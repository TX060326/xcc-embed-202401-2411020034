#ifndef __MAIN_H
#define __MAIN_H

#ifdef __cplusplus
extern "C" {
#endif

#include "stm32f4xx_hal.h"

/* Types */
typedef uint32_t u32;
typedef uint16_t u16;
typedef uint8_t  u8;
typedef __IO uint32_t vu32;
typedef __IO uint16_t vu16;
typedef __IO uint8_t  vu8;

void Error_Handler(void);

#ifdef __cplusplus
}
#endif
#endif
