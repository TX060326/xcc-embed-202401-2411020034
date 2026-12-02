/* USART1: PA9 TX / PA10 RX, 115200 8N1, no flow control */
#include "usart.h"
#include "app.h"

UART_HandleTypeDef huart1;
extern uint8_t s_uart_rx_byte;   /* one-byte IT receive buffer in main.c */

void MX_USART1_UART_Init(void)
{
    huart1.Instance = USART1;
    huart1.Init.BaudRate = 115200;
    huart1.Init.WordLength = UART_WORDLENGTH_8B;
    huart1.Init.StopBits = UART_STOPBITS_1;
    huart1.Init.Parity = UART_PARITY_NONE;
    huart1.Init.Mode = UART_MODE_TX_RX;
    huart1.Init.HwFlowCtl = UART_HWCONTROL_NONE;
    huart1.Init.OverSampling = UART_OVERSAMPLING_16;
    if (HAL_UART_Init(&huart1) != HAL_OK)
        Error_Handler();
}

void HAL_UART_MspInit(UART_HandleTypeDef *u)
{
    GPIO_InitTypeDef g = {0};
    if (u->Instance != USART1) return;

    __HAL_RCC_USART1_CLK_ENABLE();
    __HAL_RCC_GPIOA_CLK_ENABLE();

    g.Pin = GPIO_PIN_9;
    g.Mode = GPIO_MODE_AF_PP;
    g.Pull = GPIO_NOPULL;
    g.Speed = GPIO_SPEED_FREQ_VERY_HIGH;
    g.Alternate = GPIO_AF7_USART1;
    HAL_GPIO_Init(GPIOA, &g);

    g.Pin = GPIO_PIN_10;
    g.Mode = GPIO_MODE_INPUT;
    g.Pull = GPIO_NOPULL;
    HAL_GPIO_Init(GPIOA, &g);

    HAL_NVIC_SetPriority(USART1_IRQn, 5, 0);
    HAL_NVIC_EnableIRQ(USART1_IRQn);
}

/* Called by HAL_UART_IRQHandler when one byte has been received */
void HAL_UART_RxCpltCallback(UART_HandleTypeDef *u)
{
    if (u->Instance == USART1) {
        APP_UartByteReceived(s_uart_rx_byte);  /* enqueue + echo counter */
        HAL_UART_Receive_IT(&huart1, &s_uart_rx_byte, 1); /* re-arm */
    }
}
