/*
 * Battery measurement and the low-battery switch-off (power.h).
 *
 * ADC2 channel 9 (PB1) reads the battery through a 1:2 divider, against the
 * 3.3 V supply. power_tick() runs from SysTick every millisecond and does
 * one step every 50 ms: read the last conversion, start the next.
 */
#include "power.h"

#include "board.h"
#include "system.h"

#define STEP_MS             50
#define CUTOFF_STEPS        8       /* 8 x 50 ms = 400 ms below the cut-off */
#define VREF_MV             3330
#define DIVIDER             2

static volatile uint16_t battery_mv;
static uint8_t low_steps;

static uint16_t to_mv(uint32_t raw)
{
    return (uint16_t)(raw * VREF_MV * DIVIDER / 4095);
}

bool power_external(void)
{
    return HAL_GPIO_ReadPin(PWR_EXT_OK_PORT, PWR_EXT_OK_PIN) == GPIO_PIN_RESET;
}

uint16_t power_battery_mv(void)
{
    return battery_mv;
}

int power_battery_percent(void)
{
    static const struct { uint16_t mv; uint8_t percent; } table[] = {
        {4110, 100}, {4100, 90}, {4000, 80}, {3900, 70}, {3800, 60},
        {3700, 40}, {3600, 30}, {3400, 20}, {3200, 10}, {2900, 5}, {2700, 1},
    };
    uint16_t mv = battery_mv;
    for (unsigned i = 0; i < sizeof(table) / sizeof(table[0]); i++) {
        if (mv >= table[i].mv) {
            return table[i].percent;
        }
    }
    return 0;
}

void power_tick(void)
{
    static uint32_t ms;
    if (++ms < STEP_MS) {
        return;
    }
    ms = 0;

    if (ADC2->SR & ADC_SR_EOC) {
        uint16_t mv = to_mv(ADC2->DR & 0x0FFF);
        /* Smoothed: 4/5 old, 1/5 new, like the official firmware. */
        battery_mv = battery_mv == 0 ? mv : (uint16_t)((4u * battery_mv + mv) / 5);

        if (battery_mv < POWER_CUTOFF_MV && !power_external()) {
            if (++low_steps >= CUTOFF_STEPS) {
                system_power_off();
            }
        } else {
            low_steps = 0;
        }
    }
    ADC2->CR2 |= ADC_CR2_SWSTART;
}

void power_monitor_start(void)
{
    GPIO_InitTypeDef gpio = {0};
    gpio.Pin = BATTERY_ADC_PIN;
    gpio.Mode = GPIO_MODE_ANALOG;
    gpio.Pull = GPIO_NOPULL;
    HAL_GPIO_Init(BATTERY_ADC_PORT, &gpio);

    __HAL_RCC_ADC2_CLK_ENABLE();
    ADC->CCR = (ADC->CCR & ~ADC_CCR_ADCPRE) | ADC_CCR_ADCPRE_0;    /* APB2 / 4 = 21 MHz */
    ADC2->CR1 = 0;                                                  /* 12 bits */
    ADC2->SMPR2 = (ADC2->SMPR2 & ~ADC_SMPR2_SMP9) | (7u << ADC_SMPR2_SMP9_Pos);    /* 480 cycles */
    ADC2->SQR1 = 0;
    ADC2->SQR3 = 9;                                                 /* channel 9 */
    ADC2->CR2 = ADC_CR2_ADON;
    for (volatile int i = 0; i < 100; i++) {
    }
    ADC2->CR2 |= ADC_CR2_SWSTART;
}
