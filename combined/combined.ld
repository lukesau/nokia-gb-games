/* The ROM of all the phones: the launcher's code and variables as in
   ../common/platform/gba/gba.ld, then each phone's (its phone.o). The
   phones run one at a time, so every phone's variables start at the same
   address in the internal work RAM, __phone_ram; the launcher gives the
   one it starts its first values (launcher.c). */
OUTPUT_FORMAT("elf32-littlearm")
OUTPUT_ARCH(arm)
ENTRY(_start)

MEMORY
{
    rom   (rx)  : ORIGIN = 0x08000000, LENGTH = 32M
    iwram (rwx) : ORIGIN = 0x03000000, LENGTH = 32K
    ewram (rw)  : ORIGIN = 0x02000000, LENGTH = 256K
}

__sp_irq = 0x03007fa0;
__sp_usr = 0x03007f00;
/* What a phone leaves for the stack. */
__stack_room = 0x800;

SECTIONS
{
    .text :
    {
        KEEP(*(.crt0))
        *(.text .text.*)
        *(.rodata .rodata.*)
        . = ALIGN(4);
    } > rom

    __data_lma = LOADADDR(.data);
    .data :
    {
        __data_start = .;
        *(EXCLUDE_FILE(*phone.o) .data EXCLUDE_FILE(*phone.o) .data.*)
        . = ALIGN(4);
        __data_end = .;
    } > iwram AT > rom

    .bss (NOLOAD) :
    {
        __bss_start = .;
        *(EXCLUDE_FILE(*phone.o) .bss EXCLUDE_FILE(*phone.o) .bss.*)
        . = ALIGN(4);
        __bss_end = .;
    } > iwram
    __phone_ram = .;

    /* Nothing of the launcher's is in the external work RAM. */
    __ewram_start = ORIGIN(ewram);
    __ewram_end = ORIGIN(ewram);

    __phone_5110_data_lma = LOADADDR(.data_5110);
    .data_5110 __phone_ram :
    {
        __phone_5110_data_start = .;
        *5110/build/gba/phone.o(.data .data.*)
        *5110/build/gba/phone.o(.iwram .iwram.*)
        . = ALIGN(4);
        __phone_5110_data_end = .;
    } AT > rom
    .bss_5110 __phone_5110_data_end (NOLOAD) :
    {
        *5110/build/gba/phone.o(.bss .bss.*)
        . = ALIGN(4);
        __phone_5110_bss_end = .;
    }
    ASSERT(__phone_5110_bss_end + __stack_room <= __sp_usr, "the 5110 leaves no room for the stack")
    .slow_5110 (NOLOAD) :
    {
        __phone_5110_slow_start = .;
        *5110/build/gba/phone.o(.ewram_bss .ewram_bss.*)
        . = ALIGN(4);
        __phone_5110_slow_end = .;
    } > ewram

    __phone_3210_data_lma = LOADADDR(.data_3210);
    .data_3210 __phone_ram :
    {
        __phone_3210_data_start = .;
        *3210/build/gba/phone.o(.data .data.*)
        *3210/build/gba/phone.o(.iwram .iwram.*)
        . = ALIGN(4);
        __phone_3210_data_end = .;
    } AT > rom
    .bss_3210 __phone_3210_data_end (NOLOAD) :
    {
        *3210/build/gba/phone.o(.bss .bss.*)
        . = ALIGN(4);
        __phone_3210_bss_end = .;
    }
    ASSERT(__phone_3210_bss_end + __stack_room <= __sp_usr, "the 3210 leaves no room for the stack")
    .slow_3210 (NOLOAD) :
    {
        __phone_3210_slow_start = .;
        *3210/build/gba/phone.o(.ewram_bss .ewram_bss.*)
        . = ALIGN(4);
        __phone_3210_slow_end = .;
    } > ewram

    __phone_3310_data_lma = LOADADDR(.data_3310);
    .data_3310 __phone_ram :
    {
        __phone_3310_data_start = .;
        *3310/build/gba/phone.o(.data .data.*)
        *3310/build/gba/phone.o(.iwram .iwram.*)
        . = ALIGN(4);
        __phone_3310_data_end = .;
    } AT > rom
    .bss_3310 __phone_3310_data_end (NOLOAD) :
    {
        *3310/build/gba/phone.o(.bss .bss.*)
        . = ALIGN(4);
        __phone_3310_bss_end = .;
    }
    ASSERT(__phone_3310_bss_end + __stack_room <= __sp_usr, "the 3310 leaves no room for the stack")
    .slow_3310 (NOLOAD) :
    {
        __phone_3310_slow_start = .;
        *3310/build/gba/phone.o(.ewram_bss .ewram_bss.*)
        . = ALIGN(4);
        __phone_3310_slow_end = .;
    } > ewram

    __phone_3410_data_lma = LOADADDR(.data_3410);
    .data_3410 __phone_ram :
    {
        __phone_3410_data_start = .;
        *3410/build/gba/phone.o(.data .data.*)
        *3410/build/gba/phone.o(.iwram .iwram.*)
        . = ALIGN(4);
        __phone_3410_data_end = .;
    } AT > rom
    .bss_3410 __phone_3410_data_end (NOLOAD) :
    {
        *3410/build/gba/phone.o(.bss .bss.*)
        . = ALIGN(4);
        __phone_3410_bss_end = .;
    }
    ASSERT(__phone_3410_bss_end + __stack_room <= __sp_usr, "the 3410 leaves no room for the stack")
    .slow_3410 (NOLOAD) :
    {
        __phone_3410_slow_start = .;
        *3410/build/gba/phone.o(.ewram_bss .ewram_bss.*)
        . = ALIGN(4);
        __phone_3410_slow_end = .;
    } > ewram

    /DISCARD/ : { *(.ARM.exidx* .ARM.attributes .comment) }
}
