# One ROM for all the phones

A single `.gba` that holds all four ports is built (see "GBA: built"
below). The rest of this is the plan from when there were three phones, for
a single `.gb` and a picker screen; none of that is built.

## The first screen

```
+--------------------------------+
|                                |
|          ^                     |
|     +---------+                |
|     |  NOKIA  |   Nokia 3310   |
|     | [84x48] |                |
|     |  phone  |   Snake II      |
|     +---------+   Space Impact |
|          v        Bantumi      |
|                   Pairs II     |
|                                |
|   A: start       up/down: phone|
+--------------------------------+
```

- Up and down step through the phones whose firmware was found at build
  time, wrapping round. With only one, the picker is skipped.
- Each phone is shown by its own Games icon frame (already extracted for
  the banners and the boot animation) inside a drawing of the phone, its
  name, and its list of games.
- A (or Start) starts the phone. The picker remembers the last phone and
  opens on it next time.
- A+B+Start+Select inside a phone returns to the picker (a soft reset into
  the launcher). Holding Select at power-on opens the picker even when a
  last phone is remembered and "start straight into it" is on.

The picker draws with Game Boy tiles and the GBA's tile modes directly. It
does not use any phone's LCD buffer, because the screens differ in size
(84x48 for the 3210 and 3310, 96x65 for the 3410).

## What stands in the way

**Names.** The ports use the same names for different things: `main`,
`menu_*`, `games_*`, `snake2_*`, `sound_*`, `platform_*`, and `lcd_*`
compiled at two sizes. The 3310 and 3410 builds share 117 global symbols,
and all three share 61. One link of the three would collide.

**Screen size.** `common/core/lcd.c` is compiled against each port's
`lcd.h`. So a 3410 `lcd_fill_rect` is a different function from a 3310
one, with the same name.

**Game Boy bank 0.** Only bank 0 is always mapped. Today each port fills
it with its own resident code:

| Port | Bank 0 (code + home) | Switchable banks | WRAM (`_DATA`) | Cart RAM |
|---|---|---|---|---|
| 3210 | 28.6 KB, no banking | none | 4.6 KB | 8 KB |
| 3310 | 15.1 KB | 6 (bank 1 to 6) | 7.3 KB | 8 KB (save + Space Impact data + game states) |
| 3410 | 10.1 KB | 2 | 6.5 KB | 8 KB (save + Snake II state) |

Together that is about 54 KB that wants to be resident, in a 16 KB bank.
WRAM is 18 KB against the DMG's 8 KB.

**Cart RAM.** Each port uses `0xa000` to `0xbfff` as if it owned it.

**Rumble.** On a rumble MBC5, bit 3 of the RAM bank register (`0x4000`)
is the motor. The 3310 and 3410 write it as `0x08` or `0`, which today
also means RAM bank 0.

## Game Boy: link each phone separately, share one bank 0

The ports would not be linked together at all. Each phone would be linked
as its own program against the same bank 0, and the banks would be spliced
into one ROM:

```
bank 0        launcher: crt0, vectors, picker, joypad, bank switch helpers,
              interrupt trampolines, the phone table      (same in every link)
bank 1..2     3210: its resident code, then its games
bank 3..9     3310: resident code (today's bank 0), then today's banks 1..6
bank 10..12   3410: resident code, then today's banks 1..2
bank 13..     the picker's pictures and text
```

That is about 14 banks, a 256 KB MBC5 ROM (`-yo 16`), rumble type `0x1e`.

- **Names stop mattering.** Each phone's link only sees its own code, so
  `menu_draw` can exist three times. Only the launcher's symbols are shared,
  and every phone's link gets them at the same addresses. The build checks
  that bank 0 came out byte-identical in all three links, and fails if it
  did not.
- **Entering a phone.** The first bytes of a phone's first bank are a jump
  table (`init`, `vblank`, `timer`, `lcd_stat`). The launcher maps that
  bank and jumps to `init`. The phone's main loop then runs from its own
  resident bank and never returns, except through the soft reset.
- **Calls within a phone.** Today the resident code is in bank 0 and calls
  the game banks through `far.c`. Now the resident code is itself in a
  switchable bank, so these calls go through a bank 0 trampoline that
  restores the caller's bank on return. SDCC's `__banked` calls already do
  this. The 3210's 28 KB of resident code is split between two banks the
  same way.
- **Interrupts.** The vectors are in bank 0, so they jump to bank 0 stubs
  that save the mapped bank, map the phone's resident bank, call the
  handler from its jump table, and restore. The VBlank, timer and LCD STAT
  handlers move into the phones as they are.
- **WRAM.** Only one phone runs at a time, so each phone's `_DATA` starts
  at the same address, just after the launcher's few hundred bytes. The
  largest (3310, 7.3 KB) still fits in 8 KB. This works only because the
  links are separate.
- **Cart RAM.** The combined ROM declares 32 KB (`-ya 4`, four 8 KB banks):
  bank 0 for the launcher (last phone, picker options), banks 1 to 3 for
  the 3210, 3310 and 3410. The launcher selects the phone's bank before
  `init`. Each phone keeps using `0xa000` to `0xbfff` unchanged, so saves
  and Space Impact's data never meet.
- **Rumble.** `platform_rumble` writes `ram_bank | 0x08` instead of `0x08`.
  This is the one change the separate ROMs need too, harmlessly, since their
  RAM bank is 0.
- **VRAM.** Each phone sets up its own tiles and maps in `init`, as it does
  at power-on today. The picker reloads its own on the way back.

## GBA: built (`combined/`)

`make combined` builds `combined/build/nokia-games.gba`, all four phones in
one ROM. There is no picker screen: each phone's first screen is as in its
own ROM, with its name above the LCD and two arrows beside it, and up and
down there go to the phone before and after (5110, 3210, 3310, 3410, and
round again). Start and A do what they do in the phone's ROM. The ROM
starts on the phone last used.

- Each phone is its port as it is. Its Makefile's `phone.o` rule compiles
  the same sources as its ROM, with `PHONE_SWITCH`, into one relocatable
  object (`gcc -r`), and `objcopy` hides every name in it but its entry,
  `phone_3310_main`. So `menu_draw` and the rest exist four times, each at
  its phone's screen size, and nothing is shared or deduplicated.
- `combined/launcher.c` has the cartridge header and the startup. The
  phones run one at a time, so `combined.ld` puts every phone's variables
  at the same address in the internal work RAM; the launcher copies the
  starting phone's first values there, clears the rest and calls its entry.
- Going to another phone (`platform_switch_phone`, called by the menu on
  its first screen) is a restart: the stacks are emptied and the next
  phone is started like the first.
- The cartridge RAM's first bytes are the launcher's (the phone last
  used); each phone's records are at its `GBA_SAVE_OFFSET`, 0x1000 apart,
  all within 32 KB. Saves of the separate ROMs are not read.

Checked in mGBA (`common/tools/gba_shot.c`): every phone is reached with
up and down and round again; each phone's menus after the same presses
are the same picture as in its own ROM; a setting changed in three of the
phones lands in that phone's part of the save and the others' are left;
the phone last used comes back after a restart. A game's random choices
differ from the same presses in the separate ROM, since the time it starts
at does.

## Building it

- `make combined` at the top level builds the GBA ROM above. It needs all
  four phones' dumps. The Game Boy ROM is not built.
- The separate ROMs stay as they are, and stay the reference: the menu and
  golden checks keep running on them.

## The common library, in order

What would move into `common/` next, each step useful on its own:

1. **Done:** the identical files (LCD buffer, font, test card, GBA linker
   script and libc, PGM writer, frame/ROM tools, mGBA setup).
2. **Game Boy platform:** the MBC registers, `far.c`, save, rumble and
   joypad code, once their differences are made into options. The
   launcher's bank 0 is built from these.
3. **The full-screen menus as pre-built tiles.** Each menu screen's text
   and pictures are rendered once (at build time where they are fixed, at
   entry where they are not) into Game Boy tiles and GBA tiles. Moving the
   selection then only rewrites a few tile map entries, instead of drawing
   into the LCD buffer and presenting it. This fixes the lag on fast
   presses in all three ports, and the picker is built the same way.
4. **The sprite engine and presenter**, shared by the 3310 and 3410.
5. **The GBA layer**, so the 3410 gets a `.gba`.
6. **The launcher and the combined build** described above.
