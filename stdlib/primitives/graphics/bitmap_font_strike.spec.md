# prim.graphics.bitmap_font_strike — CANONICAL SPEC (the Apple bitmap-font strike: header + packed BitImage + LocTable + OWTable)

**CANONICAL PRIMITIVE:** `prim.graphics.bitmap_font_strike`
**TAGS:** `{level: structural, form: spec-only}`  **DOMAIN:** `graphics/`

> MODE-S distillation of GS/OS 6.0.1 QuickDraw II font.asm (SystemFont strike: the FontRec header + BitImage +
> LocTable + OWTable) + FONTEQUS (FontRec/FontLore field offsets). Owned-redrawn. THE bitmap-font data model QD2
> text rendering reads — the IIgs equivalent of the classic Mac NFNT/font strike. NET-NEW. The data peer of the
> (composed) text-draw path; central to the [[font-ip-redraw-own-format]] posture (glyph shapes aren't
> copyrightable; the FORMAT redrawn into our owned bitmap strike is owned IP).

## DATA MODEL (the FontRec / font strike — owned-redrawn layout)

```
FontRec header (words):
  FontType     font format flags ($9001 = the strike type)
  FirstChar    first char code present (e.g. $0000)
  LastChar     last char code present (e.g. $00FF)
  WidMax       max glyph advance width
  KernMax      max negative kern (left bearing, may be negative)
  nDescent     negative of the descent (a font-global)
  fRectWidth   the font rectangle width (max glyph cell width)
  fRectHeight  the font rectangle height (the strike's pixel height — all glyphs share it)
  owTLoc       offset (words) from this field to the OWTable
  ascent       baseline-to-top
  descent      baseline-to-bottom
  leading      extra inter-line space
  RowWords     width of the BitImage in WORDS (the strike is one wide bitmap, RowWords*16 px wide)

BitImage:  fRectHeight scan lines, each RowWords words = ALL glyphs laid side-by-side in one bitmap.
LocTable:  (LastChar-FirstChar+3) words. LocTable[c] = the X bit-offset of char c's left edge into the BitImage.
           Char c's pixel WIDTH in the strike = LocTable[c+1] - LocTable[c]. A zero-width entry = a missing glyph
           (renders as the missing-char box, the entry after LastChar).
OWTable:   (LastChar-FirstChar+3) words. OWTable[c] = high byte: offset (left side bearing); low byte: logical
           advance width. $FFFF = a missing glyph. This drives kerning + advance (the "offset/width" table).
```

FontRec/FontLore/RefFont field offsets (FONTEQUS): rfFamNum/rfStyle/rfSize/rfFBRExtent (the font-reference record);
o_FLFamNum/Style/Size/Version/MaxWd/FBRXtent (the font-lore summary); o_FamNum/MaxWd (the in-font fields).

## ALGORITHM (how a glyph is drawn)

To draw char c: width = LocTable[c+1]-LocTable[c]; the glyph is the `width`-bit-wide column of the BitImage
starting at bit LocTable[c], `fRectHeight` rows tall; blit it (via shifted_slice_blit, since the column start is a
sub-word bit offset) to the pen position; advance the pen by OWTable[c].low (+ char/space extra). The whole strike
is ONE bitmap so glyph access is a sub-word column extract — exactly what word_pixel_shift + shifted_slice_blit
were built for.

## INVARIANTS

- All glyphs share ONE fRectHeight (the strike is a fixed-height band) — a glyph is a vertical column slice of the
  BitImage; there is no per-glyph height.
- LocTable has LastChar-FirstChar+2 real entries PLUS a sentinel after LastChar (so width = next-offset works for
  the last char) PLUS the missing-char entry — off-by-one in the table breaks the last/missing glyph.
- OWTable $FFFF marks a missing glyph -> render the missing-char box.
- owTLoc is the SELF-RELATIVE word offset to the OWTable (a font is relocatable; tables are reached by offset from
  a header field, not absolute).
- Glyph width = LocTable difference, NOT OWTable (OWTable.low is the ADVANCE, which may differ from the inked
  width — kerning); the strike column width vs the advance width is the classic distinction.
- Char codes outside [FirstChar,LastChar] map to the missing-char glyph.

## EVIDENCE

font.asm SystemFont: the FontRec header `DC.W $9001 (FontType) / $0000 (FirstChar) / $00FF (LastChar) / $000C
(WidMax) / $0000 (KernMax) / $FFFF (nDescent) / $000A (fRectWidth) / $0008 (fRectHeight) / $032F (owTLoc) / $0007
(ascent) / $0001 (descent) / $0001 (leading) / $0045 (RowWords)`; then `* BitImage:` (the packed strike DC.B
block, RowWords=$45 words wide), `* LocTable:` (per-char word offsets), `* OWTable:`. FONTEQUS gives the FontRec/
Lore/Ref field offsets.

## PROVENANCE

GS/OS 6.0.1 QuickDraw II font.asm/FONTEQUS — QuickDraw II team. (c) Apple 1985-1987. occ. 1. MODE-S; no Apple code
copied. The GLYPH SHAPES are not redistributed; this is the FORMAT spec (the redrawn-own-format posture).

## IMPL (LAYER 2) — spec-only; `graphics/qd_fontrec.h` struct + a strike accessor on demand

The strike model is a layout; a `qd_fontrec.h` + `glyph_column(font, c) -> (bit_offset, width, height)` accessor
on demand. spec-only first.

---
