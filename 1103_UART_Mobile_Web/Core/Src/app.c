/* 1103_UART_Mobile_Web - 应用逻辑
 * 在 UartDhtLab(串口校时+DHT11+LCD)基础上增加:
 *   - ENV/ERR 文本上报到 USART1
 *   - ACK 文本累计计数(替代旧二进制回显)
 *   - TIME 文本校时命令与 OK/FAIL 确认
 */
#include "app.h"
#include "lcd_work.h"
#include "usart.h"
#include "string.h"
#include "stdio.h"

Clock_t   g_clock = {26, 11, 28, 6, 9, 41, 33};
RxQueue_t g_rxq;
uint8_t   g_rx_counter = 0;
uint16_t  g_time_ack_counter = 0;
DHT11_Data g_dht;
volatile uint8_t g_dht_status = DHT_ST_FAIL;
volatile uint8_t g_sec_flag = 0;
volatile uint8_t g_key_flag = 0;
volatile uint8_t g_tick_1ms = 0;

static uint8_t s_line[UART_LINE_MAX];
static uint8_t s_line_len = 0;

static void uart_send_str(const char *s)
{
    HAL_UART_Transmit(&huart1, (uint8_t *)s, strlen(s), 100);
}

static uint8_t days_in_month(uint8_t y, uint8_t m)
{
    static const uint8_t dm[12] = {31,28,31,30,31,30,31,31,30,31,30,31};
    if (m < 1 || m > 12) return 0;
    if (m == 2) {
        uint16_t yy = 2000u + y;
        if ((yy % 4 == 0 && yy % 100 != 0) || (yy % 400 == 0)) return 29;
    }
    return dm[m-1];
}

/* ---- ISR 回调: 入队 + 累计计数(文本 ACK) ---- */
void APP_UartByteReceived(uint8_t b)
{
    uint16_t next = (g_rxq.head + 1u) % UART_RX_BUF_SIZE;
    if (next != g_rxq.tail) {
        g_rxq.buf[g_rxq.head] = b;
        g_rxq.head = next;
    }
    g_rx_counter++;
}

/* ---- 逐字节组行; 0xFF 作为重同步探测字节 ---- */
static void parse_line(uint8_t *line, uint8_t len)
{
    char s[UART_LINE_MAX + 1];
    uint8_t i;
    for (i = 0; i < len && i < UART_LINE_MAX; i++) s[i] = (char)line[i];
    s[len] = '\0';
    if (strncmp(s, "TIME,", 5) != 0) return;

    uint8_t y,mo,d,w,h,mi,se;
    int n = sscanf(s, "TIME,%hhu,%hhu,%hhu,%hhu,%hhu,%hhu,%hhu",
                   &y,&mo,&d,&w,&h,&mi,&se);
    if (n != 7) {
        uart_send_str("TIME,FAIL\r\n");
        return;
    }
    /* 合法性检查: 日期、 weekday、时分秒 */
    if (y <= 99 && mo >= 1 && mo <= 12 && d >= 1 && d <= days_in_month(y,mo) &&
        w >= 1 && w <= 7 && h <= 23 && mi <= 59 && se <= 59) {
        g_clock.year=y; g_clock.mon=mo; g_clock.day=d; g_clock.wday=w;
        g_clock.hour=h; g_clock.min=mi; g_clock.sec=se;
        g_time_ack_counter++;
        char ack[64];
        snprintf(ack, sizeof(ack), "TIME,OK,%02u,%02u,%02u,%u,%02u,%02u,%02u\r\n",
                 y,mo,d,w,h,mi,se);
        uart_send_str(ack);
    } else {
        uart_send_str("TIME,FAIL\r\n");
    }
}

void APP_ProcessUart(void)
{
    while (g_rxq.tail != g_rxq.head) {
        uint8_t b = g_rxq.buf[g_rxq.tail];
        g_rxq.tail = (g_rxq.tail + 1u) % UART_RX_BUF_SIZE;

        if (b == 0xFF) { s_line_len = 0; continue; }  /* 重同步边界 */
        if (b == '\r') continue;
        if (b == '\n') {
            if (s_line_len > 0) parse_line(s_line, s_line_len);
            s_line_len = 0;
            continue;
        }
        if (s_line_len < UART_LINE_MAX) s_line[s_line_len++] = b;
        else s_line_len = 0;  /* 超长行丢弃, 等下一行恢复 */
    }
}

/* ---- 上报 ENV/ERR(每次有效采样调用) ---- */
void APP_ReportEnv(void)
{
    char line[64];
    if (g_dht_status == DHT_ST_OK) {
        snprintf(line, sizeof(line), "ENV,%u,%u,%u,%u\r\n",
                 g_dht.temp_int, g_dht.temp_dec,
                 g_dht.humidity_int, g_dht.humidity_dec);
    } else {
        snprintf(line, sizeof(line), "ERR,SENSOR\r\n");
    }
    uart_send_str(line);
}

/* ---- 1秒软件时钟 ---- */
void APP_UpdateClock(void)
{
    g_clock.sec++;
    if (g_clock.sec >= 60) {
        g_clock.sec = 0;
        g_clock.min++;
        if (g_clock.min >= 60) {
            g_clock.min = 0;
            g_clock.hour++;
            if (g_clock.hour >= 24) g_clock.hour = 0;
        }
    }
}

#define KEY_DEBOUNCE_MS 20
static uint32_t s_key_time[3] = {0,0,0};

void APP_ProcessKeys(void)
{
    uint8_t f = g_key_flag;
    if (!f) return;
    __disable_irq(); g_key_flag = 0; __enable_irq();

    if (f & 0x01) {
        if (HAL_GetTick() - s_key_time[0] > KEY_DEBOUNCE_MS &&
            HAL_GPIO_ReadPin(GPIOE, GPIO_PIN_0) == GPIO_PIN_RESET) {
            g_clock.hour = (g_clock.hour + 1) % 24;
            s_key_time[0] = HAL_GetTick();
        }
    }
    if (f & 0x02) {
        if (HAL_GetTick() - s_key_time[1] > KEY_DEBOUNCE_MS &&
            HAL_GPIO_ReadPin(GPIOE, GPIO_PIN_1) == GPIO_PIN_RESET) {
            g_clock.min = (g_clock.min + 1) % 60;
            s_key_time[1] = HAL_GetTick();
        }
    }
    if (f & 0x04) {
        if (HAL_GetTick() - s_key_time[2] > KEY_DEBOUNCE_MS &&
            HAL_GPIO_ReadPin(GPIOE, GPIO_PIN_2) == GPIO_PIN_RESET) {
            g_clock.sec = 0;
            s_key_time[2] = HAL_GetTick();
        }
    }
}

#define DIGITRON_LATCH_ADDR  ((uint32_t)0x68000000)
static const uint8_t seg_tab[10] = {
    0xC0,0xF9,0xA4,0xB0,0x99,0x92,0x82,0xF8,0x80,0x90
};
void APP_DigitronScan(void)
{
    static uint8_t idx = 0;
    uint8_t d;
    switch (idx) {
        case 0: d = g_clock.hour/10; break;
        case 1: d = g_clock.hour%10; break;
        case 2: d = g_clock.min/10;  break;
        case 3: d = g_clock.min%10;  break;
        case 4: d = g_clock.sec/10;  break;
        default:d = g_clock.sec%10;  break;
    }
    *(volatile uint8_t *)(DIGITRON_LATCH_ADDR) = seg_tab[d];
    idx = (idx + 1u) % 6u;
}

static const char *week_str[8] = {"","Mon","Tue","Wed","Thu","Fri","Sat","Sun"};

void APP_RefreshLCD(void)
{
    char line[32];
    uint16_t x, wday_y = 108;
    LCD_Fill(0,0,239,159,WHITE);
    LCD_Fill(0,160,239,319,BLUE);
    LCD_ShowString(8,8,224,24,16,(uint8_t *)"UART + DHT11 + WEB",BLACK,WHITE);
    snprintf(line,sizeof(line),"%02d:%02d:%02d",g_clock.hour,g_clock.min,g_clock.sec);
    LCD_ShowString(20,40,200,32,24,(uint8_t *)line,BLACK,WHITE);
    snprintf(line,sizeof(line),"20%02d-%02d-%02d",g_clock.year,g_clock.mon,g_clock.day);
    LCD_ShowString(30,78,180,24,16,(uint8_t *)line,BLACK,WHITE);
    LCD_Fill(70,wday_y,170,wday_y+23,WHITE);
    {
        const char *ws = week_str[g_clock.wday];
        uint8_t len = (uint8_t)strlen(ws);
        x = (uint16_t)(120 - len*8/2);
        LCD_ShowString(x,wday_y,120,24,16,(uint8_t *)ws,BLACK,WHITE);
    }
    snprintf(line,sizeof(line),"Temp : %2d.%d C",g_dht.temp_int,g_dht.temp_dec);
    LCD_ShowString(12,176,216,24,16,(uint8_t *)line,WHITE,BLUE);
    snprintf(line,sizeof(line),"Humi : %2d.%d %%",g_dht.humidity_int,g_dht.humidity_dec);
    LCD_ShowString(12,206,216,24,16,(uint8_t *)line,WHITE,BLUE);
    {
        const char *st;
        if (g_dht_status == DHT_ST_OK) st = "DHT11: OK";
        else if (g_dht_status == DHT_ST_DBG_PAUSE) st = "DHT11: DBG PAUSE";
        else st = "DHT11: FAIL";
        LCD_ShowString(12,236,216,24,16,(uint8_t *)st,WHITE,BLUE);
    }
    LCD_ShowString(12,276,216,20,12,(uint8_t *)"UART1 115200 -> PC",GRAY,BLUE);
}

void APP_Init(void)
{
    memset(&g_rxq, 0, sizeof(g_rxq));
    memset(&g_dht, 0, sizeof(g_dht));
    s_line_len = 0;
    g_dht_status = DHT_ST_FAIL;
}
