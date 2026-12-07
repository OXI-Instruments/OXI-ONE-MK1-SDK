/*
 * Bluetooth updater, built by oxi_one_add_ble_updater(): installs the
 * application linked in as ble_image on the Bluetooth chip, shows the
 * result, and on a press of Shift restarts the OXI ONE in bootloader mode
 * for the next firmware. It answers the SysEx debug tool too
 * (tools/oxi_one_debug.py), which can follow `updater` and restart it.
 */
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "ble_update.h"
#include "controls.h"
#include "debug.h"
#include "display.h"
#include "font.h"
#include "leds.h"
#include "midi.h"
#include "system.h"

#define LEVEL   30

extern const uint8_t ble_image[];
extern const uint8_t ble_image_end[];

/* For the debug tool: state 1 = updating, 2 = finished; result is a ble_update_result_t. */
volatile struct {
    uint32_t state;
    uint32_t result;
    uint32_t done;
    uint32_t total;
    uint32_t ms;
} updater;

static void print(int page, const char *s)
{
    uint8_t row[DISPLAY_WIDTH] = {0};
    for (int i = 0; s[i] && (i + 1) * FONT_WIDTH <= DISPLAY_WIDTH; i++) {
        char c = s[i] >= FONT_FIRST && s[i] <= FONT_LAST ? s[i] : '?';
        memcpy(&row[i * FONT_WIDTH], font[c - FONT_FIRST], FONT_WIDTH);
    }
    display_write(page, 0, row, sizeof(row));
}

/* The first `columns` columns of pads in one colour. */
static void fill_columns(int columns, uint8_t r, uint8_t g, uint8_t b)
{
    leds_clear();
    for (int x = 0; x < columns; x++) {
        for (int y = 0; y < LEDS_ROWS; y++) {
            leds_set(x, y, r, g, b);
        }
    }
    while (!leds_show()) {
    }
}

static void on_progress(size_t done, size_t total)
{
    updater.done = done;

    uint8_t bar[DISPLAY_WIDTH];
    int filled = (int)(done * DISPLAY_WIDTH / total);
    for (int x = 0; x < DISPLAY_WIDTH; x++) {
        bar[x] = x < filled ? 0x7E : (x == 0 || x == DISPLAY_WIDTH - 1) ? 0x7E : 0x42;
    }
    display_write(3, 0, bar, sizeof(bar));

    if (!leds_busy()) {
        fill_columns((int)(done * LEDS_COLUMNS / total), 0, 0, LEVEL);
    }
}

int main(void)
{
    system_init();
    midi_init();
    debug_init();
    display_init();
    leds_init();
    controls_init();

    size_t len = (size_t)(ble_image_end - ble_image);
    char text[32];

    updater.state = 1;
    updater.total = len;
    print(0, "BLUETOOTH UPDATE");
    snprintf(text, sizeof(text), "%u OF %u KB", (unsigned)((len + 1023) / 1024),
             (unsigned)(BLE_APP_MAX_SIZE / 1024));
    print(1, text);

    uint32_t start = system_millis();
    ble_update_result_t result = ble_update(ble_image, len, on_progress);
    updater.ms = system_millis() - start;
    updater.result = result;

    switch (result) {
    case BLE_UPDATE_OK:
        print(5, "DONE");
        fill_columns(LEDS_COLUMNS, 0, LEVEL, 0);
        break;
    case BLE_UPDATE_TOO_LARGE:
        print(5, "IMAGE TOO LARGE");
        fill_columns(LEDS_COLUMNS, LEVEL, 0, 0);
        break;
    case BLE_UPDATE_NO_BOOTLOADER:
        print(5, "NO ANSWER FROM BLE CHIP");
        fill_columns(LEDS_COLUMNS, LEVEL, 0, 0);
        break;
    default:
        print(5, "FAILED, TRY AGAIN");
        fill_columns(LEDS_COLUMNS, LEVEL, 0, 0);
        break;
    }
    print(7, "PRESS SHIFT TO CONTINUE");
    updater.state = 2;

    while (!button_pressed(BTN_SHIFT)) {
    }
    system_enter_bootloader();
}
