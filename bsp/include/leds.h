#ifndef LEDS_H
#define LEDS_H

#include <stdbool.h>
#include <stdint.h>

#define LEDS_COLUMNS        16
#define LEDS_ROWS           8

/*
 * Highest level per colour: the most the official firmware ever sends (it
 * scales its colours down, at most to 127 x 0.6).
 */
#define LEDS_MAX_LEVEL      76

/*
 * The RGB LEDs under the 16 x 8 pads. x 0-15 runs left to right, y 0-7 top
 * to bottom. Changes are buffered until leds_show().
 *
 * Levels above LEDS_MAX_LEVEL are lowered to it: 128 LEDs at full power
 * draw more than the OXI ONE's supply and battery are designed for.
 *
 * At equal levels, white looks yellowish: the blue LEDs are weaker. The
 * official firmware gives blue about 15% more than red and green.
 */
void leds_init(void);

void leds_set(int x, int y, uint8_t r, uint8_t g, uint8_t b);
void leds_clear(void);

/*
 * Send the buffer to the LEDs in the background (~4 ms).
 * Returns false and does nothing if the previous frame is still being sent.
 */
bool leds_show(void);
bool leds_busy(void);

/*
 * The LEDs behind the function buttons' labels, named after the labels.
 * Many buttons have two labels, each with its own LED (e.g. Copy has
 * LED_COPY and LED_DUPLICATE); docs/panel.md lists which belong together. On or off; they
 * change within 0.2 ms, no leds_show() needed. leds_init() starts them.
 */
typedef enum {
    LED_BACK, LED_CONFIG, LED_ARRANGER, LED_ARRANGER_STATE, LED_KEYBOARD,
    LED_PREVIEW, LED_ARP, LED_ARP_HOLD, LED_SHIFT, LED_STOP,
    LED_SEQ1, LED_REC, LED_PLAY, LED_SEQ3, LED_NUDGE,
    LED_SYNC, LED_SEQ1_SEL, LED_SEQ2, LED_SEQ2_SEL, LED_MUTE,
    LED_LOAD, LED_SEQ4, LED_SEQ4_SEL, LED_SEQ3_SEL, LED_SAVE,
    LED_CLEAR, LED_DUPLICATE, LED_PASTE, LED_COPY, LED_UNDO,
    LED_RANDOM, LED_REDO, LED_RANDOM2, LED_INIT, LED_X2,
    LED_END, LED_DIV2, LED_MOD, LED_DIVISION, LED_FOLLOW,
    LED_LFO, LED_CONDENSE, LED_CVOUT, LED_STEP_CHORD, LED_EXPAND,
    LED_16, LED_LEFT, LED_32, LED_UP, LED_48,
    LED_RIGHT, LED_64, LED_DOWN, LED_UNUSED, LED_PLAY2,
    LED_BUTTON_COUNT,
} button_led_t;

void leds_button(button_led_t led, bool on);

/* Brightness of all button LEDs, 0-7. leds_init() sets 1, like the official firmware. */
void leds_buttons_brightness(uint8_t level);

#endif
