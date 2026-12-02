/* Interrupt handlers for UartDhtLab */
#include "main.h"
#include "stm32f4xx_it.h"
#include "app.h"
#include "usart.h"

extern TIM_HandleTypeDef htim6;
extern TIM_HandleTypeDef htim7;

void SysTick_Handler(void) { HAL_IncTick(); }

void USART1_IRQHandler(void)
{
    HAL_UART_IRQHandler(&huart1);
}

/* TIM6: 1 Hz software clock tick */
void TIM6_DAC_IRQHandler(void)
{
    if (__HAL_TIM_GET_FLAG(&htim6, TIM_FLAG_UPDATE) != RESET) {
        __HAL_TIM_CLEAR_IT(&htim6, TIM_IT_UPDATE);
        g_sec_flag = 1;
    }
}

/* TIM7: 1 kHz digitron scan + 1 ms flag */
void TIM7_IRQHandler(void)
{
    if (__HAL_TIM_GET_FLAG(&htim7, TIM_FLAG_UPDATE) != RESET) {
        __HAL_TIM_CLEAR_IT(&htim7, TIM_IT_UPDATE);
        g_tick_1ms = 1;
        APP_DigitronScan();
    }
}

void EXTI0_IRQHandler(void)
{
    HAL_GPIO_EXTI_IRQHandler(GPIO_PIN_0);
}
void EXTI1_IRQHandler(void)
{
    HAL_GPIO_EXTI_IRQHandler(GPIO_PIN_1);
}
void EXTI2_IRQHandler(void)
{
    HAL_GPIO_EXTI_IRQHandler(GPIO_PIN_2);
}

/* HAL EXTI callback: mark key press (main loop debounces) */
void HAL_GPIO_EXTI_Callback(uint16_t GPIO_Pin)
{
    switch (GPIO_Pin) {
        case GPIO_PIN_0: g_key_flag |= 0x01; break;
        case GPIO_PIN_1: g_key_flag |= 0x02; break;
        case GPIO_PIN_2: g_key_flag |= 0x04; break;
        default: break;
    }
}

void NMI_Handler(void) {}
void HardFault_Handler(void) { while (1) {} }
void MemManage_Handler(void) { while (1) {} }
void BusFault_Handler(void)  { while (1) {} }
void UsageFault_Handler(void){ while (1) {} }
void SVC_Handler(void) {}
void DebugMon_Handler(void) {}
void PendSV_Handler(void) {}
