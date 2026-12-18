/* Bumper's picture (bumper.h). The phone keeps two layers: the table, a
   bitmap of 96 by 144 that it scrolls under the ball, with the ball, the
   plunger, the flippers and a few pictures over it; and the status bar,
   96 by 11, at the top. Objects that change (lights, targets, the kicker)
   are drawn into the table's bitmap when they do. See the MAME fork's
   docs/games_bumper_3410.md.

   With BUMPER_ROWS the game and the Instructions' demos are drawn as the
   Game Boy shows them, into the rows of its tiles (Space Impact's screen,
   si_rows.h) instead of sprite_screen, the same picture to the pixel: the
   table is scrolled by copying bytes, where the phone's bands would have
   every one shifted. */
#include "bumper_draw.h"

#include <string.h>

#include "bumper_data.h"
#ifdef BUMPER_ROWS
#include "si_rows.h"
#endif
#include "title.h"

#define FIELD_W 96
#define FIELD_H 144
#define BAR_H 11

/* b_pic, by what the pictures are. */
enum {
    PIC_FIELD = 1,
    PIC_BALL,
    PIC_FLIPPER_LEFT,
    PIC_FLIPPER_RIGHT = 8,
    PIC_LIGHT = 13,
    PIC_LIGHT_ON,
    PIC_BUMPER,
    PIC_TARGET_A,
    PIC_TARGET_A_GONE,
    PIC_TARGET_B,
    PIC_TARGET_B_GONE,
    PIC_GATE_LEFT,
    PIC_GATE_RIGHT,
    PIC_SLING_LEFT = 23,
    PIC_SLING_RIGHT,
    PIC_SCORE = 26,
    PIC_BALLS,
    PIC_LANE_LEFT,
    PIC_LANE_RIGHT,
    PIC_HOLE,
    PIC_KICKER = 32,
    PIC_KICKER_OUT,
    PIC_CUP,
    PIC_CUP_FULL
};
/* b_lane */
enum {
    LANE_BOTTOM, LANE_MIDDLE, LANE_TOP, LANE_PLUNGER, LANE_ARROWS, LANE_BAR,
    TITLE_SHADE, TITLE_NAME, TITLE_BUMPER_LEFT, TITLE_BUMPER_RIGHT, TITLE_LIT, TITLE_BALL
};

enum { OP_COPY, OP_OR, OP_XOR };
/* What a picture of the table is drawn on. */
enum { ON_SCREEN, ON_FIELD, ON_BAR };

/* The table's bitmap and the bar's are kept as their pictures are: in the
   phone's bands, a byte eight rows of a column; or, with BUMPER_ROWS, in
   rows, a byte eight pixels of a row, one column of bytes after another
   (the table's of 144, the bar's of 16), so that the eight rows a tile
   shows are eight bytes one after another, wherever the table is
   scrolled to. On the Game Boy they are in cartridge RAM, after the
   game's state (bumper.h). */
#ifdef BUMPER_ROWS
#define TILES_X (FIELD_W / 8)
#define BAR_PITCH 16
#define FIELD_BYTES (TILES_X * FIELD_H)
#define BAR_BYTES (TILES_X * BAR_PITCH)
/* The screen is Space Impact's (si_rows.h), which a platform shows. */
#define rows_screen si_rows_screen
typedef char rows_screen_fits[SI_ROWS_TILES_X == TILES_X && LCD_HEIGHT == 8 * (SI_ROWS_TILES_Y - 1) + 1 ? 1 : -1];
#else
#define FIELD_BYTES (FIELD_W * (FIELD_H / 8))
#define BAR_BYTES (FIELD_W * ((BAR_H + 7) / 8))
#endif
#ifdef BUMPER_STATE_AT
static __at(BUMPER_FIELD_AT) uint8_t field[FIELD_BYTES];
static __at(BUMPER_FIELD_AT + FIELD_BYTES) uint8_t bar[BAR_BYTES];
typedef char bumper_field_fits[BUMPER_FIELD_AT + FIELD_BYTES + BAR_BYTES <= BUMPER_STATE_END ? 1 : -1];
#else
static uint8_t field[FIELD_BYTES];
static uint8_t bar[BAR_BYTES];
#endif
/* What each object's picture in the table shows: present, and 2 with the
   kicker out; 0xff nothing yet. */
static uint8_t drawn[B_MAX_OBJ];
static uint32_t bar_score;
static uint8_t bar_balls;

/* Draws w by h of a picture at (x, y) of a bitmap 96 wide and `rows` high,
   a byte of eight rows at a time. A copy through a mask clears the mask's
   bits, then sets the picture's, those outside the mask too (the Golf
   table's ramp cover has some). */
static void put(uint8_t *dst, uint8_t rows, int16_t x, int16_t y, const struct sprite_image *image,
                const uint8_t *mask, uint8_t op, uint8_t w, uint8_t h)
{
    uint8_t bands = (uint8_t)((rows + 7) >> 3), last = (uint8_t)(rows & 7 ? (1u << (rows & 7)) - 1 : 0xff);
    uint8_t first = 0, count = w, sb, shift, valid, px, bits, clear, part, keep;
    int8_t band;
    uint16_t from, word;
    const uint8_t *src, *msk;
    uint8_t *d;

    /* the columns on the bitmap */
    if (x < 0) {
        if (-x >= w)
            return;
        first = (uint8_t)-x;
        count = (uint8_t)(w - first);
        x = 0;
    }
    if (x >= FIELD_W)
        return;
    if (count > FIELD_W - x)
        count = (uint8_t)(FIELD_W - x);

    for (sb = 0; (uint8_t)(sb << 3) < h; sb++) {
        /* where this byte's rows land: a band and the one under it */
        from = (uint16_t)(y + (sb << 3) + 256);
        band = (int8_t)((from >> 3) - 32);
        shift = (uint8_t)(from & 7);
        if (band < -1 || band >= (int8_t)bands)
            continue;
        valid = (uint8_t)(h - (sb << 3) >= 8 ? 0xff : (1u << (h - (sb << 3))) - 1);
        src = image->bitmap + (uint16_t)image->w * sb + first;
        msk = mask ? mask + (uint16_t)image->w * sb + first : 0;
        for (part = 0; part < 2; part++, band++) {
            if (band < 0 || band >= (int8_t)bands || (part && !shift))
                continue;
            keep = (uint8_t)(band == (int8_t)(bands - 1) ? last : 0xff);
            d = dst + x + FIELD_W * (uint8_t)band;
            for (px = 0; px < count; px++, d++) {
                word = (uint16_t)((uint16_t)(src[px] & valid) << shift);
                bits = (uint8_t)((part ? word >> 8 : word) & keep);
                if (op == OP_XOR) {
                    *d ^= bits;
                    continue;
                }
                if (op == OP_COPY) {
                    word = (uint16_t)((uint16_t)((msk ? msk[px] : 0xff) & valid) << shift);
                    clear = (uint8_t)((part ? word >> 8 : word) & keep);
                    *d &= (uint8_t)~clear;
                }
                *d |= bits;
            }
        }
    }
}

/* A picture of the title, the High scores page or game over, which are
   the phone's bands whatever the table's are. */
static void put_pic(int16_t x, int16_t y, const struct b_masked *pic)
{
    /* the phone leaves out a picture that starts on the screen's last row */
    if (y >= LCD_HEIGHT - 1)
        return;
    put(sprite_screen, LCD_HEIGHT, x, y, &pic->image, pic->mask, OP_COPY, pic->image.w, pic->image.h);
}

static void table_pic(uint8_t on, int16_t x, int16_t y, const struct b_masked *pic, uint8_t op);

#ifdef BUMPER_ROWS
/* Whether the pictures over the ball are in the table's bitmap yet
   (rows_bake). */
static uint8_t baked;
/* The flippers and the plunger come shifted to their columns
   (tools/extract_bumper.py): drawn from the byte the column is in. */
#define AT_BYTE(x) ((int16_t)((x) & ~7))
#else
#define AT_BYTE(x) (x)
#endif

#ifdef BUMPER_ROWS

/* A picture in rows, drawn a column of bytes at a time: each of its bytes
   lands in one column of the bitmap, or shifted in two. Down a column
   the bytes are one after another, but on the screen from a tile to the
   one under it. */
static void rput(uint8_t on, int16_t x, int16_t y, const struct sprite_image *image, const uint8_t *mask, uint8_t op)
{
    uint8_t wide = (uint8_t)((image->w + 7) >> 3), h = image->h, shift = (uint8_t)(x & 7), c, part, k, n, v, m, left, run;
    uint8_t rows = (uint8_t)(on == ON_SCREEN ? LCD_HEIGHT : on == ON_FIELD ? FIELD_H : BAR_H);
    /* past the picture's width in its last byte */
    uint8_t edge = (uint8_t)(image->w & 7 ? 0xff << (8 - (image->w & 7)) : 0xff);
    int8_t tx = (int8_t)(x >> 3), t;
    const uint8_t *src = image->bitmap, *s, *ms;
    uint8_t *d;

    if (y < 0) {
        if (-y >= h)
            return;
        src += (uint16_t)wide * (uint8_t)-y;
        if (mask)
            mask += (uint16_t)wide * (uint8_t)-y;
        h = (uint8_t)(h + y);
        y = 0;
    }
    if (y >= rows)
        return;
    if (h > rows - y)
        h = (uint8_t)(rows - y);
    for (c = 0; c < wide; c++, tx++) {
        for (part = 0; part < 2; part++) {
            if (part && !shift)
                break;
            t = (int8_t)(tx + part);
            if (t < 0 || t >= TILES_X)
                continue;
            k = (uint8_t)(part ? 8 - shift : shift);
            if (on == ON_SCREEN)
                d = rows_screen + (uint16_t)((uint8_t)y >> 3) * SI_ROWS_ROW_BYTES + (uint8_t)(t << 3) + ((uint8_t)y & 7);
            else if (on == ON_FIELD)
                d = field + (uint16_t)(uint8_t)t * FIELD_H + (uint8_t)y;
            else
                d = bar + (uint8_t)(t * BAR_PITCH) + (uint8_t)y;
            s = src + c;
            ms = mask ? mask + c : 0;
            /* without a mask, a copy clears the picture's box */
            m = (uint8_t)(c == wide - 1 ? edge : 0xff);
            m = (uint8_t)(part ? m << k : m >> k);
            /* a run of rows at a time: on the screen, to the tile's end */
            left = h;
            run = (uint8_t)(on == ON_SCREEN ? 8 - ((uint8_t)y & 7) : h);
            for (;;) {
                if (run > left)
                    run = left;
                left = (uint8_t)(left - run);
                if (op == OP_COPY && ms) {
                    for (n = run; n; n--, s += wide, ms += wide, d++) {
                        v = *s;
                        m = *ms;
                        if (part) {
                            v = (uint8_t)(v << k);
                            m = (uint8_t)(m << k);
                        } else if (k) {
                            v = (uint8_t)(v >> k);
                            m = (uint8_t)(m >> k);
                        }
                        *d = (uint8_t)((*d & (uint8_t)~m) | v);
                    }
                } else if (op == OP_COPY) {
                    for (n = run; n; n--, s += wide, d++) {
                        v = *s;
                        if (part)
                            v = (uint8_t)(v << k);
                        else if (k)
                            v = (uint8_t)(v >> k);
                        *d = (uint8_t)((*d & (uint8_t)~m) | v);
                    }
                } else if (op == OP_OR) {
                    for (n = run; n; n--, s += wide, d++) {
                        v = *s;
                        if (part)
                            v = (uint8_t)(v << k);
                        else if (k)
                            v = (uint8_t)(v >> k);
                        *d |= v;
                    }
                } else {
                    for (n = run; n; n--, s += wide, d++) {
                        v = *s;
                        if (part)
                            v = (uint8_t)(v << k);
                        else if (k)
                            v = (uint8_t)(v >> k);
                        *d ^= v;
                    }
                }
                if (!left)
                    break;
                d += SI_ROWS_ROW_BYTES - 8;
                run = 8;
            }
        }
    }
}

/* The screen from the table's bitmap, row `view` of it at the top: a
   tile's eight rows are eight bytes of a column. Rows past the bitmap are
   clear. The last tiles have the screen's last row alone; the rows under
   it stay clear from bumper_draw_start. */
static void rows_field(int16_t view)
{
    const uint8_t *src = field, *from;
    uint8_t *dst = rows_screen, *d;
    uint8_t tx, ty, r;
    int16_t row;

    if (view >= 0 && view + LCD_HEIGHT <= FIELD_H) {
        /* all of it on the bitmap, as it nearly always is */
        for (tx = 0; tx < TILES_X; tx++, src += FIELD_H, dst += 8) {
            from = src + view;
            d = dst;
            for (ty = SI_ROWS_TILES_Y - 1; ty; ty--, from += 8, d += SI_ROWS_ROW_BYTES)
                memcpy(d, from, 8);
            *d = *from;
        }
        return;
    }
    /* at the table's top or bottom: a tile wholly on the bitmap, wholly
       off it, or a row at a time */
    for (tx = 0; tx < TILES_X; tx++, src += FIELD_H, dst += 8)
        for (ty = 0, row = view, d = dst; ty < SI_ROWS_TILES_Y; ty++, row += 8, d += SI_ROWS_ROW_BYTES) {
            if (ty == SI_ROWS_TILES_Y - 1)
                *d = (uint8_t)(row >= 0 && row < FIELD_H ? src[row] : 0);
            else if (row >= 0 && row + 8 <= FIELD_H)
                memcpy(d, src + row, 8);
            else if (row + 8 <= 0 || row >= FIELD_H)
                memset(d, 0, 8);
            else
                for (r = 0; r < 8; r++)
                    d[r] = (uint8_t)(row + r >= 0 && row + r < FIELD_H ? src[row + r] : 0);
        }
}

/* The pictures over the ball stay where they are on the table, so all of
   each but its first row is drawn into the table's bitmap once, and again
   when an object under them changes, instead of onto every picture. The
   first row is left for draw_table: the phone leaves out a picture that
   starts on the screen's last row, and the bitmap would show that row.
   This draws those that meet the w by h at (x, y) just drawn. */
static void rows_bake(int16_t x, int16_t y, uint8_t w, uint8_t h)
{
    const struct b_fixed *over = b.table == 3 ? b_over3 : b_over2;
    uint8_t i, wide, count = b.table == 3 ? B_NOVER3 : B_NOVER2;
    struct sprite_image body;

    for (i = 0; i < count; i++, over++) {
        if (over->pic.image.h < 2)
            continue;
        if (over->y >= y + h || over->y + over->pic.image.h <= y || over->x >= x + w || over->x + over->pic.image.w <= x)
            continue;
        wide = (uint8_t)((over->pic.image.w + 7) >> 3);
        body.bitmap = over->pic.image.bitmap + wide;
        body.w = over->pic.image.w;
        body.h = (uint8_t)(over->pic.image.h - 1);
        rput(ON_FIELD, over->x, (int16_t)(over->y + 1), &body, over->pic.mask ? over->pic.mask + wide : 0, OP_COPY);
    }
}

/* What a picture has had drawn over the table's bitmap so far, as boxes of
   the table's pixels, each side kept within 0 to 255: the ball, the
   plunger, the flippers, and of the pictures over them the first rows and
   whatever rows were drawn again. Where one of the pictures over the ball
   meets a box, something that belongs under it is over the rows it has
   in the bitmap, and those rows of it are drawn again. When the list is
   full the pictures are drawn whole, as the phone draws them. */
struct rect { uint8_t x0, y0, x1, y1; };
#define RECTS 32
#ifdef BUMPER_STATE_AT
static __at(BUMPER_FIELD_AT + FIELD_BYTES + BAR_BYTES) struct rect over_drawn[RECTS];
typedef char bumper_rects_fit[BUMPER_FIELD_AT + FIELD_BYTES + BAR_BYTES + RECTS * sizeof(struct rect) <= BUMPER_STATE_END ? 1 : -1];
#else
static struct rect over_drawn[RECTS];
#endif
static uint8_t over_count;

static uint8_t within(int16_t v)
{
    return (uint8_t)(v < 0 ? 0 : v > 255 ? 255 : v);
}

static void rows_drawn(int16_t x, int16_t y, uint8_t w, uint8_t h)
{
    struct rect *r;

    if (over_count == RECTS)
        return;
    r = &over_drawn[over_count++];
    r->x0 = within(x);
    r->y0 = within(y);
    r->x1 = within((int16_t)(x + w - 1));
    r->y1 = within((int16_t)(y + h - 1));
}

/* Rows `from` to `to` of a picture over the ball, onto the screen. */
static void rows_slice(const struct b_fixed *over, int16_t top, uint8_t from, uint8_t to)
{
    uint8_t wide = (uint8_t)((over->pic.image.w + 7) >> 3);
    struct sprite_image part;

    part.bitmap = over->pic.image.bitmap + (uint16_t)wide * from;
    part.w = over->pic.image.w;
    part.h = (uint8_t)(to - from + 1);
    rput(ON_SCREEN, over->x, (int16_t)(over->y + from + top), &part,
         over->pic.mask ? over->pic.mask + (uint16_t)wide * from : 0, OP_COPY);
    rows_drawn(over->x, (int16_t)(over->y + from), part.w, part.h);
}

static void rows_over(const struct b_fixed *over, int16_t top)
{
    const struct rect *r = over_drawn;
    uint8_t x0 = within(over->x), x1 = within((int16_t)(over->x + over->pic.image.w - 1));
    uint8_t y0 = within(over->y), y1 = within((int16_t)(over->y + over->pic.image.h - 1));
    uint8_t i, from, to, last = (uint8_t)(over->pic.image.h - 1);

    /* the phone leaves out a picture that starts on the screen's last row */
    if (over->y + top >= LCD_HEIGHT - 1)
        return;
    if (over_count + 2 >= RECTS || over->y < 0) {
        rows_slice(over, top, 0, last);
        return;
    }
    /* what was drawn before this picture's own rows */
    for (i = over_count; i; i--, r++) {
        if (r->y0 > y1 || r->y1 < y0 || r->x0 > x1 || r->x1 < x0)
            continue;
        if (over_count + 2 >= RECTS) {
            rows_slice(over, top, 0, last);
            return;
        }
        from = (uint8_t)(r->y0 > y0 ? r->y0 - y0 : 0);
        to = (uint8_t)(r->y1 < y1 ? r->y1 - y0 : last);
        if (!from)
            from = 1; /* the first row is drawn below */
        if (from <= to)
            rows_slice(over, top, from, to);
    }
    rows_slice(over, top, 0, 0);
}

/* The status bar over the screen's first rows. */
static void rows_bar(void)
{
    const uint8_t *s = bar;
    uint8_t *d = rows_screen;
    uint8_t tx;

    for (tx = 0; tx < TILES_X; tx++, s += BAR_PITCH, d += 8) {
        memcpy(d, s, 8);
        memcpy(d + SI_ROWS_ROW_BYTES, s + 8, BAR_H - 8);
    }
}
#endif

/* A picture of the table's, on its bitmap, the bar's or the screen. */
static void table_put(uint8_t on, int16_t x, int16_t y, const struct sprite_image *image, const uint8_t *mask, uint8_t op)
{
#ifdef BUMPER_ROWS
    rput(on, x, y, image, mask, op);
#else
    if (on == ON_FIELD)
        put(field, FIELD_H, x, y, image, mask, op, image->w, image->h);
    else if (on == ON_BAR)
        put(bar, BAR_H, x, y, image, mask, op, image->w, image->h);
    else
        put(sprite_screen, LCD_HEIGHT, x, y, image, mask, op, image->w, image->h);
#endif
}

static void table_pic(uint8_t on, int16_t x, int16_t y, const struct b_masked *pic, uint8_t op)
{
    /* the phone leaves out a picture that starts on the screen's last row */
    if (on == ON_SCREEN && y >= LCD_HEIGHT - 1)
        return;
    table_put(on, x, y, &pic->image, pic->mask, op);
}

/* 0x3b532c: an object's picture, drawn into the table. Objects with a
   picture of their own over the ball have none here. */
static void draw_object(uint8_t i)
{
    const struct b_obj *o = &b.obj[i];
    uint8_t pic;

    if (o->over)
        return;
    switch (o->kind) {
    case 0: pic = PIC_BUMPER; break;
    case 2: pic = o->present ? PIC_LIGHT : PIC_LIGHT_ON; break;
    case 3: pic = o->present == 1 ? PIC_TARGET_A : PIC_TARGET_A_GONE; break;
    case 4: pic = o->present == 1 ? PIC_TARGET_B : PIC_TARGET_B_GONE; break;
    case 5: pic = o->side == 2 ? PIC_GATE_RIGHT : PIC_GATE_LEFT; break;
    case 9: pic = o->side == 2 ? PIC_SLING_RIGHT : PIC_SLING_LEFT; break;
    case 10: pic = o->side == 2 ? PIC_LANE_RIGHT : PIC_LANE_LEFT; break;
    case 11: pic = PIC_HOLE; break;
    case 12: pic = o->lit == 1 ? PIC_KICKER_OUT : PIC_KICKER; break;
    case 13: pic = B_RAMP_PIC; break;
    default: return;
    }
    table_pic(ON_FIELD, o->x, o->y, &b_pic[pic], OP_COPY);
#ifdef BUMPER_ROWS
    if (baked)
        rows_bake(o->x, o->y, b_pic[pic].image.w, b_pic[pic].image.h);
#endif
}

/* 0x2d5584: the score and the balls left, dark on the labels' boxes. The
   score's digits are counted out, which the Game Boy does far sooner
   than it divides. */
static void draw_bar(void)
{
    static const uint8_t score_x[6] = { 42, 37, 32, 25, 20, 15 };
    static const uint8_t balls_x[2] = { 75, 70 };
    static const uint32_t tens[6] = { 1, 10, 100, 1000, 10000, 100000 };
    uint32_t n = b.score;
    uint8_t i, digit, left = b.balls;

    table_pic(ON_BAR, 13, 2, &b_pic[PIC_SCORE], OP_COPY);
    table_pic(ON_BAR, 66, 2, &b_pic[PIC_BALLS], OP_COPY);
    while (n >= 1000000ul)
        n -= 1000000ul;
    for (i = 6; i--;) {
        for (digit = 0; n >= tens[i]; digit++)
            n -= tens[i];
        table_put(ON_BAR, score_x[i], 3, &b_digit[digit], 0, OP_XOR);
    }
    for (i = 0; i < 2; i++, left /= 10)
        table_put(ON_BAR, balls_x[i], 3, &b_digit[left % 10], 0, OP_XOR);
    bar_score = b.score;
    bar_balls = b.balls;
}

void bumper_draw_start(void) BUMPER_FAR
{
    uint8_t i;

#ifdef BUMPER_ROWS
    baked = 0;
#endif
    memset(field, 0, sizeof field);
    memset(bar, 0, sizeof bar);
    /* 0x321428, 0x321208: the playfield, then the plunger lane beside it */
    table_pic(ON_FIELD, 0, 0, &b_pic[PIC_FIELD], OP_COPY);
    table_pic(ON_FIELD, 88, 103, &b_lane[LANE_ARROWS], OP_COPY);
    table_pic(ON_FIELD, 85, 0, &b_lane[LANE_TOP], OP_COPY);
    for (i = 0; i < 5; i++)
        table_pic(ON_FIELD, 85, (int16_t)(5 + 10 * i), &b_lane[LANE_MIDDLE], OP_COPY);
    table_pic(ON_FIELD, 85, 55, &b_lane[LANE_BOTTOM], OP_COPY);
    for (i = 0; i < b.nobj; i++) {
        draw_object(i);
        drawn[i] = (uint8_t)(b.obj[i].present | b.obj[i].lit << 1);
    }
    /* 0x2d6770 */
    table_pic(ON_BAR, 0, 0, &b_lane[LANE_BAR], OP_COPY);
    draw_bar();
#ifdef BUMPER_ROWS
    rows_bake(0, 0, FIELD_W, FIELD_H);
    baked = 1;
    memset(rows_screen, 0, SI_ROWS_SCREEN_SIZE);
#endif
}

static void draw_table(uint8_t with_bar)
{
#ifndef BUMPER_ROWS
    static const struct sprite_image field_image = { field, FIELD_W, FIELD_H };
    static const struct sprite_image bar_image = { bar, FIELD_W, BAR_H };
#endif
    const struct b_fixed *over = b.table == 3 ? b_over3 : b_over2;
    uint8_t i, state, count = b.table == 3 ? B_NOVER3 : B_NOVER2;
    int16_t top = (int16_t)-b.view, x, y;
    uint16_t n;

    for (i = 0; i < b.nobj; i++) {
        state = (uint8_t)(b.obj[i].present | b.obj[i].lit << 1);
        if (state != drawn[i]) {
            drawn[i] = state;
            draw_object(i);
        }
    }
    if (b.score != bar_score || b.balls != bar_balls)
        draw_bar();

#ifdef BUMPER_ROWS
    rows_field(b.view);
    over_count = 0;
    if (b.ball_mode)
        rows_drawn(b.sx, b.sy, b_pic[PIC_BALL].image.w, b_pic[PIC_BALL].image.h);
    rows_drawn(AT_BYTE(B_PLUNGER_X), (int16_t)(123 + 2 * b.pull), b_lane[LANE_PLUNGER].image.w, b_lane[LANE_PLUNGER].image.h);
    for (i = 0; i < b.nflip; i++) {
        const struct sprite_image *flipper = &b_pic[b.obj[i].side == 2 ? PIC_FLIPPER_RIGHT : PIC_FLIPPER_LEFT].image;

        rows_drawn(AT_BYTE(b.obj[i].x), b.obj[i].y, flipper->w, flipper->h);
    }
#else
    memset(sprite_screen, 0, sizeof sprite_screen);
    put(sprite_screen, LCD_HEIGHT, 0, top, &field_image, 0, OP_COPY, FIELD_W, FIELD_H);
#endif
    if (b.ball_mode)
        table_pic(ON_SCREEN, b.sx, (int16_t)(b.sy + top), &b_pic[PIC_BALL], b.ball_mode == B_BALL_OR ? OP_OR : OP_COPY);
    table_pic(ON_SCREEN, AT_BYTE(B_PLUNGER_X), (int16_t)(123 + 2 * b.pull + top), &b_lane[LANE_PLUNGER], OP_COPY);
    for (i = 0; i < b.nflip; i++)
        table_pic(ON_SCREEN, AT_BYTE(b.obj[i].x), (int16_t)(b.obj[i].y + top),
                  &b_pic[(b.obj[i].side == 2 ? PIC_FLIPPER_RIGHT : PIC_FLIPPER_LEFT) + b.frame[i]], OP_OR);
    for (i = 0; i < count; i++) {
#ifdef BUMPER_ROWS
        rows_over(&over[i], top);
#else
        table_pic(ON_SCREEN, over[i].x, (int16_t)(over[i].y + top), &over[i].pic, OP_COPY);
#endif
    }
    if (b.popup_on == 1) {
        /* 0x2d5724: the points, beside the object, sinking a row a tick */
        const struct b_obj *o = &b.obj[b.popup_obj];
        uint16_t points = b.popup_pts;
        uint8_t digits = 0;

        for (n = points; n; n /= 10)
            digits++;
        x = o->x < 0x2b ? (int16_t)(o->x + b.popup_w + 5 + digits * 5 - 10) : (int16_t)(o->x - 5);
        y = (int16_t)(o->y + b.popup_t / 0x42 + top);
        for (i = 0; i < digits; i++, points /= 10, x -= 5)
            table_put(ON_SCREEN, x, y, &b_digit[points % 10], 0, OP_COPY);
    }
    if (with_bar) {
#ifdef BUMPER_ROWS
        rows_bar();
#else
        put(sprite_screen, LCD_HEIGHT, 0, 0, &bar_image, 0, OP_COPY, FIELD_W, BAR_H);
#endif
    }
}

void bumper_draw(void) BUMPER_FAR
{
    draw_table(1);
}

/* The screens around the game. Each is a few pictures straight on the
   screen, drawn afresh each step. */

static void screen_clear(void)
{
    memset(sprite_screen, 0, sizeof sprite_screen);
}

static void screen_put(int16_t x, int16_t y, uint8_t lane_pic)
{
    put_pic(x, y, &b_lane[lane_pic]);
}

/* The name over its two bumpers: the title's, and game over's. */
static void draw_name(void)
{
    screen_put(3, 9, TITLE_NAME);
    screen_put(10, 31, TITLE_BUMPER_LEFT);
    screen_put(58, 31, TITLE_BUMPER_RIGHT);
}

/* 0x3d1834, 0x3d1702: the title, a step every 230 ms. The letters' shades
   go one by one as the ball bounces between the bumpers, each lit as it is
   hit; then the shades blink. */
static uint8_t title_step;

void bumper_title_start(void) BUMPER_FAR
{
    title_step = 0;
}

uint8_t bumper_title_tick(void) BUMPER_FAR
{
    return title_step++ == 10;
}

void bumper_title_draw(void) BUMPER_FAR
{
    /* the picture after `title_step` ticks: the last tick's count */
    uint8_t n = title_step ? (uint8_t)(title_step - 1) : 0, i, shades, frame = 0, lit = 0, ball = 1;
    int8_t bx = b_title_ball[0][0], by = b_title_ball[0][1];

    if (!title_step)
        shades = 0x0f;
    else if (n < 5)
        shades = (uint8_t)(0x0f & (0x0f << n));
    else
        shades = n & 1 ? 0x0f : 0;
    if (title_step) {
        if (n < 6) {
            bx = b_title_ball[n][0];
            by = b_title_ball[n][1];
            if (n > 1) {
                frame = n & 1 ? 1 : 2;
                lit = n & 1 ? 2 : 1;
                if (n == 5)
                    frame = 0;
            }
        } else {
            bx = b_title_ball[5][0];
            by = b_title_ball[5][1];
            ball = 0;
        }
    }
    screen_clear();
    for (i = 0; i < 4; i++)
        if (shades & (1 << i))
            screen_put((int16_t)(3 + 22 * i), 9, TITLE_SHADE);
    draw_name();
    if (ball)
        screen_put(bx, by, (uint8_t)(TITLE_BALL + frame));
    if (lit == 1)
        screen_put(16, 37, TITLE_LIT);
    if (lit == 2)
        screen_put(64, 37, TITLE_LIT);
}

/* 0x3cc502, 0x3cc658: High scores. The table's best score at the top, the
   last game's under it when it was played on this table, and a ball
   rolling into a cup, 3 pixels every 75 ms. */
static struct {
    uint32_t best, last;
    uint8_t show_last, cup, ball;
    int16_t x;
} scores;

void bumper_scores_start(uint32_t best, uint32_t last, uint8_t show_last) BUMPER_FAR
{
    scores.best = best;
    scores.last = last;
    scores.show_last = show_last;
    scores.cup = 0;
    scores.ball = 1;
    scores.x = -2;
}

uint8_t bumper_scores_tick(void) BUMPER_FAR
{
    if (!scores.ball)
        return 0;
    scores.x += 3;
    if (scores.x >= LCD_WIDTH / 2 && scores.x < 65)
        scores.cup = 1;
    else if (scores.x >= 65 + 5) {
        scores.cup = 0;
        scores.ball = 0;
    }
    return 1;
}

void bumper_scores_draw(void) BUMPER_FAR
{
    screen_clear();
    draw_score_box_of(scores.best, 6, 1, 1);
    if (scores.show_last)
        draw_score_box_of(scores.last, 6, LCD_HEIGHT - 19, 0);
    put_pic(65, 23, &b_pic[scores.cup ? PIC_CUP_FULL : PIC_CUP]);
    if (scores.ball)
        put_pic(scores.x, 29, &b_score_ball);
}

/* 0x2d5d86: game over, the name with the score in a box under it. */
void bumper_over_draw(void) BUMPER_FAR
{
    screen_clear();
    draw_name();
    draw_score_box_of(b.score, 6, LCD_HEIGHT - 19, 0);
}

/* 0x38fdec, 0x38fda4: the Instructions' demos, the game played by a script
   with a keypad over it that shows the key pressed. The four, in the
   order of their texts: a flipper (0x38fd7c, 0x38fc44), the plunger
   (0x38fd14, 0x38fb4c), both flippers (0x38fcc0, 0x38f9cc) and the nudges
   (0x38fca4, 0x38f766). All are on the Snake table. While a key is shown
   before it goes down the game stands still, but for the plunger's. */
static struct {
    uint16_t t;          /* ms since the start, 66 a tick */
    uint8_t which, pad, light;
    int16_t pad_x, pad_y, light_x, light_y;
} demo;

static void demo_pad(int16_t x, int16_t y)
{
    demo.pad = 1;
    demo.pad_x = x;
    demo.pad_y = y;
}

static void demo_light(int16_t dx, int16_t dy)
{
    demo.light = 1;
    demo.light_x = (int16_t)(demo.pad_x + dx);
    demo.light_y = (int16_t)(demo.pad_y + dy);
}

/* The key shown goes down: its light goes out. */
static void demo_press(uint8_t key)
{
    if (demo.light) {
        demo.light = 0;
        b_key(key);
    }
}

void bumper_demo_start(uint8_t which) BUMPER_FAR
{
    demo.t = 0;
    demo.which = which;
    demo.pad = demo.light = 0;
    b_new_game(2);
    switch (which) {
    case 0:
        b_place(0x290, -1696, -10);
        break;
    case 1:
        demo_pad((int16_t)(LCD_WIDTH / 2 - b_keypad[0].image.w / 2), (int16_t)(LCD_HEIGHT - b_keypad[0].image.h));
        break;
    case 2:
        demo_pad((int16_t)(LCD_WIDTH / 2 - b_keypad[0].image.w / 2), 0);
        break;
    default:
        b_place(0x280, -1120, 0);
        break;
    }
    bumper_draw_start();
}

uint8_t bumper_demo_tick(void) BUMPER_FAR
{
    uint16_t t = demo.t += 0x42;
    uint8_t held = 0;

    switch (demo.which) {
    case 0:
        if (t >= 2500)
            return 1;
        b_tick(0);
        if (b.y < -1984)
            b_key(1);
        return 0;
    case 1:
        if (t >= 7000)
            return 1;
        if (t >= 1000 && t < 3000) {
            if (!demo.light)
                demo_light(8, 7);
            held = 1;
        } else if (t >= 3000) {
            demo.light = 0;
            if (t < 3500)
                return 0;
            demo.pad = 0;
        }
        break;
    case 2:
        if (t >= 5000)
            return 1;
        if (t >= 1000 && t < 1500) {
            demo_light(2, 2);
            return 0;
        } else if (t >= 1500 && t < 2500) {
            demo_press(1);
        } else if (t >= 2500 && t < 3000) {
            demo_light(14, 2);
            return 0;
        } else if (t >= 3000 && t < 4000) {
            demo_press(3);
        } else if (t >= 4000) {
            return 0;
        }
        break;
    default:
        if (t >= 500 && t < 1000) {
            if (!demo.pad) {
                demo_pad((int16_t)((b.x >> 4) + 10), (int16_t)(LCD_HEIGHT / 2 - b_keypad[0].image.h / 2));
                demo_light(14, 7);
            }
            return 0;
        } else if (t >= 1000 && t < 1500) {
            demo.pad = 0;
            demo_press(6);
        } else if (t >= 1500 && t < 2000) {
            if (!demo.pad) {
                demo_pad((int16_t)((b.x >> 4) + 10), (int16_t)(LCD_HEIGHT / 2 - b_keypad[0].image.h / 2));
                demo_light(2, 7);
            }
            return 0;
        } else if (t >= 2000) {
            demo.pad = 0;
            demo_press(4);
        }
        b_tick(0);
        return t >= 3000;
    }
    b_tick(held);
    return 0;
}

void bumper_demo_draw(void) BUMPER_FAR
{
    draw_table(0);
    if (demo.pad)
        table_pic(ON_SCREEN, demo.pad_x, demo.pad_y, &b_keypad[0], OP_COPY);
    if (demo.light)
        table_pic(ON_SCREEN, demo.light_x, demo.light_y, &b_keypad[1], OP_COPY);
}
