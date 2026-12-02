/* 实验3 PWM调光与按键控制呼吸灯 - 应用逻辑 */
#include "pwm_led.h"

extern TIM_HandleTypeDef htim6;
extern TIM_HandleTypeDef htim10;

volatile uint8_t  g_tick_1ms   = 0;
volatile uint8_t  g_key_event  = 0;
uint8_t           g_key_pressed = 0;
uint8_t           g_key_stable  = 0;
uint16_t          g_key_low_ms  = 0;
uint16_t          g_key_high_ms = 0;
LedMode_t         g_led_mode   = LED_MODE_ON;
uint8_t           g_breath_speed = 0; /* 0: 2s, 1: 4s */

static uint16_t s_breath_ccr   = 0;
static int8_t   s_breath_dir   = 1;
static uint32_t s_breath_tick  = 0;
static uint32_t s_blink_tick   = 0;
static uint8_t  s_blink_on     = 0;

void PWMLED_SetCCR(uint16_t ccr)
{
    if (ccr > PWM_ARR) ccr = PWM_ARR;
    __HAL_TIM_SET_COMPARE(&htim10, TIM_CHANNEL_1, ccr);
}

void PWMLED_NextMode(void)
{
    g_led_mode = (LedMode_t)((g_led_mode + 1) % LED_MODE_COUNT);
    s_breath_ccr  = 0;
    s_breath_dir  = 1;
    s_breath_tick = 0;
    s_blink_tick  = 0;
    s_blink_on    = 0;

    switch (g_led_mode) {
        case LED_MODE_ON:
            PWMLED_SetCCR(PWM_CCR_FULL);
            break;
        case LED_MODE_BLINK:
            PWMLED_SetCCR(PWM_CCR_FULL);
            s_blink_on = 1;
            break;
        case LED_MODE_BREATH:
            PWMLED_SetCCR(0);
            break;
        default:
            break;
    }
}

void PWMLED_Init(void)
{
    g_led_mode = LED_MODE_ON;
    g_breath_speed = 0;
    s_breath_ccr = 0;
    s_breath_dir = 1;
    s_breath_tick = 0;
    s_blink_tick = 0;
    s_blink_on = 0;
    PWMLED_SetCCR(PWM_CCR_FULL);
}

/* TIM6 周期回调(1ms): 只更新时间计数与候选事件采样计数 */
void PWMLED_TIM6_Callback(void)
{
    g_tick_1ms = 1;
}

/* EXTI0 回调: 只记录候选事件, 不消抖、不跑灯效 */
void PWMLED_EXTI_Callback(uint16_t GPIO_Pin)
{
    if (GPIO_Pin == GPIO_PIN_0) {
        g_key_event = 1;
    }
}

/* 1ms 按键消抖状态机 + 灯效更新, 在主循环调用 */
void PWMLED_Process(void)
{
    if (!g_tick_1ms) return;
    g_tick_1ms = 0;

    /* ---- K1 消抖(PE0: 按下低电平, 上拉) ---- */
    uint8_t pin_low = (HAL_GPIO_ReadPin(GPIOE, GPIO_PIN_0) == GPIO_PIN_RESET);

    if (g_key_event) {
        __disable_irq();
        g_key_event = 0;
        __enable_irq();
    }

    if (pin_low) {
        if (g_key_low_ms < KEY_SAMPLE_MS) g_key_low_ms++;
        g_key_high_ms = 0;
    } else {
        if (g_key_high_ms < KEY_SAMPLE_MS) g_key_high_ms++;
        g_key_low_ms = 0;
    }

    if (!g_key_pressed && g_key_low_ms >= KEY_SAMPLE_MS) {
        g_key_pressed = 1;
        g_key_stable  = 1;   /* 一次确认按下, 按住不重复 */
    }
    if (g_key_pressed && g_key_high_ms >= KEY_SAMPLE_MS) {
        g_key_pressed = 0;   /* 稳定释放后才允许下一次 */
    }

    if (g_key_stable) {
        g_key_stable = 0;
        PWMLED_NextMode();
    }

    /* ---- 灯效 ---- */
    switch (g_led_mode) {
        case LED_MODE_ON:
            /* CCR1 保持 800, 无需周期更新 */
            break;

        case LED_MODE_BLINK:
            if (++s_blink_tick >= 500u) {
                s_blink_tick = 0;
                s_blink_on = !s_blink_on;
                PWMLED_SetCCR(s_blink_on ? PWM_CCR_FULL : PWM_CCR_OFF);
            }
            break;

        case LED_MODE_BREATH: {
            uint8_t interval = (g_breath_speed == 0) ? BREATH_UPDATE_MS
                                                      : BREATH_UPDATE_MS_4S;
            if (++s_breath_tick >= interval) {
                s_breath_tick = 0;
                s_breath_ccr += s_breath_dir * BREATH_STEP;
                if (s_breath_ccr >= PWM_ARR) {
                    s_breath_ccr = PWM_ARR;
                    s_breath_dir = -1;
                } else if (s_breath_ccr == 0) {
                    s_breath_dir = 1;
                }
                PWMLED_SetCCR(s_breath_ccr);
            }
            break;
        }
        default:
            break;
    }
}
