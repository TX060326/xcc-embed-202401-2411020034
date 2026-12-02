#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""1103_UART_Mobile_Web 上位机网关
============================================================
串口(USART1, 115200 8N1) <-> 电脑缓存 <-> HTTP(8765) <-> 手机网页

功能:
  * 读取开发板上报的 ENV / ERR / ACK / TIME 文本行, 保存最新有效样本与接收时间
  * 历史最多 180 个样本, 超过 7 秒无有效样本标记过期, 断开标记 disconnected
  * 手机点击"校时" -> 上位机用电脑本地时间下发 TIME 命令, 等待设备 TIME,OK 确认
  * HTTP 202 表示校时请求已排队, 不等于校时成功(必须以 TIME,OK 为准)
  * 设备断开后自动重连; 端口名变化需重启并指定新端口

用法:
  python server.py --port COM3                 # 指定串口
  python server.py --port COM3 --http-port 8765
  python server.py --list                      # 列出可用串口
  python server.py --port COM3 --simulate      # 无硬件演示(模拟数据, 仅供界面调试)

依赖: pip install pyserial
"""
import argparse
import json
import os
import re
import sys
import threading
import time
from datetime import datetime
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer

WEB_DIR = os.path.dirname(os.path.abspath(__file__))
HISTORY_MAX = 180
STALE_SEC = 7.0

# ---------------------- 全局缓存 ----------------------
state = {
    "connected": False,
    "port": "",
    "status": "disconnected",     # disconnected | ok | stale | sensor_error
    "temp": None,
    "humidity": None,
    "sample_time": None,          # 上位机收到样本的时间
    "device_time": None,          # 设备 LCD 软件时钟(若上报)
    "history": [],                # [{t, temp, humidity}]
    "counter": 0,                 # 累计 ACK
    "last_line": "",
    "time_request": None,         # {"status": "queued|ok|fail", "at":..., "detail":...}
}
state_lock = threading.Lock()

# ---------------------- 串口线程 ----------------------
class SerialGateway(threading.Thread):
    def __init__(self, port, baudrate=115200, simulate=False):
        super().__init__(daemon=True)
        self.port = port
        self.baudrate = baudrate
        self.simulate = simulate
        self.stop_flag = threading.Event()
        self.ser = None
        self.pending_time = None      # (sent_at, payload)
        self.line_buf = bytearray()

    def open(self):
        if self.simulate:
            return True
        try:
            import serial
            self.ser = serial.Serial(self.port, self.baudrate, timeout=0.2)
            return True
        except Exception as e:
            print(f"[SER] 打开 {self.port} 失败: {e}", flush=True)
            return False

    def run(self):
        if not self.open():
            with state_lock:
                state["status"] = "disconnected"
            return
        print(f"[SER] 已连接 {self.port} @ {self.baudrate}", flush=True)
        with state_lock:
            state["connected"] = True
            state["port"] = self.port

        _serial = None
        if not self.simulate:
            import serial as _serial
        last_sim = 0.0
        while not self.stop_flag.is_set():
            try:
                if self.simulate:
                    time.sleep(1.0)
                    if time.time() - last_sim < 2.0:
                        continue
                    last_sim = time.time()
                    self.handle_line("ENV,25,6,58,3")
                    continue

                if self.ser and self.ser.in_waiting:
                    data = self.ser.read(self.ser.in_waiting)
                    self.feed(data)
                else:
                    time.sleep(0.02)

                # 校时超时判定
                if self.pending_time and time.time() - self.pending_time[0] > 5.0:
                    with state_lock:
                        if state.get("time_request", {}).get("status") == "queued":
                            state["time_request"] = {
                                "status": "fail", "at": datetime.now().isoformat(timespec="seconds"),
                                "detail": "等待设备确认超时"
                            }
                    self.pending_time = None
            except Exception as e:
                if _serial is not None and not isinstance(e, _serial.SerialException) and not isinstance(e, OSError):
                    raise
                print(f"[SER] 断开: {e}, 尝试重连...", flush=True)
                with state_lock:
                    state["connected"] = False
                    state["status"] = "disconnected"
                self.close_port()
                time.sleep(1.0)
                self.open()
                with state_lock:
                    state["connected"] = self.ser is not None

        self.close_port()

    def close_port(self):
        if self.ser:
            try:
                self.ser.close()
            except Exception:
                pass
            self.ser = None

    def feed(self, data):
        for b in data:
            if b == 0xFF:
                self.line_buf.clear()          # 0xFF 探测: 恢复组包边界
                continue
            if b == 0x0D:
                continue
            if b == 0x0A:
                if self.line_buf:
                    try:
                        self.handle_line(self.line_buf.decode("ascii", "replace"))
                    except Exception as e:
                        print(f"[SER] 解析失败: {e}", flush=True)
                    self.line_buf.clear()
                continue
            if len(self.line_buf) < 128:
                self.line_buf.append(b)

    def handle_line(self, line):
        with state_lock:
            state["last_line"] = line
        print("[RX]", line, flush=True)

        if line.startswith("ENV,"):
            m = re.match(r"ENV,(\d+),(\d+),(\d+),(\d+)", line)
            if m:
                ti, td, hi, hd = map(int, m.groups())
                temp = ti + td / 10.0
                hum = hi + hd / 10.0
                now = datetime.now()
                with state_lock:
                    state["temp"] = temp
                    state["humidity"] = hum
                    state["sample_time"] = now.isoformat(timespec="seconds")
                    state["status"] = "ok"
                    state["history"].append({
                        "t": now.isoformat(timespec="seconds"),
                        "temp": temp, "humidity": hum
                    })
                    if len(state["history"]) > HISTORY_MAX:
                        state["history"] = state["history"][-HISTORY_MAX:]
            return

        if line.startswith("ERR"):
            with state_lock:
                # 故障: 保留旧值并标错
                if state["status"] == "ok":
                    state["status"] = "sensor_error"
            return

        if line.startswith("ACK,"):
            m = re.match(r"ACK,(\d+)", line)
            if m:
                with state_lock:
                    state["counter"] = int(m.group(1))
            return

        if line.startswith("TIME,OK"):
            with state_lock:
                state["time_request"] = {
                    "status": "ok", "at": datetime.now().isoformat(timespec="seconds"),
                    "detail": line
                }
            self.pending_time = None
            return

        if line == "TIME,FAIL":
            with state_lock:
                state["time_request"] = {
                    "status": "fail", "at": datetime.now().isoformat(timespec="seconds"),
                    "detail": "设备拒绝非法时间"
                }
            self.pending_time = None

    def request_time(self, payload):
        """payload: 'TIME,yy,mo,d,w,h,mi,s\\r\\n'"""
        if self.simulate:
            with state_lock:
                state["time_request"] = {
                    "status": "ok", "at": datetime.now().isoformat(timespec="seconds"),
                    "detail": "SIM TIME,OK"
                }
            return True
        if not self.ser:
            return False
        try:
            self.ser.write(payload.encode("ascii"))
            self.pending_time = (time.time(), payload)
            return True
        except Exception as e:
            print(f"[SER] 下发校时失败: {e}", flush=True)
            return False


gateway = None  # type: SerialGateway

# ---------------------- HTTP ----------------------
class Handler(BaseHTTPRequestHandler):
    def log_message(self, fmt, *args):
        pass

    def _send(self, code, body, content_type="application/json; charset=utf-8"):
        data = body.encode("utf-8") if isinstance(body, str) else body
        self.send_response(code)
        self.send_header("Content-Type", content_type)
        self.send_header("Content-Length", str(len(data)))
        self.send_header("Cache-Control", "no-store")
        self.send_header("Access-Control-Allow-Origin", "*")
        self.end_headers()
        self.wfile.write(data)

    def do_GET(self):
        path = self.path.split("?", 1)[0]
        if path == "/api/state":
            with state_lock:
                snap = json.loads(json.dumps(state))
                if snap["sample_time"]:
                    age = (datetime.now() - datetime.fromisoformat(snap["sample_time"])).total_seconds()
                    if age > STALE_SEC and snap["status"] == "ok":
                        snap["status"] = "stale"
            self._send(200, json.dumps(snap, ensure_ascii=False))
            return
        if path in ("/", "/index.html"):
            try:
                with open(os.path.join(WEB_DIR, "index.html"), "r", encoding="utf-8") as f:
                    self._send(200, f.read(), "text/html; charset=utf-8")
            except FileNotFoundError:
                self._send(404, "index.html not found", "text/plain; charset=utf-8")
            return
        self._send(404, "not found", "text/plain; charset=utf-8")

    def do_POST(self):
        path = self.path.split("?", 1)[0]
        if path == "/api/time":
            n = datetime.now()
            wday = n.isoweekday()  # 1=Mon..7=Sun
            payload = ("TIME,%02d,%02d,%02d,%d,%02d,%02d,%02d\r\n" %
                       (n.year % 100, n.month, n.day, wday, n.hour, n.minute, n.second))
            queued = bool(gateway and gateway.request_time(payload))
            with state_lock:
                state["time_request"] = {
                    "status": "queued" if queued else "fail",
                    "at": n.isoformat(timespec="seconds"),
                    "detail": payload.strip()
                }
            # 202 仅表示已排队, 需等待设备 TIME,OK
            self._send(202, json.dumps({"queued": queued, "payload": payload.strip(),
                                        "note": "HTTP 202 只表示排队; 请以 TIME,OK 为准"},
                                       ensure_ascii=False))
            return
        self._send(404, "not found", "text/plain; charset=utf-8")


def main():
    global gateway
    ap = argparse.ArgumentParser(description="1103_UART_Mobile_Web 上位机网关")
    ap.add_argument("--port", default="", help="串口号, 如 COM3; 留空则自动探测")
    ap.add_argument("--baud", type=int, default=115200)
    ap.add_argument("--http-port", type=int, default=8765)
    ap.add_argument("--list", action="store_true", help="列出串口后退出")
    ap.add_argument("--simulate", action="store_true", help="模拟数据(无硬件演示)")
    args = ap.parse_args()

    try:
        import serial
        if args.list:
            ports = [p.device for p in serial.tools.list_ports.comports()]
            print("可用串口:", ports if ports else "(无)")
            return
        port = args.port
        if not port and not args.simulate:
            ports = [p.device for p in serial.tools.list_ports.comports()]
            port = ports[0] if ports else ""
            if port:
                print(f"[INIT] 自动选择串口 {port}")
    except ImportError:
        if not args.simulate:
            print("需要 pyserial: pip install pyserial", file=sys.stderr)
            return
        port = ""

    if not args.simulate and not port:
        print("未找到可用串口; 可用 --list 查看或用 --simulate 演示", file=sys.stderr)
        return

    gateway = SerialGateway(port, args.baud, args.simulate)
    gateway.start()

    with state_lock:
        state["port"] = port or "SIMULATE"

    srv = ThreadingHTTPServer(("0.0.0.0", args.http_port), Handler)
    print(f"[WEB] 服务已启动: http://localhost:{args.http_port}  (手机用电脑IP:{args.http_port})", flush=True)
    print("[提示] 退出按 Ctrl+C", flush=True)
    try:
        srv.serve_forever()
    except KeyboardInterrupt:
        pass
    finally:
        gateway.stop_flag.set()
        srv.shutdown()
        print("\n[EXIT] 已停止", flush=True)


if __name__ == "__main__":
    main()
