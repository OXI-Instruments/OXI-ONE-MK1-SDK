/*
 * Clock example: sends a clock on the Clock OUT jack, 4 pulses per quarter
 * note (5 ms each), at a tempo set with encoder 1. Play starts and Stop
 * stops it; the start/stop ring of the jack is high while running. The
 * display also shows the tempo of a clock arriving at Clock IN (4 pulses
 * per quarter note assumed).
 */
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>

#include "clock.h"
#include "controls.h"
#include "display.h"
#include "leds.h"
#include "system.h"
#include "text.h"

#define PPQN        4
#define PULSE_US    5000

int main(void)
{
    system_init();
    display_init();
    leds_init();
    controls_init();
    clock_init();

    int bpm = 120;
    bool running = false;
    uint32_t next_us = 0, pulse_end_us = 0;
    bool pulse = false;
    uint32_t last_in = 0, last_in_us = 0, in_period_us = 0;
    uint32_t shown = 0;

    text_line(0, "CLOCK");
    for (;;) {
        uint32_t now = system_micros();

        bpm += enc_read(0);
        bpm = bpm < 20 ? 20 : bpm > 300 ? 300 : bpm;
        uint32_t period_us = 60000000u / (uint32_t)(bpm * PPQN);

        if (button_pressed(BTN_PLAY) && !running) {
            running = true;
            next_us = now;
            start_stop_out(true);
            leds_button(LED_PLAY, true);
        }
        if (button_pressed(BTN_STOP) && running) {
            running = false;
            start_stop_out(false);
            leds_button(LED_PLAY, false);
        }

        if (running && (int32_t)(now - next_us) >= 0) {
            clock_out(true);
            pulse = true;
            pulse_end_us = now + PULSE_US;
            next_us += period_us;
        }
        if (pulse && (int32_t)(now - pulse_end_us) >= 0) {
            clock_out(false);
            pulse = false;
        }

        uint32_t count = clock_in_count();
        if (count != last_in) {
            uint32_t at = clock_in_last_us();
            if (last_in != 0) {
                in_period_us = at - last_in_us;
            }
            last_in = count;
            last_in_us = at;
        }

        if (system_millis() - shown >= 100) {
            shown = system_millis();
            char line[24];
            snprintf(line, sizeof(line), "OUT %d BPM %s", bpm, running ? "PLAY" : "STOP");
            text_line(2, line);
            if (in_period_us > 0 && now - last_in_us < 2000000) {
                snprintf(line, sizeof(line), "IN  %lu BPM", (unsigned long)(60000000u / (in_period_us * PPQN)));
            } else {
                snprintf(line, sizeof(line), "IN  --");
            }
            text_line(4, line);
        }
    }
}
