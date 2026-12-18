#include "slow_ram.h"
#include "bumper_play.h"

#include "bumper.h"
#include "bumper_draw.h"
#include "game.h"
#include "games.h"
#include "menu.h"
#include "sound.h"

/* The phone's sound ids 0xfaa.. are the sound table's records from this
   one; a new best score and another game over are Snake II's. */
#define SOUND_FIRST_ID 0xfaa
#define SOUND_FIRST 0x18
#define SOUND_GAME_OVER 0x21
#define SOUND_TOP_SCORE 0x23

/* The periods, in ms. */
#define PERIOD_TITLE 230
#define PERIOD_GAME 66
#define PERIOD_SCORES 75
#define PERIOD_OVER 3000

enum { SHOW_NOTHING, SHOW_TITLE, SHOW_GAME, SHOW_SCORES, SHOW_DEMO, SHOW_OVER };

#define SCORE_MAX 999999ul
#define TABLE_SNAKE 2 /* as the phone numbers them */

uint8_t bumper_saved;
static uint32_t over_score;

static uint8_t showing;
static uint16_t period;  /* phone timer units a tick */
static uint16_t units;   /* to the next tick; 0 none */
static uint16_t left_us; /* time not yet turned into units */
static uint8_t was_vib;
/* The game put away; on the Game Boy in cartridge RAM. */
#ifdef BUMPER_STATE_AT
static __at(BUMPER_STATE_AT + BUMPER_STATE_SIZE) struct b_game put_away;
#else
static struct b_game put_away SLOW_RAM;
#endif

/* The phone divides milliseconds by 255/32 for its timer. */
static void show(uint8_t what, uint16_t ms)
{
    showing = what;
    period = units = (uint16_t)(ms / 255 * 32 + ms % 255 * 32 / 255);
    left_us = 0;
}

/* What the game asked for in a call: the last of its sounds, and the
   vibrator for as long as the game runs it, 100 or 50 ms on the game's
   clock. */
static void outputs(void)
{
    if (b.nsound) {
        if (games_options.sounds)
            sound_play((uint8_t)(b.sound[b.nsound - 1] - SOUND_FIRST_ID + SOUND_FIRST));
        b.nsound = 0;
    }
    if (b.vib && !was_vib)
        games_vibrate_for((uint8_t)(b.vib_len > 0x42 ? 2 * period : period));
    was_vib = b.vib;
}

void bumper_play_title(void) BUMPER_FAR
{
    bumper_title_start();
    show(SHOW_TITLE, PERIOD_TITLE);
}

void bumper_play_new(uint8_t table) BUMPER_FAR
{
    bumper_saved = 0;
    was_vib = 0;
    b_new_game((uint8_t)(TABLE_SNAKE + table));
    bumper_draw_start();
    show(SHOW_GAME, PERIOD_GAME);
}

void bumper_play_continue(void) BUMPER_FAR
{
    b = put_away;
    b_ready();
    bumper_saved = 0;
    was_vib = 0;
    bumper_draw_start();
    show(SHOW_GAME, PERIOD_GAME);
}

void bumper_play_pause(void) BUMPER_FAR
{
    uint8_t i;

    if (showing == SHOW_GAME) {
        for (i = 0; i < sizeof b.keys; i++)
            b.keys[i] = 0;
        b.vib = 0;
        put_away = b;
        bumper_saved = 1;
    }
    show(SHOW_NOTHING, 0);
}

/* A six-digit score in a record, its level holding bits 16 to 19, and the
   record's option. */
static uint8_t score_load(uint8_t slot, uint32_t *score, uint8_t *tag)
{
    struct game_settings record;
    uint8_t have = platform_settings_load(slot, &record);

    *score = have ? (uint32_t)record.level << 16 | record.top_score : 0;
    *tag = have ? record.option : 0;
    return have;
}

static void score_save(uint8_t slot, uint32_t score, uint8_t tag)
{
    struct game_settings record;

    record.top_score = (uint16_t)score;
    record.level = (uint8_t)(score >> 16);
    record.option = tag;
    platform_settings_save(slot, &record);
}

/* 0x3cc502 */
void bumper_play_scores(uint8_t table) BUMPER_FAR
{
    uint32_t best, last;
    uint8_t tag;

    score_load(GAME_SLOT_BUMPER_BEST(table), &best, &tag);
    score_load(GAME_SLOT_BUMPER_LAST, &last, &tag);
    bumper_scores_start(best, last, (uint8_t)(tag == table + 1));
    show(SHOW_SCORES, PERIOD_SCORES);
}

/* 0x3cc430: the table's best score when the game beats it or there was
   none, and the last game's with its table. */
void bumper_play_record(uint8_t table) BUMPER_FAR
{
    uint32_t score = over_score > SCORE_MAX ? SCORE_MAX : over_score, best;
    uint8_t tag, have = score_load(GAME_SLOT_BUMPER_BEST(table), &best, &tag);
    uint8_t new_best = (uint8_t)(!have || score > best);

    if (new_best)
        score_save(GAME_SLOT_BUMPER_BEST(table), score, 0);
    score_save(GAME_SLOT_BUMPER_LAST, score, (uint8_t)(table + 1));
    if (games_options.sounds)
        sound_play(new_best ? SOUND_TOP_SCORE : SOUND_GAME_OVER);
}

void bumper_play_demo(uint8_t which) BUMPER_FAR
{
    was_vib = 0;
    bumper_demo_start(which);
    show(SHOW_DEMO, PERIOD_GAME);
}

void bumper_play_stop(void) BUMPER_FAR
{
    show(SHOW_NOTHING, 0);
}

static uint8_t tick(void)
{
    switch (showing) {
    case SHOW_TITLE:
        return bumper_title_tick() ? BUMPER_PLAY_CLOSED : 0;
    case SHOW_GAME:
        b_tick(0);
        outputs();
        if (b.phase == 1) {
            /* 0x2d5d14: the game-over picture, for 3 s */
            over_score = b.score;
            show(SHOW_OVER, PERIOD_OVER);
            return BUMPER_PLAY_OVER;
        }
        return 0;
    case SHOW_SCORES:
        bumper_scores_tick();
        return 0;
    case SHOW_DEMO:
        if (bumper_demo_tick())
            return BUMPER_PLAY_CLOSED;
        outputs();
        return 0;
    default:
        return BUMPER_PLAY_CLOSED;
    }
}

uint8_t bumper_play_elapse(uint16_t us) BUMPER_FAR
{
    uint8_t done = 0;

    for (left_us += us; left_us >= GAMES_UNIT_US; left_us -= GAMES_UNIT_US) {
        if (!units || --units)
            continue;
        units = period;
        done |= (uint8_t)(BUMPER_PLAY_TICKED | tick());
        if (done & BUMPER_PLAY_CLOSED) {
            show(SHOW_NOTHING, 0);
            break;
        }
    }
    return done;
}

static uint8_t button_code(uint8_t key)
{
    static const uint8_t codes[] = {
        BUMPER_KEY_BOTH, BUMPER_KEY_PLUNGER, BUMPER_KEY_RIGHT, BUMPER_KEY_NUDGE_LEFT, BUMPER_KEY_LEFT,
        BUMPER_KEY_NUDGE_RIGHT
    };

    return key < sizeof codes ? codes[key] : 0;
}

uint8_t bumper_play_button(uint8_t key) BUMPER_FAR
{
    uint8_t code = button_code(key);

    if (code && showing == SHOW_GAME) {
        b_key(code);
        outputs();
    }
    return code;
}

void bumper_play_buttons(uint8_t keys) BUMPER_FAR
{
    uint8_t key, code;

    for (code = 1; code < sizeof b.keys; code++)
        b.keys[code] = 0;
    for (key = MENU_KEY_UP; key <= MENU_KEY_RIGHT; key++)
        if (keys >> key & 1)
            b.keys[button_code(key)] = 2;
    if (b.keys[BUMPER_KEY_RIGHT])
        b.keys[BUMPER_KEY_PLUNGER] = 2;
}

uint8_t bumper_play_render(void) BUMPER_FAR
{
    switch (showing) {
    case SHOW_TITLE:
        bumper_title_draw();
        break;
    case SHOW_GAME:
        bumper_draw();
        return BUMPER_DRAW_ROWS;
    case SHOW_SCORES:
        bumper_scores_draw();
        break;
    case SHOW_DEMO:
        bumper_demo_draw();
        return BUMPER_DRAW_ROWS;
    case SHOW_OVER:
        bumper_over_draw();
        break;
    default:
        break;
    }
    return 0;
}
