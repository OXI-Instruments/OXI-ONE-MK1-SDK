/*
 * MIDI example: the pads play notes on channel 1 (bottom-left is C2, each
 * pad to the right a semitone up, each row up a fourth), the encoders send
 * CC 20-23, both on the TRS output and USB. The display lists the last
 * messages arriving at the TRS input and over USB.
 */
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "controls.h"
#include "display.h"
#include "leds.h"
#include "midi.h"
#include "system.h"
#include "text.h"

#define CHANNEL     0       /* MIDI channel 1 */
#define LOWEST_NOTE 36      /* C2, bottom-left pad */
#define CC_FIRST    20

static void send(const uint8_t *msg, size_t len)
{
    midi_write(MIDI_TRS_OUT, msg, len);
    midi_write(MIDI_USB, msg, len);
}

int main(void)
{
    system_init();
    display_init();
    leds_init();
    controls_init();
    midi_init();

    text_line(0, "MIDI");
    int cc[ENC_COUNT] = {64, 64, 64, 64};
    char lines[6][24] = {{0}};

    for (;;) {
        control_event_t e;
        while (controls_read(&e)) {
            if (!e.is_pad) {
                continue;
            }
            uint8_t note = (uint8_t)(LOWEST_NOTE + e.x + (LEDS_ROWS - 1 - e.y) * 5);
            const uint8_t msg[] = {(uint8_t)((e.pressed ? 0x90 : 0x80) | CHANNEL), note, e.pressed ? 100 : 0};
            send(msg, sizeof(msg));
            leds_set(e.x, e.y, 0, e.pressed ? 50 : 0, e.pressed ? 30 : 0);
            leds_show();
        }

        for (int i = 0; i < ENC_COUNT; i++) {
            int steps = enc_read(i);
            if (steps == 0) {
                continue;
            }
            cc[i] += steps;
            cc[i] = cc[i] < 0 ? 0 : cc[i] > 127 ? 127 : cc[i];
            const uint8_t msg[] = {(uint8_t)(0xB0 | CHANNEL), (uint8_t)(CC_FIRST + i), (uint8_t)cc[i]};
            send(msg, sizeof(msg));
        }

        midi_msg_t in;
        while (midi_read(&in)) {
            if (in.len > 3) {
                continue;   /* SysEx: not listed */
            }
            memmove(lines[1], lines[0], sizeof(lines) - sizeof(lines[0]));
            snprintf(lines[0], sizeof(lines[0]), "%s %02X %02X %02X", in.port == MIDI_USB ? "USB" : "TRS",
                     in.data[0], in.len > 1 ? in.data[1] : 0, in.len > 2 ? in.data[2] : 0);
            for (int i = 0; i < 6; i++) {
                text_line(2 + i, lines[i]);
            }
        }
    }
}
