#include "link5.h"

#include <string.h>

#include "link5_ai.h"
#include "link5_data.h"

uint8_t link5_sound;
uint8_t link5_level = 1, link5_rule, link5_challenge;
uint16_t link5_period;
uint8_t link5_saved;

uint16_t l5_rand(void)
{
    return link5_rand();
}

/* What is shown (0x12643f): a demo, or the game. */
enum {
    SHOW_NONE,
    SHOW_DEMO_WIN = 0x0b,
    SHOW_DEMO_KEYS = 0x0c,
    SHOW_DEMO_RULES = 0x0d,
    SHOW_GAME = 0x0e
};

/* How a game ended (0x12643a), which picks the picture after it. */
enum {
    RESULT_NONE = 1,
    RESULT_WON = 2,
    RESULT_LOST = 3
};

/* The cursor's moves (0x2ce840). */
enum {
    MOVE_LEFT = 5,
    MOVE_RIGHT,
    MOVE_UP,
    MOVE_DOWN,
    MOVE_UP_LEFT,
    MOVE_DOWN_LEFT,
    MOVE_UP_RIGHT,
    MOVE_DOWN_RIGHT
};

/* The game's state (0x126438). */
static uint8_t challenge;        /* +3: as link5_challenge, for the game on */
static uint8_t turn;             /* +4: 1 the player, 2 the phone */
static uint8_t over;             /* +5 */
static uint8_t title;            /* +6: the title is up */
static uint8_t show;             /* +7 */
static uint8_t demo_wait;        /* +8: ticks to a demo's next step */
static uint8_t demo_step;        /* +9 */
static uint8_t result;           /* +2 */
static int8_t result_delay;      /* +0xa: ticks from the last tile to the picture */
static int8_t result_frames;     /* +0xc: frames of the picture left */
static uint8_t cursor_hold;      /* +0xe: ticks the cursor stays up after it moved */
static uint8_t blink;            /* +0x10: 1, 2, 3 by the tick */
static int8_t cursor_x, cursor_y; /* +0x20, +0x22 */
static int8_t line_blinks = 0;   /* +0xf8: blinks of the line left; never reset for a new game */
static uint8_t line_as;          /* +0xf4: the tiles the line is drawn with next */

/* The pictures up: the phone's are objects, these only what a redraw
   needs. The cursor's is where it was drawn, which the cursor may have
   left. */
static uint8_t cursor_up, cursor_px, cursor_py;
static uint8_t black_face_up, white_face_up, result_up, result_frame;
static uint8_t title_step, title_frame;
static uint8_t title_y[10];
static uint8_t changed;

struct big {
    /* The tiles in the order the phone drew them, each a cell x * 15 + y:
       one overlaps the next cell's by a pixel, and the later is on top. */
    uint8_t order[L5_N * L5_N];
    /* The game put away by Menu (0x32adc4), packed as the phone packs it. */
    struct {
        uint8_t board[60];
        int8_t x, y;
        uint8_t level, rule, turn, challenge;
    } saved;
};
/* On the Game Boy in cartridge RAM, with SDCC's __at. */
#ifdef LINK5_STATE_AT
static __at(LINK5_STATE_AT) struct big big;
#ifdef LINK5_STATE_END
typedef char link5_state_fits[LINK5_STATE_AT + sizeof(struct big) <= LINK5_STATE_END ? 1 : -1];
#endif
#else
static struct big big;
#endif
#define order big.order
#define saved big.saved
static uint8_t order_n;

#define FREE(c) ((c) != 1 && (c) != 2)
#define CELL_X(x) ((uint8_t)((x) * 4 + 7))
#define CELL_Y(y) ((uint8_t)((y) * 4 + 2))

/* A picture copied to the screen, clear bits and all. */
static void put(const struct sprite_image *image, uint8_t x, uint8_t y)
{
    static const uint8_t *src;
    static uint8_t *dst;
    static uint8_t col, band, rows, shift, mask, bits;
    uint8_t w = image->w, h = image->h;

    src = image->bitmap;
    shift = y & 7;
    for (band = 0, rows = h; rows; band++) {
        mask = rows >= 8 ? 0xff : (uint8_t)((1 << rows) - 1);
        rows = rows >= 8 ? (uint8_t)(rows - 8) : 0;
        dst = sprite_screen + (uint16_t)((y >> 3) + band) * LCD_WIDTH + x;
        if (!shift) {
            if (mask == 0xff) {
                memcpy(dst, src, w);
                src += w;
                continue;
            }
            for (col = w; col; col--, dst++)
                *dst = (uint8_t)((*dst & ~mask) | (*src++ & mask));
            continue;
        }
        for (col = w; col; col--, dst++) {
            bits = *src++ & mask;
            *dst = (uint8_t)((*dst & ~(mask << shift)) | (bits << shift));
            if (mask >> (8 - shift))
                dst[LCD_WIDTH] = (uint8_t)((dst[LCD_WIDTH] & ~(mask >> (8 - shift))) | (bits >> (8 - shift)));
        }
    }
    changed = 1;
}

/* The part of a picture at (x, y) that lies in the cell at (cx, cy),
   copied. */
static void put_in_cell(const struct sprite_image *image, uint8_t x, uint8_t y, uint8_t cx, uint8_t cy)
{
    static uint8_t px, py, sx, sy;
    static uint8_t *dst;

    for (py = cy; py != (uint8_t)(cy + 5); py++) {
        sy = (uint8_t)(py - y);
        if (sy >= image->h)
            continue;
        for (px = cx; px != (uint8_t)(cx + 5); px++) {
            sx = (uint8_t)(px - x);
            if (sx >= image->w)
                continue;
            dst = sprite_screen + (uint16_t)(py >> 3) * LCD_WIDTH + px;
            if (image->bitmap[sx + (uint16_t)image->w * (sy >> 3)] & (1 << (sy & 7)))
                *dst |= (uint8_t)(1 << (py & 7));
            else
                *dst &= (uint8_t)~(1 << (py & 7));
        }
    }
    changed = 1;
}

static void clear_screen(void)
{
    memset(sprite_screen, 0, sizeof sprite_screen);
    order_n = 0;
    cursor_up = 0;
    changed = 1;
}

/* A tile drawn (0x2cd3e2). */
static void draw_tile(int8_t x, int8_t y, uint8_t who)
{
    put(who == 1 ? link5_black : link5_white, CELL_X(x), CELL_Y(y));
}

static void add_tile(int8_t x, int8_t y, uint8_t who)
{
    draw_tile(x, y, who);
    if (order_n < sizeof order)
        order[order_n++] = (uint8_t)(x * L5_N + y);
}

/* The cursor's picture taken away: what was under it comes back. */
static void cursor_down(void)
{
    static uint8_t i, cell, x, y, cx, cy;

    if (!cursor_up)
        return;
    cursor_up = 0;
    cx = (uint8_t)((cursor_px - 7) >> 2);
    cy = (uint8_t)((cursor_py - 2) >> 2);
    put_in_cell(link5_board, 0, 0, cursor_px, cursor_py);
    for (i = 0; i < order_n; i++) {
        cell = order[i];
        x = cell / L5_N;
        y = cell % L5_N;
        if ((uint8_t)(x - cx + 1) > 2 || (uint8_t)(y - cy + 1) > 2)
            continue;
        put_in_cell(l5_board[cell] == 1 ? link5_black : link5_white, CELL_X(x), CELL_Y(y), cursor_px, cursor_py);
    }
}

static void cursor_show(void)
{
    cursor_px = CELL_X(cursor_x);
    cursor_py = CELL_Y(cursor_y);
    cursor_up = 1;
    put(link5_cursor, cursor_px, cursor_py);
}

static void black_face(uint8_t frame)
{
    black_face_up = 1;
    put(&link5_black_faces[frame], 0x49, 0);
}

static void white_face(uint8_t frame)
{
    if (white_face_up)
        put(&link5_white_faces[frame], 0x49, 0x23);
}

/* Both faces at rest (0x2ce2d8): the white one is not there in the demo
   of the keys, whose keypad has its place. */
static void faces(void)
{
    black_face(0);
    if (show != SHOW_DEMO_KEYS)
        white_face_up = 1;
    white_face(0);
}

/* The board and every tile on it, a column after another, with the cells
   near each marked for the computer (0x2ce362). */
static void draw_tiles(void)
{
    static int8_t x, y;
    static uint8_t c;

    order_n = 0;
    for (x = 0; x < L5_N; x++)
        for (y = 0; y < L5_N; y++) {
            c = L5_AT(x, y);
            if (c == 1 || c == 2) {
                add_tile(x, y, c);
                l5_mark(x, y);
            }
        }
}

static void redraw(void)
{
    cursor_up = 0;
    put(link5_board, 0, 0);
    draw_tiles();
    black_face(0);
    white_face_up = 1;
    white_face(0);
}

/* The board as a new game or a demo first shows it (0x2ce770). */
static void first_draw(void)
{
    put(link5_board, 0, 0);
    faces();
    if (challenge)
        draw_tiles();
}

/* The pictures put away (0x2cd318). */
static void cleanup(void)
{
    title = 0;
    black_face_up = white_face_up = 0;
    clear_screen();
}

/* The line of five through a tile just put down (0x2cd84c): its cells,
   and seven blinks of them to come. */
static const int8_t line_dx[4] = { -1, 0, -1, 1 };
static const int8_t line_dy[4] = { 0, -1, -1, -1 };

static void line_add(int8_t x, int8_t y)
{
    l5_line[l5_line_n * 2] = (uint8_t)x;
    l5_line[l5_line_n * 2 + 1] = (uint8_t)y;
    l5_line_n++;
}

static void find_five(int8_t x, int8_t y, uint8_t who)
{
    static uint8_t d, side;
    static int8_t px, py, dx, dy;

    for (d = 0; d < 4; d++) {
        l5_line_n = 0;
        line_add(x, y);
        for (side = 0; side < 2; side++) {
            dx = side ? (int8_t)-line_dx[d] : line_dx[d];
            dy = side ? (int8_t)-line_dy[d] : line_dy[d];
            for (px = (int8_t)(x + dx), py = (int8_t)(y + dy);
                 (uint8_t)px < L5_N && (uint8_t)py < L5_N && L5_AT(px, py) == who;
                 px = (int8_t)(px + dx), py = (int8_t)(py + dy))
                line_add(px, py);
        }
        if (l5_line_n >= 5) {
            line_as = who == 1 ? 2 : 1;
            line_blinks = 7;
            return;
        }
    }
}

/* The two lines a move against the rules made, threes (0x3ea) or fours
   (0x3eb): each may have one gap in it (0x2cdaec). Blinks only when both
   are found. */
static void find_forbidden(int8_t x, int8_t y, uint8_t who, uint16_t code)
{
    static uint8_t d, side, gap, gaps, allow, cnt, keep, found, c;
    static int8_t px, py, dx, dy, need;

    need = code == L5_THREES ? 3 : code == L5_FOURS ? 4 : 0;
    l5_line_n = 0;
    line_add(x, y);
    keep = 1;
    found = 0;
    for (d = 0; d < 4; d++) {
        allow = 1;
        cnt = 1;
        gaps = 0;
        for (side = 0; side < 2; side++) {
            dx = side ? (int8_t)-line_dx[d] : line_dx[d];
            dy = side ? (int8_t)-line_dy[d] : line_dy[d];
            gap = 0;
            for (px = (int8_t)(x + dx), py = (int8_t)(y + dy); (uint8_t)px < L5_N && (uint8_t)py < L5_N;
                 px = (int8_t)(px + dx), py = (int8_t)(py + dy)) {
                c = L5_AT(px, py);
                if (c != who && !FREE(c))
                    break;
                if (c != who) {
                    gap++;
                    continue;
                }
                if (!side) {
                    if (gap < 2) {
                        if (gap == 1)
                            allow = 0;
                        line_add(px, py);
                    }
                } else if (gap <= allow) {
                    line_add(px, py);
                }
                cnt++;
            }
            gaps = (uint8_t)(gaps + gap);
        }
        if ((int8_t)l5_line_n != (int8_t)(need + found * (need - 1)) || (uint8_t)(gaps + cnt) < 5) {
            l5_line_n = keep;
            if (d == 3)
                return;
            continue;
        }
        if (d == 3) {
            if (found != 1)
                return;
            break;
        }
        keep = l5_line_n;
        if (++found == 2)
            break;
    }
    line_as = who == 1 ? 2 : 1;
    line_blinks = 7;
}

static void lose_by_rule(void)
{
    over = 1;
    result = RESULT_LOST;
    result_delay = 4;
    put(link5_marker, 0x49, 0x1d);
    L5_AT(cursor_x, cursor_y) = 1;
}

/* The player's tile at the cursor (0x2ce0e4). */
static void place(void)
{
    static uint16_t r;

    if (over || !FREE(L5_AT(cursor_x, cursor_y)))
        return;
    cursor_down();
    add_tile(cursor_x, cursor_y, turn);
    r = l5_eval(cursor_x, cursor_y, turn);
    if (r == L5_OVERLINE) {
        lose_by_rule();
        find_five(cursor_x, cursor_y, 1);
    } else if (r == L5_FOURS || r == L5_THREES) {
        lose_by_rule();
        find_forbidden(cursor_x, cursor_y, 1, r);
    } else if (r == L5_FIVE) {
        over = 1;
        result = RESULT_WON;
        result_delay = 4;
        L5_AT(cursor_x, cursor_y) = 1;
        link5_sound = LINK5_SOUND_FIVE;
        find_five(cursor_x, cursor_y, 1);
    } else {
        turn = 2;
        L5_AT(cursor_x, cursor_y) = 1;
        l5_mark(cursor_x, cursor_y);
        link5_sound = LINK5_SOUND_TILE;
        if (black_face_up)
            black_face(0);
        white_face(1);
    }
}

/* The phone's tile (0x3a2b8c). */
static void computer(void)
{
    static uint16_t r;

    r = l5_choose(2);
    if (l5_move_x < 0 || l5_move_y < 0) {
        /* No cell is left. The phone goes on to write outside its board. */
        turn = 1;
        return;
    }
    add_tile(l5_move_x, l5_move_y, 2);
    L5_AT(l5_move_x, l5_move_y) = 2;
    if (r == L5_FIVE) {
        over = 1;
        result = RESULT_LOST;
        result_delay = 4;
        find_five(l5_move_x, l5_move_y, 2);
        link5_sound = LINK5_SOUND_FIVE;
    } else {
        turn = 1;
        l5_mark(l5_move_x, l5_move_y);
        link5_sound = LINK5_SOUND_TILE;
        cursor_x = l5_move_x;
        cursor_y = l5_move_y;
    }
}

/* The cursor moved to the next free cell that way, round the board's
   edges (0x2ce840). */
static void move(uint8_t way)
{
    static int8_t x, y, t;

    cursor_hold = 3;
    x = cursor_x;
    y = cursor_y;
    for (;;) {
        switch (way) {
        case MOVE_LEFT:
            if (--x < 0)
                x = 14;
            break;
        case MOVE_RIGHT:
            if (++x > 14)
                x = 0;
            break;
        case MOVE_UP:
            if (--y < 0)
                y = 14;
            break;
        case MOVE_DOWN:
            if (++y > 14)
                y = 0;
            break;
        case MOVE_UP_LEFT:
            x--, y--;
            if (x < 0 || y < 0) {
                t = (int8_t)(13 - y);
                y = (int8_t)(13 - x);
                x = t;
            }
            break;
        case MOVE_DOWN_RIGHT:
            x++, y++;
            if (x > 14 || y > 14) {
                t = (int8_t)(15 - y);
                y = (int8_t)(15 - x);
                x = t;
            }
            break;
        case MOVE_DOWN_LEFT:
            x--, y++;
            if (x < 0 || y > 14) {
                t = (int8_t)(y - 1);
                y = (int8_t)(x + 1);
                x = t;
            }
            break;
        case MOVE_UP_RIGHT:
            x++, y--;
            if (x > 14 || y < 0) {
                t = (int8_t)(y + 1);
                y = (int8_t)(x - 1);
                x = t;
            }
            break;
        default:
            return;
        }
        if (x == cursor_x && y == cursor_y)
            return;
        if (FREE(L5_AT(x, y)))
            break;
    }
    cursor_down();
    cursor_x = x;
    cursor_y = y;
    cursor_show();
}

/* A tick of the board (0x2ce49c); returns whether the game closes. */
static uint8_t board_tick(void)
{
    static uint8_t i;

    if (++blink == 4)
        blink = 1;
    if (!over) {
        if (turn == 1) {
            if (!black_face_up) {
                faces();
            } else {
                black_face(blink);
                white_face(0);
            }
        }
        if (cursor_hold)
            cursor_hold--;
        if (turn != 1 || cursor_hold)
            return 0;
        if (cursor_up)
            cursor_down();
        else
            cursor_show();
        return 0;
    }
    if (result_delay > 0)
        result_delay--;
    if (result_delay == 0 && result_frames >= 0) {
        if (result_frames == 0x0c) {
            black_face_up = white_face_up = 0;
            clear_screen();
        }
        if (result >= 1 && result <= 3) {
            if (!result_up) {
                result_up = 1;
                result_frame = 0;
            } else {
                result_frame ^= 1;
            }
            put(&link5_results[(result - 1) * 2 + result_frame], 0x17, 0x11);
            link5_sound = result == 1 ? LINK5_SOUND_FIVE : result == 2 ? LINK5_SOUND_WON : LINK5_SOUND_TILE;
        }
        result_frames--;
    }
    if (result_frames >= 0)
        return 0;
    if (line_blinks < 0) {
        if (show == SHOW_GAME)
            link5_saved = 0;
        cleanup();
        return 1;
    }
    if (line_blinks != 7) {
        line_blinks--;
        for (i = 0; i < l5_line_n; i++)
            draw_tile((int8_t)l5_line[i * 2], (int8_t)l5_line[i * 2 + 1], line_as);
        line_as = line_as == 1 ? 2 : 1;
        return 0;
    }
    /* The picture goes and the board comes back for the blinks. */
    memset(sprite_screen, 0, sizeof sprite_screen);
    redraw();
    line_blinks = 6;
    return 0;
}

/* The demos' scripts (0x32a134), a step every fourth tick: a tile at the
   cursor, a white tile at a cell, the cursor moved; in the demo of the
   keys, the key that moves it shown on a keypad. */
#define D_PLACE 0x10
#define D_WHITE(x, y) (uint8_t)(0x80 | (x) << 3 | ((y) - 5)) /* x 5..9, y 5..12 */
#define D_END 0

static const uint8_t demo_win[] = {
    D_PLACE, D_WHITE(8, 7), MOVE_UP, D_PLACE, D_WHITE(7, 6), MOVE_UP, MOVE_RIGHT, MOVE_RIGHT, D_PLACE,
    D_WHITE(9, 8), MOVE_LEFT, MOVE_LEFT, MOVE_LEFT, D_PLACE, D_WHITE(5, 9), MOVE_DOWN_LEFT, MOVE_UP_RIGHT,
    D_PLACE, D_END
};
static const uint8_t demo_rules[] = {
    D_PLACE, D_WHITE(8, 6), MOVE_DOWN, D_PLACE, D_WHITE(7, 6), MOVE_DOWN, D_PLACE, D_WHITE(6, 9), MOVE_RIGHT,
    MOVE_RIGHT, D_PLACE, D_WHITE(7, 10), MOVE_LEFT, MOVE_UP, MOVE_UP, D_PLACE, D_END
};
/* The key shown, and the move it makes. */
static const uint8_t demo_keys[][2] = {
    { 4, MOVE_LEFT }, { 6, MOVE_RIGHT }, { 2, MOVE_UP }, { 8, MOVE_DOWN },
    { 1, MOVE_UP_LEFT }, { 9, MOVE_DOWN_RIGHT }, { 7, MOVE_DOWN_LEFT }, { 3, MOVE_UP_RIGHT }
};

static void demo_key(uint8_t key)
{
    put(link5_keypad, 0x4b, 0x2a);
    put(link5_key, (uint8_t)(0x4d + 6 * ((key - 1) % 3)), (uint8_t)(0x2c + 5 * ((key - 1) / 3)));
}

static uint8_t demo_tick(void)
{
    static uint8_t op, closed;
    static const uint8_t *script;

    closed = board_tick();
    if (closed)
        return 1;
    if (show == SHOW_DEMO_KEYS) {
        /* A keypad more every tick, over the last key shown. */
        put(link5_keypad, 0x4b, 0x2a);
        if (!demo_wait) {
            if (demo_step <= 16) {
                demo_key(demo_keys[(demo_step - 1) >> 1][0]);
                move(demo_keys[(demo_step - 1) >> 1][1]);
                demo_step++;
            } else if (demo_step == 17) {
                demo_key(5);
                place();
                demo_step++;
            } else if (demo_step == 18) {
                demo_step++;
            }
        }
        if (demo_wait)
            demo_wait--;
        else
            demo_wait = 3;
        if (demo_step == 0x13) {
            cleanup();
            return 1;
        }
        return 0;
    }
    if (!demo_wait) {
        script = show == SHOW_DEMO_WIN ? demo_win : demo_rules;
        op = demo_step <= (show == SHOW_DEMO_WIN ? sizeof demo_win : sizeof demo_rules) ? script[demo_step - 1] : D_END;
        if (op == D_PLACE) {
            place();
            if (show == SHOW_DEMO_RULES && demo_step == 1)
                faces();
        } else if (op & 0x80) {
            cursor_x = (int8_t)((op >> 3) & 0x0f);
            cursor_y = (int8_t)((op & 7) + 5);
            add_tile(cursor_x, cursor_y, turn);
            turn = 1;
            L5_AT(cursor_x, cursor_y) = 2;
            faces();
        } else if (op != D_END) {
            move(op);
        }
        if (op != D_END)
            demo_step++;
        demo_wait = 3;
    } else {
        demo_wait--;
    }
    return 0;
}

/* The title (0x3ddeb2, 0x3ddd3e): ten faces, five of them animated, that
   cross, then the game's name. A face moved off the screen is not drawn. */
static void title_draw(void)
{
    static uint8_t i;

    memset(sprite_screen, 0, sizeof sprite_screen);
    for (i = 0; i < 10; i++)
        if (title_y[i] <= LCD_HEIGHT - 16)
            put(i < 5 ? &link5_title_faces[title_frame] : link5_title_face, (uint8_t)link5_title_at[i][0], title_y[i]);
    changed = 1;
}

static void title_start(void)
{
    static uint8_t i;

    title_step = 0;
    title_frame = 0;
    link5_period = 300;
    for (i = 0; i < 10; i++)
        title_y[i] = (uint8_t)link5_title_at[i][1];
    title = 1;
    title_draw();
}

static void title_move(uint8_t first, uint8_t last, int8_t dy, int8_t other)
{
    static uint8_t i;

    for (i = first; i <= last; i++)
        title_y[i] = (uint8_t)(title_y[i] + ((i == 5 || i == 8) ? other : dy));
}

static uint8_t title_tick(void)
{
    if (title_step < 4) {
        if (title_step < 2)
            title_move(5, 9, 4, -4);
        else
            title_move(5, 9, 5, -6);
        if (title_step == 1 || title_step == 2)
            title_frame = title_frame == 2 ? 0 : (uint8_t)(title_frame + 1);
        title_draw();
    } else if (title_step == 4) {
        title_move(0, 4, 0x46, 0x46);
        title_draw();
    } else if (title_step == 5) {
        title_move(5, 9, -2, -2);
        title_draw();
    } else if (title_step == 6) {
        memset(sprite_screen, 0, sizeof sprite_screen);
        put(link5_title_name, 4, 0x18);
        link5_period = 2000;
    } else if (title_step == 7) {
        cleanup();
        return 1;
    }
    title_step++;
    return 0;
}

/* A packed board unpacked onto the empty one (0x2ce26e), and packed
   (0x2cd35a). */
static void unpack(const uint8_t *from)
{
    static uint8_t x, y, c;

    memset(l5_board, 0, L5_N * L5_N);
    for (x = 0; x < L5_N; x++)
        for (y = 0; y < L5_N; y++) {
            c = (uint8_t)(from[x * 4 + (y >> 2)] >> (6 - (y & 3) * 2)) & 3;
            if (c == 1 || c == 2)
                L5_AT(x, y) = c;
        }
}

static void pack(uint8_t *to)
{
    static uint8_t x, y, c;

    memset(to, 0, 60);
    for (x = 0; x < L5_N; x++)
        for (y = 0; y < L5_N; y++) {
            c = L5_AT(x, y);
            if (c == 1 || c == 2)
                to[x * 4 + (y >> 2)] |= (uint8_t)(c << (6 - (y & 3) * 2));
        }
}

/* What New game, Continue and a demo all set (0x2cd694). */
static void start(uint8_t what)
{
    turn = 1;
    over = 0;
    result = RESULT_NONE;
    result_delay = 0;
    result_up = 0;
    cursor_hold = 0;
    blink = 0;
    result_frames = 0x0c;
    show = what;
}

static void new_game(void)
{
    clear_screen();
    link5_period = 300;
    challenge = link5_challenge;
    memset(l5_board, 0, L5_N * L5_N);
    cursor_x = cursor_y = 7;
    if (challenge == 1) {
        unpack(link5_challenge_1);
        l5_level = 3;
        l5_rule = 1;
        cursor_x = 6;
    } else {
        challenge = 0;
        l5_rule = link5_rule;
        l5_level = link5_level;
    }
    start(SHOW_GAME);
    first_draw();
}

static void demo(uint8_t which)
{
    clear_screen();
    link5_period = 200;
    challenge = 0;
    l5_rule = 1;
    l5_level = 2;
    memset(l5_board, 0, L5_N * L5_N);
    cursor_x = cursor_y = 7;
    start(which == 1 ? SHOW_DEMO_WIN : which == 2 ? SHOW_DEMO_KEYS : SHOW_DEMO_RULES);
    demo_step = 1;
    demo_wait = 3;
    first_draw();
}

/* Continue (0x2ce72c, 0x2cd694). */
static void resume(void)
{
    challenge = saved.challenge;
    l5_rule = saved.rule;
    l5_level = saved.level;
    cursor_x = saved.x;
    cursor_y = saved.y;
    unpack(saved.board);
    start(SHOW_GAME);
    turn = saved.turn;
    redraw();
}

/* Menu (0x32adc4). */
static void pause(void)
{
    if (title) {
        title = 0;
        return;
    }
    if (over) {
        link5_saved = 0;
    } else if (show == SHOW_GAME) {
        saved.turn = turn;
        saved.challenge = challenge;
        saved.rule = l5_rule;
        saved.level = l5_level;
        saved.x = cursor_x;
        saved.y = cursor_y;
        pack(saved.board);
        link5_saved = 1;
    }
    cleanup();
}

static const uint8_t key_moves[10] = {
    0, MOVE_UP_LEFT, MOVE_UP, MOVE_UP_RIGHT, MOVE_LEFT, 0, MOVE_RIGHT, MOVE_DOWN_LEFT, MOVE_DOWN, MOVE_DOWN_RIGHT
};

uint8_t link5_event(uint8_t event, uint8_t a) LINK5_FAR
{
    switch (event) {
    case LINK5_EVENT_PAUSE:
        pause();
        return LINK5_DONE_CLOSE;
    case LINK5_EVENT_DEMO:
        demo(a);
        return 0;
    case LINK5_EVENT_NEW_GAME:
        new_game();
        return 0;
    case LINK5_EVENT_CONTINUE:
        resume();
        return 0;
    case LINK5_EVENT_TITLE:
        title_start();
        return 0;
    default:
        break;
    }
    /* The phone's move comes with the next event after the player's,
       whichever it is (0x32a72c). */
    if (turn == 2 && !over && show == SHOW_GAME) {
        computer();
        if (!over) {
            faces();
            white_face(1);
        }
    }
    if (event == LINK5_EVENT_TICK) {
        if (title)
            return title_tick() ? LINK5_DONE_CLOSE : 0;
        if (show == SHOW_GAME)
            return board_tick() ? LINK5_DONE_CLOSE : 0;
        return demo_tick() ? LINK5_DONE_CLOSE : 0;
    }
    if (event != LINK5_EVENT_KEY)
        return 0;
    if (show == SHOW_GAME) {
        if (over)
            return 0;
        if (a == LINK5_KEY_UP)
            a = 2;
        else if (a == LINK5_KEY_DOWN)
            a = 8;
        if (a == 5)
            place();
        else if (a >= 1 && a <= 9)
            move(key_moves[a]);
        return 0;
    }
    if (title)
        return LINK5_DONE_CLOSE;
    return 0;
}

uint8_t link5_render(void) LINK5_FAR
{
    uint8_t was = changed;

    changed = 0;
    return was;
}
