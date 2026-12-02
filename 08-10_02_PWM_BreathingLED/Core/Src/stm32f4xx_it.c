/* Interrupt handlers - 08-10_02_PWM_BreathingLED */
#include "main.h"
#include "stm32f4xx_it.h"
#include "pwm_led.h"

extern TIM_HandleTypeDef htim6;

void SysTick_Handler(void)
{
    HAL_IncTick();
}

/* TIM6: 1ms 应用节拍 -> 只置标志, 灯效在主循环处理 */
void TIM6_DAC_IRQHandler(void)
{
    if (__HAL_TIM_GET_FLAG(&htim6, TIM_FLAG_UPDATE) != RESET) {
        __HAL_TIM_CLEAR_IT(&htim6, TIM_IT_UPDATE);
        PWMLED_TIM6_Callback();
    }
}

/* PE0 K1 下降沿 EXTI: 只记录候选事件 */
void EXTI0_IRQHandler(void)
{
    HAL_GPIO_EXTI_IRQHandler(GPIO_PIN_0);
}

/* HAL 用户回调: 记录候选边沿 */
void HAL_GPIO_EXTI_Callback(uint16_t GPIO_Pin)
{
    PWMLED_EXTI_Callback(GPIO_Pin);
}

void NMI_Handler(void) {}
void HardFault_Handler(void) { while (1) {} }
void MemManage_Handler(void) { while (1) {} }
void BusFault_Handler(void)  { while (1) {} }
void UsageFault_Handler(void){ while (1) {} }
void SVC_Handler(void) {}
void DebugMon_Handler(void) {}
void PendSV_Handler(void) {}
