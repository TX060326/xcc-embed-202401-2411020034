#ifndef __PWM_LED_H
#define __PWM_LED_H

#ifdef __cplusplus
extern "C" {
#endif

#include "main.h"

/* ---------------- 实验3 参数 ----------------
 * TIM6:  84 MHz / (83+1) / (999+1) = 1 kHz -> 1 ms 应用节拍
 * TIM10: 168 MHz / (20+1) / (799+1) = 10 kHz PWM
 * 有效占空比 = CCR1 / (ARR+1) = CCR1 / 800
 * LED 低有效且采用 PWM Mode 1 / Low 极性 => CCR1 越大, 有效低电平时间越长, LED 越亮。
 */
#define PWM_ARR             800u
#define PWM_CCR_FULL        800u   /* 常亮 */
#define PWM_CCR_OFF         0u     /* 熄灭 */

/* 呼吸参数 */
#define BREATH_STEP         4u
#define BREATH_UPDATE_MS    5u     /* 基础2s版本: 800/4*5ms*2 = 2.0s */
#define BREATH_UPDATE_MS_4S 10u    /* 4s版本:   800/4*10ms*2 = 4.0s */

/* 按键消抖(1ms采样) */
#define KEY_SAMPLE_MS       20u

typedef enum {
    LED_MODE_ON = 0,
    LED_MODE_BLINK,
    LED_MODE_BREATH,
    LED_MODE_COUNT
} LedMode_t;

/* 全局状态(定义于 pwm_led.c) */
extern volatile uint8_t  g_tick_1ms;
extern volatile uint8_t  g_key_event;
extern uint8_t           g_key_pressed;
extern uint8_t           g_key_stable;
extern uint16_t          g_key_low_ms;
extern uint16_t          g_key_high_ms;
extern LedMode_t         g_led_mode;

/* 当前呼吸速度: 0=2s(默认), 1=4s */
extern uint8_t           g_breath_speed;

void PWMLED_Init(void);
void PWMLED_Process(void);
void PWMLED_SetCCR(uint16_t ccr);
void PWMLED_NextMode(void);
void PWMLED_TIM6_Callback(void);
void PWMLED_EXTI_Callback(uint16_t GPIO_Pin);

#ifdef __cplusplus
}
#endif
#endif
