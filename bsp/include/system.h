#ifndef SYSTEM_H
#define SYSTEM_H

#include <stdint.h>

/*
 * Clocks, power, SysTick and interrupts. Call once, first thing in main().
 *
 * The SDK also watches the power button in the background: holding it for
 * 400 ms switches the OXI ONE off, as in the official firmware.
 */
void system_init(void);

/* Milliseconds since system_init(). Wraps after ~49 days. */
uint32_t system_millis(void);

/* Microseconds since system_init(), from TIM5. Wraps after ~71 minutes. */
uint32_t system_micros(void);

void system_delay_ms(uint32_t ms);

/* Reboot into the OXI bootloader so new firmware can be sent over USB MIDI. */
void system_enter_bootloader(void) __attribute__((noreturn));

/* Switch the OXI ONE off. On USB power it may stay on. */
void system_power_off(void) __attribute__((noreturn));

#endif
