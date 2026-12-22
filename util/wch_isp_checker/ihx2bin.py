#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Convert the checker from Intel HEX to a binary that starts at START and must end below END.

  python3 -I ihx2bin.py IHX BIN START END
"""
import sys


def main():
    ihx, out, start, end = sys.argv[1], sys.argv[2], int(sys.argv[3], 0), int(sys.argv[4], 0)
    mem = {}
    for line in open(ihx):
        rec = bytes.fromhex(line.strip().lstrip(":"))
        if sum(rec) & 0xff:
            raise SystemExit("%s: wrong checksum: %s" % (ihx, line.strip()))
        if rec[3] == 0:
            for i, b in enumerate(rec[4:4 + rec[0]]):
                mem[(rec[1] << 8 | rec[2]) + i] = b
    if min(mem) != start or max(mem) >= end or len(mem) != max(mem) + 1 - start:
        raise SystemExit("%s: 0x%04X-0x%04X does not fit into 0x%04X-0x%04X without gaps"
                         % (ihx, min(mem), max(mem), start, end - 1))
    with open(out, "wb") as f:
        f.write(bytes(mem[a] for a in sorted(mem)))
    print("%s: 0x%04X-0x%04X, %d of %d bytes" % (out, start, max(mem), len(mem), end - start))


if __name__ == "__main__":
    main()
