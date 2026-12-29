/* The GBA ROM of all the phones. Each phone is its own port, whole, built
   as one object with its names hidden (the phone.o rule in its Makefile),
   and all of them use the same work RAM, one at a time. This starts one:
   the phone last used, and from a phone's first screen, where up and down
   ask for it (common/core/phone_switch.h), the one before or after. */
#include <stdint.h>

#define REG16(addr) (*(volatile uint16_t *)(addr))
#define REG_DISPCNT REG16(0x04000000)
#define REG_DISPSTAT REG16(0x04000004)
#define REG_SOUND2CNT_L REG16(0x04000068)
#define REG_SOUND2CNT_H REG16(0x0400006c)
#define REG_TM2CNT_H REG16(0x0400010a)
#define REG_IE REG16(0x04000200)
#define REG_IF REG16(0x04000202)
#define REG_WAITCNT REG16(0x04000204)
#define REG_IME REG16(0x04000208)
#define GPIO_DATA REG16(0x080000c4)

/* The first bytes of the cartridge RAM are the launcher's: a signature,
   the phone last used and a check byte. The phones' records follow, each
   phone's at its GBA_SAVE_OFFSET (the Makefile). */
#define SAVE ((volatile uint8_t *)0x0e000000)
#define SAVE_CHECK(phone) ((uint8_t)((phone) ^ 0x5a))

/* The phones in the order up and down go through them, oldest first. */
#define PHONES(X) X(5110) X(3210) X(3310) X(3410)
/* The one a cartridge never used starts on. */
#define FIRST_PHONE 2

struct phone {
    void (*main)(void);
    /* From combined.ld: the phone's variables' first values in the ROM and
       where they and its other variables go. */
    const uint32_t *data_lma;
    uint32_t *data_start, *data_end, *bss_end;
    uint32_t *slow_start, *slow_end;
};

#define DECLARE(n) \
    void phone_##n##_main(void); \
    extern const uint32_t __phone_##n##_data_lma[]; \
    extern uint32_t __phone_##n##_data_start[], __phone_##n##_data_end[], __phone_##n##_bss_end[]; \
    extern uint32_t __phone_##n##_slow_start[], __phone_##n##_slow_end[];
PHONES(DECLARE)

#define ENTRY(n) \
    { phone_##n##_main, __phone_##n##_data_lma, __phone_##n##_data_start, __phone_##n##_data_end, \
      __phone_##n##_bss_end, __phone_##n##_slow_start, __phone_##n##_slow_end },
static const struct phone phones[] = { PHONES(ENTRY) };
#define PHONE_COUNT ((uint8_t)(sizeof phones / sizeof phones[0]))

void launcher_restart(void);

/* The phone that runs. Outside the RAM the phones share. */
static uint8_t current;

/* Entered with empty stacks, from main and from launcher_restart. Leaves
   the hardware as it is at power-on where a phone's startup counts on it,
   gives the phone its variables and starts it. */
void launcher_run(void)
{
    const struct phone *phone = &phones[current];
    const uint32_t *from = phone->data_lma;
    uint32_t *to;

    REG_IME = 0;
    REG_IE = 0;
    REG_IF = 0xffff;
    REG_DISPSTAT = 0;
    REG_DISPCNT = 0x0080; /* blank until the phone has drawn */
    REG_TM2CNT_H = 0; /* stopped, so the phone's period is loaded when it starts it */
    REG_SOUND2CNT_L = 0;
    REG_SOUND2CNT_H = 0x8000;
    GPIO_DATA = 0;

    for (to = phone->data_start; to < phone->data_end;)
        *to++ = *from++;
    while (to < phone->bss_end)
        *to++ = 0;
    for (to = phone->slow_start; to < phone->slow_end;)
        *to++ = 0;
    phone->main();
    for (;;)
        ;
}

void platform_switch_phone(uint8_t next)
{
    REG_IME = 0;
    current = (uint8_t)((current + (next ? 1 : PHONE_COUNT - 1)) % PHONE_COUNT);
    SAVE[0] = 'N';
    SAVE[1] = 'A';
    SAVE[2] = current;
    SAVE[3] = SAVE_CHECK(current);
    launcher_restart();
}

int main(void)
{
    uint8_t saved = SAVE[2];

    REG_WAITCNT = 0x4317;
    current = FIRST_PHONE;
    if (SAVE[0] == 'N' && SAVE[1] == 'A' && SAVE[3] == SAVE_CHECK(saved) && saved < PHONE_COUNT)
        current = saved;
    launcher_run();
    return 0;
}

/* Emulators and flash carts find the save type by this string. */
__attribute__((used)) static const char save_type[] = "SRAM_V113";
