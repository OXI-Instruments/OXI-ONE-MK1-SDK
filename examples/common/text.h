#ifndef TEXT_H
#define TEXT_H

/* One line of text per display page, for the examples (5x7 font). */

#include <stdint.h>
#include <string.h>

#include "display.h"
#include "font.h"

static inline void text_line(int page, const char *s)
{
    uint8_t row[DISPLAY_WIDTH] = {0};
    for (int i = 0; s[i] && (i + 1) * (FONT_WIDTH + 1) <= DISPLAY_WIDTH; i++) {
        char c = s[i] >= FONT_FIRST && s[i] <= FONT_LAST ? s[i] : '?';
        memcpy(&row[i * (FONT_WIDTH + 1)], font[c - FONT_FIRST], FONT_WIDTH);
    }
    display_write(page, 0, row, sizeof(row));
}

#endif
