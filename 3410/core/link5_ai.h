/* Link5 (Nokia 3410): the board and the computer player. */
#ifndef LINK5_AI_H
#define LINK5_AI_H
#include <stdint.h>

#define L5_N 15
/* The phone reads a little outside the board at the edges, so what lies
 * around it is kept in place: 16 bytes before, then the board (column
 * first), 3 unused bytes, the count of the winning line and its cells. */
#define L5_BEFORE 16
#define L5_AFTER 63
#define L5_MEM_SIZE (L5_BEFORE + L5_N * L5_N + L5_AFTER)
#ifdef LINK5_AI_AT
extern __at(LINK5_AI_AT) uint8_t l5_mem[L5_MEM_SIZE];
#else
extern uint8_t l5_mem[L5_MEM_SIZE];
#endif
#define l5_board (l5_mem + L5_BEFORE)
#define L5_AT(x, y) l5_board[(x) * L5_N + (y)]
#define l5_line_n l5_board[228]
#define l5_line (l5_board + 232)

extern uint8_t l5_level;   /* 1..3 */
extern uint8_t l5_rule;    /* 1: black may not make an overline, 3-3 or 4-4 */

#define L5_FIVE 1000
#define L5_THREES 0x3ea
#define L5_FOURS 0x3eb
#define L5_OVERLINE 0x3ec

uint16_t l5_eval(int8_t x, int8_t y, uint8_t who);
void l5_mark(int8_t x, int8_t y);
/* Picks who's move into l5_move_x/y; returns its score. */
uint16_t l5_choose(uint8_t who);
extern int8_t l5_move_x, l5_move_y;
uint16_t l5_rand(void);   /* the game's rand(), supplied by the caller */
#endif
