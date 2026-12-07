#ifndef CONTROLS_H
#define CONTROLS_H

#include <stdbool.h>
#include <stdint.h>

#define PADS_COLUMNS    16
#define PADS_ROWS       8
#define ENC_COUNT       4

/* The function buttons, named after their main label. docs/panel.md shows where each one is. */
typedef enum {
    BTN_ARP, BTN_SEQ4, BTN_LEFT, BTN_END,
    BTN_KEYBOARD, BTN_SEQ3, BTN_UP, BTN_INIT,
    BTN_ARRANGER, BTN_SEQ2, BTN_DOWN, BTN_SAVE,
    BTN_BACK, BTN_SEQ1, BTN_RIGHT, BTN_LOAD,
    BTN_ENC1, BTN_SHIFT, BTN_MOD, BTN_COPY,
    BTN_ENC2, BTN_STOP, BTN_DIVISION, BTN_PASTE,
    BTN_ENC3, BTN_PLAY, BTN_LFO, BTN_UNDO,
    BTN_ENC4, BTN_REC, BTN_STEP_CHORD, BTN_RANDOM,
    BTN_MUTE,
    BTN_COUNT,
} button_t;

/*
 * The 16 x 8 pads, the function buttons and the 4 encoders (their pushes
 * are BTN_ENC1-BTN_ENC4). After controls_init() they are scanned in the
 * background: one pad row every 200 us, so all pads every 1.6 ms, debounced
 * over 4 scans. Pads x 0-15 left to right, y 0-7 top to bottom, like the LEDs.
 *
 * A column with more than 5 pads held is ignored, as in the official
 * firmware: the pad matrix can't tell which of them are really pressed.
 *
 * Holding Mute while switching on starts the bootloader, whatever firmware
 * is installed.
 */
void controls_init(void);

bool pad_pressed(int x, int y);
bool button_pressed(button_t button);

/* Steps turned since the last call for this encoder; positive is clockwise. */
int enc_read(int index);

typedef struct {
    bool is_pad;        /* a pad, or else a function button */
    bool pressed;       /* pressed, or else released */
    uint8_t x, y;       /* the pad */
    button_t button;    /* the button */
    uint32_t time;      /* system_millis() when it was detected */
} control_event_t;

/*
 * Presses and releases in the order they happened, so short presses are
 * never missed. 64 are kept; when the queue is full, new ones are dropped.
 */
bool controls_read(control_event_t *event);

#endif
