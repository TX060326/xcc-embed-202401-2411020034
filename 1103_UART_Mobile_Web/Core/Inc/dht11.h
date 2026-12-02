#ifndef __DHT11_H
#define __DHT11_H
#ifdef __cplusplus
extern "C" {
#endif
#include "main.h"

/* DHT11 data pin: PC13, on-board U11, R25 pull-up, dynamic direction switching */
#define DHT11_GPIO_PORT   GPIOC
#define DHT11_GPIO_PIN    GPIO_PIN_13

typedef enum {
    DHT11_FAIL = 0,
    DHT11_OK   = 1
} DHT11_Result;

typedef struct {
    uint8_t humidity_int;
    uint8_t humidity_dec;
    uint8_t temp_int;
    uint8_t temp_dec;
    uint8_t checksum;
    DHT11_Result valid;
} DHT11_Data;

void DHT11_Init(void);
/* Non-blocking state machine. Call periodically (every ~1 ms) from main loop.
   Returns 1 when a new sample completes (valid or failed), 0 otherwise. */
uint8_t DHT11_Task(DHT11_Data *out);
/* Legacy blocking read (kept for reference/simple use). */
DHT11_Result DHT11_Read(DHT11_Data *out);

#ifdef __cplusplus
}
#endif
#endif
