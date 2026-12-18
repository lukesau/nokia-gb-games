"""Link5's data on the 3410 v5.46, for extract_assets.py.

The game draws through the 3410's graphics library, as Bantumi does
(extract_bantumi.py): each picture is a list of 24-byte descriptors, the
bitmaps in the LCD's band layout. See core/link5.c and the MAME fork's
docs/games_link5_3410.md.
"""

# The runs of the image the bitmaps are in.
RUNS = [
    ("link5_bits", 0x4A2EB4, 0x4A38D4),        # the board, the cursor, the tiles, the faces, the results
    ("link5_marker_bits", 0x4A3994, 0x4A39C2),  # the mark of a move against the rules
    ("link5_demo_bits", 0x4B4A38, 0x4B4A7D),    # the Instructions' keypad and its key
    ("link5_title_bits", 0x4BAA90, 0x4BABBE),   # the title's name and faces
]
# Picture tables: name, the first descriptor, how many.
TABLES = [
    ("link5_board", 0x4BCCD0, 1),
    ("link5_cursor", 0x4BCCE8, 1),
    ("link5_black", 0x4BCD00, 1),
    ("link5_marker", 0x4BCD18, 1),
    ("link5_white", 0x4BCD30, 1),
    ("link5_results", 0x4BCD48, 6),  # two frames each: the phone's five, the player's, a move against the rules
    ("link5_black_faces", 0x4A38D4, 4),
    ("link5_white_faces", 0x4A3934, 4),
    ("link5_keypad", 0x4B4A80, 1),
    ("link5_key", 0x4B4A98, 1),
    ("link5_title_name", 0x4BAC20, 1),
    ("link5_title_faces", 0x4BABC0, 3),
    ("link5_title_face", 0x4BAC08, 1),
]
# Where the title's ten faces start: s16 x and y each.
TITLE_AT = (0x4BAC38, 10)
# Challenge 1's board, two bits a cell, four bytes a column (the phone
# copies it to RAM, 0x1264b4).
CHALLENGE = (0x406888, 60)


def extract_link5(at, c_bytes):
    """Returns the lines of link5_data.h and the text of link5_data.c."""
    def u16(addr):
        return int.from_bytes(at(addr, 2), "big")

    def u32(addr):
        return int.from_bytes(at(addr, 4), "big")

    def ref(addr, size):
        for name, start, end in RUNS:
            if start <= addr and addr + size <= end:
                return f"{name} + {addr - start}"
        raise SystemExit(f"Link5: a bitmap at 0x{addr:06x} is outside the runs copied")

    header = [f"extern const uint8_t {name}[{end - start}];" for name, start, end in RUNS]
    source = [c_bytes(name, at(start, end - start)) for name, start, end in RUNS]
    for name, first, count in TABLES:
        items = []
        for n in range(count):
            d = first + 24 * n
            w, h, zero, one, bitmap = u16(d), u16(d + 2), u16(d + 4), u16(d + 6), u32(d + 8)
            if zero != 0 or one != 1 or u32(d + 12):
                raise SystemExit(f"Link5: 0x{d:06x} is not a plain picture's descriptor")
            items.append(f"    {{ {ref(bitmap, w * ((h + 7) // 8))}, {w}, {h} }},")
        header.append(f"extern const struct sprite_image {name}[{count}];")
        source.append("\n".join([f"const struct sprite_image {name}[{count}] = {{", *items, "};"]))
    first, count = TITLE_AT
    spots = [(int.from_bytes(at(first + 4 * n, 2), "big", signed=True),
              int.from_bytes(at(first + 4 * n + 2, 2), "big", signed=True)) for n in range(count)]
    header.append(f"extern const int8_t link5_title_at[{count}][2];")
    source.append("\n".join([f"const int8_t link5_title_at[{count}][2] = {{",
                             "    " + ", ".join(f"{{ {x}, {y} }}" for x, y in spots) + ",", "};"]))
    header.append(f"extern const uint8_t link5_challenge_1[{CHALLENGE[1]}];")
    source.append(c_bytes("link5_challenge_1", at(*CHALLENGE)))
    return header, "\n\n".join(source)
