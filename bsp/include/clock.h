#ifndef CLOCK_H
#define CLOCK_H

#include <stdbool.h>
#include <stdint.h>

/*
 * The clock jacks: clock out, start/stop (reset) out, and clock in.
 *
 * The outputs are plain levels; the firmware decides the timing. The
 * official firmware sends short high pulses per clock tick, and on the
 * start/stop jack either a level (high while running) or a 10 ms pulse.
 *
 * clock_init() sets both outputs low and starts counting pulses on the
 * clock input in an interrupt (priority 2), with their time.
 */
void clock_init(void);

void clock_out(bool high);
void start_stop_out(bool high);

/* Pulses that arrived on the clock input since clock_init(). */
uint32_t clock_in_count(void);

/* system_micros() at the last pulse on the clock input. */
uint32_t clock_in_last_us(void);

#endif
