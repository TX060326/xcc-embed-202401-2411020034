#include "dht11.h"

/* ---------------------------------------------------------------------------
 * DHT11 driver for STM32F407ZET6 "Xinghuo" board, on-board DHT11 at PC13.
 * R25 pulls the line high. The pin direction is switched dynamically:
 *   - output push-pull for the >=18 ms start pulse
 *   - input (no pull) to receive the 40-bit response
 * A DWT-based microsecond counter is used so TIM6 (software clock) and
 * TIM7 (digitron scan) are not disturbed.
 * Timing requirement from the lab manual: >=2 s after power-up, and >=2 s
 * between two acquisitions. That is enforced in the task state machine.
 * ------------------------------------------------------------------------ */

#define DHT11_US_TIMEOUT   1000u   /* max wait for a level, microseconds */

static void DHT11_Pin_Output(void)
{
    GPIO_InitTypeDef g;
    g.Pin = DHT11_GPIO_PIN;
    g.Mode = GPIO_MODE_OUTPUT_PP;
    g.Pull = GPIO_NOPULL;
    g.Speed = GPIO_SPEED_FREQ_LOW;
    HAL_GPIO_Init(DHT11_GPIO_PORT, &g);
}

static void DHT11_Pin_Input(void)
{
    GPIO_InitTypeDef g;
    g.Pin = DHT11_GPIO_PIN;
    g.Mode = GPIO_MODE_INPUT;
    g.Pull = GPIO_NOPULL;
    g.Speed = GPIO_SPEED_FREQ_LOW;
    HAL_GPIO_Init(DHT11_GPIO_PORT, &g);
}

static void DWT_Delay_Init(void)
{
    CoreDebug->DEMCR |= CoreDebug_DEMCR_TRCENA_Msk;
    DWT->CYCCNT = 0;
    DWT->CTRL |= DWT_CTRL_CYCCNTENA_Msk;
}

static uint32_t DWT_GetUs(void)
{
    return DWT->CYCCNT / (SystemCoreClock / 1000000u);
}

static void DWT_Delay_us(uint32_t us)
{
    uint32_t start = DWT_GetUs();
    while ((DWT_GetUs() - start) < us) { __NOP(); }
}

/* Wait until the pin reaches 'level', or timeout. Returns 0 on timeout. */
static uint8_t DHT11_WaitLevel(uint8_t level, uint32_t timeout_us)
{
    uint32_t t0 = DWT_GetUs();
    while (HAL_GPIO_ReadPin(DHT11_GPIO_PORT, DHT11_GPIO_PIN) == level) {
        if ((DWT_GetUs() - t0) >= timeout_us) return 0;
    }
    return 1;
}

/* Low-level blocking acquisition, returns raw bytes in buf[5] */
static DHT11_Result DHT11_ReadRaw(uint8_t buf[5])
{
    uint8_t i, j, bit;
    uint32_t t;
    uint8_t bytes[5] = {0,0,0,0,0};

    DHT11_Pin_Output();
    HAL_GPIO_WritePin(DHT11_GPIO_PORT, DHT11_GPIO_PIN, GPIO_PIN_RESET);
    DWT_Delay_us(18000);                 /* >18 ms start signal */
    HAL_GPIO_WritePin(DHT11_GPIO_PORT, DHT11_GPIO_PIN, GPIO_PIN_SET);
    DWT_Delay_us(30);                    /* 20-40 us high period */
    DHT11_Pin_Input();
    __NOP(); __NOP();

    /* DHT11 response: 80 us low + 80 us high */
    if (!DHT11_WaitLevel(GPIO_PIN_RESET, 100)) return DHT11_FAIL;
    if (!DHT11_WaitLevel(GPIO_PIN_SET,   100)) return DHT11_FAIL;

    /* 40 data bits */
    for (i = 0; i < 5; i++) {
        for (j = 0; j < 8; j++) {
            if (!DHT11_WaitLevel(GPIO_PIN_RESET, 80)) return DHT11_FAIL;
            t = DWT_GetUs();
            if (!DHT11_WaitLevel(GPIO_PIN_SET, 80)) return DHT11_FAIL;
            bit = ((DWT_GetUs() - t) > 40) ? 1 : 0;
            bytes[i] = (uint8_t)((bytes[i] << 1) | bit);
        }
    }

    /* Checksum: low 8 bits of the sum of the first four bytes */
    if ((uint8_t)(bytes[0] + bytes[1] + bytes[2] + bytes[3]) != bytes[4])
        return DHT11_FAIL;

    for (i = 0; i < 5; i++) buf[i] = bytes[i];
    return DHT11_OK;
}

void DHT11_Init(void)
{
    DWT_Delay_Init();
    DHT11_Pin_Input();            /* idle: released, pulled up by R25 */
}

/* Blocking read, with the required >=18 ms start and checksum check */
DHT11_Result DHT11_Read(DHT11_Data *out)
{
    uint8_t b[5];
    if (DHT11_ReadRaw(b) != DHT11_OK) { out->valid = DHT11_FAIL; return DHT11_FAIL; }
    out->humidity_int = b[0];
    out->humidity_dec = b[1];
    out->temp_int     = b[2];
    out->temp_dec     = b[3];
    out->checksum     = b[4];
    out->valid        = DHT11_OK;
    return DHT11_OK;
}

/* ---- Non-blocking task ---------------------------------------------------
 * States:
 *   0 idle / waiting >= 2 s
 *   1 start acquisition (blocking ~4 ms inside one call; does not block
 *     software clock / UART / digitron for long)
 * Called every 1 ms from the main loop. Enforces >=2 s between reads.
 */
static uint32_t s_last_read_ms = 0;   /* filled with HAL_GetTick at first call */
static uint8_t s_started = 0;

uint8_t DHT11_Task(DHT11_Data *out)
{
    uint32_t now = HAL_GetTick();
    if (!s_started) { s_started = 1; s_last_read_ms = now; return 0; }
    if ((now - s_last_read_ms) < 2000u) return 0;   /* >=2 s between reads */
    s_last_read_ms = now;

    if (DHT11_Read(out) != DHT11_OK) {
        /* Keep last valid values in *out? handled by caller: on failure the
         * caller simply ignores out and retains the previous reading. */
        return 1;   /* completed, with failure flag */
    }
    return 1;       /* completed, with fresh data */
}
