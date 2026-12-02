/* FSMC configuration for STM32F407ZET6
 * Bank1 NE4 (PG12) + A6 (PF12) + 16-bit bus -> ILI9341 LCD
 * Bank1 NE3 (PG10) + 8-bit/16-bit bus        -> digitron latch
 * Generated in the style of STM32CubeMX HAL code.
 */
#include "fsmc.h"

SRAM_HandleTypeDef hsram1;

void MX_FSMC_Init(void)
{
    FSMC_NORSRAM_TimingTypeDef Timing = {0};
    FSMC_NORSRAM_TimingTypeDef ExtTiming = {0};

    hsram1.Instance   = FSMC_NORSRAM_DEVICE;
    hsram1.Extended   = FSMC_NORSRAM_EXTENDED_DEVICE;
    hsram1.Init.NSBank            = FSMC_NORSRAM_BANK4;   /* NE4 -> LCD */
    hsram1.Init.DataAddressMux    = FSMC_DATA_ADDRESS_MUX_DISABLE;
    hsram1.Init.MemoryType        = FSMC_MEMORY_TYPE_SRAM;
    hsram1.Init.MemoryDataWidth   = FSMC_NORSRAM_MEM_BUS_WIDTH_16;
    hsram1.Init.BurstAccessMode   = FSMC_BURST_ACCESS_MODE_DISABLE;
    hsram1.Init.WaitSignalPolarity= FSMC_WAIT_SIGNAL_POLARITY_LOW;
    hsram1.Init.WrapMode          = FSMC_WRAP_MODE_DISABLE;
    hsram1.Init.WaitSignalActive  = FSMC_WAIT_TIMING_BEFORE_WS;
    hsram1.Init.WriteOperation    = FSMC_WRITE_OPERATION_ENABLE;
    hsram1.Init.WaitSignal        = FSMC_WAIT_SIGNAL_DISABLE;
    hsram1.Init.ExtendedMode      = FSMC_EXTENDED_MODE_ENABLE;
    hsram1.Init.AsynchronousWait  = FSMC_ASYNCHRONOUS_WAIT_DISABLE;
    hsram1.Init.WriteBurst        = FSMC_WRITE_BURST_DISABLE;
    hsram1.Init.PageSize          = FSMC_PAGE_SIZE_NONE;

    Timing.AddressSetupTime       = 2;
    Timing.AddressHoldTime        = 15;
    Timing.DataSetupTime          = 15;
    Timing.BusTurnAroundDuration  = 15;
    Timing.CLKDivision            = 16;
    Timing.DataLatency            = 17;
    Timing.AccessMode             = FSMC_ACCESS_MODE_A;

    ExtTiming.AddressSetupTime    = 2;
    ExtTiming.AddressHoldTime     = 15;
    ExtTiming.DataSetupTime       = 3;
    ExtTiming.BusTurnAroundDuration = 3;
    ExtTiming.CLKDivision         = 16;
    ExtTiming.DataLatency         = 17;
    ExtTiming.AccessMode          = FSMC_ACCESS_MODE_A;

    if (HAL_SRAM_Init(&hsram1, &Timing, &ExtTiming) != HAL_OK)
        Error_Handler();
}

static uint32_t FSMC_Initialized = 0;

static void HAL_FSMC_MspInit(void)
{
    GPIO_InitTypeDef g = {0};
    if (FSMC_Initialized) return;
    FSMC_Initialized = 1;

    __HAL_RCC_FSMC_CLK_ENABLE();

    /* PF12 -> FSMC_A6 (LCD RS) */
    g.Pin = GPIO_PIN_12;
    g.Mode = GPIO_MODE_AF_PP; g.Pull = GPIO_NOPULL;
    g.Speed = GPIO_SPEED_FREQ_VERY_HIGH; g.Alternate = GPIO_AF12_FSMC;
    HAL_GPIO_Init(GPIOF, &g);

    /* PE7..PE15 -> FSMC_D4..D12 */
    g.Pin = GPIO_PIN_7|GPIO_PIN_8|GPIO_PIN_9|GPIO_PIN_10|
            GPIO_PIN_11|GPIO_PIN_12|GPIO_PIN_13|GPIO_PIN_14|GPIO_PIN_15;
    HAL_GPIO_Init(GPIOE, &g);

    /* PD0,1,8,9,10,14,15 -> D2,D3,D13,D14,D15,D0,D1 ; PD4/5 -> NOE/NWE */
    g.Pin = GPIO_PIN_0|GPIO_PIN_1|GPIO_PIN_4|GPIO_PIN_5|
            GPIO_PIN_8|GPIO_PIN_9|GPIO_PIN_10|GPIO_PIN_14|GPIO_PIN_15;
    HAL_GPIO_Init(GPIOD, &g);

    /* PG12 -> FSMC_NE4 (LCD CS), PG10 -> FSMC_NE3 (digitron latch) */
    g.Pin = GPIO_PIN_10|GPIO_PIN_12;
    HAL_GPIO_Init(GPIOG, &g);
}

void HAL_SRAM_MspInit(SRAM_HandleTypeDef *sramHandle)
{
    HAL_FSMC_MspInit();
}
