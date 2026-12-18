/* Bumper driven as the 3410's games application drives it: its title, the
   game, the High scores page, the Instructions' demos and the game-over
   picture, each with a tick every period it asks for, counted in the
   phone's timer units; the keys, the sounds and the vibrator. Apart from
   the menus, so that a platform can keep it with the game. */
#ifndef CORE_BUMPER_PLAY_H
#define CORE_BUMPER_PLAY_H

#include <stdint.h>

#include "bumper.h"

/* What the calls report. */
#define BUMPER_PLAY_CLOSED 1 /* what was shown has ended: back to the menu */
#define BUMPER_PLAY_TICKED 2 /* a tick came: the picture may have changed */
#define BUMPER_PLAY_OVER 4   /* the game ended; its picture is up for 3 s */

/* The phone's keys the game takes: the flippers, both, the nudges, the
   plunger. */
#define BUMPER_KEY_LEFT 1
#define BUMPER_KEY_BOTH 2
#define BUMPER_KEY_RIGHT 3
#define BUMPER_KEY_NUDGE_LEFT 4
#define BUMPER_KEY_PLUNGER 5
#define BUMPER_KEY_NUDGE_RIGHT 6

/* A game put away by a pause, for Continue. */
extern uint8_t bumper_saved;

/* The tables here are 0, the Snake table, and 1, the Golf table. */
void bumper_play_title(void) BUMPER_FAR;
void bumper_play_new(uint8_t table) BUMPER_FAR;
void bumper_play_continue(void) BUMPER_FAR;
/* Menu: the game is put away. */
void bumper_play_pause(void) BUMPER_FAR;
/* The High scores page: the table's best score, and the last game's when
   it was played on this table, from the records. */
void bumper_play_scores(uint8_t table) BUMPER_FAR;
/* An Instructions demo, 0 to 3. */
void bumper_play_demo(uint8_t which) BUMPER_FAR;
/* Nothing is shown any more. */
void bumper_play_stop(void) BUMPER_FAR;
/* After BUMPER_PLAY_OVER: the game that ended, on this table, goes into
   the records, and its sound is played. */
void bumper_play_record(uint8_t table) BUMPER_FAR;

/* Lets `us` microseconds pass, the ticks in them delivered. */
uint8_t bumper_play_elapse(uint16_t us) BUMPER_FAR;
/* A button went down, a MENU_KEY_ code: Left and A are the flippers and
   Up both, Down pulls the plunger, B and Right nudge the table, as 1, 3,
   2, 5, 4 and 6 do on the phone. Returns 0 for Start and Select, which
   pause: the caller's. */
uint8_t bumper_play_button(uint8_t key) BUMPER_FAR;
/* The buttons down now, as bits 1 << MENU_KEY_. A pulls the plunger too:
   the right flipper has nothing to do while the ball waits in its lane. */
void bumper_play_buttons(uint8_t keys) BUMPER_FAR;
/* Brings the picture up to date: sprite_screen, or, when it returns 1
   (the game and the demos, with BUMPER_ROWS), si_rows_screen. */
uint8_t bumper_play_render(void) BUMPER_FAR;

#endif
