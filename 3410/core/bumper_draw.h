/* Bumper's picture, drawn into sprite_screen (bumper_draw.c); with
   BUMPER_ROWS the game's and the demos' into si_rows_screen instead. */
#ifndef CORE_BUMPER_DRAW_H
#define CORE_BUMPER_DRAW_H

#include "bumper.h"

#ifdef BUMPER_ROWS
#define BUMPER_DRAW_ROWS 1
#else
#define BUMPER_DRAW_ROWS 0
#endif

/* After b_new_game: the table and the status bar as a game starts. */
void bumper_draw_start(void) BUMPER_FAR;
/* The frame as the game stands. */
void bumper_draw(void) BUMPER_FAR;

/* The title: a tick every 230 ms; the tick that ends it returns 1. */
void bumper_title_start(void) BUMPER_FAR;
uint8_t bumper_title_tick(void) BUMPER_FAR;
void bumper_title_draw(void) BUMPER_FAR;

/* High scores: a tick every 75 ms, returning whether the picture changed. */
void bumper_scores_start(uint32_t best, uint32_t last, uint8_t show_last) BUMPER_FAR;
uint8_t bumper_scores_tick(void) BUMPER_FAR;
void bumper_scores_draw(void) BUMPER_FAR;

/* An Instructions demo, 0 to 3: a tick every 66 ms; the tick that ends it
   returns 1. */
void bumper_demo_start(uint8_t which) BUMPER_FAR;
uint8_t bumper_demo_tick(void) BUMPER_FAR;
void bumper_demo_draw(void) BUMPER_FAR;

/* Game over, shown 3 s: the score of the game just played. */
void bumper_over_draw(void) BUMPER_FAR;

#endif
