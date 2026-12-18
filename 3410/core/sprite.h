/* The sprite list the phone's games draw with.

   Sprites live in a fixed table and are linked in draw order: by layer,
   and within a layer in order of creation. A sprite's id is its index in
   the table, 1 upwards; the games keep their own per-object data under
   the same index. Drawing replays the whole list onto a cleared screen,
   which gives the picture the phone reaches by redrawing only what
   changed.

   Coordinates are bytes, as on the phone: a sprite that has moved past
   the left edge has an x near 255 and is not drawn. */
#ifndef CORE_SPRITE_H
#define CORE_SPRITE_H

#include <stdint.h>

/* The table's size, and how many sprites a game gets unless it asks for
   more (sprite_reset). */
#define SPRITE_COUNT 76
#define SPRITE_COUNT_DEFAULT 60

/* What a sprite is. */
enum {
    SPRITE_BITMAP, /* image */
    SPRITE_LINE,   /* from (x, y) to (x2, y2) */
    SPRITE_FILL    /* rectangle at (x, y), x2 wide and y2 high */
};

/* How a sprite's pixels combine with what is under them. For a bitmap,
   "set" and "clear" are its 1 and 0 bits; lines and fills are all set. */
enum {
    SPRITE_MODE_CLEAR_BACKGROUND, /* clear bits clear the screen, set bits leave it */
    SPRITE_MODE_SET,              /* set bits set, clear bits leave */
    SPRITE_MODE_XOR,              /* set bits flip, clear bits leave */
    SPRITE_MODE_INVERSE,          /* set bits clear, clear bits set */
    SPRITE_MODE_OPAQUE,           /* set bits set, clear bits clear */
    SPRITE_MODE_OPAQUE_BLINK,     /* as opaque here; the phone also blinks it */
    SPRITE_MODE_HIDDEN
};

/* A bitmap in the LCD's own layout: bands of 8 rows, one byte per column,
   bit (y & 7) of byte x + w * (y >> 3). */
struct sprite_image {
    const uint8_t *bitmap;
    uint8_t w, h;
};

struct sprite {
    uint16_t next; /* id of the next sprite in draw order, 0 at the end */
    uint8_t flags; /* kind in bits 0..2, mode in bits 3..5, layer in bits 6..7 */
    uint8_t x, y;
    uint8_t x2, y2; /* lines and fills only */
    struct sprite_image image;
#ifdef __SDCC
    /* 16 bytes, so that finding a sprite by its id is a shift. */
    uint8_t unused[5];
#endif
};

/* sprites[0] is only the head of the list. */
/* Only Bantumi makes sprites, afresh for every game and after every
   pause (sprite_reset), so on the Game Boy the pool is in cartridge RAM
   after Bantumi's state, with SDCC's __at: the work RAM is short. */
#ifdef SPRITES_AT
extern __at(SPRITES_AT) struct sprite sprites[SPRITE_COUNT + 1];
#else
extern struct sprite sprites[SPRITE_COUNT + 1];
#endif

#define sprite_kind(s) ((s)->flags & 7)
#define sprite_mode(s) (((s)->flags >> 3) & 7)

/* Clears every sprite and makes `count` of them free, ids 1 to count, as
   the phone's engine does when a game asks it for that many. */
void sprite_reset(uint8_t count);
#define sprite_reset_all() sprite_reset(SPRITE_COUNT_DEFAULT)
uint16_t sprite_create(const struct sprite_image *image, uint8_t mode, uint8_t layer, int x, int y);
uint16_t sprite_create_line(uint8_t mode, uint8_t layer, int x, int y, int x2, int y2);
uint16_t sprite_create_fill(uint8_t mode, uint8_t layer, int x, int y, int w, int h);
/* Returns the id that followed the freed sprite. */
uint16_t sprite_free(uint16_t id);
void sprite_move(uint16_t id, int x, int y);
void sprite_set_line(uint16_t id, int x, int y, int x2, int y2);
void sprite_set_image(uint16_t id, const struct sprite_image *image);
void sprite_set_mode(uint16_t id, uint8_t mode);

/* The picture, in the layout of sprite_image: LCD_WIDTH bytes per band of
   8 rows, the last band only partly on the screen. */
#include "lcd.h"
#define SPRITE_SCREEN_BANDS ((LCD_HEIGHT + 7) / 8)
extern uint8_t sprite_screen[LCD_WIDTH * SPRITE_SCREEN_BANDS];

/* Draws the list into sprite_screen. */
void sprite_render(void);
/* Draws one sprite into sprite_screen over what is there; it need not be
   in the list. */
void sprite_draw(const struct sprite *s);
/* Copies what changed in sprite_screen since the last call to the LCD view;
   with `all`, everything: the view then holds something else, or nothing. */
void sprite_present(uint8_t all);

#endif
