#!/usr/bin/env python3
"""fill_resolve.py - apply the IIgs SHR fill-mode rule to a captured PNG.

    fill_resolve.py IN.png OUT.png

GSSquared's CTRL "shr" verb (a2gspu_ctrl_cmds.cpp, profile shr-linear) turns
SHR memory into a PNG without SCB bit 5: a 0 pixel on a fill-mode line comes
out as palette colour 0 instead of repeating its left neighbour, which the
emulator's own display (VideoScanGenerator) and the IIgs do.  Act 4 of the
Christmas 2026 demo fills its tree, star and sky that way, so the raw capture
shows only polygon edges.

TOOL061 marks colour 0 of every fill-mode palette (1-13, used only by the
fill lines 16-167) magenta $F0F, a colour the IIgs never displays there.  This
script replaces each magenta pixel, left to right, with its left neighbour --
exactly the hardware rule -- and leaves every other pixel alone.  A magenta
pixel at the start of a row (which the demo never produces) is left as is.
"""
import sys

from PIL import Image

SENTINEL = (255, 0, 255)


def main():
    src, dst = sys.argv[1], sys.argv[2]
    im = Image.open(src).convert("RGB")
    w, h = im.size
    px = im.load()
    n = 0
    for y in range(h):
        prev = None
        for x in range(w):
            p = px[x, y]
            if p == SENTINEL and prev is not None:
                px[x, y] = prev
                n += 1
            else:
                prev = px[x, y]
    im.save(dst)
    print("%s: %d fill pixels resolved -> %s" % (src, n, dst))


if __name__ == "__main__":
    main()
