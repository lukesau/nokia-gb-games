#!/usr/bin/env bash
# Regenerate the README banner: screenshots of both consoles in both modes.
#
# Fully automated and headless. For each screenshot it builds the ROM with a
# scripted key sequence, runs it in the emulator core (tools/gb_run on
# SameBoy's for the Game Boy, tools/gba_shot on mGBA's for the GBA), and
# stitches the pictures into a labelled grid: two rows per console, the
# phone-sized mode and under it the full-screen mode; columns for the first
# screen, the Select game list, and each of the games being played. The
# full-screen rows leave the first screen out, which is the same for both
# modes, and the Game Boy rows leave out Munkiki's Castles, which is in the
# GBA ROM only. Bumper's plunger has to be held, which a key script cannot
# do, so its screenshots hold the Down button in the emulator.
#
#   ./scripts/make-banner.sh [output.png]     # default: docs/banner.png
#
# Needs everything `make check-gb` and `make check-gba` need (the firmware
# dump, scripts/setup-sameboy.sh, ../common/scripts/setup-mgba.sh) and ImageMagick
# (`brew install imagemagick`). SAMEBOY and MGBA name the emulator clones if
# they are not in tools/.
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
OUT="${1:-$ROOT/docs/banner.png}"
BUILD="$ROOT/build"
SAMEBOY="${SAMEBOY:-$ROOT/../tools/SameBoy}"
MGBA="${MGBA:-$ROOT/../tools/mgba}"
BOOT="$SAMEBOY/build/bin/tester/dmg_boot.bin"
FONT="${BANNER_FONT:-/System/Library/Fonts/Menlo.ttc}"
GREEN='#9bbc0f' # Game Boy pea green, for the labels and the Game Boy screens
DARK='#0f380f'

command -v magick >/dev/null || { echo "error: ImageMagick not found (brew install imagemagick)"; exit 1; }
[ -f "$BOOT" ] || { echo "error: no SameBoy boot ROM at $BOOT (scripts/setup-sameboy.sh)"; exit 1; }

TMP="$(mktemp -d "${TMPDIR:-/tmp}/nokia-banner.XXXXXX")"
trap 'rm -rf "$TMP"' EXIT

build() { make -C "$ROOT" SAMEBOY="$SAMEBOY" MGBA="$MGBA" "$@" >/dev/null; }

# Key scripts (see menu_script in core/menu.c): s the Navi key, a the
# full-screen key, u/d/l/r the direction buttons, z the power-on seed, w a
# second of the running game, t a tenth of one.
SELECT_PHONE="ss"
SELECT_FULL="as"
# Snake II from the power-on seed: a few seconds of the snake turning
# about the board, on the bigger board in full screen.
SNAKE_PLAY="wwutttttttdtttttttt"
SNAKE_PHONE="zsssss${SNAKE_PLAY}"
SNAKE_FULL="zassss${SNAKE_PLAY}"
# Space Impact's first chapter: the ship shooting at the first waves.
SI_PLAY="wwsttsttsttwwwsttsttdsttwwwwwwsttsttusttstt"
SI_PHONE="ssdsss${SI_PLAY}"
SI_FULL="asdsss${SI_PLAY}"
# Bumper: the table, and then the ball sent up by the plunger (BUMPER_HOLD
# frames of the Down button, the picture BUMPER_AFTER frames later).
BUMPER_PHONE="ssddsss"
BUMPER_FULL="asddsss"
BUMPER_HOLD=90
BUMPER_AFTER=150
# Bantumi: the hand carrying the third pit's beans over the board.
BANTUMI_PLAY="wwwwwrrsttttt"
BANTUMI_PHONE="ssdddsss${BANTUMI_PLAY}"
BANTUMI_FULL="asdddsss${BANTUMI_PLAY}"
# Link5: a few stones down, the phone answering each.
LINK5_PLAY="wwswwrswwdswwlsww"
LINK5_PHONE="ssddddsss${LINK5_PLAY}"
LINK5_FULL="asddddsss${LINK5_PLAY}"
# Munkiki's Castles: through the opening pages into the first level and a
# step toward its first note.
MUNKIKI_PLAY="swswswswswswuww"
MUNKIKI_PHONE="ssddddds${MUNKIKI_PLAY}"
MUNKIKI_FULL="asddddds${MUNKIKI_PLAY}"

# The ROM plays its keys before it shows anything, which takes the Game Boy
# a good ten seconds for a game under way, so each screenshot is taken a
# few frames after the screen first has something on it. On the Game Boy
# that is after the boot ROM's logo, which is gone by frame GB_BOOT.
blank() { [ "$(magick "$1" -format '%k' info:)" -le 1 ]; }

# gb_shot KEYS OUT [HOLD AFTER]: a Game Boy screenshot at 3x, in the
# console's own green. With HOLD, the Down button is held for that many
# frames and the picture taken AFTER frames later; the ROM is given
# GB_READY frames first, since a script that ends in Bumper leaves the
# screen blank until the table changes.
GB_BOOT=100
GB_STEP=5
GB_READY=900
gb_shot() {
  local steps=() n
  build build/nokia3410-keys.gb KEYS="$1"
  if [ -n "${3:-}" ]; then
    "$BUILD/gb_run" "$BUILD/nokia3410-keys.gb" "$BOOT" "$GB_READY" +d "$3" -d "$4" \
      "shot:$TMP/gb-held.pgm" >/dev/null 2>&1
    blank "$TMP/gb-held.pgm" && { echo "error: the Game Boy ROM showed nothing after keys '$1'"; exit 1; }
    magick "$TMP/gb-held.pgm" -filter point -resize 300% +level-colors "$DARK","$GREEN" "$2"
    return
  fi
  for n in $(seq 1 300); do steps+=("$GB_STEP" "shot:$TMP/gb-frame-$n.pgm"); done
  "$BUILD/gb_run" "$BUILD/nokia3410-keys.gb" "$BOOT" "$GB_BOOT" "${steps[@]}" >/dev/null 2>&1
  for n in $(seq 1 298); do
    blank "$TMP/gb-frame-$n.pgm" && continue
    magick "$TMP/gb-frame-$((n + 2)).pgm" -filter point -resize 300% +level-colors "$DARK","$GREEN" "$2"
    return
  done
  echo "error: the Game Boy ROM showed nothing after keys '$1'"; exit 1
}

# gba_shot KEYS OUT [HOLD AFTER]: a GBA screenshot at 2x, the Down button
# (0x80) held the same way from frame GBA_READY.
GBA_READY=300
gba_shot() {
  local n
  build build/nokia3410-keys.gba KEYS="$1"
  if [ -n "${3:-}" ]; then
    "$BUILD/gba_shot" "$BUILD/nokia3410-keys.gba" "$TMP/gba.bmp" "$((GBA_READY + $3 + $4))" 0x80 \
      "$GBA_READY" "$((GBA_READY + $3))"
    python3 "$ROOT/../common/tools/bmp_to_png.py" "$TMP/gba.bmp" "$2" 2 >/dev/null
    return
  fi
  for n in $(seq 5 5 900); do
    "$BUILD/gba_shot" "$BUILD/nokia3410-keys.gba" "$TMP/gba.bmp" "$n"
    python3 "$ROOT/../common/tools/bmp_to_png.py" "$TMP/gba.bmp" "$TMP/gba.png" 1 >/dev/null
    blank "$TMP/gba.png" && continue
    "$BUILD/gba_shot" "$BUILD/nokia3410-keys.gba" "$TMP/gba.bmp" "$((n + 5))"
    python3 "$ROOT/../common/tools/bmp_to_png.py" "$TMP/gba.bmp" "$2" 2 >/dev/null
    return
  done
  echo "error: the GBA ROM showed nothing after keys '$1'"; exit 1
}

build build/gb_run build/gba_shot

# Panel 0 is the first screen, 1 the Select game list, 2 to 7 the games in
# the order of that list.
for c in gb gba; do
  ${c}_shot "" "$TMP/$c-0.png"
  ${c}_shot "$SELECT_PHONE" "$TMP/$c-1.png"
  ${c}_shot "$SNAKE_PHONE" "$TMP/$c-2.png"
  ${c}_shot "$SI_PHONE" "$TMP/$c-3.png"
  ${c}_shot "$BUMPER_PHONE" "$TMP/$c-4.png" "$BUMPER_HOLD" "$BUMPER_AFTER"
  ${c}_shot "$BANTUMI_PHONE" "$TMP/$c-5.png"
  ${c}_shot "$LINK5_PHONE" "$TMP/$c-6.png"
  ${c}_shot "$SELECT_FULL" "$TMP/${c}full-1.png"
  ${c}_shot "$SNAKE_FULL" "$TMP/${c}full-2.png"
  ${c}_shot "$SI_FULL" "$TMP/${c}full-3.png"
  ${c}_shot "$BUMPER_FULL" "$TMP/${c}full-4.png" "$BUMPER_HOLD" "$BUMPER_AFTER"
  ${c}_shot "$BANTUMI_FULL" "$TMP/${c}full-5.png"
  ${c}_shot "$LINK5_FULL" "$TMP/${c}full-6.png"
done
# A key script that ends in one of the phone-sized menus leaves the Game
# Boy showing its first screen until a button is pressed, so that list is
# reached by pressing A twice in the emulator.
build build/nokia3410-keys.gb KEYS=""
"$BUILD/gb_run" "$BUILD/nokia3410-keys.gb" "$BOOT" 300 +a 6 -a 60 +a 6 -a 60 "shot:$TMP/gb-list.pgm" >/dev/null 2>&1
magick "$TMP/gb-list.pgm" -filter point -resize 300% +level-colors "$DARK","$GREEN" "$TMP/gb-1.png"
gba_shot "$MUNKIKI_PHONE" "$TMP/gba-7.png"
gba_shot "$MUNKIKI_FULL" "$TMP/gbafull-7.png"

# --- layout: 480 px panels, a label column on the left, headers on top ------
PANEL=480
GUT=12
SIDE=56
HEAD=44

PANELS="0 1 2 3 4 5 6 7"

row() { # row PREFIX HEIGHT LABEL OUT
  local prefix="$1" h="$2" label="$3" out="$4" i files=()
  magick -size "${GUT}x${h}" xc:black "$TMP/gut.png"
  magick -size "${h}x${SIDE}" xc:black -font "$FONT" -pointsize 26 -fill "$GREEN" \
    -gravity center -annotate 0 "$label" -rotate -90 "$TMP/side.png"
  files+=("$TMP/side.png")
  for i in $PANELS; do
    # A panel with no screenshot is left blank.
    [ -f "$TMP/$prefix-$i.png" ] || magick -size "${PANEL}x${h}" xc:black "$TMP/$prefix-$i.png"
    [ "$i" = 0 ] || files+=("$TMP/gut.png")
    files+=("$TMP/$prefix-$i.png")
  done
  magick "${files[@]}" +append "$out"
}

header() { # header OUT
  local files=("$TMP/head.png") i=0 title
  magick -size "${SIDE}x${HEAD}" xc:black "$TMP/head.png"
  magick -size "${GUT}x${HEAD}" xc:black "$TMP/hg.png"
  for title in "First screen" "Select game" "Snake II" "Space Impact" "Bumper" "Bantumi" "Link5" "Munkiki's Castles"; do
    magick -size "${PANEL}x${HEAD}" xc:black -font "$FONT" -pointsize 24 -fill "$GREEN" \
      -gravity center -annotate 0 "$title" "$TMP/h-$i.png"
    [ "$i" = 0 ] || files+=("$TMP/hg.png")
    files+=("$TMP/h-$i.png")
    i=$((i + 1))
  done
  magick "${files[@]}" +append "$1"
}

header "$TMP/header.png"
row gb 432 "Game Boy" "$TMP/row-gb.png"
row gbfull 432 "Game Boy, full screen" "$TMP/row-gbfull.png"
row gba 320 "Game Boy Advance" "$TMP/row-gba.png"
row gbafull 320 "GBA, full screen" "$TMP/row-gbafull.png"
W="$(magick identify -format '%w' "$TMP/row-gb.png")"
magick -size "${W}x${GUT}" xc:black "$TMP/hgut.png"
mkdir -p "$(dirname "$OUT")"
magick "$TMP/header.png" "$TMP/row-gb.png" "$TMP/hgut.png" "$TMP/row-gbfull.png" "$TMP/hgut.png" \
  "$TMP/row-gba.png" "$TMP/hgut.png" "$TMP/row-gbafull.png" -append \
  -bordercolor black -border "${GUT}x${GUT}" -strip "$OUT"
echo "wrote $OUT ($(magick identify -format '%wx%h' "$OUT"))"
