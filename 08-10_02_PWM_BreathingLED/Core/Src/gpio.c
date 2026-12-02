/* GPIO configuration - 08-10_02_PWM_BreathingLED
 * PE0: K1, pull-up, falling-edge EXTI
 * PF6: TIM10_CH1 PWM output (AF3), configured in main.c MX_TIM10_Init
 */
#include "gpio.h"

void MX_GPIO_Init(void)
{
    GPIO_InitTypeDef g = {0};

    __HAL_RCC_GPIOE_CLK_ENABLE();
    __HAL_RCC_GPIOF_CLK_ENABLE();

    /* PE0: K1, 上拉, 下降沿外部中断 */
    g.Pin   = GPIO_PIN_0;
    g.Mode  = GPIO_MODE_IT_FALLING;
    g.Pull  = GPIO_PULLUP;
    g.Speed = GPIO_SPEED_FREQ_LOW;
    HAL_GPIO_Init(GPIOE, &g);

    HAL_NVIC_SetPriority(EXTI0_IRQn, 5, 0);
    HAL_NVIC_EnableIRQ(EXTI0_IRQn);
}
