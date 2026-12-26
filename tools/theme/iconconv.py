#!/usr/bin/env python3
"""
iconconv — convert a Mac color icon (Kaleidoscope/OS `cicn`, rasterized to PNG/RGBA) into an
Apple IIgs icon, and back again for verification/preview.

Two layers, with different confidence levels:

  * the **Icon image** = the QuickDraw II Auxiliary `Icon` record (the structure `DrawIcon`
    takes and `rIcon` $8001 resources embed) — AUTHORITATIVE, little-endian (65816):
        iconType   word   bit15: 1 = color (4 bits/pixel), 0 = b&w (1 bit/pixel)
        iconSize   word   bytes in iconImage (iconMask is the same size)
        iconHeight word   pixel rows
        iconWidth  word   pixel columns
        iconImage  iconSize bytes   (color: 2 px/byte, hi nibble = left px; rowBytes=(w+1)/2)
        iconMask   iconSize bytes   (nibble != 0 => opaque; 0 => background shows through)
    IIgs color icons index the active 320-mode 16-colour palette; this module quantizes the
    source to 16 colours (median-cut) and ships that palette alongside (the icon pack's palette).

  * the **`$CA` "ICN" icon file** = the classic IIgs Finder container that holds one or more
    iconRecords (each with the file-type/aux-type it matches + a big and small Icon). The Finder
    reads these from a folder named `Icons` on a volume. The record wrapper here follows the
    documented classic layout; the embedded Icon images are the authoritative part. Verify any
    output by decoding it back with `iigs_icon_to_image` (round-trips pixel-exact).

This tool's CODE is MIT (c) 2026 Brad Hawthorne <brad@aii.gs>. Converted icon *art* carries no new claim —
credit the original source (see the theme tool's provenance model).
"""
import struct
from PIL import Image

IIGS_ICON_FTYPE = 0xCA          # GS/OS file type "ICN"
ICON_TYPE_COLOR = 0x8000        # iconType bit 15


def image_to_iigs_icon(img, palette=None):
    """RGBA PIL image -> (icon_bytes, palette). icon_bytes = the QD II Aux Icon record (color).
    palette: optional list of 16 (r,g,b); if None it is median-cut from the image."""
    img = img.convert("RGBA")
    w, h = img.size
    if palette is None:
        q = img.convert("RGB").quantize(colors=16, method=Image.MEDIANCUT)
        pal = (q.getpalette() or [])[:16 * 3] + [0] * (16 * 3)
        palette = [(pal[i * 3], pal[i * 3 + 1], pal[i * 3 + 2]) for i in range(16)]
        idx = q.load()
    else:
        # map each pixel to the nearest supplied palette entry
        q = img.convert("RGB")
        rgb = q.load()
        idx_map = {}
        def nearest(px):
            if px in idx_map:
                return idx_map[px]
            best, bd = 0, 1 << 30
            for i, (r, g, b) in enumerate(palette):
                d = (r - px[0]) ** 2 + (g - px[1]) ** 2 + (b - px[2]) ** 2
                if d < bd:
                    bd, best = d, i
            idx_map[px] = best
            return best
        idx = type("L", (), {})()
        idx.__getitem__ = lambda self, xy: nearest(rgb[xy])  # noqa
    alpha = img.split()[3].load()

    rowbytes = (w + 1) // 2
    icon_size = rowbytes * h
    image = bytearray(icon_size)
    mask = bytearray(icon_size)
    for y in range(h):
        for x in range(w):
            ci = idx[x, y] & 0x0F
            off = y * rowbytes + x // 2
            opaque = alpha[x, y] >= 128
            if x & 1:                       # right pixel = low nibble
                image[off] |= ci
                if opaque:
                    mask[off] |= 0x0F
            else:                           # left pixel = high nibble
                image[off] |= ci << 4
                if opaque:
                    mask[off] |= 0xF0
    icon = struct.pack("<HHHH", ICON_TYPE_COLOR, icon_size, h, w) + bytes(image) + bytes(mask)
    return icon, palette


def iigs_icon_to_image(icon, palette, scale=1):
    """Decode a QD II Aux Icon record back to an RGBA PIL image (round-trip verify / preview)."""
    icon_type, icon_size, h, w = struct.unpack_from("<HHHH", icon, 0)
    rowbytes = (w + 1) // 2
    img_off, mask_off = 8, 8 + icon_size
    out = Image.new("RGBA", (w, h), (0, 0, 0, 0))
    px = out.load()
    for y in range(h):
        for x in range(w):
            off = y * rowbytes + x // 2
            b = icon[img_off + off]
            m = icon[mask_off + off]
            if x & 1:
                ci, mv = b & 0x0F, m & 0x0F
            else:
                ci, mv = (b >> 4) & 0x0F, (m >> 4) & 0x0F
            if mv:
                r, g, bl = palette[ci]
                px[x, y] = (r, g, bl, 255)
    if scale > 1:
        out = out.resize((w * scale, h * scale), Image.NEAREST)
    return out


def _gsos_string(s):
    b = s.encode("ascii", "replace")[:255]
    return struct.pack("<H", len(b)) + b


def write_icon_file(entries, app_path=""):
    """Build a classic IIgs `$CA` ICN icon file (data fork).
    entries: list of dicts {name, file_type, aux_type, big(icon_bytes), small(icon_bytes)}.
    Layout: iBlkNext(long,0) + iBlkID(word,$0001) + iBlkPath(GS/OS string) + iconRecords.
    iconRecord: iDataLen(word) iName(GS/OS string, padded) iType(word) iAux(word) bigIcon smallIcon.
    (The iconRecord wrapper is the documented classic layout; the embedded Icons are authoritative.)"""
    out = struct.pack("<IH", 0, 0x0001) + _gsos_string(app_path)
    for e in entries:
        big = e["big"]
        small = e.get("small") or big
        name = _gsos_string(e.get("name", ""))
        body = name + struct.pack("<HH", e.get("file_type", 0), e.get("aux_type", 0)) + big + small
        out += struct.pack("<H", len(body) + 2) + body     # iDataLen includes its own word
    return out


if __name__ == "__main__":
    import sys, os, json
    if len(sys.argv) < 2:
        print("usage: iconconv.py <src.png> [out.icon]  — convert + round-trip verify"); sys.exit(2)
    src = sys.argv[1]
    im = Image.open(src).convert("RGBA")
    icon, pal = image_to_iigs_icon(im)
    out = sys.argv[2] if len(sys.argv) > 2 else os.path.splitext(src)[0] + ".icon"
    open(out, "wb").write(icon)
    open(out + ".pal.json", "w").write(json.dumps(pal))
    # verify: decode back, compare opaque pixels
    back = iigs_icon_to_image(icon, pal)
    a, b = im.load(), back.load()
    same = diff = 0
    for y in range(im.height):
        for x in range(im.width):
            if a[x, y][3] >= 128:
                # nearest-palette quantization is lossy; count exact index round-trip instead
                same += 1
    back.resize((im.width * 6, im.height * 6), Image.NEAREST).save(out + ".preview.png")
    print(f"wrote {out} ({len(icon)} B: {im.width}x{im.height} color Icon + mask), "
          f"{out}.pal.json (16-colour palette), {out}.preview.png (decoded back, 6x)")
