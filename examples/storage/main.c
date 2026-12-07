/*
 * Storage example: tap pads to toggle a 16 x 8 pattern; press Save to store
 * it. It is loaded again at the next start. The Save label lights green
 * after saving and blinks if the flash refused (storage.h: erase limit).
 *
 * Save only when the user asks for it, never automatically or on a timer:
 * each flash sector survives a limited number of erases.
 *
 * Uses the last 4 KB sector of the flash. The official firmware keeps the
 * user's projects in this flash too.
 */
#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#include "controls.h"
#include "leds.h"
#include "storage.h"
#include "system.h"

#define MAGIC   0x4F4E4531u     /* "ONE1" */

typedef struct {
    uint32_t magic;
    uint16_t rows[LEDS_ROWS];   /* bit x = pad x on */
} pattern_t;

static pattern_t pattern;
static uint32_t save_addr;

static bool save(void)
{
    if (!storage_erase(save_addr, sizeof(pattern))) {
        return false;
    }
    return storage_write(save_addr, &pattern, sizeof(pattern));
}

int main(void)
{
    system_init();
    leds_init();
    controls_init();

    bool have_storage = storage_init();
    if (have_storage) {
        save_addr = storage_size() - STORAGE_SECTOR_SIZE;
        storage_read(save_addr, &pattern, sizeof(pattern));
    }
    if (pattern.magic != MAGIC) {
        memset(&pattern, 0, sizeof(pattern));
        pattern.magic = MAGIC;
    }

    uint32_t failed_at = 0;
    bool failed = false;
    for (;;) {
        control_event_t e;
        while (controls_read(&e)) {
            if (e.is_pad && e.pressed) {
                pattern.rows[e.y] ^= (uint16_t)(1u << e.x);
                leds_button(LED_SAVE, false);   /* unsaved */
            } else if (!e.is_pad && e.pressed && e.button == BTN_SAVE && have_storage) {
                failed = !save();
                failed_at = system_millis();
                leds_button(LED_SAVE, !failed);
            }
        }
        if (failed) {
            leds_button(LED_SAVE, (system_millis() - failed_at) / 150 % 2);
            if (system_millis() - failed_at > 1500) {
                failed = false;
                leds_button(LED_SAVE, false);
            }
        }

        for (int y = 0; y < LEDS_ROWS; y++) {
            for (int x = 0; x < LEDS_COLUMNS; x++) {
                bool on = pattern.rows[y] >> x & 1;
                leds_set(x, y, on ? 0 : 2, on ? 50 : 2, on ? 40 : 4);
            }
        }
        leds_show();
        system_delay_ms(10);
    }
}
