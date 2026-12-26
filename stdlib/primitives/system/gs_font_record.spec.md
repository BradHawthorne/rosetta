# prim.system.gs_font_record — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.system.gs_font_record`
**TAGS:** `{level: structural, form: spec-only}`  **DOMAIN:** `graphics/`

> MODE-S owned-redrawn distillation (GS/OS 6.0.1). No Apple code copied.

## ALGORITHM

A IIgs bitmap font is a self-describing blob: a IIgs-specific header whose first word is the offset (in words) to the embedded Mac-format FontRec; that FontRec gives the character range (firstChar..lastChar), the strike geometry (rowWords -> rowBytes, chHeight, fRectMax) and the WORD offset (owTLoc) to the offset/width table; the strike bitmap, a location table (per-char start column), and the offset/width table follow. To address a glyph: deref the font handle, follow offset-to-Mac to FontRec, compute strikePtr=FontRec+FStrike, locTPtr=owTPtr-tableLength, owTPtr=FontRec+FLength+ (highOwTLoc|owTLoc)*2. The format EVOLVED additively: v1.01 header=12 bytes, v1.02 header=14 bytes adding highOwTLoc (the high word of the owTLoc offset) so strikes can exceed 64K; readers detect version by the bytes-returned from GetFontLore (cmp #14) and zero-fill the missing field for old fonts -> backward compatible by construction.

## DATA MODEL

the full field equate set (O_*, F* offsets) + o_FL* font-lore fields; NormalHeadLength 12/14; owTLoc word-offset; the missing-symbol sentinel owMSVal=-1 in the offset/width table.

## INVARIANTS

- the header is ADDITIVE-VERSIONED: v1.02 appended highOwTLoc; a v1.01 reader ignores it, a v1.02 reader zero-fills it for v1.01 fonts (cmp #14 / NoHighOffset stz hiOwTOffset) -> never subtractive, exemplary compat.
- owTLoc is a WORD count doubled by asl ('ignoring the high bit entirely') -> the bit-15 carry into highOwTLoc must be propagated (the 6-Jan-91 + 21-Apr-91 DAL bugs were exactly the lost carry).
- owMSVal=-1 marks an in-range MISSING glyph in the offset/width table (distinct from out-of-range).
- the embedded Mac FontRec is reused verbatim -> cross-format compatibility with Mac fonts is structural, not converted.

## EVIDENCE

the O_*/F*/o_FL* equates + CalcFontPtrs/SetUp2Bufs pointer arithmetic + the v1.02 cmp#14 detection in scale.asm; dated invariants 4-Oct-88 SMD (14-byte header), 6-Jan-91/21-Apr-91 DAL (owTLoc carry).

## PROVENANCE

GS/OS 6.0.1 FontMgr scale.asm font equates — Bennet Marks, Sue Dumont, Dave Lyons. (c)Apple 1987-1991. occ.1. MODE-S, owned-redrawn (offsets re-derived).

## IMPL (LAYER 2)

- **form**: spec-only
- **note**: a pascal/C record interface on demand; the frozen-additive layout the renderer/scaler/cache share.

---
