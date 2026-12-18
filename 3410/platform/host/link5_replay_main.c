/* Replays a recorded Link5 game and writes the frames it produces, for
   comparison with frames captured from the firmware in MAME.

   Usage: link5_replay EVENTS OUT_DIR LEVEL RULE CHALLENGE

   EVENTS holds the handler's calls, one "EVENT A B" in hex per line, and
   between them "r VALUE", the random numbers the phone's computer player
   drew, in order (tools/link5_events.py). A frame is written each time
   the picture changes, as OUT_DIR/NNNNNN.pgm, numbered by the event that
   produced it. The sounds each event asks for go to OUT_DIR/sounds.txt,
   as link5_events.py writes the phone's. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "lcd.h"
#include "link5.h"
#include "pgm.h"
#include "sprite.h"

static unsigned randoms[4096], random_count, random_next;

void platform_tone(uint8_t note)
{
    (void)note;
}

void platform_rumble(uint8_t on)
{
    (void)on;
}

uint16_t link5_rand(void)
{
    if (random_next >= random_count) {
        fprintf(stderr, "the game drew a random number the phone did not\n");
        exit(1);
    }
    return (uint16_t)randoms[random_next++];
}

int main(int argc, char **argv)
{
    static uint8_t last[sizeof sprite_screen];
    static unsigned events[20000][3];
    char path[1024], line[64];
    unsigned n = 0, count = 0, written = 0, at_random[20000];
    FILE *file, *sounds;

    if (argc != 6) {
        fprintf(stderr, "usage: link5_replay EVENTS OUT_DIR LEVEL RULE CHALLENGE\n");
        return 2;
    }
    file = fopen(argv[1], "r");
    if (!file) {
        perror(argv[1]);
        return 1;
    }
    while (fgets(line, sizeof line, file)) {
        if (line[0] == 'r')
            randoms[random_count++] = (unsigned)strtoul(line + 1, NULL, 16);
        else if (sscanf(line, "%x %x %x", &events[count][0], &events[count][1], &events[count][2]) == 3) {
            at_random[count] = random_count;
            count++;
        }
    }
    fclose(file);
    snprintf(path, sizeof path, "%s/sounds.txt", argv[2]);
    sounds = fopen(path, "w");
    if (!sounds) {
        perror(path);
        return 1;
    }
    link5_level = (uint8_t)atoi(argv[3]);
    link5_rule = (uint8_t)atoi(argv[4]);
    link5_challenge = (uint8_t)atoi(argv[5]);
    lcd_view_phone();
    memset(last, 0xaa, sizeof last);
    for (n = 0; n < count; n++) {
        unsigned event = events[n][0];
        uint8_t done = link5_event((uint8_t)event, (uint8_t)events[n][1]);

        if (random_next != at_random[n]) {
            fprintf(stderr, "event %u: %u random numbers drawn, the phone had drawn %u\n", n, random_next,
                    at_random[n]);
            return 1;
        }
        if (link5_sound)
            fprintf(sounds, "%u snd %x\n", n, link5_sound);
        link5_sound = 0;
        link5_render();
        /* The phone draws nothing of a game it has closed, or of a demo
           before its first tick: the text before it stays up. And the
           cursor's moves reach its LCD only with the next tick: the game
           asks for the screen after a tile, and gets it after a tick. */
        if ((done & LINK5_DONE_CLOSE) || event == LINK5_EVENT_PAUSE || event == LINK5_EVENT_DEMO)
            continue;
        if (event != LINK5_EVENT_TICK && !(event == LINK5_EVENT_KEY && events[n][1] == 5))
            continue;
        if (memcmp(last, sprite_screen, sizeof last) == 0)
            continue;
        memcpy(last, sprite_screen, sizeof last);
        sprite_present(1);
        snprintf(path, sizeof path, "%s/%06u.pgm", argv[2], n);
        if (pgm_write_lcd(path) != 0) {
            perror(path);
            return 1;
        }
        written++;
    }
    fclose(sounds);
    printf("%u events, %u frames in %s\n", count, written, argv[2]);
    return 0;
}
