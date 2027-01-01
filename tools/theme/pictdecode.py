"""Vendored QuickDraw PICT -> PIL.Image decoder (from the resource-extraction toolchain).

Best-effort: handles the common image-bearing opcodes (BitsRect / PackBitsRect /
DirectBitsRect; indexed 1/2/4/8-bit, direct 16/32-bit incl. packType 1/2/3/4) and skips a
512-byte PICT-file header. Vector-only / unhandled PICTs return None. Never raises.

Kept in sync with the sibling PICT decoder in the extraction toolchain. MIT (c) 2026 Brad Hawthorne <brad@aii.gs>.
"""
import struct, io
from PIL import Image

def _packbits(src, i, expected):
    out = bytearray()
    while i < len(src) and len(out) < expected:
        n = src[i]; i += 1
        if n == 128:
            continue
        elif n < 128:
            c = n + 1; out += src[i:i+c]; i += c
        else:
            c = 257 - n
            if i < len(src): out += bytes([src[i]]) * c
            i += 1
    return bytes(out[:expected]), i

def _read_rows(d, i, rowbytes, height):
    """Return (list-of-row-bytes, new_index). rowbytes = low 14 bits."""
    rows = []
    if rowbytes < 8:
        for _ in range(height):
            rows.append(d[i:i+rowbytes]); i += rowbytes
        return rows, i
    for _ in range(height):
        if rowbytes > 250:
            cnt, = struct.unpack_from('>H', d, i); i += 2
        else:
            cnt = d[i]; i += 1
        row, _ = _packbits(d[i:i+cnt], 0, rowbytes); i += cnt
        rows.append(row)
    return rows, i

def _packbits_words(src, expected):
    """PackBits whose repeat/literal UNIT is a 16-bit word (PICT DirectBits packType 3)."""
    out = bytearray(); i = 0
    while i < len(src) and len(out) < expected:
        n = src[i]; i += 1
        if n == 128:
            continue
        if n < 128:                              # literal run of (n+1) words
            c = (n + 1) * 2; out += src[i:i+c]; i += c
        else:                                    # repeat next word (257-n) times
            out += bytes(src[i:i+2]) * (257 - n); i += 2
    return bytes(out[:expected])

def _read_packed_rows(d, i, rb, h, expected, packed, word):
    """Generic DirectBits row reader: `expected` bytes/row, optionally PackBits-compressed
    (byte- or word-wise). Length prefix is 2 bytes when rb>250 else 1."""
    rows = []
    if not packed:
        for _ in range(h):
            rows.append(d[i:i+expected]); i += expected
        return rows, i
    for _ in range(h):
        if rb > 250:
            cnt, = struct.unpack_from('>H', d, i); i += 2
        else:
            cnt = d[i]; i += 1
        chunk = d[i:i+cnt]; i += cnt
        rows.append(_packbits_words(chunk, expected) if word else _packbits(chunk, 0, expected)[0])
    return rows, i

def _color_table(d, i, sparse=False):
    """Read a ColorTable. Device tables index by position; others by each entry's value.
    sparse=True returns a dict that keeps every index and tolerates a truncated table,
    preserving the cicn decoder's support for sparse pixel values."""
    ctSeed, ctFlags, ctSize = struct.unpack_from('>IHH', d, i); i += 8
    n = ctSize + 1
    pal = {} if sparse else [None] * n
    for k in range(n):
        if sparse and i + 8 > len(d):
            break
        val, r, g, b = struct.unpack_from('>HHHH', d, i); i += 8
        idx = k if (ctFlags & 0x8000) else val
        if sparse or 0 <= idx < n:
            pal[idx] = (r >> 8, g >> 8, b >> 8)
    if sparse:
        return pal, i
    return [c or (0, 0, 0) for c in pal], i

def _indexed_image(rows, w, h, depth, pal):
    px = bytearray(w*h*3)
    for y in range(min(h, len(rows))):
        row = rows[y]
        for x in range(w):
            if depth == 8:
                idx = row[x] if x < len(row) else 0
            elif depth == 4:
                b = row[x>>1] if (x>>1) < len(row) else 0
                idx = (b >> 4) if (x & 1) == 0 else (b & 0xf)
            elif depth == 2:
                b = row[x>>2] if (x>>2) < len(row) else 0
                idx = (b >> (6 - 2*(x & 3))) & 3
            else:  # 1
                b = row[x>>3] if (x>>3) < len(row) else 0
                idx = (b >> (7 - (x & 7))) & 1
            r, g, bl = pal[idx] if idx < len(pal) else (0, 0, 0)
            o = (y*w + x)*3; px[o]=r; px[o+1]=g; px[o+2]=bl
    return Image.frombytes('RGB', (w, h), bytes(px))

def _mono_image(rows, w, h):
    px = bytearray(w*h*3)
    for y in range(min(h, len(rows))):
        row = rows[y]
        for x in range(w):
            b = row[x>>3] if (x>>3) < len(row) else 0
            on = (b >> (7 - (x & 7))) & 1
            v = 0 if on else 255
            o = (y*w + x)*3; px[o]=px[o+1]=px[o+2]=v
    return Image.frombytes('RGB', (w, h), bytes(px))

def _direct_image(rows, w, h, layout, cmpCount):
    """layout: 'rgb16' (2B/px RGB555) | 'planar' (R-plane,G-plane,B-plane[,after A]) |
    'chunky3' (RGB) | 'chunky4' (ARGB, skip A)."""
    px = bytearray(w*h*3)
    for y in range(min(h, len(rows))):
        row = rows[y]; ln = len(row)
        if layout == 'rgb16':
            for x in range(w):
                if 2*x+1 >= ln: break
                v = (row[2*x] << 8) | row[2*x+1]
                o = (y*w + x)*3
                px[o]=((v>>10)&31)<<3; px[o+1]=((v>>5)&31)<<3; px[o+2]=(v&31)<<3
        elif layout == 'planar':
            base = w if cmpCount == 4 else 0     # cmpCount 4 -> alpha plane first, skip it
            for x in range(w):
                o = (y*w + x)*3
                px[o]   = row[base + x]       if base + x       < ln else 0
                px[o+1] = row[base + w + x]   if base + w + x   < ln else 0
                px[o+2] = row[base + 2*w + x] if base + 2*w + x < ln else 0
        elif layout == 'chunky3':
            for x in range(w):
                o = (y*w + x)*3
                px[o]   = row[3*x]   if 3*x   < ln else 0
                px[o+1] = row[3*x+1] if 3*x+1 < ln else 0
                px[o+2] = row[3*x+2] if 3*x+2 < ln else 0
        else:  # 'chunky4' ARGB, skip the alpha byte
            for x in range(w):
                o = (y*w + x)*3
                px[o]   = row[4*x+1] if 4*x+1 < ln else 0
                px[o+1] = row[4*x+2] if 4*x+2 < ln else 0
                px[o+2] = row[4*x+3] if 4*x+3 < ln else 0
    return Image.frombytes('RGB', (w, h), bytes(px))

def _decode_bits(d, i, opcode):
    direct = opcode in (0x9A, 0x9B)
    has_rgn = opcode in (0x91, 0x99, 0x9B)
    if direct:
        i += 4                                   # pmBaseAddr (ignored)
    rowBytes, = struct.unpack_from('>H', d, i); i += 2
    is_pixmap = bool(rowBytes & 0x8000) or direct
    rb = rowBytes & 0x3FFF
    top, left, bot, right = struct.unpack_from('>hhhh', d, i); i += 8
    w = right - left; h = bot - top
    if w <= 0 or h <= 0 or w > 4096 or h > 4096:
        return None, i
    pixelSize = 1; cmpCount = 1; pal = None; packType = 0
    if is_pixmap:
        (pmVersion, packType, packSize, hRes, vRes, pixelType,
         pixelSize, cmpCount, cmpSize, planeBytes, pmTable, pmReserved
         ) = struct.unpack_from('>HHIIIHHHHIII', d, i); i += 36
    if is_pixmap and not direct:
        pal, i = _color_table(d, i)              # indexed has a color table
    # srcRect, dstRect, mode
    i += 8 + 8 + 2
    if has_rgn:
        rgnSize, = struct.unpack_from('>H', d, i); i += rgnSize
    try:
        if direct:
            cc = cmpCount if cmpCount in (3, 4) else 3
            if pixelSize == 16:                              # RGB555, word-wise PackBits
                layout='rgb16'; expected=w*2; packed=(rb>=8 and packType!=1); word=True
            elif packType == 2:                              # uncompressed, pad byte dropped
                layout='chunky3'; expected=w*3; packed=False; word=False
            elif packType == 4 or (packType == 0 and rb >= 8):  # planar, byte-wise PackBits
                layout='planar'; expected=w*cc; packed=True; word=False
            else:                                            # unpacked chunky ARGB
                layout='chunky4'; expected=rb; packed=False; word=False
            rows, i = _read_packed_rows(d, i, rb, h, expected, packed, word)
            img = _direct_image(rows, w, h, layout, cc)
        elif not is_pixmap:
            rows, i = _read_rows(d, i, rb, h)
            img = _mono_image(rows, w, h)
        else:
            rows, i = _read_rows(d, i, rb, h)
            img = _indexed_image(rows, w, h, pixelSize, pal or [(0,0,0)])
    except Exception:
        return None, i
    return img, i

# opcode -> fixed data length, or sentinel string for variable
_LEN = {0x0000:0,0x0002:8,0x0003:2,0x0004:2,0x0005:2,0x0006:4,0x0007:4,0x0008:2,
        0x0009:8,0x000A:8,0x000B:4,0x000C:4,0x000D:2,0x000E:4,0x000F:4,0x0010:8,
        0x0015:2,0x0016:2,0x0017:0,0x0018:0,0x0019:0,0x001A:6,0x001B:6,0x001C:0,
        0x001D:6,0x001E:0,0x001F:6,0x0020:8,0x0021:4,0x0022:6,0x0023:2,
        0x0030:8,0x0031:8,0x0032:8,0x0033:8,0x0034:8,0x0035:8,0x0036:8,0x0037:8,
        0x0038:0,0x0039:0,0x003A:0,0x003B:0,0x003C:0,0x003D:0,0x003E:0,0x003F:0,
        0x0040:8,0x0041:8,0x0042:8,0x0043:8,0x0044:8,0x0045:8,0x0046:0,0x0047:0,
        0x0048:0,0x0049:0,0x004A:0,0x0050:8,0x0051:8,0x0052:8,0x0053:8,0x0054:8,
        0x0055:8,0x0056:0,0x0057:0,0x0058:8,0x0059:8,0x005A:8,0x005B:8,0x005C:8,
        0x005D:8,0x005E:0,0x005F:0,0x0060:12,0x0061:12,0x0068:4,0x0069:4,0x006A:4,
        0x00A0:2,0x0C00:24,0x0012:'pat',0x0013:'pat',0x0014:'pat'}

def to_image(d):
    """d = raw PICT resource bytes (no 512 header). Return PIL.Image or None."""
    try:
        if len(d) < 12:
            return None
        # PICT *file* (vs resource) has a 512-byte leading header; skip it. Detect by the
        # all-zero header (the Mac convention) or by finding the v2 version op at +512.
        if len(d) >= 524:
            if d[:512] == b"\x00" * 512:
                d = d[512:]
            else:
                o0, = struct.unpack_from(">H", d, 10)
                o5, = struct.unpack_from(">H", d, 522)
                if o0 != 0x0011 and o5 == 0x0011:
                    d = d[512:]
        i = 2 + 8                                # picSize + frame rect
        # version
        op, = struct.unpack_from('>H', d, i)
        if op == 0x0011:
            ver, = struct.unpack_from('>H', d, i+2)
            if ver == 0x02FF:                    # v2
                i += 4
                v2 = True
            else:                                # v1 (1-byte opcodes)
                return _v1(d, i)
        else:
            return _v1(d, i)
        while i + 2 <= len(d):
            op, = struct.unpack_from('>H', d, i); i += 2
            if op == 0x00FF:
                break
            if op in (0x0090, 0x0091, 0x0098, 0x0099, 0x009A, 0x009B):
                img, i = _decode_bits(d, i, op & 0xff)
                if img is not None:
                    return img
                return None
            if op == 0x0001:                     # clip region
                sz, = struct.unpack_from('>H', d, i); i += sz
                continue
            if op == 0x00A1:                     # long comment
                kind, sz = struct.unpack_from('>HH', d, i); i += 4 + sz
                if sz & 1: i += 1
                continue
            if op in (0x8200, 0x8201):           # QuickTime: handled elsewhere
                return None
            L = _LEN.get(op)
            if L is None:
                return None                      # unknown -> give up (raw fallback)
            if L == 'pat':
                i += 1 + 8 if d[i] == 1 else 1   # patType then 8-byte pat
                continue
            i += L
            if L & 1: i += 1                      # even alignment
        return None
    except Exception:
        return None

def _v1(d, i):
    try:
        while i + 1 <= len(d):
            op = d[i]; i += 1
            if op == 0xFF:
                break
            if op in (0x90, 0x91, 0x98, 0x99):
                img, _ = _decode_bits(d, i, op)
                return img
            if op == 0x01:
                sz, = struct.unpack_from('>H', d, i); i += sz; continue
            if op == 0x11:
                i += 1; continue
            if op == 0xA0:
                i += 2; continue
            if op == 0xA1:
                _, sz = struct.unpack_from('>HH', d, i); i += 4 + sz; continue
            v1len = {0x00:0,0x07:4,0x08:1,0x0E:4,0x0F:4,0x1E:0,0x03:2,0x0D:2,
                     0x20:8,0x21:4,0x22:6,0x30:8,0x40:8,0x50:8,0x68:4}
            L = v1len.get(op)
            if L is None:
                return None
            i += L
        return None
    except Exception:
        return None


def _bits_to_alpha(maskbytes, w, h, rb=None):
    if rb is None:
        rb = (w + 7) // 8
    a = bytearray(w * h)
    for y in range(h):
        for x in range(w):
            bi = y * rb + (x >> 3)
            byte = maskbytes[bi] if bi < len(maskbytes) else 0
            if byte & (0x80 >> (x & 7)):
                a[y * w + x] = 255
    return a


def cicn_png(d):
    """'cicn' (color icon) -> PIL RGBA (alpha from the embedded 1-bit mask). 1/2/4/8-bit."""
    try:
        if len(d) < 82:
            return None
        pm_rowbytes, = struct.unpack_from('>H', d, 4); pm_rowbytes &= 0x3fff
        t, l, bm, rt = struct.unpack_from('>hhhh', d, 6)
        pm_depth, = struct.unpack_from('>H', d, 4 + 2 + 8 + 2 + 2 + 4 + 4 + 4 + 2)  # pixelSize
        W = rt - l; H = bm - t
        # Each embedded BitMap (iconMask and iconBMap) has its own row stride.
        mask_rb, = struct.unpack_from('>H', d, 50 + 4); mask_rb &= 0x3fff
        bw_rb,   = struct.unpack_from('>H', d, 64 + 4); bw_rb &= 0x3fff
        if W <= 0 or H <= 0 or W > 256 or H > 256:
            return None
        p = 82
        mask = d[p:p + mask_rb * H]; p += mask_rb * H
        p += bw_rb * H                                          # bw bitmap (skip)
        if p + 8 > len(d):
            return None
        pal, p = _color_table(d, p, sparse=True)
        pix = d[p:p + pm_rowbytes * H]
        a = _bits_to_alpha(mask, W, H, mask_rb) if mask_rb else bytes([255] * (W * H))
        out = bytearray(W * H * 4)
        for y in range(H):
            for x in range(W):
                idx = _index_at(pix, y * pm_rowbytes, x, pm_depth)
                r, g, b = pal.get(idx, (0, 0, 0))
                o = (y * W + x) * 4
                out[o] = r; out[o+1] = g; out[o+2] = b; out[o+3] = a[y*W + x]
        return Image.frombytes('RGBA', (W, H), bytes(out))
    except Exception:
        return None


def _index_at(pix, rowoff, x, depth):
    if depth == 8:
        bi = rowoff + x;        return pix[bi] if bi < len(pix) else 0
    if depth == 4:
        bi = rowoff + (x >> 1); byte = pix[bi] if bi < len(pix) else 0
        return (byte >> 4) if (x & 1) == 0 else (byte & 0xf)
    if depth == 2:
        bi = rowoff + (x >> 2); byte = pix[bi] if bi < len(pix) else 0
        return (byte >> (6 - 2 * (x & 3))) & 3
    if depth == 1:
        bi = rowoff + (x >> 3); byte = pix[bi] if bi < len(pix) else 0
        return 1 if (byte & (0x80 >> (x & 7))) else 0
    return 0


def ppat_png(d):
    """'ppat' (pixel pattern) -> PIL RGB. Color types 1/2; the embedded PixMap is uncompressed."""
    try:
        if len(d) < 28:
            return None
        patType, = struct.unpack_from('>H', d, 0)
        if patType not in (1, 2):
            return None                                        # type 0 = old 1-bit only
        patMap,  = struct.unpack_from('>I', d, 2)
        patData, = struct.unpack_from('>I', d, 6)
        pm = patMap
        if pm + 50 > len(d):
            return None
        rowBytes, = struct.unpack_from('>H', d, pm + 4); rowBytes &= 0x3fff
        top, left, bot, right = struct.unpack_from('>hhhh', d, pm + 6)
        pixelSize, = struct.unpack_from('>H', d, pm + 32)
        pmTable,   = struct.unpack_from('>I', d, pm + 42)
        w = right - left; h = bot - top
        if w <= 0 or h <= 0 or w > 256 or h > 256:
            return None
        pal = {}
        ct = pmTable
        if ct + 8 <= len(d):
            ctSeed, ctFlags, ctSize = struct.unpack_from('>IHH', d, ct); ct += 8
            for _ in range(ctSize + 1):
                if ct + 8 > len(d):
                    break
                val, r, g, b = struct.unpack_from('>HHHH', d, ct); ct += 8
                pal[val] = (r >> 8, g >> 8, b >> 8)
        pix = d[patData:patData + rowBytes * h]
        out = bytearray(w * h * 3)
        for y in range(h):
            for x in range(w):
                r, g, b = pal.get(_index_at(pix, y * rowBytes, x, pixelSize), (0, 0, 0))
                o = (y * w + x) * 3; out[o] = r; out[o+1] = g; out[o+2] = b
        return Image.frombytes('RGB', (w, h), bytes(out))
    except Exception:
        return None
