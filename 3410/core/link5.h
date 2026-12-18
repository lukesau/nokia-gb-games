/* Link5, after the Nokia 3410's (NHM-2 v5.46): five in a row on a board
   of 15 by 15 against the phone, the player's tiles black.

   One handler for the title, the game and the Instructions' demos, called
   with the phone's events, as the 3410's Bantumi is. The game draws
   straight into the sprite screen (core/sprite.h): the phone keeps every
   tile as a picture of its own, more than the picture table here holds.
   The pictures and Challenge 1 are read from the user's dump
   (tools/extract_link5.py). The map this follows is
   docs/games_link5_3410.md in the MAME fork. */
#ifndef CORE_LINK5_H
#define CORE_LINK5_H

#include <stdint.h>

#ifdef LINK5_BANKED
#define LINK5_FAR __banked
#else
#define LINK5_FAR
#endif

enum {
    LINK5_EVENT_TICK = 0x00,
    LINK5_EVENT_KEY_DOWN = 0x01, /* nothing by itself */
    LINK5_EVENT_KEY = 0x02,      /* a: the key's code, 1..9 or these */
    LINK5_EVENT_PAUSE = 0x03,    /* Menu: the game is put away for Continue */
    LINK5_EVENT_DEMO = 0x09,     /* a: 1 a game won, 2 the keys, 3 a move against the rules */
    LINK5_EVENT_NEW_GAME = 0x0a, /* from link5_level, link5_rule and link5_challenge */
    LINK5_EVENT_START = 0x0c,
    LINK5_EVENT_CONTINUE = 0x0d,
    LINK5_EVENT_TITLE = 0x0e     /* chosen in Select game */
};

#define LINK5_KEY_UP 0x0d   /* the scroll keys, as 2 and 8 */
#define LINK5_KEY_DOWN 0x0e

/* What the handler asks of the framework. */
enum {
    LINK5_DONE_CLOSE = 1 /* back to the game's menu */
};

/* The sounds, as codes in the phone's sound table (0x3f7d0e, less 3): a
   tile put down, and each frame of the picture after a game lost; five in
   a row; each frame of the picture after a game won. */
#define LINK5_SOUND_TILE 0x1f /* 0xfa0 */
#define LINK5_SOUND_FIVE 0x20 /* 0xfa1 */
#define LINK5_SOUND_WON 0x22  /* 0xfa3 */

/* The last sound the last event asked for, 0 for none; the caller plays
   it and clears it. */
extern uint8_t link5_sound;

/* The phone's settings, read at New game: the level 1..3; the rules, 0
   Beginner and 1 Professional (black may not make two open threes, two
   fours or more than five in a row); the challenge, 0 off, 1 a board set
   up to finish, at level 3 under the Professional rules. */
extern uint8_t link5_level, link5_rule, link5_challenge;

/* The tick period the game asks for, in milliseconds. */
extern uint16_t link5_period;

/* Whether a game is put away for Continue: set by Menu in a game, cleared
   when a game ends. */
extern uint8_t link5_saved;

uint8_t link5_event(uint8_t event, uint8_t a) LINK5_FAR;

/* Whether the picture, which the game draws in the sprite screen as it
   goes, has changed since the last call. */
uint8_t link5_render(void) LINK5_FAR;

/* The phone's rand(), which the computer player draws on: the caller's. */
uint16_t link5_rand(void);

#endif
