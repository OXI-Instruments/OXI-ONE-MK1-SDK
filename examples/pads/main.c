/*
 * Pads example: a slow rainbow across the grid. A pressed pad lights white
 * while held, and a held function button lights its label.
 */
#include <stdint.h>

#include "controls.h"
#include "leds.h"
#include "system.h"

/* Each button's main label LED (docs/panel.md); LED_UNUSED where there is none. */
static const button_led_t button_led[BTN_COUNT] = {
    [BTN_ARP] = LED_ARP, [BTN_SEQ4] = LED_SEQ4, [BTN_LEFT] = LED_16, [BTN_END] = LED_END,
    [BTN_KEYBOARD] = LED_KEYBOARD, [BTN_SEQ3] = LED_SEQ3, [BTN_UP] = LED_32, [BTN_INIT] = LED_INIT,
    [BTN_ARRANGER] = LED_ARRANGER, [BTN_SEQ2] = LED_SEQ2, [BTN_DOWN] = LED_48, [BTN_SAVE] = LED_SAVE,
    [BTN_BACK] = LED_BACK, [BTN_SEQ1] = LED_SEQ1, [BTN_RIGHT] = LED_64, [BTN_LOAD] = LED_LOAD,
    [BTN_ENC1] = LED_UNUSED, [BTN_SHIFT] = LED_SHIFT, [BTN_MOD] = LED_MOD, [BTN_COPY] = LED_COPY,
    [BTN_ENC2] = LED_UNUSED, [BTN_STOP] = LED_STOP, [BTN_DIVISION] = LED_DIVISION, [BTN_PASTE] = LED_PASTE,
    [BTN_ENC3] = LED_UNUSED, [BTN_PLAY] = LED_PLAY, [BTN_LFO] = LED_LFO, [BTN_UNDO] = LED_UNDO,
    [BTN_ENC4] = LED_UNUSED, [BTN_REC] = LED_REC, [BTN_STEP_CHORD] = LED_STEP_CHORD, [BTN_RANDOM] = LED_RANDOM,
    [BTN_MUTE] = LED_MUTE,
};

static void hue(int h, int level, uint8_t *r, uint8_t *g, uint8_t *b)
{
    h %= 768;
    int up = (h % 256) * level / 256, down = level - up;
    if (h < 256) {
        *r = (uint8_t)down; *g = (uint8_t)up; *b = 0;
    } else if (h < 512) {
        *r = 0; *g = (uint8_t)down; *b = (uint8_t)up;
    } else {
        *r = (uint8_t)up; *g = 0; *b = (uint8_t)down;
    }
}

int main(void)
{
    system_init();
    leds_init();
    controls_init();

    for (;;) {
        control_event_t e;
        while (controls_read(&e)) {
            if (!e.is_pad) {
                leds_button(button_led[e.button], e.pressed);
            }
        }

        uint32_t now = system_millis();
        for (int y = 0; y < LEDS_ROWS; y++) {
            for (int x = 0; x < LEDS_COLUMNS; x++) {
                uint8_t r, g, b;
                hue((int)(x * 32 + y * 16 + now / 10), 20, &r, &g, &b);
                if (pad_pressed(x, y)) {
                    r = g = b = 60;
                }
                leds_set(x, y, r, g, b);
            }
        }
        leds_show();
        system_delay_ms(10);
    }
}
