/*
 * The pad LEDs: one chain of 128 WS2812, driven by PWM on TIM2 channel 2.
 *
 * Each bit is one 1.26 us PWM period, high for 0.44 us (0) or 0.80 us (1),
 * green, red, blue, most significant bit first. leds_show() encodes the
 * whole frame into one word per bit (12.5 KB), and DMA writes them into
 * the compare register, one per period. TIM2's registers are 32 bits wide:
 * a half-word write lands in both halves, and the DMA FIFO packs smaller
 * items together instead of widening them, so it has to be words. Zeros at the end hold the line low for the
 * reset the LEDs need before the next frame.
 */
#include "leds.h"

#include <string.h>

#include "board.h"

void panel_start(void); /* panel.c */

#define LED_COUNT       (LEDS_COLUMNS * LEDS_ROWS)
#define TIMER_PERIOD    106     /* timer ticks per bit at 84 MHz: 1.26 us */
#define PULSE_0         37      /* 0.44 us */
#define PULSE_1         67      /* 0.80 us */
#define RESET_BITS      48      /* 60 us low */
#define DMA_PRIORITY    6

static uint8_t colors[LED_COUNT][3];   /* r, g, b */
/* DMA can't reach CCM RAM, so this stays in normal RAM. */
static uint32_t pulses[LED_COUNT * 24 + RESET_BITS];
static volatile bool busy;

static DMA_HandleTypeDef dma;

void leds_set(int x, int y, uint8_t r, uint8_t g, uint8_t b)
{
    if (x < 0 || x >= LEDS_COLUMNS || y < 0 || y >= LEDS_ROWS) {
        return;
    }
    /* The chain starts at the bottom-left pad and runs row by row upwards. */
    uint8_t *c = colors[(LEDS_ROWS - 1 - y) * LEDS_COLUMNS + x];
    c[0] = r > LEDS_MAX_LEVEL ? LEDS_MAX_LEVEL : r;
    c[1] = g > LEDS_MAX_LEVEL ? LEDS_MAX_LEVEL : g;
    c[2] = b > LEDS_MAX_LEVEL ? LEDS_MAX_LEVEL : b;
}

void leds_clear(void)
{
    memset(colors, 0, sizeof(colors));
}

bool leds_busy(void)
{
    return busy;
}

static uint32_t *encode(uint32_t *p, uint8_t level)
{
    for (int bit = 7; bit >= 0; bit--) {
        *p++ = level >> bit & 1 ? PULSE_1 : PULSE_0;
    }
    return p;
}

bool leds_show(void)
{
    if (busy) {
        return false;
    }
    uint32_t *p = pulses;
    for (int i = 0; i < LED_COUNT; i++) {
        p = encode(p, colors[i][1]);
        p = encode(p, colors[i][0]);
        p = encode(p, colors[i][2]);
    }
    /* The reset zeros at the end were set once in leds_init(). */

    busy = true;
    TIM2->CR1 &= ~TIM_CR1_CEN;
    TIM2->CNT = 0;
    TIM2->CCR2 = 0;
    HAL_DMA_Start_IT(&dma, (uint32_t)pulses, (uint32_t)&TIM2->CCR2, LED_COUNT * 24 + RESET_BITS);
    TIM2->DIER |= TIM_DIER_CC2DE;
    TIM2->CR1 |= TIM_CR1_CEN;
    return true;
}

static void frame_sent(DMA_HandleTypeDef *hdma)
{
    (void)hdma;
    /* The last value written was a zero, so the line stays low. */
    TIM2->DIER &= ~TIM_DIER_CC2DE;
    TIM2->CR1 &= ~TIM_CR1_CEN;
    TIM2->CCR2 = 0;
    busy = false;
}

void DMA1_Stream6_IRQHandler(void)
{
    HAL_DMA_IRQHandler(&dma);
}

void leds_init(void)
{
    memset(pulses, 0, sizeof(pulses));

    __HAL_RCC_TIM2_CLK_ENABLE();
    __HAL_RCC_DMA1_CLK_ENABLE();

    GPIO_InitTypeDef gpio = {0};
    gpio.Pin = GRID_LEDS_PIN;
    gpio.Mode = GPIO_MODE_AF_PP;
    gpio.Pull = GPIO_NOPULL;
    gpio.Speed = GPIO_SPEED_FREQ_HIGH;
    gpio.Alternate = GPIO_AF1_TIM2;
    HAL_GPIO_Init(GRID_LEDS_PORT, &gpio);

    /* PWM mode 1 on channel 2, compare value buffered until the next period. */
    TIM2->CR1 = TIM_CR1_ARPE;
    TIM2->PSC = 0;
    TIM2->ARR = TIMER_PERIOD - 1;
    TIM2->CCR2 = 0;
    TIM2->CCMR1 = (6 << TIM_CCMR1_OC2M_Pos) | TIM_CCMR1_OC2PE;
    TIM2->CCER = TIM_CCER_CC2E;
    TIM2->EGR = TIM_EGR_UG;

    /* One word per bit, written to the compare register. */
    dma.Instance = DMA1_Stream6;
    dma.Init.Channel = DMA_CHANNEL_3;   /* TIM2_CH2 */
    dma.Init.Direction = DMA_MEMORY_TO_PERIPH;
    dma.Init.PeriphInc = DMA_PINC_DISABLE;
    dma.Init.MemInc = DMA_MINC_ENABLE;
    dma.Init.PeriphDataAlignment = DMA_PDATAALIGN_WORD;
    dma.Init.MemDataAlignment = DMA_MDATAALIGN_WORD;
    dma.Init.Mode = DMA_NORMAL;
    dma.Init.Priority = DMA_PRIORITY_VERY_HIGH;
    dma.Init.FIFOMode = DMA_FIFOMODE_DISABLE;
    HAL_DMA_Init(&dma);
    HAL_DMA_RegisterCallback(&dma, HAL_DMA_XFER_CPLT_CB_ID, frame_sent);
    HAL_DMA_RegisterCallback(&dma, HAL_DMA_XFER_ERROR_CB_ID, frame_sent); /* never stay busy */

    HAL_NVIC_SetPriority(DMA1_Stream6_IRQn, DMA_PRIORITY, 0);
    HAL_NVIC_EnableIRQ(DMA1_Stream6_IRQn);

    /* Start dark. */
    leds_clear();
    leds_show();

    /* The button LEDs are on the front panel bus (panel.c). */
    panel_start();
}
