/*
 * The clock jacks (clock.h). The clock input's circuit inverts, so a pulse
 * arrives as a falling edge on CLOCK_IN, as in the official firmware.
 */
#include "clock.h"

#include "board.h"
#include "system.h"

#define IRQ_PRIORITY    2

static volatile uint32_t in_count;
static volatile uint32_t in_last_us;

void clock_out(bool high)
{
    HAL_GPIO_WritePin(CLOCK_OUT_PORT, CLOCK_OUT_PIN, high ? GPIO_PIN_SET : GPIO_PIN_RESET);
}

void start_stop_out(bool high)
{
    HAL_GPIO_WritePin(START_STOP_OUT_PORT, START_STOP_OUT_PIN, high ? GPIO_PIN_SET : GPIO_PIN_RESET);
}

uint32_t clock_in_count(void)
{
    return in_count;
}

uint32_t clock_in_last_us(void)
{
    return in_last_us;
}

void EXTI9_5_IRQHandler(void)
{
    if (__HAL_GPIO_EXTI_GET_IT(CLOCK_IN_PIN)) {
        __HAL_GPIO_EXTI_CLEAR_IT(CLOCK_IN_PIN);
        in_last_us = system_micros();
        in_count++;
    }
}

void clock_init(void)
{
    clock_out(false);
    start_stop_out(false);

    GPIO_InitTypeDef gpio = {0};
    gpio.Pin = CLOCK_IN_PIN;
    gpio.Mode = GPIO_MODE_IT_FALLING;
    gpio.Pull = GPIO_NOPULL;
    HAL_GPIO_Init(CLOCK_IN_PORT, &gpio);

    HAL_NVIC_SetPriority(EXTI9_5_IRQn, IRQ_PRIORITY, 0);
    HAL_NVIC_EnableIRQ(EXTI9_5_IRQn);
}
