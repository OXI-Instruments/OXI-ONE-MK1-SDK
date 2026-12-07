/*
 * The front panel bus, SPI1 (controls.h, and the button LEDs in leds.h).
 *
 * Three devices share it, each with its own speed and select line:
 *   - shift registers for the pads, buttons and encoders: 4 bytes out select
 *     one pad row (its bit low), 4 bytes in come back from the row selected
 *     by the transfer before: pads 8-15, pads 0-7, encoder A/B pairs,
 *     4 function buttons (bits 0-3). Inputs read low when pressed. LATCH is high (shift)
 *     during the transfer, low (load) between transfers; RCLK rising latches
 *     the new row selection.
 *   - the TM1628 LED driver for the button LEDs: 6 grids of 10 LEDs,
 *     LSB first, its own chip select.
 *   - the gate outputs' shift register: one byte, bit 0 = gate 1, latched by
 *     pulsing GATES_LATCH high briefly after the transfer. Keeping it low at
 *     all other times prevents pad and LED transfers on SPI1 from leaking to
 *     the gate outputs.
 *
 * TIM6 interrupts every 200 us; each tick reads one row and sends one
 * changed LED grid. Everything runs in that interrupt, so nothing else
 * touches SPI1.
 */
#include <string.h>

#include "board.h"
#include "controls.h"
#include "leds.h"
#include "system.h"

#define TICK_HZ             5000
#define IRQ_PRIORITY        7
#define DEBOUNCE_SCANS      4       /* full scans (1.6 ms each) a change must last */
#define GHOST_LIMIT         5       /* more pads held in one column than this: ignore the column */
#define BUTTONS_PER_ROW     4
#define SHIFT_BUTTONS       32      /* BTN_MUTE is read directly */
#define EVENTS              64      /* a power of two */

#define LED_GRIDS           6
#define LEDS_PER_GRID       10

static TIM_HandleTypeDef tim;
static bool started;

/* ---- Inputs, written by the interrupt ---- */

static uint8_t raw_pads[PADS_ROWS][2];      /* last sample per row, as read */
static uint8_t raw_buttons[PADS_ROWS];
static uint8_t pad_history[PADS_ROWS * PADS_COLUMNS];
static uint8_t button_history[BTN_COUNT];
static volatile uint8_t pad_state[PADS_ROWS][2];   /* bit per pad, 1 = pressed */
static volatile bool button_state[BTN_COUNT];

static uint8_t enc_history[ENC_COUNT];      /* last A and B sample: B in bit 1, A in bit 0 */
static volatile int16_t enc_steps[ENC_COUNT];

static control_event_t events[EVENTS];
static volatile uint32_t events_head, events_tail;

static void push_event(bool is_pad, bool pressed, uint8_t x, uint8_t y, button_t button)
{
    uint32_t head = events_head;
    if (head - events_tail >= EVENTS) {
        return;
    }
    control_event_t *e = &events[head & (EVENTS - 1)];
    e->is_pad = is_pad;
    e->pressed = pressed;
    e->x = x;
    e->y = y;
    e->button = button;
    e->time = HAL_GetTick();
    events_head = head + 1;
}

/* history: newest sample in bit 0, 1 = pressed. Returns +1 pressed, -1 released, 0 no change. */
static int debounce(uint8_t *history, bool sample, bool currently)
{
    const uint8_t mask = (1 << DEBOUNCE_SCANS) - 1;
    *history = (uint8_t)(*history << 1 | sample);
    if (!currently && (*history & mask) == mask) {
        return 1;
    }
    if (currently && (*history & mask) == 0) {
        return -1;
    }
    return 0;
}

/* After row 7: the whole matrix is fresh. */
static void scan_done(void)
{
    /* Pads: the chain's row 0 is the bottom row, as with the LEDs. */
    uint8_t held_in_column[PADS_COLUMNS] = {0};
    bool sample[PADS_ROWS][PADS_COLUMNS];
    for (int row = 0; row < PADS_ROWS; row++) {
        uint16_t bits = (uint16_t)(raw_pads[row][1] | raw_pads[row][0] << 8);
        for (int col = 0; col < PADS_COLUMNS; col++) {
            sample[row][col] = !(bits >> col & 1);
            held_in_column[col] += sample[row][col];
        }
    }
    for (int row = 0; row < PADS_ROWS; row++) {
        int y = PADS_ROWS - 1 - row;
        for (int x = 0; x < PADS_COLUMNS; x++) {
            bool s = sample[row][x] && held_in_column[x] <= GHOST_LIMIT;
            uint8_t bit = (uint8_t)(1 << (x & 7));
            volatile uint8_t *state = &pad_state[y][x >> 3];
            int change = debounce(&pad_history[row * PADS_COLUMNS + x], s, *state & bit);
            if (change > 0) {
                *state |= bit;
                push_event(true, true, (uint8_t)x, (uint8_t)y, 0);
            } else if (change < 0) {
                *state &= (uint8_t)~bit;
                push_event(true, false, (uint8_t)x, (uint8_t)y, 0);
            }
        }
    }

    /* Function buttons: 5 per row, then Mute on its own pin (high = pressed). */
    for (int b = 0; b < BTN_COUNT; b++) {
        bool s = b < SHIFT_BUTTONS
            ? !(raw_buttons[b / BUTTONS_PER_ROW] >> (b % BUTTONS_PER_ROW) & 1)
            : HAL_GPIO_ReadPin(MUTE_BTN_PORT, MUTE_BTN_PIN) == GPIO_PIN_SET;
        int change = debounce(&button_history[b], s, button_state[b]);
        if (change != 0) {
            button_state[b] = change > 0;
            push_event(false, change > 0, 0, 0, (button_t)b);
        }
    }
}

/*
 * Encoders, every tick. The detents sit where A and B are equal, two edges
 * apart, so a step counts when an edge lands on a detent: B moving there is
 * one direction, A moving there the other.
 */
static void encoders(uint8_t bits)
{
    for (int i = 0; i < ENC_COUNT; i++) {
        uint8_t ab = bits >> (2 * i) & 3;  /* B in bit 1, A in bit 0 */
        uint8_t prev = enc_history[i];
        enc_history[i] = ab;
        bool a_moved = (prev ^ ab) & 1, b_moved = (prev ^ ab) >> 1 & 1;
        bool on_detent = (ab & 1) == (ab >> 1);
        if (!on_detent || a_moved == b_moved) {
            continue;   /* between detents, no change, or a missed sample */
        }
        enc_steps[i] += a_moved ? 1 : -1;
    }
}

/* ---- Button LEDs ---- */

static volatile uint16_t led_grids[LED_GRIDS];
static volatile uint8_t led_dirty;          /* bit per grid */
static volatile uint8_t led_brightness;     /* 0-7 */
static volatile bool led_brightness_dirty;

void leds_button(button_led_t led, bool on)
{
    if (led >= LED_BUTTON_COUNT) {
        return;
    }
    int grid = led / LEDS_PER_GRID;
    uint16_t bit = (uint16_t)(1u << (led % LEDS_PER_GRID));
    __disable_irq();
    uint16_t before = led_grids[grid];
    led_grids[grid] = on ? before | bit : before & (uint16_t)~bit;
    if (led_grids[grid] != before) {
        led_dirty |= (uint8_t)(1 << grid);
    }
    __enable_irq();
}

void leds_buttons_brightness(uint8_t level)
{
    led_brightness = level > 7 ? 7 : level;
    led_brightness_dirty = true;
}

/* ---- Gates ---- */

static volatile uint8_t gate_bits;
static volatile bool gates_dirty;

void panel_gates(uint8_t bits)
{
    gate_bits = bits;
    gates_dirty = true;
}

/* ---- The bus ---- */

static void spi_mode(uint32_t prescaler, bool lsb_first)
{
    SPI1->CR1 &= ~SPI_CR1_SPE;
    SPI1->CR1 = (SPI1->CR1 & ~(SPI_CR1_BR | SPI_CR1_LSBFIRST)) | prescaler | (lsb_first ? SPI_CR1_LSBFIRST : 0);
    SPI1->CR1 |= SPI_CR1_SPE;
}

static void spi_transfer(const uint8_t *tx, uint8_t *rx, size_t len)
{
    for (size_t i = 0; i < len; i++) {
        while (!(SPI1->SR & SPI_SR_TXE)) {
        }
        *(volatile uint8_t *)&SPI1->DR = tx[i];
        while (!(SPI1->SR & SPI_SR_RXNE)) {
        }
        uint8_t b = *(volatile uint8_t *)&SPI1->DR;
        if (rx) {
            rx[i] = b;
        }
    }
    while (SPI1->SR & SPI_SR_BSY) {
    }
}

static void tm1628(const uint8_t *bytes, size_t len)
{
    spi_mode(SPI_BAUDRATEPRESCALER_16, true);
    HAL_GPIO_WritePin(BUTTON_LEDS_CS_PORT, BUTTON_LEDS_CS_PIN, GPIO_PIN_RESET);
    spi_transfer(bytes, NULL, len);
    HAL_GPIO_WritePin(BUTTON_LEDS_CS_PORT, BUTTON_LEDS_CS_PIN, GPIO_PIN_SET);
}

static void send_leds(void)
{
    if (led_brightness_dirty) {
        led_brightness_dirty = false;
        const uint8_t on = (uint8_t)(0x88 | led_brightness);   /* display on, brightness */
        tm1628(&on, 1);
        return;
    }
    if (!led_dirty) {
        return;
    }
    int grid = __builtin_ctz(led_dirty);
    led_dirty &= (uint8_t)~(1 << grid);
    uint16_t bits = led_grids[grid];
    const uint8_t data[] = {(uint8_t)(0xC0 | grid * 2), (uint8_t)bits, (uint8_t)(bits >> 8)};
    tm1628(data, sizeof(data));
}

static void send_gates(void)
{
    if (!gates_dirty) {
        return;
    }
    gates_dirty = false;
    uint8_t bits = gate_bits;
    spi_mode(SPI_BAUDRATEPRESCALER_64, false);
    HAL_GPIO_WritePin(GATES_LATCH_PORT, GATES_LATCH_PIN, GPIO_PIN_RESET);
    spi_transfer(&bits, NULL, 1);
    /*
     * Pulse STROBE high briefly to latch, then return it low: the gate shift
     * register is transparent while high, so leaving it high lets the pad and
     * LED transfers on SPI1 leak straight to the gate outputs in 5 V mode.
     */
    HAL_GPIO_WritePin(GATES_LATCH_PORT, GATES_LATCH_PIN, GPIO_PIN_SET);
    uint32_t t = system_micros();
    while (system_micros() - t < 2) {
    }
    HAL_GPIO_WritePin(GATES_LATCH_PORT, GATES_LATCH_PIN, GPIO_PIN_RESET);
}

static void tick(void)
{
    static int row;     /* the row the last transfer selected */
    uint8_t tx[4], rx[4];
    int next = (row + 1) % PADS_ROWS;
    memset(tx, (uint8_t)~(1 << next), sizeof(tx));

    spi_mode(SPI_BAUDRATEPRESCALER_8, false);
    HAL_GPIO_WritePin(PANEL_LATCH_PORT, PANEL_LATCH_PIN, GPIO_PIN_SET);
    HAL_GPIO_WritePin(PANEL_RCLK_PORT, PANEL_RCLK_PIN, GPIO_PIN_RESET);
    spi_transfer(tx, rx, sizeof(rx));
    HAL_GPIO_WritePin(PANEL_LATCH_PORT, PANEL_LATCH_PIN, GPIO_PIN_RESET);
    HAL_GPIO_WritePin(PANEL_RCLK_PORT, PANEL_RCLK_PIN, GPIO_PIN_SET);

    /* rx holds the row selected by the previous transfer. */
    raw_pads[row][0] = rx[0];
    raw_pads[row][1] = rx[1];
    raw_buttons[row] = rx[3];
    encoders(rx[2]);
    if (row == PADS_ROWS - 1) {
        scan_done();
    }
    row = next;

    send_gates();
    send_leds();
}

void TIM6_DAC_IRQHandler(void)
{
    __HAL_TIM_CLEAR_FLAG(&tim, TIM_FLAG_UPDATE);
    tick();
}

void panel_start(void)
{
    if (started) {
        return;
    }
    started = true;

    memset(pad_history, 0, sizeof(pad_history));
    __HAL_RCC_SPI1_CLK_ENABLE();
    GPIO_InitTypeDef gpio = {0};
    gpio.Pin = PANEL_SCK_PIN | PANEL_MISO_PIN | PANEL_MOSI_PIN;
    gpio.Mode = GPIO_MODE_AF_PP;
    gpio.Pull = GPIO_NOPULL;
    gpio.Speed = GPIO_SPEED_FREQ_VERY_HIGH;
    gpio.Alternate = GPIO_AF5_SPI1;
    HAL_GPIO_Init(PANEL_SCK_PORT, &gpio);

    HAL_GPIO_WritePin(BUTTON_LEDS_CS_PORT, BUTTON_LEDS_CS_PIN, GPIO_PIN_SET);
    HAL_GPIO_WritePin(PANEL_RCLK_PORT, PANEL_RCLK_PIN, GPIO_PIN_SET);

    /* Mode 0, 8 bits, software select; speed and bit order set per device. */
    SPI1->CR1 = SPI_CR1_MSTR | SPI_CR1_SSM | SPI_CR1_SSI | SPI_BAUDRATEPRESCALER_8;
    SPI1->CR2 = 0;
    SPI1->CR1 |= SPI_CR1_SPE;

    /* TM1628: write with auto-increment, 6 grids x 11 segments, all LEDs off, display on. */
    const uint8_t data_mode = 0x40, display_mode = 0x02;
    tm1628(&data_mode, 1);
    tm1628(&display_mode, 1);
    led_dirty = (1 << LED_GRIDS) - 1;
    for (int i = 0; i < LED_GRIDS; i++) {
        send_leds();
    }
    led_brightness = 1;
    led_brightness_dirty = true;
    send_leds();

    /* APB1 timers run at twice PCLK1. */
    __HAL_RCC_TIM6_CLK_ENABLE();
    uint32_t timer_hz = HAL_RCC_GetPCLK1Freq() * 2;
    tim.Instance = TIM6;
    tim.Init.Prescaler = timer_hz / 1000000 - 1;
    tim.Init.Period = 1000000 / TICK_HZ - 1;
    tim.Init.CounterMode = TIM_COUNTERMODE_UP;
    tim.Init.AutoReloadPreload = TIM_AUTORELOAD_PRELOAD_ENABLE;
    HAL_TIM_Base_Init(&tim);
    HAL_NVIC_SetPriority(TIM6_DAC_IRQn, IRQ_PRIORITY, 0);
    HAL_NVIC_EnableIRQ(TIM6_DAC_IRQn);
    HAL_TIM_Base_Start_IT(&tim);
}

void controls_init(void)
{
    panel_start();
}

/* ---- Reading, from the main loop ---- */

bool pad_pressed(int x, int y)
{
    if (x < 0 || x >= PADS_COLUMNS || y < 0 || y >= PADS_ROWS) {
        return false;
    }
    return pad_state[y][x >> 3] >> (x & 7) & 1;
}

bool button_pressed(button_t button)
{
    return button < BTN_COUNT && button_state[button];
}

int enc_read(int index)
{
    if (index < 0 || index >= ENC_COUNT) {
        return 0;
    }
    __disable_irq();
    int steps = enc_steps[index];
    enc_steps[index] = 0;
    __enable_irq();
    return steps;
}

bool controls_read(control_event_t *event)
{
    uint32_t tail = events_tail;
    if (tail == events_head) {
        return false;
    }
    *event = events[tail & (EVENTS - 1)];
    events_tail = tail + 1;
    return true;
}
