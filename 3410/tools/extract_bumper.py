"""Bumper's data on the 3410 v5.46, for extract_assets.py.

The two tables share one playfield: its wall, the ramp and its path, the
flippers, the slingshots and the kicker. Each table adds its own objects.
An object's kind picks its outline from the shape table. See core/bumper.c
and the MAME fork's docs/games_bumper_3410.md.
"""
import re

SHAPES = (0x4B2580, 14)      # 16 bytes each: segments, outline, width, height, bounce
FLIPPER = (0x4B22EC, 30)     # five frames of five points, and what a sixth frame would read
COS = (0x4BF2C0, 91)         # 128 * cos, a degree a step
ACOS = (0x4BF23C, 129)       # degrees, of n / 128
FIELD = 0x4ACDF4             # what the tables share
# Picture tables, 24-byte descriptors as the 3410's graphics library takes
# them (extract_bantumi.py), some with a mask: name, the first, how many.
PICTURES = [
    # the playfield, the ball, the flippers, the objects, the status bar's labels, the High scores page's cup
    ("b_pic", 0x497040, 36),
    # the plunger lane's bottom, middle and top, the plunger, the arrows, the status bar, then the title's:
    # a letter's shade, the name, the two bumpers, a bumper lit, the ball's three frames
    ("b_lane", 0x4A9844, 14),
    ("b_keypad", 0x4B4A80, 2),  # the Instructions' keypad, and a key pressed
]
PIC_BASE = 0x497040
# The right lane guide's descriptor says 6 rows; the bitmap has 9 and the
# game draws 9 (0x3b5464).
ROWS = {0x4972F8: 9}
DIGITS = (0x4B4828, 10)      # the score's digits
# bumper_data.c's arrays, by their names' starts (the Makefile's BUMPER_MIRRORED)
GEOMETRY = ("b_shape", "b_flip", "b_cos", "b_acos", "b_wall", "b_ramp", "b_path", "b_objs", "b_need")
TITLE_BALL = (0x4C5660, 6)   # where the title's ball goes, s16 x and y
TABLES = ((2, 0x4ACE0C), (3, 0x4ACE24))
# With BUMPER_ROWS the pictures of the table are rows of bytes, the
# leftmost pixel a byte's top bit, as the Game Boy's tiles are; these, of
# the title and the High scores page, stay the phone's bands, and the
# first playfield, which no table uses, is left out.
BAND_PICTURES = {"b_pic": (34, 35), "b_lane": tuple(range(6, 14))}
UNUSED_PICTURES = {"b_pic": (0,)}
BALL = ("b_pic", 2)          # the ball, which the High scores page draws too
# Pictures that are always drawn at the same column: with BUMPER_ROWS their
# rows come shifted to it, to be drawn from the byte it is in. The
# flippers' frames, left and right (their columns are the tables'), and
# the plunger, which is copied and so gets a mask of its box.
FLIPPER_PICTURES = ((3, 8), (8, 13))
PLUNGER = ("b_lane", 3)
PLUNGER_X = 87


def extract_bumper(at, c_bytes):
    """Returns the lines of bumper_data.h, the text of bumper_data.c (the
    table's geometry, which the Game Boy keeps a copy of in each of the
    game's banks) and that of bumper_pics.c (the pictures)."""
    def u8(addr):
        return at(addr, 1)[0]

    def u16(addr):
        return int.from_bytes(at(addr, 2), "big")

    def s16(addr):
        return int.from_bytes(at(addr, 2), "big", signed=True)

    def u32(addr):
        return int.from_bytes(at(addr, 4), "big")

    header, source = [], []

    def descriptor(addr):
        w, h, zero, one, bitmap, mask = u16(addr), u16(addr + 2), u16(addr + 4), u16(addr + 6), u32(addr + 8), u32(addr + 12)
        if zero != 0 or one != 1 or not bitmap:
            raise SystemExit(f"Bumper: 0x{addr:06x} is not a picture's descriptor")
        return w, ROWS.get(addr, h), bitmap, mask

    pics = {name: [descriptor(first + 24 * n) for n in range(count)] for name, first, count in PICTURES}
    digits = [descriptor(DIGITS[0] + 24 * n) for n in range(DIGITS[1])]
    def record(addr, x, y):
        # a picture drawn over the table: its descriptor, then where from (x, y), two signed bytes
        d = descriptor(u32(addr))
        dx, dy = (int.from_bytes(at(addr + 4 + k, 1), "big", signed=True) for k in (0, 1))
        return d + (x + dx, y + dy)

    def points(name, addr, count):
        pts = ", ".join("{%d,%d,%d}" % (s16(addr + 10 * k), s16(addr + 10 * k + 2), u8(addr + 10 * k + 4))
                        for k in range(count))
        header.append("extern const struct b_pt %s[%d];" % (name, count))
        source.append("const struct b_pt %s[%d] = {%s};" % (name, count, pts))

    shapes = []
    for kind in range(SHAPES[1]):
        entry = SHAPES[0] + 16 * kind
        count, outline = u16(entry + 2), u32(entry + 4)
        name = "0"
        if outline and kind != 1:
            name = "b_shape%d" % kind
            points(name, outline, count + 1)
        shapes.append("{%d,%d,%d,%d,%s}" % (count, s16(entry + 8), s16(entry + 10), u8(entry + 12), name))
    header.append("extern const struct b_shape b_shapes[%d];" % len(shapes))
    source.append("const struct b_shape b_shapes[%d] = {%s};" % (len(shapes), ", ".join(shapes)))
    points("b_flip", *FLIPPER)
    for name, (addr, count) in (("b_cos", COS), ("b_acos", ACOS)):
        header.append("extern const uint8_t %s[%d];" % (name, count))
        source.append("const uint8_t %s[%d] = {%s};" % (name, count, ",".join(map(str, at(addr, count)))))

    ramp = u32(FIELD)
    wall_n, ramp_n, path_n = u8(FIELD + 0x16), u8(ramp + 0x10), u8(ramp + 0x11)
    points("b_wall", u32(FIELD + 4), wall_n + 1)
    points("b_ramp", u32(ramp + 4), ramp_n + 1)
    path = u32(ramp)
    header.append("extern const int16_t b_path[%d][2];" % path_n)
    source.append("const int16_t b_path[%d][2] = {%s};" % (
        path_n, ", ".join("{%d,%d}" % (s16(path + 4 * k), s16(path + 4 * k + 2)) for k in range(path_n))))
    header += ["#define %s %d" % pair for pair in (
        ("B_WALL_N", wall_n), ("B_RAMP_N", ramp_n), ("B_PATH_N", path_n),
        ("B_PATH_X", s16(ramp + 0xc)), ("B_PATH_Y", s16(ramp + 0xe)),
        ("B_PATH_UP", u8(ramp + 0x13)), ("B_PATH_DOWN", u8(ramp + 0x14)), ("B_PATH_TOP", u8(ramp + 0x15)),
        ("B_RAMP_IN", u8(ramp + 0x16)),
        ("B_START_X", s16(FIELD + 0x10)), ("B_START_Y", s16(FIELD + 0x12)))]

    def records(addr, count):
        # a picture drawn over it or none, then kind, x, y and a byte of side (high) and group (low)
        return [(u8(addr + 8 * k + 5), u8(addr + 8 * k + 6), u8(addr + 8 * k + 4),
                 u8(addr + 8 * k + 7) >> 4, u8(addr + 8 * k + 7) & 15, u32(addr + 8 * k)) for k in range(count)]

    shared = records(u32(FIELD + 8), u8(FIELD + 0x15))
    flippers = [o for o in shared if o[2] == 1]
    # where the left flipper is and the right (its side is 2)
    flipper_x = [next(o[0] for o in flippers if (o[3] == 2) == right) for right in (False, True)]
    fixed = [o for o in shared if o[2] != 1]
    entrance = (s16(ramp + 0xc), s16(ramp + 0xe), 0xd, 0, 0, 0)
    over = {}
    for table, desc in TABLES:
        objs = flippers + [entrance] + fixed + records(u32(desc + 4), u8(desc + 0x15))
        # what is drawn over the ball, in the order the phone makes them: the ramp's covers, then the objects' pictures
        over[table] = [record(u32(desc + k), entrance[0], entrance[1]) for k in (8, 12) if u32(desc + k)]
        over[table] += [record(o[5], o[0], o[1]) for o in objs if o[5]]
        objs = [o[:5] + (1 if o[5] else 0,) for o in objs]
        groups = max(o[4] for o in objs) + 1
        need = [sum(1 for o in objs if o[4] == g) for g in range(15)]
        header.append("extern const struct b_objdef b_objs%d[%d];" % (table, len(objs)))
        source.append("const struct b_objdef b_objs%d[%d] = {%s};" % (
            table, len(objs), ", ".join("{%d,%d,%d,%d,%d,%d}" % o for o in objs)))
        header.append("extern const uint8_t b_need%d[15];" % table)
        source.append("const uint8_t b_need%d[15] = {%s};" % (table, ",".join(map(str, need))))
        # the segments of the objects' outlines, a flipper's in each of its five frames (core/bumper.h's b_boxes)
        def segments(kind):
            if kind == 2:
                return 0
            count = wall_n if kind == 0x14 else ramp_n if kind == 0xd else u16(SHAPES[0] + 16 * kind + 2)
            return 5 * count if kind == 1 else count
        header += ["#define B_NOBJ%d %d" % (table, len(objs)), "#define B_NFLIP%d %d" % (table, len(flippers)),
                   "#define B_NGROUP%d %d" % (table, groups),
                   "#define B_NBOX%d %d" % (table, sum(segments(o[2]) for o in objs))]
    header.append("#define B_RAMP_PIC %d" % ((u32(ramp + 8) - PIC_BASE) // 24))
    header.append("extern const int8_t b_title_ball[%d][2];" % TITLE_BALL[1])
    source.append("const int8_t b_title_ball[%d][2] = {%s};" % (TITLE_BALL[1], ", ".join(
        "{%d,%d}" % (s16(TITLE_BALL[0] + 4 * k), s16(TITLE_BALL[0] + 4 * k + 2)) for k in range(TITLE_BALL[1]))))

    def pictures_text(rows):
        """bumper_pics.c's arrays: every picture the phone's bands, or
        (rows) the table's pictures as rows."""
        def bands(name, n):
            return not rows or n in BAND_PICTURES.get(name, ())

        def unused(name, n):
            return rows and n in UNUSED_PICTURES.get(name, ())

        # Every bitmap and mask the band pictures name, gathered into the
        # runs of the image they lie in.
        spans = []
        ball = pics[BALL[0]][BALL[1]]
        as_bands = [d for name, items in pics.items() for n, d in enumerate(items)
                    if bands(name, n) and not unused(name, n)] + [ball]
        if not rows:
            as_bands += digits + [d for items in over.values() for d in items]
        for d in as_bands:
            size = d[0] * ((d[1] + 7) // 8)
            spans += [(a, size) for a in (d[2], d[3]) if a]
        runs = []
        for start, size in sorted(set(spans)):
            if runs and start <= runs[-1][1]:
                runs[-1][1] = max(runs[-1][1], start + size)
            else:
                runs.append([start, start + size])

        def ref(addr):
            for n, (start, end) in enumerate(runs):
                if start <= addr < end:
                    return "b_bits%d + %d" % (n, addr - start)
            raise SystemExit("Bumper: a picture outside the runs")

        # A picture's rows: (w + 7) / 8 bytes each, the bits past its width
        # clear.
        blob, placed = bytearray(), {}

        def row_ref(addr, w, h, shift=0):
            # addr 0: the picture's box, for a mask
            if (addr, w, h, shift) not in placed:
                data = at(addr, w * ((h + 7) // 8)) if addr else None
                placed[addr, w, h, shift] = len(blob)
                for y in range(h):
                    for c in range((w + shift + 7) // 8):
                        blob.append(sum((data[x - shift + w * (y // 8)] >> (y % 8) & 1 if data else 1) << (7 - x % 8)
                                        for x in range(max(c * 8, shift), min(c * 8 + 8, w + shift))))
            return "b_rows + %d" % placed[addr, w, h, shift]

        def image(d, as_bands, shift=0):
            if as_bands:
                return "{%s, %d, %d}" % (ref(d[2]), d[0], d[1])
            return "{%s, %d, %d}" % (row_ref(d[2], d[0], d[1], shift), d[0] + shift, d[1])

        def masked(d, as_bands=not rows, shift=0, box=False):
            if d[3]:
                mask = ref(d[3]) if as_bands else row_ref(d[3], d[0], d[1], shift)
            else:
                mask = row_ref(0, d[0], d[1], shift) if box and not as_bands else "0"
            return "{%s, %s}" % (image(d, as_bands, shift), mask)

        def shift_of(name, n):
            if name == "b_pic":
                for side, (first, end) in enumerate(FLIPPER_PICTURES):
                    if first <= n < end:
                        return flipper_x[side] & 7
            return PLUNGER_X & 7 if (name, n) == PLUNGER else 0

        tables = []
        for name, items in pics.items():
            tables.append("const struct b_masked %s[%d] = {%s};" % (name, len(items), ", ".join(
                "{{0, 0, 0}, 0}" if unused(name, n)
                else masked(d, bands(name, n), shift_of(name, n), (name, n) == PLUNGER) for n, d in enumerate(items))))
        tables.append("const struct sprite_image b_digit[%d] = {%s};" % (
            len(digits), ", ".join(image(d, not rows) for d in digits)))
        for table, items in over.items():
            tables.append("const struct b_fixed b_over%d[%d] = {%s};" % (
                table, len(items), ", ".join("{%s, %d, %d}" % (masked(d), d[4], d[5]) for d in items)))
        tables.append("const struct b_masked b_score_ball = %s;" % masked(ball, True))
        arrays = ["static " + c_bytes("b_bits%d" % n, at(start, end - start)) for n, (start, end) in enumerate(runs)]
        if blob:
            arrays.append("static " + c_bytes("b_rows", bytes(blob)))
        return "\n\n".join(arrays) + "\n\n" + "\n".join(tables)

    for name, items in pics.items():
        header.append("extern const struct b_masked %s[%d];" % (name, len(items)))
    header.append("extern const struct sprite_image b_digit[%d];" % len(digits))
    for table, items in over.items():
        header.append("extern const struct b_fixed b_over%d[%d];" % (table, len(items)))
        header.append("#define B_NOVER%d %d" % (table, len(items)))
    header.append("extern const struct b_masked b_score_ball;")
    header.append("#define B_PLUNGER_X %d" % PLUNGER_X)
    # The shapes' outlines are only named by b_shapes.
    header = [line for line in header if not re.match(r"extern const struct b_pt b_shape\d", line)]
    source = [re.sub(r"^const struct b_pt (b_shape\d)", r"static const struct b_pt \1", line) for line in source]
    geometry = [line for line in source if re.match(r"(static )?const [\w ]+ (%s)\w*\[" % "|".join(GEOMETRY), line)]
    rest = "\n".join(line for line in source if line not in geometry)
    return header, "\n".join(geometry), "\n".join([
        rest, "", "#ifndef BUMPER_ROWS", pictures_text(False), "#else", pictures_text(True), "#endif"])
