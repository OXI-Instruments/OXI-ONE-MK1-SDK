#ifndef CV_H
#define CV_H

#include <stdbool.h>
#include <stdint.h>

#define CV_COUNT        8
#define GATE_COUNT      8
#define CV_MIN_MV       (-3000)
#define CV_MAX_MV       5000

/*
 * The 8 CV outputs (-3 V to +5 V) and 8 gate outputs.
 *
 * cv_init() finds the two DACs and reads the unit's factory calibration
 * (read only: the SDK never writes it), then sets every CV to 0 V and every
 * gate low. Returns false if a DAC doesn't answer.
 *
 * CV changes go out in the background over I2C, each DAC (CV 1-4, CV 5-8)
 * about every 0.25 ms; if a channel changes again before that, only the
 * newest value is sent. Gates change within 0.2 ms.
 *
 * Whatever is connected to these jacks follows them: check what a voltage
 * does to the connected gear before sending it.
 */
bool cv_init(void);

/*
 * True if the factory calibration was found and is valid. Without it the
 * outputs use a nominal table and are off by up to a few hundred millivolts.
 */
bool cv_calibrated(void);

/* Calibrated output in millivolts, clamped to CV_MIN_MV..CV_MAX_MV. 1 V per octave. */
void cv_set_mv(int channel, int32_t millivolts);

/* Uncalibrated DAC code, 0-4095. Higher codes give lower voltages. */
void cv_set_raw(int channel, uint16_t code);

void gate_set(int gate, bool high);
void gates_set(uint8_t mask);       /* bit 0 is gate 1 */

/* Gate level: false = 5 V (the default), true = 10 V. */
void gates_10v(bool on);

/*
 * The CV input: the ring of the Clock IN jack (its tip is the clock input,
 * clock.h). It doubles as the start/stop input. cv_in_init() starts the ADC
 * converting continuously; cv_in_read() returns the latest reading,
 * -2048..2047, 0 at 0 V. Not calibrated.
 */
void cv_in_init(void);
int cv_in_read(void);

#endif
