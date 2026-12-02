#ifndef __APP_H
#define __APP_H

#ifdef __cplusplus
extern "C" {
#endif

#include "main.h"
#include "dht11.h"

/* ---------------- 串口业务协议(ASCII 行, 以 \r\n 结束) ----------------
 * 旧版 7 字节无帧头二进制包/ACK 无法可靠组包: 丢一个字节就会永久错位。
 * 本实验改用可自恢复的 ASCII 行协议, 并保留 0xFF 探测恢复边界。
 *
 * 设备 -> 电脑:
 *   ENV,<t_int>,<t_dec>,<h_int>,<h_dec>\r\n     有效温湿度样本
 *   ERR,SENSOR\r\n                            DHT11 读取失败
 *   ACK,<counter>\r\n                         累计接收计数(文本 ACK)
 *   TIME,OK,<yy>,<mo>,<d>,<w>,<h>,<mi>,<s>\r\n 校时已接受并生效
 *   TIME,FAIL\r\n                             校时数据非法被拒绝
 *
 * 电脑 -> 设备:
 *   TIME,<yy>,<mo>,<d>,<w>,<h>,<mi>,<s>\r\n    校时命令(年=00..99)
 */
#define UART_RX_BUF_SIZE   128
#define UART_LINE_MAX      96

typedef struct {
    uint8_t year;      /* 00..99 -> 2000..2099 */
    uint8_t mon;
    uint8_t day;
    uint8_t wday;      /* 1=Mon..7=Sun */
    uint8_t hour;
    uint8_t min;
    uint8_t sec;
} Clock_t;

typedef struct {
    uint8_t buf[UART_RX_BUF_SIZE];
    volatile uint16_t head;
    volatile uint16_t tail;
} RxQueue_t;

typedef enum { DHT_ST_OK = 0, DHT_ST_FAIL, DHT_ST_DBG_PAUSE } DhtStatus;

extern Clock_t   g_clock;
extern RxQueue_t g_rxq;
extern uint8_t   g_rx_counter;
extern uint16_t  g_time_ack_counter;
extern DHT11_Data g_dht;
extern volatile uint8_t g_dht_status;
extern volatile uint8_t g_sec_flag;
extern volatile uint8_t g_key_flag;
extern volatile uint8_t g_tick_1ms;

void APP_Init(void);
void APP_ProcessUart(void);          /* 解析 TEXT 行: TIME/ACK */
void APP_UartByteReceived(uint8_t b);/* ISR: 入队 + 累计计数 */
void APP_ReportEnv(void);            /* 上报 ENV / ERR */
void APP_UpdateClock(void);
void APP_ProcessKeys(void);
void APP_RefreshLCD(void);
void APP_DigitronScan(void);

#ifdef __cplusplus
}
#endif
#endif
