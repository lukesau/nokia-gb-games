#include "font.h"

#include "lcd.h"

/* A platform with banks can keep the fonts in bank FONT_BANK and the text
   wherever the caller's is: the fonts' bank is mapped only while a font
   is read. */
#ifdef FONT_BANK
extern uint8_t far_mapped;
void far_bank(uint8_t bank);
#define FONTS_OPEN() uint8_t font_was = far_mapped; far_bank(FONT_BANK)
#define FONTS_CLOSE() far_bank(font_was)
#else
#define FONTS_OPEN()
#define FONTS_CLOSE()
#endif

static uint8_t glyph_index(char c)
{
    uint8_t code = (uint8_t)c;

    if (code < FONT_FIRST_CHAR || code > FONT_LAST_CHAR)
        code = '?';
    return (uint8_t)(code - FONT_FIRST_CHAR);
}

uint8_t font_height(const struct font *font)
{
    uint8_t height;
    FONTS_OPEN();

    height = font->height;
    FONTS_CLOSE();
    return height;
}

uint8_t font_char_width(const struct font *font, char c)
{
    uint8_t i = glyph_index(c), width;
    FONTS_OPEN();

    width = (uint8_t)(font->offsets[i + 1] - font->offsets[i]);
    FONTS_CLOSE();
    return width;
}

uint8_t font_text_width(const struct font *font, const char *text)
{
    uint8_t width = 0;

    while (*text && *text != '\n')
        width += font_char_width(font, *text++);
    return width;
}

int font_draw(const struct font *font, int x, int y, const char *text, uint8_t color)
{
    int start = x;
    uint8_t height = font_height(font);
    /* Clipped whole when the line does not fit the view's height. */
    uint8_t shown = (uint8_t)(y >= 0 && y + height <= lcd_view_h);
    uint8_t *row = shown ? lcd_fb + (y + lcd_view_y) * LCD_STRIDE : 0;

    while (*text && *text != '\n') {
        uint8_t i = glyph_index(*text++);
        const uint16_t *column, *end;
        FONTS_OPEN();

        column = font->columns + font->offsets[i];
        end = font->columns + font->offsets[i + 1];
        for (; column != end; column++, x++) {
            uint16_t bits = *column;
            uint8_t mask, *pixel;

            if (!shown || x < 0 || x >= lcd_view_w)
                continue;
            mask = lcd_bit[(x + lcd_view_x) & 7];
            for (pixel = row + ((x + lcd_view_x) >> 3); bits; pixel += LCD_STRIDE, bits >>= 1) {
                if (!(bits & 1))
                    continue;
                if (color)
                    *pixel |= mask;
                else
                    *pixel &= (uint8_t)~mask;
            }
        }
        FONTS_CLOSE();
    }
    /* Mark what was drawn, clipped as the columns above were. */
    if (shown) {
        int left = start < 0 ? 0 : start, right = x > lcd_view_w ? lcd_view_w : x;

        if (right > left)
            lcd_mark_dirty((uint8_t)(left + lcd_view_x), (uint8_t)(y + lcd_view_y), (uint8_t)(right - left), height);
    }
    return x;
}
