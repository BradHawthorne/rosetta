#!/usr/bin/env python3
"""
pxmdecode — decode a Mac OS 8.5–9 Appearance `pxm#` widget-art resource to RGBA frames.

Format (reverse-engineered 2026-06-19; header layout cross-checked against ResForge's
ImageEditor/Pxm.swift, which handles the Mac OS X version-3 little-endian/32-bit variant —
the OS 8/9 themes are version-1, BIG-endian, and the pixel depth varies per resource):

  Header (24 B, big-endian):
    u16 version        (1 for OS 8/9)
    u16 flags          bit0 = shared click-mask (one mask for all frames)
    u32 -              (skip)
    u16 height
    u16 width
    u16 -              (rowBytes-ish; not trusted — depth is derived from size)
    u16 -              (depth-ish)
    u32 -
    u16 clutId         resource id of the `clut` this pixmap indexes (for <=8-bit)
    u16 count          number of frames (states), stacked vertically in the data

  1-bit click mask:  maskRowBytes = ((width+15)//16)*2;  maskSize = maskRowBytes*height,
                     ×count unless flags bit0 (shared).  mask bit 1 = opaque.
  Pixels:            `count` frames; each row is Mac-aligned rowBytes = ((width*depth+15)//16)*2.
                     depth ∈ {1,4,8,16,32} is DERIVED (the value where rowBytes*height == frameBytes):
                       4/8  = indexed into `clut` clutId   (16 / 256 colours)
                       16   = RGB555 big-endian
                       32   = (x,R,G,B) bytes

MIT (c) 2026 Brad Hawthorne <brad@aii.gs> (code).
"""
import struct
from PIL import Image
import ksimport

DEPTHS = (32, 16, 8, 4, 2, 1)
_GREY = {d: [i * 255 // ((1 << d) - 1) for i in range(1 << d)] for d in (1, 2, 4)}  # ramp fallback


def theme_cluts(fork):
    """Build {clutId: {index:(r,g,b)}} from a parsed theme fork's 'clut' resources."""
    out = {}
    for rid, _, d in fork.get("clut", []):
        out[rid] = {v: (int(h[1:3], 16), int(h[3:5], 16), int(h[5:7], 16))
                    for v, h in ksimport.parse_color_table(d)}
    return out


def _row_bytes(width, depth):
    return ((width * depth + 15) // 16) * 2


def _match_depth(eff_w, height, fb):
    """Find (depth, rowBytes) such that rowBytes*height == fb, where rowBytes is the minimum bytes
    for eff_w pixels at depth, padded to a 2- OR 4-byte boundary (both occur in the wild). Highest
    depth (least padding) wins. Returns (depth, rb) or None."""
    if height <= 0 or fb % height:
        return None
    rb = fb // height
    if rb <= 0 or rb % 2:
        return None
    for depth in DEPTHS:
        min_rb = (eff_w * depth + 7) // 8
        if min_rb <= rb < min_rb + 4:        # exact, or padded to 2/4 bytes
            return depth, rb
    return None


def decode_pxm(d, cluts=None):
    """Decode pxm# bytes -> list of RGBA PIL.Image frames (one per state). cluts: {id:{idx:rgb}}."""
    if len(d) < 24:
        return []
    version, flags = struct.unpack_from(">HH", d, 0)
    height, width = struct.unpack_from(">HH", d, 8)
    clut_id, count = struct.unpack_from(">H", d, 20)[0], struct.unpack_from(">H", d, 22)[0]
    if not (0 < width <= 1024 and 0 < height <= 1024 and 0 < count <= 64):
        return []
    # The (mask, frame-layout) convention varies: flags bit0 = shared mask; frames are usually
    # stacked, but some pieces are a SINGLE image, and animation/state sheets store `count` frames
    # laid HORIZONTALLY (so the header's width = frameW*count). Try the plausible combos —
    # candidate frame width = full width, or width/count for a horizontal sprite-sheet.
    shared0 = bool(flags & 1)
    widths = [width] + ([width // count] if (count > 1 and width % count == 0) else [])
    chosen = None
    for eff_w in widths:
        mask_rb = ((eff_w + 15) // 16) * 2
        for mask_shared in (shared0, True, False):
            for nframes in (count, 1):
                mask_total = mask_rb * height * (1 if mask_shared else nframes)
                body = len(d) - 24 - mask_total
                if body <= 0 or body % nframes:
                    continue
                fb = body // nframes
                md = _match_depth(eff_w, height, fb)
                if md and 24 + mask_total + nframes * fb <= len(d):
                    chosen = (eff_w, mask_rb, mask_shared, nframes, mask_total, fb, md[0], md[1])
                    break
            if chosen:
                break
        if chosen:
            break
    if not chosen:
        return []
    eff_w, mask_rb, mask_shared, nframes, mask_total, frame_bytes, depth, rb = chosen
    pix0 = 24 + mask_total
    n = len(d)
    pal = (cluts or {}).get(clut_id) or (cluts or {}).get(2000) or {}
    frames = []
    for f in range(nframes):
        im = Image.new("RGBA", (eff_w, height), (0, 0, 0, 0))
        px = im.load()
        for y in range(height):
            row = pix0 + f * frame_bytes + y * rb
            mrow = 24 + (0 if mask_shared else f * mask_rb * height) + y * mask_rb
            for x in range(eff_w):
                if depth == 16:
                    o = row + x * 2
                    if o + 1 >= n: continue
                    v = (d[o] << 8) | d[o + 1]
                    c = (((v >> 10) & 31) * 255 // 31, ((v >> 5) & 31) * 255 // 31, (v & 31) * 255 // 31)
                elif depth == 32:
                    o = row + x * 4
                    if o + 3 >= n: continue
                    c = (d[o + 1], d[o + 2], d[o + 3])           # (x,R,G,B)
                else:                                            # indexed 1/2/4/8-bit (high bits first)
                    ppb = 8 // depth
                    o = row + x // ppb
                    if o >= n: continue
                    idx = (d[o] >> (8 - depth - (x % ppb) * depth)) & ((1 << depth) - 1)
                    if idx in pal:
                        c = pal[idx]
                    elif depth in _GREY:                         # no clut entry -> grey ramp
                        g = _GREY[depth][idx]; c = (g, g, g)
                    else:
                        c = (255, 0, 255)
                mo = mrow + x // 8
                opaque = ((d[mo] >> (7 - (x & 7))) & 1) if mo < n else 1
                px[x, y] = (c[0], c[1], c[2], 255 if opaque else 0)
        frames.append(im)
    return frames


def decode_named(fork, name, cluts=None):
    for rid, n, d in fork.get("pxm#", []):
        if n == name:
            return decode_pxm(d, cluts or theme_cluts(fork))
    return []
