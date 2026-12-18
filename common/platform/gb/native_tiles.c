/* The full-screen menus made at build time (native_tiles.h), on the Game
   Boy.

   The menus' screen gives every 8x8 cell its own tile in video RAM, the
   first 12 rows' at 0x8000 and the rest at 0x9000 (the cut in crt0.s), and
   the tile map names them in order. A made screen keeps that, except that
   empty cells and full ones name two tiles kept for them; every other cell
   gets its tile copied into its own. So nothing is drawn: a screen is
   about a hundred and fifty tiles copied, one in each line's horizontal
   blank (native_put.s has how), and its tile map written.

   Which tiles those are takes longer to work out than to copy. So a
   screen is worked out whole first, with the screen before it still up,
   and then copied in one go, which takes about a frame. The list of the
   tiles and the new tile map are kept in lcd_fb meanwhile: with a made
   screen up it does not hold what is on the screen, and the menus clear
   it before they draw into it again. What was used of it is left clear.

   Only the first bit plane is written. The ports' palette (NATIVE_PALETTE)
   takes the colour from that plane alone, so what the second holds from
   before does not matter.

   This file and the screens are in one bank, NATIVE_BANK; the tiles fill
   the next (native_put.s, in the first bank, reads them). The port says
   what both are and calls these through its far_ functions.

   The functions in assembly take their first argument in de and their
   second in bc or a, and return in bc, as the compiler calls them. */
#include <stdint.h>

#include <string.h>

#include "lcd.h"
#include "native_gb.h"
#include "native_tiles.h"

#define REG(addr) (*(volatile uint8_t *)(addr))
#ifdef NATIVE_PLATFORM_PALETTE
/* What the boot ROM left in A, which the port's crt0.s keeps: 0x11 on a
   Game Boy Color or an Advance. */
uint8_t gb_cgb;

#define LCDC REG(0xff40)
#define LY REG(0xff44)
#define BGP REG(0xff47)
#define BCPS REG(0xff68)
#define BCPD REG(0xff69)
#define KEY1 REG(0xff4d)
#define VBK REG(0xff4f)
#define P1 REG(0xff00)

/* In work RAM, which starts clear. */
static uint8_t color_started;

void native_palette(uint8_t shades)
{
    /* White, light grey, dark grey, black, as RGB555. */
    static const uint16_t colours[4] = { 0x7fff, 0x56b5, 0x294a, 0x0000 };
    uint8_t i;

    BGP = shades;
    if (gb_cgb != GB_CGB)
        return;
    /* The first call, at power-on with the LCD off: Color mode at double
       speed, the tiles' attributes cleared. */
    if (!color_started) {
        color_started = 1;
        VBK = 1;
        memset((uint8_t *)0x9800, 0, 0x800);
        VBK = 0;
        P1 = 0x30;
        KEY1 = 0x01;
        __asm__("stop");
    }
    /* The Color palette is not there to write while a line is drawn: in
       the vertical blank, with a line of it left (or at once, the LCD
       off). */
    if (LCDC & 0x80)
        while (LY < 144 || LY >= 152)
            ;
    BCPS = 0x80;
    for (i = 0; i < 4; i++, shades >>= 2) {
        BCPD = (uint8_t)colours[shades & 3];
        BCPD = (uint8_t)(colours[shades & 3] >> 8);
    }
}

#define set_palette(shades) native_palette(shades)
#else
#define BGP REG(0xff47)
#define set_palette(shades) (BGP = (shades))
#endif

#define CELLS_X 20
#define CELLS_Y 18
#define SPLIT_ROW 12

/* The two kept tiles, by the number both halves of the screen name them
   with (0x8fd0 and 0x8fe0: tiles 253 and 254 at 0x8000, -3 and -2 at
   0x9000). Clear of the tiles the game at 2x keeps up there. */
#define FULL_ID 0xfd
#define EMPTY_ID 0xfe
#define FULL_TILE ((uint8_t *)0x8fd0)
#define EMPTY_TILE ((uint8_t *)0x8fe0)

#define MAP ((uint8_t *)0x9800)

extern const uint16_t native_screen_count;
extern const uint16_t native_row_data[];
extern const uint16_t native_screen_rows[];
extern const uint16_t native_screen_start[];
extern const uint8_t native_cursor_data[];
extern const uint16_t native_cursor_start[];
extern const uint8_t native_tiles[][8];

static const uint8_t empty[8];
static const uint8_t full[8] = { 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff };

/* The screen up, as where its rows are in native_row_data; null when none
   is. */
static const uint16_t *shown;
uint8_t native_up;
/* The list row the cursor is drawn on, NO_ROW for none. */
#define NO_ROW 0xff
static uint8_t cursor_row = NO_ROW;

/* A screen being worked out, in lcd_fb: the tiles to copy, row by row as
   native_copy takes them (4 bytes a cell and 2 to end each row), and then
   the tile map. */
#define LIST (lcd_fb)
#define LIST_SIZE (CELLS_Y * (CELLS_X * 4 + 2))
#define MAPS (lcd_fb + LIST_SIZE)

/* For row_put: the number the map names the row's first cell by, where
   the row of the map it makes goes, and the same row of the screen up (or
   no_row), whose cells it goes through as it goes through the row's. */
static uint8_t row_first_id, *map_at;
static const uint16_t *old_at;
static uint8_t old_n, id_bias;
static const uint16_t no_row[1] = { 0 };
/* After the last cell of a row. */
static const uint16_t no_more[1] = { 0xffff };
/* For the functions in assembly. */
static uint8_t *row_at, *list_at;
static const uint8_t *fb_at;
static uint8_t cells, eight[8];

/* 8 bytes to the first bit plane of the tile at `tile`, in one batch.

   SYNC is native_put.s's wait, which has what it is for: it ends at the
   start of a horizontal blank, or in the vertical blank with a line or
   more left, or at once with the LCD off, interrupts off. */
static void put_tile(uint8_t *tile, const uint8_t *bytes) __naked
{
    (void)tile;
    (void)bytes;
    __asm
	.macro	SYNC ?again, ?late, ?vb, ?m3, ?m0, ?go
again:
	di
	ldh	a, (#0xff40)
	rla
	jr	nc, go
	ldh	a, (#0xff44)
	cp	a, #143
	jr	c, m3
	jr	z, late
	cp	a, #152
	jr	nc, late
	ldh	a, (#0xff41)
	and	a, #0x03
	dec	a
	jr	z, go
late:
	ei
vb:
	ldh	a, (#0xff44)
	cp	a, #143
	jr	c, again
	cp	a, #145
	jr	c, vb
	cp	a, #151
	jr	c, again
	jr	vb
m3:
	ldh	a, (#0xff41)
	and	a, #0x03
	cp	a, #0x03
	jr	nz, m3
m0:
	ldh	a, (#0xff41)
	and	a, #0x03
	jr	nz, m0
go:
	.endm

	ld	h, b
	ld	l, c
	SYNC
	.rept	7
	ld	a, (hl+)
	ld	(de), a
	inc	e
	inc	e
	.endm
	ld	a, (hl)
	ld	(de), a
	ei
	ret
    __endasm;
}

/* A row of the tile map, 20 bytes, in two batches. */
static void put_row(uint8_t *map, const uint8_t *bytes) __naked
{
    (void)map;
    (void)bytes;
    __asm
	ld	h, b
	ld	l, c
	ld	b, #2
1$:
	SYNC
	.rept	9
	ld	a, (hl+)
	ld	(de), a
	inc	e
	.endm
	ld	a, (hl+)
	ld	(de), a
	ei
	inc	e
	dec	b
	jr	nz, 1$
	ret
    __endasm;
}

/* A byte of the tile map. A passing check leaves 20 cycles for the write,
   which comes 6 after it. */
static void put_byte(uint8_t *at, uint8_t value) __naked
{
    (void)at;
    (void)value;
    __asm
	ld	b, a
	di
1$:
	ldh	a, (#0xff41)
	and	a, #0x02
	jr	nz, 1$
	ld	a, b
	ld	(de), a
	ei
	ret
    __endasm;
}

/* A row of a screen (native_gen.c): its row of the tile map made at
   map_at, each made cell's own tile being row_first_id + its column, and
   the tiles of its made cells listed at list_at for native_copy, the
   row's first tile being at `tiles`. A cell that has the
   same tile in the row at old_at is not copied again: both rows are in
   the order of their columns, and a cell is its column << 11 | its tile,
   so the same cell is the same number. */
static void row_put(const uint16_t *row, uint8_t *tiles) __naked
{
    (void)row;
    (void)tiles;
    __asm
	ld	a, c
	ld	(#_row_at), a
	ld	a, b
	ld	(#_row_at + 1), a
	ld	hl, #_map_at
	ld	a, (hl+)
	ld	h, (hl)
	ld	l, a
	;; A cell of the map is at map_at + its column, and its own tile is
	;; row_first_id + its column: the low byte of where it is, + this.
	ld	a, (#_row_first_id)
	sub	a, l
	ld	(#_id_bias), a
	ld	a, #EMPTY_ID
	ld	c, #20
1$:
	ld	(hl+), a
	dec	c
	jr	nz, 1$
	;; bc = the cell of the old row to compare with, or no_more.
	ld	hl, #_old_at
	ld	a, (hl+)
	ld	h, (hl)
	ld	l, a
	ld	a, (hl+)
	inc	hl
	ld	(#_old_n), a
	ld	b, h
	ld	c, l
	or	a, a
	jr	nz, 10$
	ld	bc, #_no_more
10$:
	ld	h, d
	ld	l, e
	ld	a, (hl+)
	inc	hl
	ld	(#_cells), a
	or	a, a
	jp	z, 9$
2$:
	ld	a, (hl+)
	ld	e, a			; the tile, low byte
	ld	a, (hl+)
	ld	d, a			; the column << 3, and the high bits of the tile
	push	hl			; the next cell
	rrca
	rrca
	rrca
	and	a, #0x1f
	ld	hl, #_map_at
	add	a, (hl)
	inc	hl
	ld	h, (hl)
	ld	l, a
	jr	nc, 3$
	inc	h
3$:
	ld	a, d
	and	a, #0x07
	jr	nz, 4$
	ld	a, e
	dec	a
	jr	nz, 4$
	ld	(hl), #FULL_ID
	jr	8$
4$:
	ld	a, (#_id_bias)
	add	a, l
	ld	(hl), a			; the tile of the cell
	;; Nothing to copy when the screen up has the same cell: on through
	;; its row to the first cell that is not before this one.
5$:
	inc	bc
	ld	a, (bc)
	dec	bc
	cp	a, d
	jr	c, 50$
	jr	nz, 6$
	ld	a, (bc)
	cp	a, e
	jr	z, 8$
	jr	nc, 6$
50$:
	inc	bc
	inc	bc
	ld	hl, #_old_n
	dec	(hl)
	jr	nz, 5$
	ld	bc, #_no_more
6$:
	;; The tile of the cell is 16 bytes a column from the first of the row.
	ld	a, d
	and	a, #0xf8
	ld	l, a
	ld	h, #0
	add	hl, hl
	ld	a, (#_row_at)
	add	a, l
	ld	l, a
	ld	a, (#_row_at + 1)
	adc	a, h
	ld	h, a
	push	hl
	;; Its bytes, in the bank of the tiles: the first made tile is 2.
	ld	a, d
	and	a, #0x07
	ld	h, a
	ld	l, e
	add	hl, hl
	add	hl, hl
	add	hl, hl
	ld	de, #(_native_tiles - 16)
	add	hl, de
	ld	d, h
	ld	e, l
	ld	hl, #_list_at
	ld	a, (hl+)
	ld	h, (hl)
	ld	l, a
	ld	a, e
	ld	(hl+), a
	ld	a, d
	ld	(hl+), a
	pop	de
	ld	a, e
	ld	(hl+), a
	ld	a, d
	ld	(hl+), a
	ld	a, l
	ld	(#_list_at), a
	ld	a, h
	ld	(#_list_at + 1), a
8$:
	ld	hl, #_cells
	dec	(hl)
	pop	hl
	jp	nz, 2$
9$:
	;; The end of the tiles of the row.
	ld	hl, #_list_at
	ld	a, (hl+)
	ld	h, (hl)
	ld	l, a
	inc	hl
	ld	(hl), #0
	inc	hl
	ld	a, l
	ld	(#_list_at), a
	ld	a, h
	ld	(#_list_at + 1), a
	ret
    __endasm;
}

/* A row of lcd_fb's 20 cells, from its first byte `fb`, to the first bit
   plane of their tiles, from `tiles` on. A framebuffer row is 20 bytes,
   so a cell is every 20th byte from its first. A cell whose 8 bytes are
   the same, an empty or a full one, is written as it is found; another is
   collected first. */
static void fb_row(uint8_t *tiles, const uint8_t *fb) __naked
{
    (void)tiles;
    (void)fb;
    __asm
	ld	a, c
	ld	(#_fb_at), a
	ld	a, b
	ld	(#_fb_at + 1), a
	ld	a, #20
	ld	(#_cells), a
1$:
	ld	hl, #_fb_at
	ld	a, (hl+)
	ld	h, (hl)
	ld	l, a
	ld	bc, #20
	ld	a, (hl)
	.rept	7
	add	hl, bc
	cp	a, (hl)
	jp	nz, 2$
	.endm
	ld	c, a
	ld	h, d
	ld	l, e
	SYNC
	ld	a, c
	.rept	7
	ld	(hl+), a
	inc	l
	.endm
	ld	(hl), a
	ei
	jp	4$
2$:
	ld	hl, #_fb_at
	ld	a, (hl+)
	ld	h, (hl)
	ld	l, a
	push	de
	ld	de, #_eight
	.rept	8
	ld	a, (hl)
	ld	(de), a
	inc	de
	add	hl, bc
	.endm
	pop	de
	ld	hl, #_eight
	SYNC
	.rept	7
	ld	a, (hl+)
	ld	(de), a
	inc	e
	inc	e
	.endm
	ld	a, (hl)
	ld	(de), a
	ei
4$:
	;; The next cell, and its tile 16 bytes on.
	ld	a, e
	and	a, #0xf0
	add	a, #16
	ld	e, a
	jr	nc, 5$
	inc	d
5$:
	ld	hl, #_fb_at
	inc	(hl)
	jr	nz, 6$
	inc	hl
	inc	(hl)
6$:
	ld	hl, #_cells
	dec	(hl)
	jp	nz, 1$
	ret
    __endasm;
}

/* `n` bytes from `at` on made 0. */
static void clear(uint8_t *at, uint16_t n) __naked
{
    (void)at;
    (void)n;
    __asm
	ld	h, d
	ld	l, e
	xor	a, a
	;; Four at a time, and then the rest.
	srl	b
	rr	c
	rra
	srl	b
	rr	c
	rra
	ld	e, a			; the rest, in the top two bits
	inc	b
	inc	c
	xor	a, a
	jr	2$
1$:
	ld	(hl+), a
	ld	(hl+), a
	ld	(hl+), a
	ld	(hl+), a
2$:
	dec	c
	jr	nz, 1$
	dec	b
	jr	nz, 1$
	bit	7, e
	jr	z, 3$
	ld	(hl+), a
	ld	(hl+), a
3$:
	bit	6, e
	ret	z
	ld	(hl), a
	ret
    __endasm;
}

/* The first cell of a row: its tile, and the number the map names it by. */
static uint8_t row_first(uint8_t ty)
{
    if (ty >= SPLIT_ROW)
        ty -= SPLIT_ROW;
    /* x 20, the cells across. */
    return (uint8_t)((ty << 4) + (ty << 2));
}

static uint8_t *row_tiles(uint8_t ty)
{
    return (ty < SPLIT_ROW ? (uint8_t *)0x8000 : (uint8_t *)0x9000) + ((uint16_t)row_first(ty) << 4);
}

uint8_t native_show(uint16_t id)
{
    /* Not on the stack, where the compiler is slow to reach them. */
    static const uint16_t *rows, *was, *now;
    static const uint8_t *list;
    static uint8_t ty, *map, differs[CELLS_Y];

    if (id >= native_screen_count || native_screen_start[id] == 0xffff)
        return 0;
    rows = native_screen_rows + native_screen_start[id];
    /* Over a made screen, only the cells whose tiles differ are copied. */
    was = shown;
    list_at = LIST;
    map_at = MAPS;
    now = rows;
    for (ty = 0; ty < CELLS_Y; ty++, now++, map_at += CELLS_X) {
        old_at = no_row;
        differs[ty] = 1;
        if (was) {
            /* The same row: nothing to do. */
            if (*was == *now) {
                differs[ty] = 0;
                was++;
                continue;
            }
            old_at = native_row_data + *was++;
        }
        row_first_id = row_first(ty);
        row_put(native_row_data + *now, row_tiles(ty));
    }
    /* The cells of the cursor are made plain first, as the screen up has
       them. */
    if (shown && cursor_row != NO_ROW)
        native_cursor(cursor_row, 0);
    if (!shown) {
        put_tile(EMPTY_TILE, empty);
        put_tile(FULL_TILE, full);
    }
    shown = rows;
    native_up = 1;
    list = LIST;
    map = MAP;
    map_at = MAPS;
    for (ty = 0; ty < CELLS_Y; ty++, map += 32, map_at += CELLS_X) {
        if (!differs[ty])
            continue;
        list = native_copy(list);
        put_row(map, map_at);
    }
    clear(LIST, (uint16_t)(list_at - LIST));
    clear(MAPS, CELLS_X * CELLS_Y);
    /* In case the screen was blanked (platform_native_blank). */
    set_palette(NATIVE_PALETTE);
    return 1;
}

/* The tile of the screen up at a cell: 0 empty, 1 full, or a made one. */
static uint16_t shown_tile(uint8_t tx, uint8_t ty)
{
    /* A cell's two bytes, the low one first: the column is the top five
       bits of the high one. */
    const uint8_t *p = (const uint8_t *)(native_row_data + shown[ty]);
    uint8_t n;

    for (n = *p, p += 2; n; n--, p += 2)
        if ((uint8_t)(p[1] >> 3) == tx)
            return (uint16_t)((p[1] & 7) << 8 | p[0]);
    return 0;
}

void native_cursor(uint8_t row, uint8_t on)
{
    const uint8_t *c, *end;

    if (!shown || row >= NATIVE_CURSOR_ROWS)
        return;
    if (on)
        cursor_row = row;
    else if (row == cursor_row)
        cursor_row = NO_ROW;
    c = native_cursor_data + native_cursor_start[row];
    end = native_cursor_data + native_cursor_start[row + 1];
    for (; c != end; c += 10) {
        uint8_t tx = c[0], ty = c[1], i;
        uint16_t tile = shown_tile(tx, ty);
        uint8_t bytes[8];

        if (tile >= 2)
            native_get_far(bytes, native_tiles[tile - 2]);
        else
            memset(bytes, tile ? 0xff : 0, sizeof bytes);
        if (on)
            for (i = 0; i < 8; i++)
                bytes[i] |= c[2 + i];
        put_tile(row_tiles(ty) + ((uint16_t)tx << 4), bytes);
        put_byte(MAP + ty * 32 + tx, (uint8_t)(row_first(ty) + tx));
    }
}

/* Every cell its own tile again in the map, the screen blanked by the
   palette; with `fb`, the tiles made from lcd_fb as well. */
static uint8_t leave(const uint8_t *fb)
{
    uint8_t tx, ty, map_row[CELLS_X];

    if (!shown)
        return 0;
    shown = 0;
    native_up = 0;
    cursor_row = NO_ROW;
    set_palette(0);
    for (ty = 0; ty < CELLS_Y; ty++) {
        uint8_t first = row_first(ty);

        if (fb) {
            fb_row(row_tiles(ty), fb);
            fb += 8 * LCD_STRIDE;
        }
        for (tx = 0; tx < CELLS_X; tx++)
            map_row[tx] = (uint8_t)(first + tx);
        put_row(MAP + ty * 32, map_row);
    }
    return 1;
}

uint8_t native_leave(void)
{
    /* The screen blanked at once by the palette, every colour light, while
       the cells' own tiles are made from lcd_fb and the tile map is put
       back; then it all comes up together. */
    if (!leave(lcd_fb))
        return 0;
    set_palette(NATIVE_PALETTE);
    memset(lcd_dirty, 0, sizeof lcd_dirty);
    return 1;
}

uint8_t native_leave_blank(void)
{
    return leave(0);
}
