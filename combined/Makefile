# One GBA ROM with all four phones. Each phone is its port as it is, built
# as one object (the phone.o rule in its Makefile); launcher.c starts one,
# and up and down on a phone's first screen go to the next. Needs the same
# firmware dumps as the ports.

PORTS := 5110 3210 3310 3410
BUILD := build
COMMON := ../common
PYTHON ?= python3
ARM_CC ?= arm-none-eabi-gcc
ARM_CFLAGS ?= -std=c99 -O2 -Wall -Wextra -mcpu=arm7tdmi -mthumb -mthumb-interwork -ffreestanding
# A GBA ROM you own, to copy the boot logo from (needed on real hardware).
GBA_LOGO_FROM ?=
MGBA_APP ?= /Applications/mGBA.app
# Keys every phone presses when it starts (see menu_script in its core),
# for scripted screenshots.
KEYS ?=

ROM := $(BUILD)/nokia-games.gba
PHONE_OBJS := $(foreach p,$(PORTS),../$(p)/build/gba/phone.o)
SRC := $(COMMON)/platform/gba/crt0.S launcher.c $(COMMON)/platform/gba/libc.c

# Where each phone's records start in the cartridge RAM; the launcher's are
# before them.
SAVE_5110 := 0x1000
SAVE_3210 := 0x2000
SAVE_3310 := 0x3000
SAVE_3410 := 0x4000

.PHONY: help gba run-gba clean FORCE

help:
	@echo "make gba       build $(ROM)"
	@echo "make run-gba   open it in mGBA"

../%/build/gba/phone.o: FORCE
	@$(MAKE) --no-print-directory -C ../$* build/gba/phone.o GBA_SAVE_OFFSET=$(SAVE_$*) KEYS=$(KEYS)

$(BUILD)/nokia-games.elf: $(SRC) combined.ld $(PHONE_OBJS)
	@mkdir -p $(BUILD)
	$(ARM_CC) $(ARM_CFLAGS) -DGBA_LAUNCHER '-DGBA_TITLE="NOKIA GAMES"' '-DGBA_CODE="NKGE"' -I$(COMMON)/platform/gba/include \
		-nostdlib -T combined.ld -Wl,--no-check-sections -Wl,--no-warn-rwx-segments -Wl,-Map,$(basename $@).map -o $@ $(SRC) $(PHONE_OBJS) -lgcc

$(ROM): $(BUILD)/nokia-games.elf $(COMMON)/tools/gbafix.py
	arm-none-eabi-objcopy -O binary $< $@
	$(PYTHON) $(COMMON)/tools/gbafix.py $@ $(if $(GBA_LOGO_FROM),--logo-from "$(GBA_LOGO_FROM)")

gba: $(ROM)

run-gba: $(ROM)
	open -a "$(MGBA_APP)" $(ROM)

clean:
	rm -rf $(BUILD)

FORCE:
