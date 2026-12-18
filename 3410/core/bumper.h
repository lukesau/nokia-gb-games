/* Bumper, the 3410's pinball game: the table, the ball and the rules
   (bumper.c). Drawing and the menus are apart. */
#ifndef CORE_BUMPER_H
#define CORE_BUMPER_H

#include <stdint.h>

#include "sprite.h"

#ifdef BUMPER_BANKED
#define BUMPER_FAR __banked
#else
#define BUMPER_FAR
#endif

/* A point of an outline, and which sides of the segment from it are solid
   (1 and 2 left and right, 4 and 8 up and down). */
struct b_pt { int16_t x, y; uint8_t sides; };
/* A kind of object: segments, size, bounce out of 64, outline. */
struct b_shape { uint8_t n; int16_t w, h; uint8_t bounce; const struct b_pt *pts; };
/* An object as a table lists it. */
struct b_objdef { int16_t x, y; uint8_t kind, side, group, over; };
/* A picture, and the mask it is drawn through or 0. */
struct b_masked { struct sprite_image image; const uint8_t *mask; };
/* A picture that stays where it is, over the ball. */
struct b_fixed { struct b_masked pic; int16_t x, y; };

#define B_MAX_OBJ 24

/* How the ball is drawn: the phone's draw modes. */
#define B_BALL_HIDDEN 0
#define B_BALL_SHOWN 0x10
#define B_BALL_OR 0x20

/* 16 bytes, so that finding one in the list is a shift. */
struct b_obj { int16_t x, y; uint8_t kind, side, group, present, counted, lit, over, unused[5]; };
/* A box of pixels, each side kept within 0 to 255. */
struct b_box { uint8_t x0, x1, y0, y1; };
#define B_MAX_BOX 160
/* What the search keeps of a table, for passing over what is far from
   the ball: the box around each segment of each object's outline (a
   flipper's for each of its five frames, one after another), each
   object's first; and the box around them all, or around a light, which
   has no outline. b_ready() works them out. */
struct b_boxes {
    uint8_t first[B_MAX_OBJ];
    struct b_box reach[B_MAX_OBJ];
    struct b_box seg[B_MAX_BOX];
};

struct b_game {
    int32_t x, y, nx, ny, vx, vy;      /* ball, 1/16 pixel, y negative downwards */
    uint32_t score;
    struct b_obj obj[B_MAX_OBJ];
    uint8_t nobj, nflip, ngroup, table;
    uint8_t flip[2], frame[2];         /* flipper state (0 rest, 1 rising, 2 falling) and frame 0..4 */
    uint8_t mult[16], need[16], hits[16], cleared[16];
    uint16_t timer[16];
    uint8_t extra, flippers_on, balls, phase;
    uint8_t on_ramp, hold, ball_mode, dirty;
    int16_t sx, sy;                    /* where the ball is drawn, a pixel of the table */
    int16_t view;                      /* the table's row at the top of the screen */
    int16_t path_i;
    uint16_t hold_t, nudge_t, power;
    uint8_t nudge_n, nudge_on;
    uint8_t vib_kind, vib_len, vib_t, vib_on;
    uint8_t in_lane, charging, released, pull;
    uint8_t popup_on, popup_obj;
    uint16_t popup_pts, popup_t;
    int16_t popup_w;                   /* the object's width, for the drawing */
    /* in: keys held (bit 1), by the phone's key numbers: 1 and 3 the
       flippers, 2 both, 5 the plunger */
    uint8_t keys[8];
    /* out: the sounds a call asked for, and the vibrator */
    uint16_t sound[4];
    uint8_t nsound, vib;
};

/* On the Game Boy in cartridge RAM, with SDCC's __at: BUMPER_STATE_SIZE
   for the game, as much for the game put away (bumper_play.c), then the
   search's boxes, then the table's bitmap (bumper_draw.c). */
#ifdef BUMPER_STATE_AT
static __at(BUMPER_STATE_AT) struct b_game b;
static __at(BUMPER_BOXES_AT) struct b_boxes b_boxes;
typedef char bumper_state_fits[sizeof(struct b_game) <= BUMPER_STATE_SIZE
                               && BUMPER_STATE_AT + 2 * BUMPER_STATE_SIZE <= BUMPER_BOXES_AT
                               && BUMPER_BOXES_AT + sizeof(struct b_boxes) <= BUMPER_FIELD_AT ? 1 : -1];
#else
extern struct b_game b;
#endif

void b_new_game(uint8_t table) BUMPER_FAR;
/* After the state is put back as it was (a game continued): works out
   what is kept beside it. b_new_game does this itself. */
void b_ready(void) BUMPER_FAR;
uint8_t b_tick(uint8_t demo) BUMPER_FAR;
void b_key(uint8_t key) BUMPER_FAR;
void b_place(int32_t x, int32_t y, int32_t vx) BUMPER_FAR;

/* The phone's random numbers: the games'; a replay supplies its own. */
#ifdef BUMPER_REPLAY
uint16_t bumper_rand(void);
#else
#include "rand.h"
#define bumper_rand() ((uint16_t)game_rand())
#endif

#endif
