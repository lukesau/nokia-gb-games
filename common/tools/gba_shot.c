/* Runs a GBA ROM headlessly in mGBA's core and saves the screen.

   Usage: gba_shot ROM.gba OUT.bmp FRAMES [KEYS FROM TO]...

   KEYS is a mask of buttons held from frame FROM up to frame TO (bit 0 A,
   1 B, 2 Select, 3 Start, 4 Right, 5 Left, 6 Up, 7 Down); more such
   triples press more. If the
   environment variable GBA_SHOT_AUDIO names a file, the left channel's
   samples are written to it as raw signed 16-bit at 32768 Hz. The ROM is
   given a rumble cartridge's motor, and "rumble FRAME ON" is printed
   whenever the ROM switches it. If GBA_SHOT_SAVE names a file, it is the
   cartridge's RAM: read at the start (made if it is not there) and
   written as the ROM writes.

   The picture is a 32-bit BMP in the layout SameBoy's tester writes, so the
   same tools read both. Built against the library scripts/setup-mgba.sh
   makes. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <mgba/core/config.h>
#include <mgba/core/core.h>
#include <mgba/core/blip_buf.h>
#include <mgba/core/log.h>
#include <mgba/internal/gba/gba.h>
#include <mgba/internal/gba/cart/gpio.h>
#include <mgba-util/vfs.h>
#include <fcntl.h>

static void quiet(struct mLogger *logger, int category, enum mLogLevel level, const char *format, va_list args)
{
    (void)logger;
    (void)category;
    (void)level;
    (void)format;
    (void)args;
}

#define AUDIO_SAMPLES 2048

static long frame_now;
static int rumble_on = -1;

static void set_rumble(struct mRumble *rumble, int enable)
{
    (void)rumble;
    if (enable != rumble_on) {
        rumble_on = enable;
        printf("rumble %ld %d\n", frame_now, enable);
    }
}

static void put32(FILE *f, unsigned long v)
{
    fputc(v & 0xff, f);
    fputc(v >> 8 & 0xff, f);
    fputc(v >> 16 & 0xff, f);
    fputc(v >> 24 & 0xff, f);
}

int main(int argc, char **argv)
{
    static struct mLogger logger = { .log = quiet };
    static struct mRumble rumble = { .setRumble = set_rumble };
    struct mCore *core;
    unsigned width, height, x, y;
    color_t *pixels;
    long frames, frame;
    int press;
    FILE *out, *audio = NULL;
    const char *audio_path;

    if (argc < 4 || (argc - 4) % 3) {
        fprintf(stderr, "usage: gba_shot ROM.gba OUT.bmp FRAMES [KEYS FROM TO]\n");
        return 2;
    }
    frames = strtol(argv[3], NULL, 10);
    mLogSetDefaultLogger(&logger);

    core = mCoreFind(argv[1]);
    if (!core || !core->init(core)) {
        fprintf(stderr, "%s: not a ROM mGBA can run\n", argv[1]);
        return 1;
    }
    mCoreInitConfig(core, NULL);
    core->desiredVideoDimensions(core, &width, &height);
    pixels = calloc(width * height, sizeof *pixels);
    core->setVideoBuffer(core, pixels, width);
    if (!mCoreLoadFile(core, argv[1])) {
        fprintf(stderr, "%s: cannot load\n", argv[1]);
        return 1;
    }
    if (getenv("GBA_SHOT_SAVE")) {
        struct VFile *save = VFileOpen(getenv("GBA_SHOT_SAVE"), O_CREAT | O_RDWR);

        if (!save || !core->loadSave(core, save)) {
            fprintf(stderr, "%s: cannot use as the save\n", getenv("GBA_SHOT_SAVE"));
            return 1;
        }
    }
    core->setPeripheral(core, mPERIPH_RUMBLE, &rumble);
    GBAHardwareInitRumble(&((struct GBA *)core->board)->memory.hw);
    core->reset(core);
    audio_path = getenv("GBA_SHOT_AUDIO");
    if (audio_path) {
        audio = fopen(audio_path, "wb");
        core->setAudioBufferSize(core, AUDIO_SAMPLES);
        blip_set_rates(core->getAudioChannel(core, 0), core->frequency(core), 32768);
        blip_set_rates(core->getAudioChannel(core, 1), core->frequency(core), 32768);
    }
    for (frame = 0; frame < frames; frame++) {
        frame_now = frame;
        uint32_t keys = 0;

        for (press = 4; press < argc; press += 3)
            if (frame >= strtol(argv[press + 1], NULL, 10) && frame < strtol(argv[press + 2], NULL, 10))
                keys |= (uint32_t)strtol(argv[press], NULL, 0);
        core->setKeys(core, keys);
        core->runFrame(core);
        if (audio) {
            static short samples[AUDIO_SAMPLES];
            int n = blip_read_samples(core->getAudioChannel(core, 0), samples, AUDIO_SAMPLES, 0);

            fwrite(samples, sizeof samples[0], (size_t)n, audio);
            /* The right channel's is read too, only so that it does not
               overflow on a long run. */
            blip_read_samples(core->getAudioChannel(core, 1), samples, AUDIO_SAMPLES, 0);
        }
    }
    if (audio)
        fclose(audio);

    out = fopen(argv[2], "wb");
    if (!out) {
        perror(argv[2]);
        return 1;
    }
    /* File header, then a 56-byte info header with channel masks. */
    fputc('B', out);
    fputc('M', out);
    put32(out, 70 + width * height * 4);
    put32(out, 0);
    put32(out, 70);
    put32(out, 56);
    put32(out, width);
    put32(out, (unsigned long)-(long)height); /* top-down */
    fputc(1, out);
    fputc(0, out);
    fputc(32, out);
    fputc(0, out);
    put32(out, 3); /* BI_BITFIELDS */
    put32(out, width * height * 4);
    put32(out, 2835);
    put32(out, 2835);
    put32(out, 0);
    put32(out, 0);
    put32(out, 0x000000ff); /* red: mGBA's pixels are 0x00BBGGRR */
    put32(out, 0x0000ff00);
    put32(out, 0x00ff0000);
    put32(out, 0);
    for (y = 0; y < height; y++)
        for (x = 0; x < width; x++)
            put32(out, pixels[y * width + x] & 0xffffff);
    fclose(out);
    core->deinit(core);
    return 0;
}
