#ifndef DEBUG_H
#define DEBUG_H

/*
 * Debugging over USB, without a debug probe. tools/oxi_one_debug.py talks to it.
 *
 * After debug_init(), the OXI ONE answers these over USB MIDI, from the USB
 * interrupt, so they work even while the main loop is stuck:
 *   - read memory and hardware registers; an address with nothing behind it
 *     returns an error instead of crashing
 *   - write RAM (only RAM: flash, and with it the bootloader, can't be reached)
 *   - restart, or restart into the bootloader so the next firmware can be
 *     uploaded without holding Mute
 *   - firmware info: chip ID, flash size, unique ID, uptime, why it last restarted
 *
 * debug_log() and debug_printf() send text to the computer.
 *
 * A crash (hard fault) saves the registers and the top of the stack, then
 * restarts; the tool shows the saved crash report. After 3 crashes in a row
 * without 3 seconds of running in between, the OXI ONE restarts into the
 * bootloader instead, so a firmware that crashes at start-up can still be
 * replaced over USB.
 *
 * It is meant for development: anything connected over USB can read the
 * OXI ONE's memory while it runs.
 *
 * SysEx format, all payload bytes as two nibbles (high first):
 *   computer -> OXI ONE  F0 00 21 5B 00 01 7D <cmd> <payload> F7
 *   OXI ONE -> computer  F0 00 21 5B 00 01 7D <cmd | 0x40> <payload> F7
 *   cmd 01 info, 02 read (addr32 LE, len8 <= 64), 03 write (addr32 LE, data),
 *       04 restart into the bootloader, 05 restart, 07 clear the crash report;
 *       10 from the OXI ONE: log text (plain 7-bit)
 * The crash report is at the start of CCM RAM (0x10000000, layout in debug.c);
 * the tool reads it with command 02.
 */

/* Call after midi_init(). */
void debug_init(void);

/*
 * Send text to the computer, one line per call. Call from the main loop only.
 * Dropped while no computer listens or the log buffer (1 KB) is full.
 */
void debug_log(const char *text);
void debug_printf(const char *format, ...) __attribute__((format(printf, 1, 2)));

#endif
