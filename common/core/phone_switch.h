/* The ROM of all the phones (../../combined): each phone is built with
   PHONE_SWITCH, and on its first screen up and down go to the phone before
   and the one after. The screen says so beside the phone's LCD: the phone's
   name above it and two arrows to its right. */
#ifndef CORE_PHONE_SWITCH_H
#define CORE_PHONE_SWITCH_H

#include <stdint.h>

#include "font.h"
#include "lcd.h"

#ifdef PHONE_SWITCH

/* The launcher's: starts the next phone, or the one before. Does not
   return. */
void platform_switch_phone(uint8_t next);

#define PHONE_SWITCH_ARROW 5

static void phone_switch_draw(const struct font *font, const char *name)
{
    /* The middle of the space to the right of the magnified LCD. */
    int x = LCD_FB_WIDTH - (LCD_FB_WIDTH - LCD_WIDTH * LCD_ZOOM) / 4, y = LCD_FB_HEIGHT / 2, i;

    lcd_view_full();
    font_draw(font, (LCD_FB_WIDTH - font_text_width(font, name)) / 2, 3, name, 1);
    for (i = 0; i < PHONE_SWITCH_ARROW; i++) {
        lcd_fill_rect(x - i, y - 4 - PHONE_SWITCH_ARROW + i, 2 * i + 1, 1, 1);
        lcd_fill_rect(x - i, y + 3 + PHONE_SWITCH_ARROW - i, 2 * i + 1, 1, 1);
    }
    lcd_view_phone();
}

#else

#define phone_switch_draw(font, name) ((void)0)

#endif

#endif
