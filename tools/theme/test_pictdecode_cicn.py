#!/usr/bin/env python3
"""Regression tests for QuickDraw color-icon ('cicn') decoding with original
synthetic data: padded 1-bit rows, color-table indexing, and indexed depths.

MIT (c) 2026 Brad Hawthorne <brad@aii.gs>.
"""
import os, struct, sys, types, unittest

sys.dont_write_bytecode = True
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))

# The decoder itself needs Pillow, which CI may not install. Without it, keep
# running every assertion against the exact pixel bytes the decoder produces.
try:
    from PIL import Image  # noqa: F401
except ModuleNotFoundError as exc:
    if exc.name not in ("PIL", "PIL.Image"):
        raise

    class _RawImage:
        def __init__(self, mode, size, data):
            self.mode, self.size = mode, size
            self.width, self.height = size
            self._data = bytes(data)
            expected = size[0] * size[1] * len(mode)
            if len(self._data) != expected:
                raise ValueError("wrong image data length")

        def tobytes(self):
            return self._data

    pil = types.ModuleType("PIL")
    image = types.ModuleType("PIL.Image")
    image.frombytes = _RawImage
    pil.Image = image
    sys.modules["PIL"] = pil
    sys.modules["PIL.Image"] = image

import pictdecode


WHITE = (255, 255, 255)
RED = (220, 30, 40)
GREEN = (20, 180, 60)
BLUE = (30, 50, 210)
COLORS = [WHITE, RED, GREEN, BLUE]


def pack_rows(pixels, depth, rowbytes, padding=0xA5):
    out = bytearray()
    for row in pixels:
        needed = (len(row) * depth + 7) // 8
        data = bytearray([0] * needed + [padding] * (rowbytes - needed))
        for x, value in enumerate(row):
            bit = x * depth
            data[bit // 8] |= value << (8 - depth - bit % 8)
        out += data
    return bytes(out)


def color_table(entries, flags=0):
    data = struct.pack(">IHH", 0, flags, len(entries) - 1)
    for value, rgb in entries:
        data += struct.pack(">HHHH", value, rgb[0] * 257, rgb[1] * 257, rgb[2] * 257)
    return data


def pixmap(w, h, depth, rb, table=0):
    data = struct.pack(">IHhhhh", 0, rb | 0x8000, 0, 0, h, w)
    data += struct.pack(">HHIIIHHHHIII", 0, 0, 0, 72 << 16, 72 << 16,
                        0, depth, 1, depth, 0, table, 0)
    assert len(data) == 50
    return data


def make_cicn(depth=4, w=13, h=4, indices=None, mask=None, mask_rb=None,
              bw_rb=None, pixel_pad=0, entries=None, ct_flags=0,
              mask_flags=0, bw_flags=0):
    if mask_rb is None:
        mask_rb = (w + 7) // 8
    if bw_rb is None:
        bw_rb = (w + 7) // 8
    pm_rb = (w * depth + 7) // 8 + pixel_pad
    bounds = struct.pack(">hhhh", 0, 0, h, w)

    def bitmap(rb, flags):
        return struct.pack(">IH", 0, rb | flags) + bounds

    header = pixmap(w, h, depth, pm_rb) + bitmap(mask_rb, mask_flags)
    header += bitmap(bw_rb, bw_flags) + struct.pack(">I", 0)
    assert len(header) == 82
    mask_data = b"" if mask_rb == 0 else pack_rows(mask, 1, mask_rb, 0xFF)
    bw_data = b"" if bw_rb == 0 else pack_rows(
        [[1 - v for v in row] for row in mask], 1, bw_rb, 0x5A)
    return (header + mask_data + bw_data + color_table(entries, ct_flags)
            + pack_rows(indices, depth, pm_rb))


def rgba(entries_map, indices, mask):
    out = bytearray()
    for y, row in enumerate(indices):
        for x, idx in enumerate(row):
            out += bytes(entries_map.get(idx, (0, 0, 0)))
            out.append(255 if mask is None or mask[y][x] else 0)
    return bytes(out)


class CicnDecodeTests(unittest.TestCase):
    def setUp(self):
        self.w, self.h = 13, 4
        self.entries = list(enumerate(COLORS))
        self.indices = [[(x + y) % 4 for x in range(self.w)] for y in range(self.h)]
        self.mask = [[int((x + 2 * y) % 5 < 3) for x in range(self.w)]
                     for y in range(self.h)]

    def check(self, data, expected, size=None):
        img = pictdecode.cicn_png(data)
        self.assertIsNotNone(img)
        self.assertEqual(img.mode, "RGBA")
        self.assertEqual(img.size, size or (self.w, self.h))
        self.assertEqual(img.tobytes(), expected)

    def build(self, **kw):
        args = dict(depth=4, w=self.w, h=self.h, indices=self.indices,
                    mask=self.mask, entries=self.entries)
        args.update(kw)
        return make_cicn(**args)

    def test_unpadded_mask(self):
        self.check(self.build(), rgba(dict(self.entries), self.indices, self.mask))

    def test_padded_mask_rows(self):
        for mask_rb in (3, 4, 6):
            with self.subTest(mask_rb=mask_rb):
                self.check(self.build(mask_rb=mask_rb, bw_rb=8, pixel_pad=3),
                           rgba(dict(self.entries), self.indices, self.mask))

    def test_odd_width_mask_padded_to_word(self):
        # Three pixels need one byte; QuickDraw stores the row as a two-byte word.
        mask = [[1, 0, 1], [0, 1, 0], [1, 1, 0]]
        indices = [[0, 1, 2], [3, 2, 1], [0, 3, 3]]
        data = make_cicn(depth=8, w=3, h=3, indices=indices, mask=mask,
                         mask_rb=2, bw_rb=2, entries=self.entries)
        self.check(data, rgba(dict(self.entries), indices, mask), (3, 3))

    def test_absent_mask_is_opaque(self):
        self.check(self.build(mask_rb=0, bw_rb=4),
                   rgba(dict(self.entries), self.indices, None))

    def test_monochrome_rowbytes_ignore_flag_bits(self):
        # Mask and black-and-white bitmap use different strides and flag bits.
        for flags in (0x4000, 0x8000, 0xC000):
            with self.subTest(flags=hex(flags)):
                data = self.build(mask_rb=4, bw_rb=6, mask_flags=flags,
                                  bw_flags=flags)
                self.check(data, rgba(dict(self.entries), self.indices, self.mask))

    def test_device_color_table_uses_table_order(self):
        # Every value differs from its position; the last value is beyond the table.
        entries = [(3, WHITE), (0, RED), (1, GREEN), (200, BLUE)]
        data = self.build(entries=entries, ct_flags=0x8000, mask_rb=4)
        self.check(data, rgba(dict(enumerate(COLORS)), self.indices, self.mask))

    def test_indexed_color_table_uses_values(self):
        entries = [(3, WHITE), (0, RED), (1, GREEN), (2, BLUE)]
        for flags in (0, 0x4000):
            with self.subTest(flags=hex(flags)):
                self.check(self.build(entries=entries, ct_flags=flags),
                           rgba(dict(entries), self.indices, self.mask))

    def test_sparse_color_table(self):
        entries = [(255, RED), (17, GREEN)]
        indices = [[(255, 17, 0)[x % 3] for x in range(self.w)]
                   for _ in range(self.h)]
        data = self.build(depth=8, indices=indices, entries=entries)
        self.check(data, rgba({255: RED, 17: GREEN}, indices, self.mask))

    def test_two_bit_pixels(self):
        entries = list(enumerate(COLORS))
        # Literal encoding of 0,1,2,3,3,2,1 -> 00 01 10 11 | 11 10 01 -
        indices = [[0, 1, 2, 3, 3, 2, 1], [3, 3, 2, 2, 1, 1, 0]]
        mask = [[1, 1, 0, 1, 0, 1, 1], [0, 1, 1, 1, 1, 0, 1]]
        data = make_cicn(depth=2, w=7, h=2, indices=indices, mask=mask,
                         mask_rb=2, bw_rb=2, pixel_pad=2, entries=entries)
        pixel_start = len(data) - 8
        self.assertEqual(data[pixel_start:pixel_start + 2], bytes([0x1B, 0xE4]))
        self.check(data, rgba(dict(entries), indices, mask), (7, 2))

    def test_all_supported_depths(self):
        for depth in (1, 2, 4, 8):
            with self.subTest(depth=depth):
                count = 1 << depth
                entries = [(k, (k * 3 % 256, (k * 5 + 1) % 256, 200 - k % 100))
                           for k in range(count)]
                indices = [[(x * 7 + y * 3) % count for x in range(self.w)]
                           for y in range(self.h)]
                data = self.build(depth=depth, indices=indices, entries=entries,
                                  mask_rb=4, bw_rb=2, pixel_pad=1)
                self.check(data, rgba(dict(entries), indices, self.mask))

    def test_duplicate_color_entries_last_wins(self):
        entries = self.entries + [(1, BLUE)]
        self.check(self.build(entries=entries),
                   rgba({0: WHITE, 1: BLUE, 2: GREEN, 3: BLUE},
                        self.indices, self.mask))

    def test_truncated_resources(self):
        self.assertIsNone(pictdecode.cicn_png(b""))
        self.assertIsNone(pictdecode.cicn_png(bytes(81)))
        self.assertIsNone(pictdecode.cicn_png(self.build()[:85]))

    def test_pict_and_ppat_use_stored_rows(self):
        # PICT and ppat already honored the stored rowBytes; keep it that way.
        w, h = 13, 2
        rows = [[int((x + y) % 3 == 0) for x in range(w)] for y in range(h)]
        bounds = struct.pack(">hhhh", 0, 0, h, w)
        mono = pack_rows(rows, 1, 4)
        bits = struct.pack(">H", 4) + bounds + bounds + bounds + struct.pack(">h", 0) + mono
        pict = struct.pack(">H", 0) + bounds + struct.pack(">HHH", 0x0011, 0x02FF, 0x0090)
        pict += bits + struct.pack(">H", 0x00FF)
        img = pictdecode.to_image(pict)
        self.assertIsNotNone(img)
        expected = bytes(c for row in rows for v in row
                         for c in ((0, 0, 0) if v else WHITE))
        self.assertEqual(img.tobytes(), expected)

        # Indexed PICT, PackBits-compressed because rowBytes >= 8.
        packed_rows = [[0, 1, 2, 3] * 3 + [1], [3, 2, 1, 0] * 3 + [2]]
        pal = list(enumerate(COLORS))
        idx_pix = struct.pack(">H", 16 | 0x8000) + bounds
        idx_pix += pixmap(w, h, 8, 16)[14:] + color_table(pal)
        idx_pix += bounds + bounds + struct.pack(">h", 0)
        for row in pack_iter(packed_rows, 8, 16):
            idx_pix += bytes([17, 15]) + row   # 17-byte chunk: one 16-byte literal run
        pict2 = struct.pack(">H", 0) + bounds + struct.pack(">HHH", 0x0011, 0x02FF, 0x0098)
        img = pictdecode.to_image(pict2 + idx_pix + struct.pack(">H", 0x00FF))
        self.assertIsNotNone(img)
        self.assertEqual(img.tobytes(),
                         bytes(c for row in packed_rows for v in row for c in COLORS[v]))

        indices = [[0, 1, 2], [3, 1, 0]]
        table = color_table(pal)
        data_off = 78 + len(table)
        pat = struct.pack(">HIII", 1, 28, data_off, 0) + bytes(14)
        self.assertEqual(len(pat), 28)
        ppat = pat + pixmap(3, 2, 8, 6, 78) + table + pack_rows(indices, 8, 6)
        img = pictdecode.ppat_png(ppat)
        self.assertIsNotNone(img)
        self.assertEqual(img.tobytes(),
                         bytes(c for row in indices for v in row for c in COLORS[v]))


def pack_iter(pixels, depth, rowbytes):
    data = pack_rows(pixels, depth, rowbytes)
    return [data[i:i + rowbytes] for i in range(0, len(data), rowbytes)]


if __name__ == "__main__":
    unittest.main(verbosity=2)
