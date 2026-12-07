/*
 * Hello: the smallest SDK firmware. It answers over USB MIDI and the SysEx
 * debug tool (tools/oxi_one_debug.py), logs a line every second and echoes
 * MIDI from the TRS input and USB back to both outputs.
 */
#include "debug.h"
#include "midi.h"
#include "system.h"

int main(void)
{
    system_init();
    midi_init();
    debug_init();

    uint32_t next_log = 0;
    uint32_t seconds = 0;
    for (;;) {
        midi_msg_t msg;
        while (midi_read(&msg)) {
            midi_write(MIDI_TRS_OUT, msg.data, msg.len);
            midi_write(MIDI_USB, msg.data, msg.len);
        }
        if (system_millis() >= next_log) {
            next_log += 1000;
            debug_printf("hello, %lu s", (unsigned long)seconds++);
        }
    }
}
