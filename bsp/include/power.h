#ifndef POWER_H
#define POWER_H

#include <stdbool.h>
#include <stdint.h>

/*
 * Battery and power supply. system_init() starts this; it measures the
 * battery every 50 ms in the background.
 *
 * Protection the SDK always applies, whatever the firmware does: running
 * on battery (no USB power), the OXI ONE switches off once the battery has
 * stayed below POWER_CUTOFF_MV for 400 ms, as the official firmware does,
 * so the battery is never run flat. Holding the power button for 400 ms
 * also switches off (system.h).
 */

#define POWER_CUTOFF_MV     2900

/* Battery voltage in millivolts, smoothed. 0 until the first measurements are in (~50 ms). */
uint16_t power_battery_mv(void);

/* Rough charge in percent, 0-100, from the voltage (the official firmware's table). */
int power_battery_percent(void);

/* True while USB (or another supply) powers the OXI ONE and charges the battery. */
bool power_external(void);

#endif
