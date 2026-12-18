#include "link5_play.h"

#include "games.h"
#include "rand.h"
#include "sound.h"

static uint16_t units;   /* phone timer units to the game's next tick; 0 none */
static uint16_t left_us; /* time not yet turned into units */

#ifndef LINK5_REPLAY
uint16_t link5_rand(void)
{
    return (uint16_t)game_rand();
}
#endif

/* The period in timer units: the phone divides milliseconds by 255/32.
   The last one worked out is kept: the Game Boy divides slowly. */
static uint16_t period_units(void)
{
    static uint16_t period, n;

    if (link5_period != period) {
        period = link5_period;
        n = (uint16_t)(period / 255 * 32 + period % 255 * 32 / 255);
    }
    return n;
}

uint8_t link5_play_call(uint8_t event, uint8_t a) LINK5_FAR
{
    uint8_t done = link5_event(event, a);

    if (link5_sound) {
        if (games_options.sounds)
            sound_play(link5_sound);
        link5_sound = 0;
    }
    if (done & LINK5_DONE_CLOSE) {
        units = 0;
        return LINK5_PLAY_CLOSED;
    }
    return 0;
}

uint8_t link5_play_open(uint8_t event, uint8_t a) LINK5_FAR
{
    uint8_t done = link5_play_call(event, a);

    if (!done)
        units = period_units();
    return done;
}

void link5_play_stop(void) LINK5_FAR
{
    units = 0;
}

uint8_t link5_play_elapse(uint16_t us) LINK5_FAR
{
    uint8_t done = 0;

    for (left_us += us; left_us >= GAMES_UNIT_US; left_us -= GAMES_UNIT_US) {
        if (!units || --units)
            continue;
        units = period_units();
        done = (uint8_t)(LINK5_PLAY_TICKED | link5_play_call(LINK5_EVENT_TICK, 0));
        if (done & LINK5_PLAY_CLOSED)
            break;
    }
    return done;
}

uint8_t link5_play_key(uint8_t code) LINK5_FAR
{
    return link5_play_call(LINK5_EVENT_KEY, code);
}
