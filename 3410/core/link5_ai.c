/* Link5 (Nokia 3410): the computer player, after the phone's routines
 * 0x27a4ce (a cell's worth for one side), 0x279666 (one line of it),
 * 0x2cd47a (the cells near a stone) and 0x3a2810 (the choice). */
#include <string.h>
#include "link5_ai.h"

#include "slow_ram.h"

#ifdef LINK5_AI_AT
__at(LINK5_AI_AT) uint8_t l5_mem[L5_MEM_SIZE];
#else
uint8_t l5_mem[L5_MEM_SIZE] SLOW_RAM;
#endif
uint8_t l5_level, l5_rule;
int8_t l5_move_x, l5_move_y;

#ifndef DEPTH
#define DEPTH 8
#endif
static const int8_t dir_x[4] = { 1, 0, -1, 1 };
static const int8_t dir_y[4] = { 0, 1, 1, 1 };

/* cnt, gap, open ends (straight side, gap side), stones beyond them */
struct rec { int8_t cnt, gap, o1, o2, e1, e2; };
/* The tiles alone, in a frame 8 cells wide all round, which is as far as
   a line is followed past a cell: 0 a free cell, 1 and 2 the tiles, 4
   outside the board. The lines are read here, with no edge to look out
   for; sync() makes it from the board. */
#define SW (L5_N + 16)
#define TILE(x, y) work.tiles[((x) + 8) * SW + (y) + 8]

/* What the search works in: a line's records and scores and the board
   put by for each tile tried, and the cells it picks among. On the Game
   Boy it is in cartridge RAM after the board, with SDCC's __at. */
struct work {
    struct rec recs[DEPTH][8];
    uint16_t scores[DEPTH][4];
    uint8_t saved[DEPTH][L5_N * L5_N];
    uint8_t list_a[32][2], list_b[32][2], list_c[32][2];
    uint8_t tiles[SW * SW];
};
#ifdef LINK5_AI_AT
static __at(LINK5_AI_AT + L5_MEM_SIZE) struct work work;
#ifdef LINK5_AI_END
typedef char l5_work_fits[LINK5_AI_AT + L5_MEM_SIZE + sizeof(struct work) <= LINK5_AI_END ? 1 : -1];
#endif
#else
static struct work work SLOW_RAM;
#endif
#define recs work.recs
#define scores work.scores
#define saved work.saved
#define list_a work.list_a
#define list_b work.list_b
#define list_c work.list_c
static const int8_t dir_step[4] = { SW, 1, 1 - SW, SW + 1 };
static uint8_t depth;

static void sync(void)
{
    static uint8_t x, y, c;
    static uint8_t *to;
    static const uint8_t *from;

    memset(work.tiles, 4, sizeof work.tiles);
    from = l5_board;
    for (x = 0; x < L5_N; x++) {
        to = &TILE(x, 0);
        for (y = L5_N; y; y--) {
            c = *from++;
            *to++ = c == 1 || c == 2 ? c : 0;
        }
    }
}
#ifdef L5_TEST
uint8_t l5_max_depth, l5_oob;
#endif

#define INSIDE(x, y) ((uint8_t)(x) < L5_N && (uint8_t)(y) < L5_N)
#define EMPTY(c) ((c) != 1 && (c) != 2)

/* A cell that may lie outside the board, as the phone reads it. */
static uint8_t raw(int8_t x, int8_t y)
{
    if (x < 0 || y < 0) {
#ifdef L5_TEST
        l5_oob = 1;
#endif
        return 0;
    }
    return L5_AT(x, y);
}

/* A line's record from a cell, `at` in the tiles, along `step`. In
   statics, which the Game Boy's compiler handles far better than the
   stack; it calls nothing. */
static void line(struct rec *r, const uint8_t *at, uint8_t who, int8_t step)
{
    static int8_t i, lim, gaps, extra, cnt, gap, o1, o2, e1, e2;
    static uint8_t c;
    static const uint8_t *p;

    cnt = 1; gap = 1; o1 = o2 = e1 = e2 = 0;
    p = at + step;
    for (i = 1; i <= 4 && *p == who; i++) {
        cnt++; p += step;
    }
    if (!*p) {
        o1++;
        p += step;
        c = *p;
        if (c == who) e1 = 1;
        if (!c) {
            o1++;
            if (*(p + step) == who) e1 = 2;
        }
    }
    lim = 5 - cnt; gaps = 0; extra = 0;
    p = at - step;
    for (i = 1; i <= lim; i++) {
        c = *p;
        if (c == 4 || gaps > 1) break;
        if (c == who) extra++;
        else if (!c) {
            gaps++;
            if (i + 1 <= lim && *(p - step) == who && gaps < 2)
                gap = 2;
        } else break;
        p -= step;
    }
    cnt += extra;
    p = at;
    for (i = extra + gap; i; i--)
        p -= step;
    if (!*p) {
        o2++;
        p -= step;
        c = *p;
        if (c == who) e2 = 1;
        if (!c) {
            o2++;
            if (*(p - step) == who) e2 = 2;
        }
    }
    r->cnt = cnt; r->gap = gap; r->o1 = o1; r->o2 = o2; r->e1 = e1; r->e2 = e2;
}

/* Whether five cells through one are still free for who. */
static uint8_t room(const uint8_t *at, uint8_t who, int8_t step)
{
    static int8_t n;
    static uint8_t c, side;
    static const uint8_t *p;

    n = 1;
    for (side = 0; side < 2; side++) {
        step = -step;
        p = at + step;
        while (n < 5) {
            c = *p;
            if (c && c != who) break;
            n++; p += step;
        }
    }
    return n >= 5;
}

static uint16_t eval(int8_t x, int8_t y, uint8_t who);

/* A split three of black's under the rule: 1 if filling it makes two fours. */
static uint8_t three_makes_fours(int8_t x, int8_t y, uint8_t d)
{
    /* the side tried first, per direction */
    static const int8_t fx[4] = { -1, 0, 1, -1 }, fy[4] = { 0, -1, -1, -1 };
    int8_t sx = fx[d], sy = fy[d], px, py, tx, ty;
    uint8_t ok, r;

    px = x + sx; py = y + sy;
    while (INSIDE(px, py) && L5_AT(px, py) == 1) { px += sx; py += sy; }
    if (!EMPTY(raw(px, py))) return 0;
    switch (d) {
    case 0: ok = px >= 1; break;
    case 1: ok = py >= 1; break;
    case 2: ok = py >= 1; break;
    default: ok = px > 0 && py > 0; break;
    }
    if (ok && raw(px + sx, py + sy) == 1) { tx = px; ty = py; }
    else {
        px = x - sx; py = y - sy;
        while (INSIDE(px, py) && L5_AT(px, py) == 1) { px -= sx; py -= sy; }
        if (!EMPTY(raw(px, py))) return 0;
        switch (d) {
        case 0: ok = px < 14; break;
        case 1: ok = py < 14; break;
        case 2: ok = py < 14 && px > 0; break;
        default: ok = px < 14 && py < 14; break;
        }
        if (!ok || raw(px - sx, py - sy) != 1) return 0;
        tx = px; ty = py;
    }
    /* Deeper than the phone was ever seen to go (4). */
    if (depth >= DEPTH - 1) return 0;
    memcpy(saved[depth], l5_board, sizeof saved[0]);
    L5_AT(x, y) = 1;
    TILE(x, y) = 1;
    l5_mark(x, y);
    depth++;
    r = eval(tx, ty, 1) == L5_FOURS;
    depth--;
    memcpy(l5_board, saved[depth], sizeof saved[0]);
    TILE(x, y) = 0;
    return r;
}

static uint16_t score(const struct rec *r, int8_t x, int8_t y, uint8_t who, uint8_t d, const uint8_t *at)
{
    uint8_t strict = who == 1 && l5_rule == 1;
    uint8_t both = r->o1 > 0 && r->o2 > 0;

    switch (r->cnt) {
    case 1:
        return room(at, who, dir_step[d]) ? 4 : 1;
    case 2:
        if (!room(at, who, dir_step[d])) return 1;
        if (r->gap != 1) return both ? 7 : 5;
        return both ? 8 : 6;
    case 3:
        if (r->gap == 1) {
            if (r->o1 + r->o2 > 2) {
                if (strict && (r->e1 == 2 || r->e2 == 2)) return 10;
                return 0x29;
            }
            if (r->o1 > 1 || r->o2 > 1) {
                if (strict && (r->e1 == 2 || r->e2 == 2)) return 1;
                return 10;
            }
            if (!both) return 1;
            if (strict && (r->e1 == 1 || r->e2 == 1)) return 1;
            return 10;
        }
        if (!both) {
            if (r->o1 + r->o2 <= 0) return 1;
            if (strict && (r->e1 == 1 || r->e2 == 1)) return 1;
            return 9;
        }
        if (!strict) return 0x28;
        if (r->e1 == 1 || r->e2 == 1) return 9;
        return three_makes_fours(x, y, d) ? 1 : 0x28;
    case 4:
        if (r->gap != 1) return both ? 0x48 : 0x46;
        if (r->o1 < 1 && r->o2 < 1) return 1;
        if (both) {
            if (strict && (r->e1 == 1 || r->e2 == 1)) return 0x47;
            return 0xcb;
        }
        if (!strict || (r->e1 != 1 && r->e2 != 1)) return 0x47;
        return 1;
    case 5:
        return L5_FIVE;
    }
    return 0;
}

static uint8_t count(uint16_t v)
{
    const uint16_t *s = scores[depth];
    return (s[0] == v) + (s[1] == v) + (s[2] == v) + (s[3] == v);
}

static uint16_t eval(int8_t x, int8_t y, uint8_t who)
{
    const uint8_t *at = &TILE(x, y);
    struct rec *r = recs[depth], *a, *b;
    uint16_t *s = scores[depth];
    uint8_t d, over = 0, strict = who == 1 && l5_rule == 1, n4, n3;
    int8_t px, py, n;

#ifdef L5_TEST
    if (depth > l5_max_depth) l5_max_depth = depth;
#endif
    for (d = 0; d < 4; d++) {
        a = &r[d * 2]; b = a + 1;
        line(a, at, who, dir_step[d]);
        line(b, at, who, -dir_step[d]);
        s[d] = score(a->cnt > b->cnt ? a : b, x, y, who, d, at);
        if (s[d] == L5_FIVE) {
            if (!strict) return L5_FIVE;
            n = 1;
            px = x + dir_x[d]; py = y + dir_y[d];
            while (INSIDE(px, py) && L5_AT(px, py) == 1) { n++; px += dir_x[d]; py += dir_y[d]; }
            px = x - dir_x[d]; py = y - dir_y[d];
            while (INSIDE(px, py) && L5_AT(px, py) == 1) { n++; px -= dir_x[d]; py -= dir_y[d]; }
            if (n < 6) return L5_FIVE;
            over = 1;
            if (d == 3) return L5_OVERLINE;
        }
    }
    if (over) return L5_OVERLINE;
    for (d = 0; d < 4; d++) {
        a = &r[d * 2]; b = a + 1;
        if (a->cnt == 4 && a->gap == 2 && b->cnt == 4 && b->gap == 2)
            return strict ? L5_FOURS : 0xca;
    }
    n4 = count(0xcb);
    if (strict ? (n4 == 1 && !count(0x48) && !count(0x47) && !count(0x46)) : n4 != 0) {
        if (!count(0x29) && !count(0x28)) return 0xcb;
        return 0x194;
    }
    n4 += count(0x47) + count(0x48) + count(0x46);
    if (n4 >= 2) return strict ? L5_FOURS : 0xca;
    n3 = count(0x29) + count(0x28);
    if (n4 == 1 && n3 == 1) return 0xc9;
    if (n3 < 2) return s[0] + s[1] + s[2] + s[3];
    return strict ? L5_THREES : 200;
}

uint16_t l5_eval(int8_t x, int8_t y, uint8_t who)
{
    sync();
    return eval(x, y, who);
}

void l5_mark(int8_t x, int8_t y)
{
    int8_t x0 = x < 2 ? 0 : x - 2, x1 = x < 13 ? x + 2 : 14;
    int8_t y0 = y < 2 ? 0 : y - 2, y1 = y < 13 ? y + 2 : 14;
    int8_t i, j, dx, dy;
    uint8_t m, *p;

    for (i = x0; i <= x1; i++)
        for (j = y0; j <= y1; j++) {
            dx = i < x ? x - i : i - x; dy = j < y ? y - j : j - y;
            if (dy > dx) dx = dy;
            m = dx ? dx + 2 : 0;
            p = &L5_AT(i, j);
            if (*p != 1 && *p != 2 && (*p == 0 || m < *p)) *p = m;
        }
}

static uint8_t rnd(int8_t n)   /* 0..n-1 */
{
    if (n < 1) n = 1;
    return l5_rand() % (uint8_t)n;
}


/* The best of a list for who, at level 3. */
static void pick_best(uint8_t (*list)[2], int8_t n, uint8_t who)
{
    int16_t best = 4, v;
    int8_t i, k = 0;

    if (n < 2) {
        l5_move_x = list[0][0]; l5_move_y = list[0][1];
        eval(l5_move_x, l5_move_y, who);
        return;
    }
    memset(list_c, 0, sizeof list_c);
    for (i = 0; i < n; i++) {
        v = (int16_t)eval(list[i][0], list[i][1], who);
        if (v == best) {
            list_c[k][0] = list[i][0]; list_c[k][1] = list[i][1];
            if (k < 31) k++;
        } else if (best < v) {
            memset(list_c, 0, sizeof list_c);
            best = v;
            list_c[0][0] = list[i][0]; list_c[0][1] = list[i][1];
            k = 1;
        }
    }
    i = rnd(k);
    l5_move_x = list_c[i][0]; l5_move_y = list_c[i][1];
}

static void pick(uint8_t (*list)[2], int8_t n, uint8_t who, uint8_t weigh)
{
    uint8_t i;

    l5_move_x = l5_move_y = 0;
    if (l5_level == 1 || l5_level == 2) {
        i = rnd(n);
        l5_move_x = list[i][0]; l5_move_y = list[i][1];
        if (weigh) eval(l5_move_x, l5_move_y, who);
    } else if (l5_level == 3)
        pick_best(list, n, who);
}

uint16_t l5_choose(uint8_t who)
{
    uint16_t best = 4, best_b = 4, v;
    uint8_t opp = who == 1 ? 2 : 1, c, pass, side;
    int8_t x, y, n = 0, m = 0;

    memset(list_a, 0, sizeof list_a);
    memset(list_b, 0, sizeof list_b);
    sync();
    for (pass = 0; pass < 2; pass++) {
        uint8_t (*list)[2] = pass ? list_b : list_a;
        uint16_t *bp = pass ? &best_b : &best;
        int8_t *np = pass ? &m : &n;
        for (x = 0; x < L5_N; x++)
            for (y = 0; y < L5_N; y++) {
                c = L5_AT(x, y);
                if (c != 3 && c != 4) continue;
                v = eval(x, y, pass ? opp : who);
                if (v == L5_FIVE) {
                    l5_move_x = x; l5_move_y = y;
                    return pass ? eval(x, y, who) : L5_FIVE;
                }
                c = L5_AT(x, y);
                if (c != 3 && !(c == 4 && v > 0x10)) continue;
                if (v == *bp) {
                    list[*np][0] = x; list[*np][1] = y;
                    if (*np < 31) (*np)++;
                } else if (*bp < v && v != L5_THREES && v != L5_FOURS && v != L5_OVERLINE) {
                    memset(list, 0, sizeof list_a);
                    *bp = v;
                    list[0][0] = x; list[0][1] = y;
                    *np = 1;
                }
            }
    }
    if (best == best_b && best == 4) {
        l5_move_x = l5_move_y = -1;
        return 1;
    }
#define FOUR(v) ((v) == 0xcb || (v) == 0x194 || (v) == 0x195)
#define TWO(v) ((v) == 0xca || (v) == 0xc9)
    if (FOUR(best)) side = 0;
    else if (FOUR(best_b)) side = !(l5_level == 1 && rnd(6) == 3);
    else if (TWO(best)) side = 0;
    else if (TWO(best_b)) side = !(l5_level == 1 && rnd(2) == 1);
    else if (best == 200) side = 0;
    else if (best_b == 200) side = !(l5_level == 1 && rnd(2) == 1);
    else if (l5_level == 2) side = best == 4;
    else if (l5_level == 3) side = best_b <= best ? best == 4 : 1;
    else side = !(best != 4 && rnd(2) != 0);
    if (side) pick(list_b, m, who, 1);
    else pick(list_a, n, who, 0);
    return best;
}
