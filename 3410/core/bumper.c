/* Bumper (Nokia 3410): the table, the ball and the rules.
 * Follows the phone's routines one for one; see docs/games_bumper_3410.md in
 * the firmware fork for the addresses. Positions are 1/16 pixel with y
 * negative downwards, as on the phone. */
#include "slow_ram.h"
#include "bumper.h"

#include <string.h>

#include "bumper_data.h"

typedef char b_boxes_fit[B_NBOX2 <= B_MAX_BOX && B_NBOX3 <= B_MAX_BOX ? 1 : -1];

/* Where the plunger lane ends, a row of the table: the ball is hidden
   from there up to the top (the loader leaves it at 0x12b3f6). */
#define B_LANE_TOP 62

/* On the Game Boy the routines are in four banks, this file built once
   for each (BUMPER_PART 1 to 4): the searches, the bounces, what settles
   a tick's hits, and the tick itself. What is not marked is small and in
   every part. The state is in cartridge RAM, with SDCC's __at. */
#ifdef BUMPER_PART
#define BUMPER_IN(part) (BUMPER_PART == (part))
#define PART_FN
#else
#define BUMPER_IN(part) 1
#define PART_FN static
#endif

#ifndef BUMPER_STATE_AT
struct b_game b;
static struct b_boxes b_boxes SLOW_RAM;
#endif

static void b_sound(uint16_t id)
{
    if (b.nsound < sizeof b.sound / sizeof b.sound[0]) b.sound[b.nsound++] = id;
}

#define b_vibrator(on) (b.vib = (on))
#define b_rand() bumper_rand()
#define b_held(key) (b.keys[key])

/* 0x2d5724: the points shown where a hole or a teleport took the ball */
static void b_popup(uint16_t points, uint8_t obj)
{
    b.popup_t = 0;
    b.popup_on = 1;
    b.popup_pts = points > 9999 ? 9999 : points;
    b.popup_obj = obj;
    b.popup_w = b_shapes[b.obj[obj].kind].w;
}

#define FX(px) ((int32_t)(px) << 4)
#define FY(py) (-((int32_t)(py) << 4))
#define D64(v) (((v) + (int32_t)((uint32_t)((v) >> 5) >> 26)) >> 6)
#define D128(v) (((v) + (int32_t)((uint32_t)((v) >> 6) >> 25)) >> 7)

struct seg { int16_t x0, y0, x1, y1; };
struct rec {                       /* what one search found */
    int32_t p[10][2], v[10][2];
    uint8_t n, seg[10], obj[10];
    uint8_t use, frame, swept;
};

PART_FN void obj_search(struct rec *rc) BUMPER_FAR;
PART_FN void flipper_search(struct rec *rc) BUMPER_FAR;
PART_FN void meeting(int32_t *p, uint8_t oi, uint8_t i, uint8_t use, uint8_t frame) BUMPER_FAR;
PART_FN void hit_sloped(int32_t *p, int32_t *v, uint8_t oi, const struct seg *sg, uint8_t i, uint8_t use, uint8_t frame) BUMPER_FAR;
PART_FN void flipper_push(int32_t *d, int32_t *p, uint8_t oi, const struct seg *sg, uint8_t sides, uint8_t i, uint8_t frame) BUMPER_FAR;
PART_FN void jitter(uint8_t i, uint8_t oi, int32_t *v, const int32_t *p) BUMPER_FAR;
PART_FN void resolve(int32_t *spd, struct rec *rc) BUMPER_FAR;
PART_FN int32_t isqrt(int32_t n) BUMPER_FAR;

/* ---- maths ---- */

static int32_t sdivq(int32_t a, int32_t d) { return d ? a / d : 0; }

#if BUMPER_IN(3)
/* The phone's square root: Newton's steps from 0x400 until one changes
   nothing, a hundred at most. They settle on the root rounded down, but
   for a number one short of a square, where they go back and forth
   between the root and one more. So the root is found a bit at a time,
   which the Game Boy does far sooner than it divides, and only those
   numbers take the phone's steps. `make check-bumper` tries every number
   (b_sqrt_check). */
static int32_t isqrt_steps(uint32_t n)
{
    uint32_t x = 0x400, prev = 0;
    uint8_t k;
    for (k = 100; k; k--) {
        prev = x;
        x = (n + x * x) / (x << 1);
        if (x == prev) return (int32_t)prev;
    }
    return (int32_t)prev;
}

PART_FN int32_t isqrt(int32_t n) BUMPER_FAR
{
    uint32_t left, bit, root = 0;
    if (n < 1) return 0;
    if ((uint32_t)n >> 26) return 0x2000;
    left = (uint32_t)n;
    if (left < 0x10000ul) {
        uint16_t l = (uint16_t)left, b16 = 0x4000, r = 0;
        while (b16 > l) b16 >>= 2;
        for (; b16; b16 >>= 2) {
            if (l >= r + b16) { l -= r + b16; r = (r >> 1) + b16; }
            else r >>= 1;
        }
        /* l is n less the root's square: one short of the next square */
        if (l == (uint16_t)(r << 1)) return isqrt_steps((uint32_t)n);
        return r;
    }
    for (bit = 0x1000000ul; bit > left; bit >>= 2) ;
    for (; bit; bit >>= 2) {
        if (left >= root + bit) { left -= root + bit; root = (root >> 1) + bit; }
        else root >>= 1;
    }
    if (left == root << 1) return isqrt_steps((uint32_t)n);
    return (int32_t)root;
}

#ifdef BUMPER_CHECK
/* How many of the numbers the phone takes the root of get another root
   here than by its steps. */
uint32_t b_sqrt_check(void)
{
    uint32_t n, wrong = 0;
    for (n = 1; n < 1ul << 26; n++)
        if (isqrt((int32_t)n) != isqrt_steps(n)) wrong++;
    return wrong;
}
#endif
#endif

static int16_t sin128(int16_t a)
{
    while (a > 360) a -= 360;
    if (a < 0) return 0;
    if (a < 91) return b_cos[90 - a];
    if (a < 181) return b_cos[a - 90];
    if (a < 271) return -(int16_t)b_cos[270 - a];
    return -(int16_t)b_cos[a - 270];
}

static int16_t cos128(int16_t a)
{
    if (a < 0) { while (a < 0) a += 360; }
    else while (a > 360) a -= 360;
    if (a < 91) return b_cos[a];
    if (a < 181) return -(int16_t)b_cos[180 - a];
    if (a < 271) return -(int16_t)b_cos[a - 180];
    return b_cos[360 - a];
}

static int16_t acos128(int32_t v)
{
    if (v >= 0 && v < 0x81) return b_acos[v];
    if (v > -0x80 && v < 0) return 180 - b_acos[-v];
    return 0;
}

static int32_t slope64(const int32_t *s) { return sdivq((s[3] - s[1]) * 64, s[2] - s[0]); }

static int32_t icept(const int32_t *s)
{
    int32_t t = s[0] * slope64(s);
    return s[1] - D64(t);
}

/* ---- small things ---- */

static void set_speed(int32_t vx, int32_t vy)
{
    if (vx > 0x80) vx = 0x80;
    if (vx < -0x80) vx = -0x80;
    if (vy > 0x80) vy = 0x80;
    if (vy < -0x80) vy = -0x80;
    b.vx = vx; b.vy = vy;
}

static void vibrate(uint8_t kind)
{
    if (b.vib_on) return;
    b.vib_len = kind ? 0x32 : 100;
    b.vib_kind = kind;
    b.vib_t = 0;
    b_vibrator(1);
    b.vib_on = 1;
}

static uint8_t nsegs(const struct b_obj *o)
{
    if (o->kind == 0x14) return B_WALL_N;
    if (o->kind == 0xd) return B_RAMP_N;
    return b_shapes[o->kind].n;
}

/* 0x29794c: segment i of an object's outline, in pixels */
static void get_seg(uint8_t oi, uint8_t i, struct seg *s, uint8_t use, uint8_t frame)
{
    const struct b_obj *o = &b.obj[oi];
    const struct b_pt *p;
    int16_t w, h, fix = 0, x, y;
    uint8_t mx = o->side == 2 || o->side == 3, my = o->side == 1 || o->side == 3; /* mirrored */
    if (o->kind == 1) {
        if (!use) frame = b.frame[oi];
        p = &b_flip[frame * 5 + i];
        w = b_shapes[1].w - 1; h = b_shapes[1].h - 1;
    } else if (o->kind == 0x14) {
        p = &b_wall[i]; w = 0; h = 0;
    } else if (o->kind == 0xd) {
        p = &b_ramp[i]; w = 0; h = 0;
    } else if (o->kind == 5 && o->side == 2) {
        p = &b_shapes[5].pts[i]; w = b_shapes[5].w; h = b_shapes[5].h; fix = -2;
    } else {
        p = &b_shapes[o->kind].pts[i];
        w = b_shapes[o->kind].w - 1; h = b_shapes[o->kind].h - 1;
    }
    x = o->x + fix; y = o->y;
    if (mx) { x += w; s->x0 = x - p[0].x; s->x1 = x - p[1].x; }
    else { s->x0 = x + p[0].x; s->x1 = x + p[1].x; }
    if (my) { y += h; s->y0 = y - p[0].y; s->y1 = y - p[1].y; }
    else { s->y0 = y + p[0].y; s->y1 = y + p[1].y; }
}

/* 0x297f3c: which sides of a segment are solid */
static uint8_t seg_sides(uint8_t oi, uint8_t i)
{
    const struct b_obj *o = &b.obj[oi];
    uint8_t m;
    if (o->kind == 1) m = b_flip[b.frame[oi] * 5 + i].sides;
    else if (o->kind == 0x14) m = b_wall[i].sides;
    else if (o->kind == 0xd) m = b_ramp[i].sides;
    else m = b_shapes[o->kind].pts[i].sides;
    if (o->side == 1) {
        if (m & 4) m = (m & ~4) | 8;
        else if (m & 8) m = (m & ~8) | 4;
    }
    if (o->side == 2) {
        if (m & 1) m = (m & ~1) | 2;
        else if (m & 2) m = (m & ~2) | 1;
    }
    return m;
}

/* A pixel's row or column kept within 0 to 255, for a b_box. */
static uint8_t within(int16_t v)
{
    return (uint8_t)(v < 0 ? 0 : v > 255 ? 255 : v);
}

/* 0x297cac: the ball's path this tick, from its middle */
static void ball_path(int32_t *q)
{
    q[0] = b.x + 0x28; q[1] = b.y - 0x28;
    q[2] = b.nx + 0x28; q[3] = b.ny - 0x28;
}

#if BUMPER_IN(1)
static void range16(int16_t *r, const int32_t *p)
{
    if (p[2] < p[0]) { r[0] = (int16_t)p[2]; r[1] = (int16_t)p[0]; } else { r[0] = (int16_t)p[0]; r[1] = (int16_t)p[2]; }
    if (p[3] < p[1]) { r[2] = (int16_t)p[3]; r[3] = (int16_t)p[1]; } else { r[2] = (int16_t)p[1]; r[3] = (int16_t)p[3]; }
}
#endif

#if BUMPER_IN(1)
/* 0x297ce4: is the object near where the ball will be */
/* What a search works out once: the box 3 around where the ball will be,
   the ball's path, and the pixels the path reaches. A segment's pixels
   reach the path's when, a sixteenth of a pixel at a time, its range and
   the path's meet (0x298070's first test). */
static int16_t bx0, bx1, by0, by1;
static int32_t path[4];
static int16_t qx0, qx1, qy0, qy1;
/* Both kept within 0 to 255, as b_box's sides are: a box that does not
   meet these does not meet the path, or the ball's box. */
static struct b_box near, ball;

#define FAR(c) ((c)->y1 < near.y0 || (c)->y0 > near.y1 || (c)->x1 < near.x0 || (c)->x0 > near.x1)
#define OFF(c) ((c)->y1 < ball.y0 || (c)->y0 > ball.y1 || (c)->x1 < ball.x0 || (c)->x0 > ball.x1)

static void ball_box(void)
{
    int16_t px = (int16_t)(b.nx >> 4), py = -(int16_t)(b.ny >> 4);
    int16_t rq[4];

    bx0 = px - 3; bx1 = px + b_shapes[6].w + 3; by0 = py - 3; by1 = py + b_shapes[6].h + 3;
    ball_path(path); range16(rq, path);
    qx0 = (rq[0] + 15) >> 4; qx1 = rq[1] >> 4;
    qy0 = (15 - rq[3]) >> 4; qy1 = -rq[2] >> 4;
    near.x0 = within(qx0); near.x1 = within(qx1);
    near.y0 = within(qy0); near.y1 = within(qy1);
    ball.x0 = within(bx0); ball.x1 = within(bx1);
    ball.y0 = within(by0); ball.y1 = within(by1);
}

static uint8_t box_test(uint8_t oi)
{
    const struct b_obj *o = &b.obj[oi];
    int16_t x0, x1, y0, y1;
    uint8_t n, i, r = 0;
    struct seg s;
    if (o->kind != 0x14 && o->kind != 0xd) {
        if (o->kind == 2) {
            x0 = o->x; x1 = o->x + b_shapes[2].w; y0 = o->y; y1 = o->y + b_shapes[2].h;
        } else {
            x0 = o->x - 3; x1 = o->x + b_shapes[o->kind].w + 3;
            y0 = o->y - 3; y1 = o->y + b_shapes[o->kind].h + 3;
        }
        if (x1 < bx0) return 0;
        if (bx1 < x0) return 0;
        if (y1 < by0) return 0;
        if (by1 < y0) return 0;
        return 1;
    }
    n = nsegs(o);
    for (i = 0; i < n; i++) {
        get_seg(oi, i, &s, 0, 0);
        if (s.x1 < s.x0) { x0 = s.x1 - 3; x1 = s.x0 + 3; } else { x0 = s.x0 - 3; x1 = s.x1 + 3; }
        if (s.y1 < s.y0) { y0 = s.y1 - 3; y1 = s.y0 + 3; } else { y0 = s.y0 - 3; y1 = s.y1 + 3; }
        if (bx0 <= x1 && x0 <= bx1 && by0 <= y1 && y0 <= by1) r = 1;
    }
    return r;
}
#endif

#if BUMPER_IN(1)
static void cross2(int32_t *c, const int32_t *p, const int32_t *q)
{
    c[0] = (q[3] - q[1]) * (p[0] - q[0]) - (q[2] - q[0]) * (p[1] - q[1]);
    c[1] = (q[3] - q[1]) * (p[2] - q[0]) - (q[2] - q[0]) * (p[3] - q[1]);
}
#endif

#if BUMPER_IN(1)
/* 0x298070: does the ball's path cross the segment from its open side */
static uint8_t crossing(uint8_t oi, uint8_t i, const struct seg *s)
{
    int32_t a[4], c[2], d[2], t;
    const int32_t *q = path;
    uint8_t m, r;
    if (s->y0 < s->y1) { if (s->y1 < qy0 || s->y0 > qy1) return 0; }
    else if (s->y0 < qy0 || s->y1 > qy1) return 0;
    if (s->x0 < s->x1) { if (s->x1 < qx0 || s->x0 > qx1) return 0; }
    else if (s->x0 < qx0 || s->x1 > qx1) return 0;
    a[0] = FX(s->x0); a[1] = FY(s->y0); a[2] = FX(s->x1); a[3] = FY(s->y1);
    if (q[0] == q[2] && q[1] == q[3]) return 0;
    cross2(c, q, a);
    if (!((c[0] < 1 && c[1] > -1) || (c[0] > -1 && c[1] < 1))) return 0;
    cross2(d, a, q);
    if (!((d[0] < 1 && d[1] > -1) || (d[0] > -1 && d[1] < 1))) return 0;
    m = seg_sides(oi, i);
    if (a[1] == a[3] || a[0] == a[2]) {
        if (a[1] == a[3]) {
            if (!(m & 4)) { if (a[1] < q[1]) return 0; if (q[3] < a[1]) return 0; }
            else { if (q[1] < a[1]) return 0; if (a[1] < q[3]) return 0; }
        } else {
            if (!(m & 1)) { if (q[0] < a[0]) return 0; if (a[0] < q[2]) return 0; }
            else { if (a[0] < q[0]) return 0; if (q[2] < a[0]) return 0; }
        }
        return 1;
    }
    if (a[1] < a[3]) {
        t = a[0]; a[0] = a[2]; a[2] = t;
        t = a[1]; a[1] = a[3]; a[3] = t;
        cross2(c, q, a);
    }
    r = 0;
    if ((m & 5) == 5 && c[0] > -1 && c[1] < 1) r = 1;
    if ((m & 9) == 9 && c[0] > -1 && c[1] < 1) r = 1;
    if ((m & 6) == 6 && c[0] < 1 && c[1] > -1) r = 1;
    if ((m & 10) == 10 && c[0] < 1 && c[1] > -1) r = 1;
    return r;
}
#endif

#if BUMPER_IN(1)
/* 0x298244: note every segment of an object the ball crosses. Only the
   segments whose boxes the ball's path reaches are looked at: crossing()
   turns the others down by the same test, a sixteenth of a pixel at a
   time. With `ask`, for the wall and the ramp, this is 0x298336 too:
   0x297ce4's answer, which nothing depends on until a segment is near, is
   asked for then. */
static uint8_t obj_hits(struct rec *rc, uint8_t oi, uint8_t ask)
{
    struct b_obj *o;
    const struct b_box *c;
    uint8_t n, i, r = 0x80;
    struct seg s;
    if (FAR(&b_boxes.reach[oi])) return 0x80;
    o = &b.obj[oi];
    n = nsegs(o);
    c = b_boxes.seg + b_boxes.first[oi];
    if (o->kind == 1) c += (uint8_t)(b.frame[oi] * n);
    for (i = 0; i < n; i++, c++) {
        if (FAR(c)) continue;
        if (ask) {
            if (!box_test(oi)) return 0x80;
            ask = 0;
        }
        get_seg(oi, i, &s, 0, 0);
        if (!crossing(oi, i, &s)) continue;
        if (!(o->present == 1 || o->kind == 4)) continue;
        r = i;
        if (o->kind == 5) {
            if (o->side == 0) { if (b.vx > -1) continue; }
            else if (b.vx < 1) continue;
        }
        rc->seg[rc->n] = i;
        rc->obj[rc->n] = oi;
        rc->n++;
    }
    return r;
}
#endif

static void add_score(uint8_t oi);

static uint8_t group_done(uint8_t kind, uint8_t group)
{
    uint8_t i;
    for (i = 0; i < b.nobj; i++)
        if (b.obj[i].kind == kind && b.obj[i].present == 1 && b.obj[i].group == group) return 0;
    return 1;
}

#if BUMPER_IN(1)
/* 0x298336 */
static uint8_t obj_test(struct rec *rc, uint8_t oi)
{
    struct b_obj *o = &b.obj[oi];
    uint8_t r = o->kind == 2 ? 0 : obj_hits(rc, oi, 0);
    if (o->kind == 2) {
        if (o->present == 1) {
            o->present = 0;
            b.dirty = 1;
            add_score(oi);
        }
        if (group_done(2, o->group)) b.cleared[o->group] = 1;
    } else if ((o->kind == 3 || o->kind == 4) && r != 0x80) {
        o->present = 0;
        b.dirty = 1;
        if (group_done(o->kind, o->group)) b.cleared[o->group] = 1;
    }
    return r != 0x80;
}
#endif

#if BUMPER_IN(1)
/* 0x299cf4 */
PART_FN void obj_search(struct rec *rc) BUMPER_FAR
{
    uint8_t i, kind;
    const struct b_box *reach = b_boxes.reach + b.nflip;
    ball_box();
    for (i = b.nflip; i < b.nobj; i++, reach++) {
        kind = b.obj[i].kind;
        if (kind == 0x14 || kind == 0xd) {
            /* the wall and the ramp: obj_test comes to obj_hits alone */
            obj_hits(rc, i, 1);
        } else if (kind == 2) {
            /* a light takes the ball's box alone */
            if (!OFF(reach) && box_test(i)) obj_test(rc, i);
        } else {
            /* the others do nothing unless a segment is crossed */
            if (!FAR(reach) && box_test(i)) obj_test(rc, i);
            if (kind == 0xc && b.obj[i].lit == 1) { b.obj[i].lit = 0; b.dirty = 1; }
        }
    }
}
#endif

#if BUMPER_IN(1)
static int16_t cross16(const int32_t *p, const int32_t *q)
{
    return (int16_t)((q[3] - q[1]) * (p[2] - p[0]) - (p[3] - p[1]) * (q[2] - q[0]));
}
#endif

#if BUMPER_IN(1)
/* 0x2984bc: a rising flipper passing through the ball between two frames */
static void flipper_sweep(struct rec *rc, uint8_t oi, uint8_t cur, uint8_t lo)
{
    struct seg s;
    int32_t bx = b.nx + 0x28, by = b.ny - 0x28;
    int32_t L[4], C[4], s1[4], s3[4], s5[4], dist, q, nvx, nvy, m, c;
    int16_t c30, c2c, c28, ang, a2;
    uint8_t n = rc->n;
    b.frame[oi] = lo;
    get_seg(oi, 0, &s, 0, 0);
    L[0] = FX(s.x0); L[1] = FY(s.y0); L[2] = FX(s.x1); L[3] = FY(s.y1);
    b.frame[oi] = cur;
    get_seg(oi, 0, &s, 0, 0);
    C[0] = FX(s.x0); C[1] = FY(s.y0); C[2] = FX(s.x1); C[3] = FY(s.y1);
    s1[0] = C[2]; s1[1] = C[3]; s1[2] = bx; s1[3] = by;
    s3[0] = L[2]; s3[1] = L[3]; s3[2] = bx; s3[3] = by;
    s5[0] = L[2]; s5[1] = L[3]; s5[2] = C[2]; s5[3] = C[3];
    c30 = cross16(s1, C);
    c2c = cross16(s3, L);
    c28 = cross16(s3, s5);
    rc->v[n][0] = b.vx; rc->v[n][1] = b.vy;
    dist = isqrt((by - C[1]) * (by - C[1]) + (bx - C[0]) * (bx - C[0]));
    if (dist == 0) ang = 0;
    else {
        q = sdivq((b.y - C[1]) * 0x80 - 0x1400, dist);
        ang = (int16_t)(0x5a - acos128((int16_t)q));
    }
    a2 = ang * 2;
    if (c30 < 1 && c2c > -1 && c28 > -1 && b.obj[oi].side == 2 && bx <= L[0] && c30 != c2c) {
        nvx = sin128(a2) * b.vy + cos128(a2) * b.vx - sdivq(sin128(ang) * dist * 0x14, 0xf);
        nvy = sin128(a2) * b.vy - cos128(a2) * b.vy + sdivq(cos128(ang) * dist * 0x14, 0xf);
    } else {
        if (c30 < 0 || c2c > 0 || c28 > 0 || b.obj[oi].side != 0 || bx < L[0] || c30 == c2c) return;
        nvx = cos128(a2) * b.vx - sin128(a2) * b.vy + sdivq(dist * sin128(ang) * 0x14, 0xf);
        nvy = -(sin128(a2) * b.vy) - cos128(a2) * b.vy + sdivq(cos128(ang) * dist * 0x14, 0xf);
    }
    rc->v[n][0] = D128(nvx);
    rc->v[n][1] = D128(nvy);
    m = slope64(C); c = icept(C);
    rc->p[n][0] = bx;
    rc->p[n][1] = c + D64(m * bx) + 1;
    rc->n++;
    rc->swept = 1;
}
#endif

#if BUMPER_IN(1)
/* 0x29892c */
PART_FN void flipper_search(struct rec *rc) BUMPER_FAR
{
    uint8_t i, found = 0, cur, f;
    ball_box();
    for (i = 0; i < b.nflip; i++) {
        if (!box_test(i)) continue;
        cur = b.frame[i];
        if (b.flip[i] == 1) {
            if (cur) for (f = cur - 1; f <= cur; f++) {
                b.frame[i] = f;
                if (!found) {
                    found = obj_test(rc, i);
                    if (found) { rc->use = 1; rc->frame = f; }
                }
            }
            if (!found) flipper_sweep(rc, i, cur, cur - 1);
            b.frame[i] = cur;
        } else if (b.flip[i] == 2) {
            f = cur + 1;
            for (;;) {
                if (f == 5) f = 4;
                b.frame[i] = f;
                if (!found) {
                    found = obj_test(rc, i);
                    if (found) { rc->use = 1; rc->frame = f; }
                }
                if (f == cur) break;
                f--;
            }
            b.frame[i] = cur;
        } else found = obj_test(rc, i);
    }
}
#endif

static uint8_t bounce_of(uint8_t kind)
{
    if (kind == 0x14 || kind == 0xd) return 0x32;
    return b_shapes[kind].bounce;
}

#if BUMPER_IN(2)
/* 0x298b14: where the ball's path meets the segment */
PART_FN void meeting(int32_t *p, uint8_t oi, uint8_t i, uint8_t use, uint8_t frame) BUMPER_FAR
{
    struct seg s;
    int32_t a[4], q[4], ma, mb, v, x, y;
    uint8_t m;
    get_seg(oi, i, &s, use, frame);
    m = seg_sides(oi, i);
    ball_path(q);
    a[0] = FX(s.x0); a[1] = FY(s.y0); a[2] = FX(s.x1); a[3] = FY(s.y1);
    ma = slope64(a);
    if (q[2] == q[0]) {
        x = q[2];
        v = x * ma;
        y = D64(v);
        if (v & 0x3f) { if (m & 4) y++; else if (m & 8) y--; }
        y += icept(a);
    } else {
        mb = slope64(q);
        v = (ma * a[0] + q[1] * 64 - a[1] * 64) - mb * q[0];
        x = ma == mb ? q[0] : sdivq(v, ma - mb);
        v = (a[1] * 64 - ma * a[0]) + ma * x;
        y = D64(v);
        if (v & 0x3f) { if (m & 4) y++; else if (m & 8) y--; }
    }
    p[0] = x; p[1] = y;
}
#endif

#if BUMPER_IN(2)
/* 0x298c70: the speed after bouncing off a sloped segment */
static void reflect(int32_t *v, uint8_t oi, const struct seg *sg)
{
    int16_t x0 = sg->x0, y0 = sg->y0, x1 = sg->x1, y1 = sg->y1, t, c, ang;
    int32_t dxp, dx, dy, len, co, si, e, t1, t2;
    if (y0 < y1) { t = x0; x0 = x1; x1 = t; t = y0; y0 = y1; y1 = t; }
    dxp = x1 - x0;
    dx = dxp * 16;
    dy = (int32_t)(y0 - y1) * 16;
    len = isqrt((dy * dy + dx * dx) * 16);
    c = len ? (int16_t)sdivq(dxp * 0x2000, len) : 0;
    ang = acos128(c);
    if (dy < 1) ang = 360 - ang;
    co = cos128(ang); si = sin128(ang);
    e = bounce_of(b.obj[oi].kind);
    t1 = b.vx * (co * co * 64 - si * si * e) + (e + 64) * co * b.vy * si;
    t2 = b.vy * (si * si * 64 - e * co * co) + (e + 64) * co * b.vx * si;
    t1 += (int32_t)((uint32_t)(t1 >> 5) >> 26);
    t2 += (int32_t)((uint32_t)(t2 >> 5) >> 26);
    v[0] = ((int32_t)((uint32_t)(t1 >> 19) >> 18) + (t1 >> 6)) >> 14;
    v[1] = ((int32_t)((uint32_t)(t2 >> 19) >> 18) + (t2 >> 6)) >> 14;
}
#endif

#if BUMPER_IN(2)
/* 0x298dcc: the ball already rests on the segment */
static void backoff(int32_t *p, int32_t *v, uint8_t oi, uint8_t i)
{
    struct seg s;
    int32_t xh, yh, xl, yl, sp, dx, dy, len, ex, ey, d;
    uint8_t m;
    get_seg(oi, i, &s, 0, 0);
    xh = FX(s.x0); yh = FY(s.y0); xl = FX(s.x1); yl = FY(s.y1);
    if (yh < yl) { d = xh; xh = xl; xl = d; d = yh; yh = yl; yl = d; }
    sp = isqrt(b.vy * b.vy + b.vx * b.vx);
    dy = yl - yh; dx = xl - xh;
    len = isqrt(dx * dx + dy * dy);
    ey = (yh - b.y) + 0x28; ex = (xh - b.x) - 0x28;
    d = isqrt(ex * ex + ey * ey);
    if (len < sp + d) {
        p[0] = xl; p[1] = yl;
        m = seg_sides(oi, i);
        if (m & 4) v[1] += 6;
        else if (m & 8) v[1] -= 6;
    } else {
        p[0] += sdivq(sp * dx, len);
        p[1] += sdivq(sp * dy, len);
    }
}
#endif

#if BUMPER_IN(2)
/* 0x298f4a */
PART_FN void hit_sloped(int32_t *p, int32_t *v, uint8_t oi, const struct seg *sg, uint8_t i, uint8_t use, uint8_t frame) BUMPER_FAR
{
    meeting(p, oi, i, use, frame);
    reflect(v, oi, sg);
    if (p[0] - b.x == 0x28 && p[1] - b.y == -0x28) backoff(p, v, oi, i);
}
#endif

#if BUMPER_IN(3)
/* 0x298fd2 */
static void hit_vertical(int32_t *p, int32_t *v, uint8_t oi, const struct seg *sg)
{
    int32_t q[4], t;
    ball_path(q);
    if (q[2] == q[0]) p[1] = q[3];
    else {
        t = (int32_t)sg->x1 * slope64(q) * 16;
        p[1] = icept(q) + D64(t);
    }
    p[0] = FX(sg->x1);
    t = -(bounce_of(b.obj[oi].kind) * b.vx);
    v[0] = D64(t);
    v[1] = b.vy;
}
#endif

#if BUMPER_IN(3)
/* 0x299074 */
static void hit_horizontal(int32_t *p, int32_t *v, uint8_t oi, const struct seg *sg)
{
    int32_t q[4], c, m, yy = (int32_t)sg->y1 * 16, t;
    ball_path(q);
    if (q[2] == q[0]) { p[0] = q[2]; p[1] = -yy; }
    else {
        c = icept(q); m = slope64(q);
        if (m == 0) { p[0] = b.x + 0x28; p[1] = -yy; }
        else if (0x28 - yy != b.y) { p[1] = -yy; p[0] = sdivq((-yy - c) * 64, m); }
        else { p[0] = b.vx + b.x + 0x28; p[1] = -yy; }
    }
    v[0] = b.vx;
    t = b.vy * bounce_of(b.obj[oi].kind);
    v[1] = -D64(t);
}
#endif

#if BUMPER_IN(2)
/* 0x299498: what a moving flipper adds to the ball */
PART_FN void flipper_push(int32_t *d, int32_t *p, uint8_t oi, const struct seg *sg, uint8_t sides, uint8_t i, uint8_t frame) BUMPER_FAR
{
    struct seg s2;
    int32_t x0, y0, x1, y1, xl, yl, xr, yr, dx, dy, l2, len, m, q, r, S[4], l, ax, ay;
    uint8_t nf = 0;
    d[0] = 0; d[1] = 0;
    if (b.flip[oi] != 1) return;
    x0 = FX(sg->x0); y0 = FY(sg->y0); x1 = FX(sg->x1); y1 = FY(sg->y1);
    xl = x0; yl = y0; xr = x1; yr = y1;
    if (x1 < x0) { xl = x1; yl = y1; xr = x0; yr = y0; }
    dx = xr - xl; dy = yr - yl;
    l2 = dy * dy + dx * dx;
    len = isqrt(l2);
    S[0] = xl; S[1] = yl; S[2] = xr; S[3] = yr;
    m = dx == 0 ? 0 : slope64(S);
    if (i != 0) {
        get_seg(oi, 0, &s2, 1, frame);
        S[0] = FX(s2.x0); S[1] = FY(s2.y0); S[2] = FX(s2.x1); S[3] = FY(s2.y1);
        if (S[2] < S[0]) { q = S[0]; S[0] = S[2]; S[2] = q; q = S[1]; S[1] = S[3]; S[3] = q; }
        l = isqrt((S[3] - S[1]) * (S[3] - S[1]) + (S[2] - S[0]) * (S[2] - S[0]));
        if (!(sides & 4)) { ax = dy; ay = -dx; } else { ax = -dy; ay = dx; }
        d[0] = sdivq(l * ax * 0x14, len);
        d[1] = sdivq(0x14 * l * ay, len);
        d[0] = sdivq(d[0] * 0x42, 1000);
        d[1] = sdivq(0x42 * d[1], 1000);
        return;
    }
    if (dy == 0) { d[1] = (p[0] - xl) * 0x14; d[0] = 0; }
    else {
        q = sdivq(((p[1] - y0) * (p[1] - y0) + (p[0] - x0) * (p[0] - x0)) * 100, l2);
        if (q != 0) {
            r = isqrt(q);
            d[0] = dy * r * 0x14;
            if (d[0] < 0) d[0] = -d[0];
            d[0] = sdivq(d[0], 0x96);
            if (((m < 0 ? sides >> 3 : sides >> 2) & 1)) d[0] = -d[0];
            d[1] = -sdivq(dx * d[0], dy);
        } else { d[0] = 0; d[1] = -b.vy; }
    }
    if (frame < 5) nf = frame + 1;
    get_seg(oi, 0, &s2, 1, nf);
    S[0] = FX(s2.x0); S[1] = FY(s2.y0); S[2] = FX(s2.x1); S[3] = FY(s2.y1);
    m = slope64(S);
    p[1] = icept(S) + D64(m * p[0]) + 1;
}
#endif

#if BUMPER_IN(2)
/* 0x29980c: a little randomness after a bounce */
PART_FN void jitter(uint8_t i, uint8_t oi, int32_t *v, const int32_t *p) BUMPER_FAR
{
    struct seg s;
    int32_t mx, my, sp;
    uint8_t left, below;
    int16_t r;
    get_seg(oi, i, &s, 0, 0);
    mx = (FX(s.x1) + FX(s.x0)) / 2;
    my = (FY(s.y1) + FY(s.y0)) / 2;
    left = p[0] < mx; below = p[1] < my;
    if (v[0] > 0x80 || v[0] < -0x80 || v[1] > 0x80 || v[1] < -0x80) {
        sp = isqrt(v[1] * v[1] + v[0] * v[0]);
        v[0] = sdivq(v[0] << 7, sp); if (v[0] == 0) v[0] = 1;
        v[1] = sdivq(v[1] << 7, sp); if (v[1] == 0) v[1] = 1;
    }
    if (isqrt(v[1] * v[1] + v[0] * v[0]) > 0x3e) {
        r = b_rand() & 3; if (left) r = -r;
        v[0] = (int16_t)(r + v[0]);
        r = b_rand() & 3; if (below) r = -r;
        v[1] = (int16_t)(r + v[1]);
    }
}
#endif

/* 0x2d5834 */
static void add_score(uint8_t oi)
{
    struct b_obj *o = &b.obj[oi];
    uint8_t g = o->group, k = o->kind;
    uint16_t pts;
    if (g == 0 && k != 0 && k != 0xd) return;
    if (k == 0 || k == 10) { b_sound(0xfac); pts = 0x96; }
    else if (k == 2) pts = 100;
    else if (k == 4) pts = 0x7d;
    else if (k == 3 || k == 5 || k == 0xb) pts = 0x96;
    else pts = (k == 0xd && b.on_ramp == 1) ? 0x5dc : 0;
    b.score += (uint32_t)pts * b.mult[g];
    if (b.score > 999999UL) b.score = 999999UL;
    b.dirty = 1;
    if (k == 5 || k == 0xb) b_popup((uint16_t)(pts * b.mult[g]), oi);
    if (o->counted == 0 && k != 0xd) { o->counted = 1; b.hits[g]++; }
}

/* 0x3f3c66: returns 2 when the ball has left the table */
/* 0x3f3c2c: the view follows the ball between two rows */
static void scroll(void)
{
    if (b.y < -415 && b.y > -1914) b.view = (int16_t)(-(b.y + 0x26c) >> 4);
}

static uint8_t commit(int32_t x, int32_t y)
{
    b.x = x; b.y = y;
    if ((int16_t)(-y >> 4) < 0xa0) {
        scroll();
        b.sx = (int16_t)((x >> 4) + 1); b.sy = (int16_t)(-y >> 4);
        return 0;
    }
    b.balls--;
    return 2;
}

#if BUMPER_IN(3)
/* 0x299948: act on the nearest thing found */
PART_FN void resolve(int32_t *spd, struct rec *rc) BUMPER_FAR
{
    uint8_t k, oi, i, kind, best = 0, sides;
    struct seg sg;
    int32_t d[2], cx, cy, bestd, dd, ex, ey;
    spd[0] = 0; spd[1] = 0;
    for (k = 0; k < rc->n; k++) {
        oi = rc->obj[k]; i = rc->seg[k];
        get_seg(oi, i, &sg, rc->use == 1, rc->use == 1 ? rc->frame : 0);
        sides = seg_sides(oi, i);
        kind = b.obj[oi].kind;
        if (kind == 0xd && i == B_RAMP_IN) {
            meeting(rc->p[k], oi, i, 0, 0);
            rc->v[k][0] = b.vx; rc->v[k][1] = b.vy;
            b.on_ramp = 1;
            b_sound(0xfad);
            b.path_i = 0;
        } else if (kind == 0xb) {
            rc->p[k][0] = b.obj[oi].x * 16 + 0x70;
            rc->p[k][1] = -(b.obj[oi].y * 16 + 0x70);
            rc->v[k][0] = b_rand() % 0x5a;
            rc->v[k][1] = b_rand() % 0x5a;
            if (!(rc->v[k][0] & 1)) { rc->v[k][0] = -rc->v[k][0]; rc->v[k][1] = -rc->v[k][1]; }
            b.hold = 1;
        } else if (kind == 9 && i == 1) {
            int32_t *v = rc->v[k], vx, vy, ax, ay, big, kk, q;
            hit_sloped(rc->p[k], v, oi, &sg, i, 0, 0);
            vx = 0; vy = 0;
            if (b.vy <= 0x7f) {
                vx = D64(v[0] * 100); vy = D64(v[1] * 100);
                ax = vx < 0 ? -vx : vx; ay = vy < 0 ? -vy : vy;
                if (!(ax < 0x81 && ay < 0x81)) {
                    if (ay < ax) { big = v[0]; kk = v[0] < 0 ? v[0] + 0x80 : 0x80 - v[0]; }
                    else { big = v[1]; kk = v[1] < 0 ? v[1] + 0x80 : 0x80 - v[1]; }
                    if (big < 0) big = -big;
                    q = sdivq(kk * 100, big) + 100;
                    vx = sdivq(q * v[0], 100);
                    vy = sdivq(q * v[1], 100);
                }
            }
            v[0] = vx; v[1] = vy;
            vibrate(1);
        } else if (kind == 5) {
            uint8_t list[32], n = 0, j;
            const struct b_obj *t;
            for (j = b.nflip; j < b.nobj; j++)
                if (b.obj[j].kind == 5 && b.obj[j].group == b.obj[oi].group && j != oi) list[n++] = j;
            if (n == 0) {
                rc->p[k][0] = b.x; rc->p[k][1] = b.y;
                rc->v[k][0] = b.vx; rc->v[k][1] = b.vy;
            } else {
                t = &b.obj[list[b_rand() % n]];
                dd = b.vx;
                if (t->side == 0) {
                    rc->p[k][0] = t->x * 16 + 0x50;
                    if (!(dd > 0)) dd = -dd;
                } else {
                    rc->p[k][0] = FX(t->x);
                    if (!(dd < 0)) dd = -dd;
                }
                rc->p[k][1] = -(t->y * 16 + 0x50);
                rc->v[k][0] = dd; rc->v[k][1] = b.vy;
                b.ball_mode = B_BALL_HIDDEN;
                b.hold = 1;
            }
        } else if (kind == 8) {
            rc->p[k][0] = b.obj[oi].x * 16 + 0x10;
            rc->p[k][1] = b.obj[oi].y * -16;
            rc->v[k][1] = b.vy < -0x2c ? -0x2d : b.vy;
            rc->v[k][0] = 0;
        } else if (kind != 1 || rc->swept != 1) {
            if (kind == 0xc) {
                rc->p[k][0] = b.x + 0x28; rc->p[k][1] = b.y;
                rc->v[k][0] = b.vx;
                if (b.obj[oi].present != 1) rc->v[k][1] = b.vy;
                else {
                    rc->v[k][1] = 0x80;
                    b.obj[oi].lit = 1;
                    b.dirty = 1;
                    if (--b.extra == 0) b.obj[oi].present = 0;
                }
            } else if (sg.y0 == sg.y1) hit_horizontal(rc->p[k], rc->v[k], oi, &sg);
            else if (sg.x0 != sg.x1) hit_sloped(rc->p[k], rc->v[k], oi, &sg, i, rc->use, rc->frame);
            else hit_vertical(rc->p[k], rc->v[k], oi, &sg);
        }
        if (b.obj[oi].kind == 1 && b.flip[oi] == 1 && rc->swept == 0) {
            flipper_push(d, rc->p[k], oi, &sg, sides, i, rc->frame);
            rc->v[k][0] += d[0]; rc->v[k][1] += d[1];
        }
    }
    if (rc->n > 1) {
        cx = b.x + 0x28; cy = b.y - 0x28;
        bestd = 100000000L;
        for (k = 0; k < rc->n; k++) {
            kind = b.obj[rc->obj[k]].kind;
            if (kind == 5) dd = 0;
            else if (kind == 8 || (kind == 0xd && rc->seg[k] == B_RAMP_IN) || kind == 0xc) { best = k; break; }
            else {
                ex = rc->p[k][0] - cx; ey = rc->p[k][1] - cy;
                dd = ey * ey + ex * ex;
            }
            if (dd < bestd) { best = k; bestd = dd; }
        }
    }
    oi = rc->obj[best];
    spd[0] = rc->v[best][0]; spd[1] = rc->v[best][1];
    if (b.obj[oi].kind == 1 && b.flip[oi] == 1) b_sound(0xfae);
    else jitter(rc->seg[best], oi, spd, rc->p[best]);
    add_score(oi);
    set_speed(spd[0], spd[1]);
    commit(rc->p[best][0] - 0x28, rc->p[best][1] + 0x28);
}
#endif

#if BUMPER_IN(4)
/* 0x3ee030 */
static void move_ball(void)
{
    int32_t vx = b.vx, vy;
    int16_t i;
    if (b.on_ramp != 1) {
        set_speed(vx, b.vy - 3);
        b.nx = b.vx + b.x;
        b.ny = b.vy + b.y;
        return;
    }
    if (b.path_i < B_PATH_TOP) vy = b.vy - B_PATH_UP;
    else vy = B_PATH_DOWN + b.vy;
    i = (int16_t)(((vy + 8) >> 4) + b.path_i);
    b.path_i = i;
    if (i < B_PATH_N && i > -1) {
        b.nx = (b_path[i][0] + B_PATH_X) * 16 - 16;
        b.ny = (b_path[i][1] + B_PATH_Y) * -16;
    } else {
        b.on_ramp = 0;
        if (i >= B_PATH_N) {
            b.nx = (b_path[B_PATH_N - 1][0] + B_PATH_X) * 16 - 16;
            b.ny = (b_path[B_PATH_N - 1][1] + B_PATH_Y) * -16;
            if (b_path[B_PATH_N - 2][1] < b_path[B_PATH_N - 1][1]) vy = -b.vy;
            else if (b_path[B_PATH_N - 1][1] == b_path[B_PATH_N - 2][1]) vy = 0;
            vx = (b_path[B_PATH_N - 1][0] - b_path[B_PATH_N - 2][0]) * 16;
        } else {
            vx = (b_path[0][0] - b_path[1][0]) * 16;
            b.nx = vx + b.x;
            b.ny = b.vy + (b_path[0][1] + B_PATH_Y) * -16;
        }
    }
    set_speed(vx, vy);
}
#endif

#if BUMPER_IN(4)
/* 0x2d6024 */
static void step_flippers(void)
{
    uint8_t l = 0, r = 0, i, f, st;
    if (b.flippers_on == 1) {
        l = b_held(1); r = b_held(3);
        if (b_held(2) & 2) { l |= 2; r |= 2; }
    }
    for (i = 0; i < b.nflip; i++) {
        f = b.frame[i]; st = b.flip[i];
        if (st == 1) f++;
        else if (st == 2) f--;
        else if (st == 0 && f == 4) f++;
        if (f == 5) {
            f = 4;
            if ((l & 2) && b.obj[i].side == 0) b.flip[i] = 0;
            else if ((r & 2) && b.obj[i].side == 2) b.flip[i] = 0;
            else b.flip[i] = 2;
        } else if (f == 0) b.flip[i] = 0;
        b.frame[i] = f;
    }
}
#endif

#if BUMPER_IN(4)
/* 0x2d5c00 */
void b_key(uint8_t key) BUMPER_FAR
{
    uint8_t go = 0, both = 0, side = 0, i, r;
    if (key == 1 || key == 3) {
        side = key == 3 ? 2 : 0;
        for (i = 0; i < b.nflip; i++)
            if (b.obj[i].side == side && (b.flip[i] & 0xfd) == 0) go = 1;
        if (!go) side = 0;
    } else if (key == 4 || key == 6) {
        if ((b.flippers_on == 1 || (b.vy + 3 > -1 && b.vy < 4)) && b.hold == 0 && b.phase != 3 && b.phase != 2) {
            b.nudge_n++;
            if (b.nudge_on == 1) { if (b.nudge_n > 3) b.flippers_on = 0; }
            else b.nudge_on = 1;
            r = b_rand() % 10 + 5;
            b.vy += r;
            if (key == 4) b.vx -= r; else b.vx += r;
            vibrate(0);
        }
    } else if (key == 2) { both = 1; go = 1; }
    if (b.flippers_on == 1 && go)
        for (i = 0; i < b.nflip; i++)
            if (b.obj[i].side == side || both) b.flip[i] = b.frame[i] == 4 ? 2 : 1;
}
#endif

#if BUMPER_IN(4)
static void clear_counted(uint8_t g)
{
    uint8_t i;
    for (i = 0; i < b.nobj; i++) if (b.obj[i].group == g) b.obj[i].counted = 0;
}
#endif

#if BUMPER_IN(4)
/* 0x2d62cc */
static void plunger(uint8_t demo)
{
    uint8_t keys = demo == 1 ? 2 : b_held(5);
    b.pull = 0;
    if (b.charging == 1) {
        if (!(keys & 2)) {
            b.vx = -(int32_t)b.power; b.vy = b.power;
            b.charging = 0; b.released = 1;
            b_sound(0xfaa);
        } else {
            b.power += 2;
            if (b.power > 0x7f) b.power = 0x80;
            b.pull = (uint8_t)((b.power - 0x28) / 0xb);
            b.sx = 0x58; b.sy = (int16_t)(2 * b.pull + 0x76);
        }
    } else if (b.released == 0 && (keys & 2)) { b.charging = 1; b.power = 0x28; }
    if (b.released != 1) return;
    b.y += b.vy;
    b.sx = (int16_t)(b.x >> 4); b.sy = (int16_t)-(b.y >> 4);
    if (b.y + B_LANE_TOP * 16 > 0) b.ball_mode = B_BALL_HIDDEN;
    if (b.y + B_START_Y * 16 > 0) {
        b.x = FX(B_START_X);
        b.y = B_START_Y * -16;
        b.in_lane = 0;
        b.phase = 0;
    }
}
#endif

#if BUMPER_IN(4)
/* 0x2d643c */
uint8_t b_tick(uint8_t demo) BUMPER_FAR
{
#ifdef BUMPER_RECS_AT
    /* On the Game Boy in cartridge RAM, after the drawing's (bumper.h). */
    static __at(BUMPER_RECS_AT) struct rec ra;
    static __at(BUMPER_RECS_AT + sizeof(struct rec)) struct rec rb;
    typedef char bumper_recs_fit[BUMPER_RECS_AT + 2 * sizeof(struct rec) <= BUMPER_STATE_END ? 1 : -1];
#else
    static struct rec ra, rb;
#endif
    int32_t spd[2];
    uint8_t g, i;
    spd[0] = 0; spd[1] = 0;
    memset(&ra, 0, sizeof ra);
    memset(&rb, 0, sizeof rb);
    if (b.phase == 1) return 0;
    if (b.phase != 2 && b.phase != 3) {
        if (b.hold == 1) {
            b.hold_t += 0x42;
            if (b.hold_t >= 500) { b.hold_t = 0; b.hold = 0; b.ball_mode = B_BALL_OR; }
        }
        if (b.popup_on == 1) {
            b.popup_t += 0x42;
            if (b.popup_t >= 500) b.popup_on = 0;
        }
        if (b.nudge_on == 1) {
            b.nudge_t += 0x42;
            if (b.nudge_t >= 10000 && b.nudge_n < 4) { b.nudge_t = 0; b.nudge_on = 0; b.nudge_n = 0; }
        }
        if (b.vib_on == 1) {
            b.vib_t += 0x42;
            if (b.vib_len <= b.vib_t) { b_vibrator(0); b.vib_on = 0; }
        }
        for (g = 0; g < b.ngroup; g++) {
            if (b.cleared[g] != 1) continue;
            b.timer[g] += 0x42;
            if (b.timer[g] >= 0x2ee) {
                for (i = 0; i < b.nobj; i++) if (b.obj[i].group == g) { b.obj[i].present = 1; b.dirty = 1; }
                b.cleared[g] = 0;
                b.timer[g] = 0;
            }
        }
        if (b.hold == 0) move_ball();
        if (b.on_ramp == 0 && b.hold == 0) obj_search(&ra);
        if (ra.n != 0) resolve(spd, &ra);
    }
    step_flippers();
    if (b.phase != 2 && b.phase != 3) {
        flipper_search(&rb);
        if (rb.n != 0) resolve(spd, &rb);
        if (rb.n == 0 && ra.n == 0) {
            if (b.hold == 0) {
                b.phase = commit(b.nx, b.ny);
                if (b.phase == 2) {
                    b.dirty = 1;
                    if (b.balls == 0) b.phase = 1;
                    else {
                        for (g = 0; g <= b.ngroup; g++) { b.mult[g] = 1; b.hits[g] = 0; clear_counted(g); }
                        for (i = 0; i < b.nobj; i++) {
                            if (b.obj[i].kind == 2 || b.obj[i].kind == 3 || b.obj[i].kind == 4) b.obj[i].present = 1;
                            else if (b.obj[i].kind == 0xc) { b.obj[i].present = 1; b.extra = 1; }
                        }
                        b.flippers_on = 1;
                        b.nudge_n = 0; b.nudge_t = 0; b.nudge_on = 0;
                        b.phase = 3;
                    }
                }
            }
        } else set_speed(spd[0], spd[1]);
        for (g = 1; g <= b.ngroup; g++) {
            if (b.hits[g] == b.need[g] && b.need[g] != 0) {
                b.mult[g]++;
                b.hits[g] = 0;
                clear_counted(g);
                b_sound(0xfab);
            }
        }
    }
    if (b.phase == 3) {
        if (b.in_lane == 0) {
            b.power = 0; b.charging = 0; b.released = 0; b.pull = 0;
            b.x = 0x580; b.y = -0x760;
            b.sx = 0x58; b.sy = 0x76;
            b.in_lane = 1;
        } else plunger(demo);
        scroll();
    } else if (b.phase == 0 && b.x < 0x540) b.ball_mode = B_BALL_SHOWN;
    return 1;
}
#endif

#if BUMPER_IN(4)
/* The search's boxes (struct b_boxes). */
void b_ready(void) BUMPER_FAR
{
    uint8_t i, j, n, f, kind, next = 0;
    struct seg s;
    struct b_box *box = b_boxes.seg, *all = b_boxes.reach;
    const struct b_obj *o = b.obj;
    int16_t x0, x1, y0, y1, ax0, ax1, ay0, ay1;
    for (i = 0; i < b.nobj; i++, all++, o++) {
        kind = o->kind;
        b_boxes.first[i] = next;
        ax0 = ay0 = 0x7fff; ax1 = ay1 = -0x7fff - 1;
        if (kind == 2) {
            /* 0x297ce4's box for a light */
            ax0 = o->x; ax1 = o->x + b_shapes[2].w; ay0 = o->y; ay1 = o->y + b_shapes[2].h;
        } else for (f = 0; f < (kind == 1 ? 5 : 1); f++)
            for (j = 0, n = nsegs(o); j < n; j++, box++, next++) {
                get_seg(i, j, &s, 1, f);
                if (s.x1 < s.x0) { x0 = s.x1; x1 = s.x0; } else { x0 = s.x0; x1 = s.x1; }
                if (s.y1 < s.y0) { y0 = s.y1; y1 = s.y0; } else { y0 = s.y0; y1 = s.y1; }
                if (x0 < ax0) ax0 = x0;
                if (x1 > ax1) ax1 = x1;
                if (y0 < ay0) ay0 = y0;
                if (y1 > ay1) ay1 = y1;
                box->x0 = within(x0); box->x1 = within(x1); box->y0 = within(y0); box->y1 = within(y1);
            }
        all->x0 = within(ax0); all->x1 = within(ax1); all->y0 = within(ay0); all->y1 = within(ay1);
    }
}
#endif

#if BUMPER_IN(4)
/* 0x2d6654 and the table loader */
/* The ball put somewhere, for an Instructions demo (0x38fca4, 0x38fd7c,
   then 0x3f3c2c). */
void b_place(int32_t x, int32_t y, int32_t vx) BUMPER_FAR
{
    b.x = x;
    b.y = y;
    b.vx = vx;
    b.vy = 0;
    b.phase = 0;
    scroll();
}
#endif

#if BUMPER_IN(4)
void b_new_game(uint8_t table) BUMPER_FAR
{
    const struct b_objdef *d = table == 3 ? b_objs3 : b_objs2;
    const uint8_t *need = table == 3 ? b_need3 : b_need2;
    uint8_t i;
    memset(&b, 0, sizeof b);
    b.table = table;
    b.nobj = table == 3 ? B_NOBJ3 : B_NOBJ2;
    b.nflip = table == 3 ? B_NFLIP3 : B_NFLIP2;
    b.ngroup = table == 3 ? B_NGROUP3 : B_NGROUP2;
    for (i = 0; i < b.nobj; i++) {
        b.obj[i].x = d[i].x; b.obj[i].y = d[i].y;
        b.obj[i].kind = d[i].kind; b.obj[i].side = d[i].side; b.obj[i].group = d[i].group;
        b.obj[i].over = d[i].over;
        b.obj[i].present = 1;
    }
    for (i = 0; i < 15; i++) { b.mult[i] = 1; b.need[i] = need[i]; }
    b_ready();
    b.extra = 1;
    b.flippers_on = 1;
    b.balls = 3;
    b.phase = 3;
    b.x = 0x580; b.y = -0x760;
    b.sx = 0x58; b.sy = 0x76;
    b.ball_mode = B_BALL_SHOWN;
    scroll();
}
#endif
