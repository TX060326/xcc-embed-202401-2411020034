/* UartDhtLab - 实验6 串口校时与温湿度监测
 * STM32F407ZET6 + STM32CubeMX(HAL) + Keil MDK5 (ARM Compiler 6)
 * Route B (CubeMX + Keil uVision) implementation.
 */
#include "main.h"
#include "gpio.h"
#include "fsmc.h"
#include "usart.h"
#include "app.h"
#include "dht11.h"
#include "lcd_work.h"

TIM_HandleTypeDef htim6;
TIM_HandleTypeDef htim7;
uint8_t s_uart_rx_byte;   /* one-byte IT receive buffer (shared with usart.c) */

void SystemClock_Config(void);
static void MX_TIM6_Init(void);
static void MX_TIM7_Init(void);

int main(void)
{
    HAL_Init();
    SystemClock_Config();

    MX_GPIO_Init();
    MX_USART1_UART_Init();
    MX_FSMC_Init();
    MX_TIM6_Init();
    MX_TIM7_Init();

    APP_Init();

    /* LCD init (FSMC NE4/A6 ILI9341) */
    LCD_Init();

    /* DHT11 init: >=2 s power-up wait is enforced inside DHT11_Task */
    DHT11_Init();

    /* Start timers: TIM6 = 1 Hz software clock, TIM7 = 1 kHz scan */
    HAL_TIM_Base_Start_IT(&htim6);
    HAL_TIM_Base_Start_IT(&htim7);

    /* Enable USART1 receive interrupt (one byte at a time) */
    HAL_UART_Receive_IT(&huart1, &s_uart_rx_byte, 1);

    APP_RefreshLCD();

    while (1)
    {
        APP_ProcessUart();     /* parse TIME/ACK text lines */
        APP_ProcessKeys();     /* PE0/PE1/PE2 adjust hour/min/sec */

        if (g_sec_flag) {
            g_sec_flag = 0;
            APP_UpdateClock();
        }

        /* DHT11: non-blocking task machine, >=2 s between reads.
         * On failure keep the last valid reading; never block the clock. */
        {
            DHT11_Data sample;
            uint8_t done = DHT11_Task(&sample);
            if (done) {
                if (sample.valid == DHT11_OK) {
                    /* commit atomic copy of the valid reading */
                    g_dht = sample;
                    g_dht_status = DHT_ST_OK;
                    APP_ReportEnv();
                } else {
                    /* debugger pause vs standalone failure is distinguished by
                       CDBGMCU freeze bit; treat as debug pause if core halted */
                    if ((DBGMCU->APB1FZ & DBGMCU_APB1_FZ_DBG_TIM6_STOP) != 0)
                        g_dht_status = DHT_ST_DBG_PAUSE;
                    else
                        g_dht_status = DHT_ST_FAIL;
                    /* keep previous valid g_dht */
                    APP_ReportEnv();
                }
            }
        }

        /* Refresh display once per second (or on key/packet change) */
        if (g_tick_1ms) {
            static uint16_t cnt = 0;
            g_tick_1ms = 0;
            if (++cnt >= 1000) { cnt = 0; APP_RefreshLCD(); }
        }
    }
}

/* ---- TIM6: PSC=8399, ARR=9999 -> 84 MHz/(8400*10000)=1 Hz ---- */
static void MX_TIM6_Init(void)
{
    TIM_ClockConfigTypeDef clk = {0};
    TIM_MasterConfigTypeDef mst = {0};
    __HAL_RCC_TIM6_CLK_ENABLE();

    htim6.Instance = TIM6;
    htim6.Init.Prescaler = 8399;
    htim6.Init.CounterMode = TIM_COUNTERMODE_UP;
    htim6.Init.Period = 9999;
    htim6.Init.ClockDivision = TIM_CLOCKDIVISION_DIV1;
    htim6.Init.AutoReloadPreload = TIM_AUTORELOAD_PRELOAD_ENABLE;
    if (HAL_TIM_Base_Init(&htim6) != HAL_OK) Error_Handler();

    clk.ClockSource = TIM_CLOCKSOURCE_INTERNAL;
    if (HAL_TIM_ConfigClockSource(&htim6, &clk) != HAL_OK) Error_Handler();
    mst.MasterOutputTrigger = TIM_TRGO_RESET;
    mst.MasterSlaveMode = TIM_MASTERSLAVEMODE_DISABLE;
    if (HAL_TIMEx_MasterConfigSynchronization(&htim6, &mst) != HAL_OK) Error_Handler();

    HAL_NVIC_SetPriority(TIM6_DAC_IRQn, 3, 0);
    HAL_NVIC_EnableIRQ(TIM6_DAC_IRQn);
}

/* ---- TIM7: PSC=83, ARR=999 -> 84 MHz/(84*1000)=1 kHz ---- */
static void MX_TIM7_Init(void)
{
    TIM_MasterConfigTypeDef mst = {0};
    __HAL_RCC_TIM7_CLK_ENABLE();

    htim7.Instance = TIM7;
    htim7.Init.Prescaler = 83;
    htim7.Init.CounterMode = TIM_COUNTERMODE_UP;
    htim7.Init.Period = 999;
    htim7.Init.ClockDivision = TIM_CLOCKDIVISION_DIV1;
    htim7.Init.AutoReloadPreload = TIM_AUTORELOAD_PRELOAD_ENABLE;
    if (HAL_TIM_Base_Init(&htim7) != HAL_OK) Error_Handler();

    mst.MasterOutputTrigger = TIM_TRGO_RESET;
    mst.MasterSlaveMode = TIM_MASTERSLAVEMODE_DISABLE;
    if (HAL_TIMEx_MasterConfigSynchronization(&htim7, &mst) != HAL_OK) Error_Handler();

    HAL_NVIC_SetPriority(TIM7_IRQn, 4, 0);
    HAL_NVIC_EnableIRQ(TIM7_IRQn);
}

/* ---- System clock: HSE 8 MHz -> PLL 168 MHz, APB1 42 MHz (timers 84 MHz) ---- */
void SystemClock_Config(void)
{
    RCC_OscInitTypeDef osc = {0};
    RCC_ClkInitTypeDef clk = {0};

    osc.OscillatorType = RCC_OSCILLATORTYPE_HSE;
    osc.HSEState = RCC_HSE_ON;
    osc.PLL.PLLState = RCC_PLL_ON;
    osc.PLL.PLLSource = RCC_PLLSOURCE_HSE;
    osc.PLL.PLLM = 4;
    osc.PLL.PLLN = 168;
    osc.PLL.PLLP = RCC_PLLP_DIV2;
    osc.PLL.PLLQ = 7;
    if (HAL_RCC_OscConfig(&osc) != HAL_OK) Error_Handler();

    clk.ClockType = RCC_CLOCKTYPE_HCLK|RCC_CLOCKTYPE_SYSCLK|
                    RCC_CLOCKTYPE_PCLK1|RCC_CLOCKTYPE_PCLK2;
    clk.SYSCLKSource = RCC_SYSCLKSOURCE_PLLCLK;
    clk.AHBCLKDivider = RCC_SYSCLK_DIV1;
    clk.APB1CLKDivider = RCC_HCLK_DIV4;
    clk.APB2CLKDivider = RCC_HCLK_DIV2;
    if (HAL_RCC_ClockConfig(&clk, FLASH_LATENCY_5) != HAL_OK) Error_Handler();
}

void Error_Handler(void)
{
    __disable_irq();
    while (1) {}
}
