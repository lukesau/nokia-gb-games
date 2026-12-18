/* Plays Bumper by a fixed script and writes every picture it draws, a byte
   a pixel, for `make check-bumper` to compare the two ways bumper_draw.c has of
   drawing the table: the phone's bands and, built with BUMPER_ROWS, the
   rows of the Game Boy's tiles; and first tries bumper.c's square root
   against the phone's steps. Three games on each table, then the
   Instructions' demos.

   Usage: bumper_frames OUT */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "bumper_draw.h"
#include "lcd.h"
#include "rand.h"
#include "sprite.h"

#ifdef BUMPER_ROWS
#include "si_rows.h"

struct si_rows_ram si_rows_ram;
#define PIXEL(x, y) si_rows_pixel(x, y)
#else
#define PIXEL(x, y) (sprite_screen[((y) >> 3) * LCD_WIDTH + (x)] >> ((y) & 7) & 1)
#endif

/* title.c's, which the pages around the game use; none is drawn here. */
void draw_score_box_of(uint32_t value, uint8_t digits, uint8_t y, uint8_t medals)
{
    (void)value;
    (void)digits;
    (void)y;
    (void)medals;
}

/* bumper.c's, built with BUMPER_CHECK. */
uint32_t b_sqrt_check(void);

static uint32_t seed = 1;

static uint8_t chance(uint8_t one_in)
{
    seed = seed * 1103515245u + 12345u;
    return (uint8_t)((seed >> 16) % one_in == 0);
}

static void frame(FILE *out, uint8_t demo)
{
    uint8_t line[LCD_WIDTH], x, y;

    if (demo)
        bumper_demo_draw();
    else
        bumper_draw();
    for (y = 0; y < LCD_HEIGHT; y++) {
        for (x = 0; x < LCD_WIDTH; x++)
            line[x] = (uint8_t)PIXEL(x, y);
        fwrite(line, 1, sizeof line, out);
    }
}

int main(int argc, char **argv)
{
    FILE *out;
    uint8_t table, which, key;
    uint16_t tick;

    if (argc != 2 || !(out = fopen(argv[1], "wb"))) {
        fprintf(stderr, "usage: bumper_frames OUT\n");
        return 1;
    }
    if (b_sqrt_check()) {
        fprintf(stderr, "Bumper: a square root is not the phone's\n");
        return 1;
    }
    for (table = 2; table <= 7; table++) {
        game_srand(table);
        b_new_game((uint8_t)(2 + (table & 1)));
        bumper_draw_start();
        for (tick = 0; tick < 4000 && b.phase != 1; tick++) {
            /* the plunger pulled and let go, the flippers and the nudges now and then */
            b.keys[5] = (uint8_t)(b.phase == 3 && tick % 40 < 30 ? 2 : 0);
            for (key = 1; key <= 6; key++) {
                if (key == 5)
                    continue;
                b.keys[key] = (uint8_t)(chance(key == 2 ? 40 : key == 4 || key == 6 ? 60 : 5) ? 2 : 0);
                if (b.keys[key])
                    b_key(key);
            }
            b.nsound = 0;
            b_tick(0);
            frame(out, 0);
        }
    }
    for (which = 0; which < 4; which++) {
        bumper_demo_start(which);
        frame(out, 1);
        while (!bumper_demo_tick())
            frame(out, 1);
    }
    fclose(out);
    return 0;
}
