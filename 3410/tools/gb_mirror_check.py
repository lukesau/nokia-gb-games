#!/usr/bin/env python3
"""Check that Space Impact's banks and Bumper's hold their data at the same
addresses.

Usage: gb_mirror_check.py LINK.map

A game's code names the first bank's copy of its data (si_templates,
b_shapes and so on); each other bank has a copy under names ending _mN. Every copy must
be at the same address within its bank as the first, so that the code
reads the same bytes whichever of the banks is mapped.
"""
import re
import sys


def main():
    if len(sys.argv) != 2:
        sys.exit(__doc__)
    names = {}
    for line in open(sys.argv[1]):
        m = re.match(r"\s*[0-9A-F]+\s+[0-9A-F]+\s+[0-9A-F]+\s+([0-9A-F]{8})\s+(_(?:si|b)_\w+)", line) or \
            re.match(r"\s*([0-9A-F]{8})\s+(_(?:si|b)_\w+)", line)
        if m:
            names[m.group(2)] = int(m.group(1), 16)
    for prefix, game in (("_si_", "Space Impact"), ("_b_", "Bumper")):
        copies = {n: a for n, a in names.items() if n.startswith(prefix) and re.search(r"_m\d+$", n)}
        if not copies:
            sys.exit(f"no copies of {game}'s data in the map")
        wrong = []
        for name, address in sorted(copies.items()):
            first = names.get(re.sub(r"_m\d+$", "", name))
            if first is None or first & 0x3FFF != address & 0x3FFF:
                wrong.append(name)
        if wrong:
            sys.exit(f"{game}'s data is not where the first bank has it: " + " ".join(wrong))
        print(f"{game}'s data: {len(copies)} copies in place")


if __name__ == "__main__":
    main()
