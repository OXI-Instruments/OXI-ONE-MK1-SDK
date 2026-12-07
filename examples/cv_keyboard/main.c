/*
 * CV keyboard example: the pads play CV 1 (pitch, 1 V per octave) and
 * gate 1, and the same notes over MIDI. The bottom-left pad is 0 V; each pad
 * to the right is a semitone up, each row up a fourth. The last pad pressed
 * sets the pitch; the gate stays high while any pad is held.
 *
 * CV and gates drive whatever is connected: check the connected gear before
 * playing it (cv.h).
 */
#include <stdint.h>
#include <stdio.h>

#include "controls.h"
#include "cv.h"
#include "display.h"
#include "leds.h"
#include "midi.h"
#include "system.h"
#include "text.h"

#define ZERO_V_NOTE 48      /* the MIDI note sent for 0 V */

int main(void)
{
    system_init();
    display_init();
    leds_init();
    controls_init();
    midi_init();

    text_line(0, "CV KEYBOARD");
    if (!cv_init()) {
        text_line(2, "NO DAC ANSWERS");
    }
    text_line(1, cv_calibrated() ? "CALIBRATED" : "NOT CALIBRATED");

    int held = 0;
    for (;;) {
        control_event_t e;
        while (controls_read(&e)) {
            if (!e.is_pad) {
                continue;
            }
            int semis = e.x + (LEDS_ROWS - 1 - e.y) * 5;
            held += e.pressed ? 1 : -1;
            if (e.pressed) {
                int32_t mv = semis * 1000 / 12;
                cv_set_mv(0, mv);
                char line[24];
                snprintf(line, sizeof(line), "CV1 %ld MV", (long)mv);
                text_line(3, line);
            }
            gate_set(0, held > 0);

            const uint8_t msg[] = {e.pressed ? 0x90 : 0x80, (uint8_t)(ZERO_V_NOTE + semis), e.pressed ? 100 : 0};
            midi_write(MIDI_TRS_OUT, msg, sizeof(msg));
            midi_write(MIDI_USB, msg, sizeof(msg));
            leds_set(e.x, e.y, e.pressed ? 60 : 0, e.pressed ? 30 : 0, 0);
            leds_show();
        }
    }
}
