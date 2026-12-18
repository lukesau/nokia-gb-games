/* Link5 driven as the 3410's games application drives it (link5.h): a
   tick every period the game asks for, counted in the phone's timer
   units, its keys, and its sounds played. Apart from the menus, so that a
   platform can keep it with the game. */
#ifndef CORE_LINK5_PLAY_H
#define CORE_LINK5_PLAY_H

#include <stdint.h>

#include "link5.h"

/* What the calls report. */
#define LINK5_PLAY_CLOSED 1 /* the game asked to be closed */
#define LINK5_PLAY_TICKED 2 /* a tick came */

/* An event, and the sound it asked for. */
uint8_t link5_play_call(uint8_t event, uint8_t a) LINK5_FAR;
/* The same, then the timer started at the period the game asks for. */
uint8_t link5_play_open(uint8_t event, uint8_t a) LINK5_FAR;
void link5_play_stop(void) LINK5_FAR;
/* Lets `us` microseconds pass, the ticks in them delivered. */
uint8_t link5_play_elapse(uint16_t us) LINK5_FAR;
/* A key pressed, with its code. */
uint8_t link5_play_key(uint8_t code) LINK5_FAR;

#endif
