# prim.graphics.shr_video_control — CANONICAL SPEC (the IIgs SHR hardware model: GrafOn/Off, SCB per-line control, CLUT palettes)

**CANONICAL PRIMITIVE:** `prim.graphics.shr_video_control`
**TAGS:** `{level: structural, form: spec-only}`  **DOMAIN:** `graphics/`

> MODE-S distillation of GS/OS 6.0.1 QuickDraw II env.asm (GrafOn/GrafOff/GetStandardSCB/InitColorTable/
> SetColorTable/GetColorTable/Set+GetColorEntry/Set+GetSCB/SetAllSCBs/ClearScreen/Get+SetMasterSCB + Table320/
> Table640). Owned-redrawn. THE IIgs Super-Hi-Res video-hardware programming model: enabling SHR, the per-scan-line
> Scan-line Control Byte (mode/palette/fill), and the 16×16 color look-up tables. NET-NEW. Directly relevant to the
> card's SHR emulation/decode (the snoop side reads exactly these registers).

## ALGORITHM / HARDWARE MODEL (language-neutral, owned-redrawn)

- **GrafOn/GrafOff**: set/clear bit 7 of NewVideo register `$E0C029` (in 8-bit native, bracketed by sep/rep) —
  enables SHR mode + linearizes the $2000-based screen memory.
- **SCB (Scan-line Control Byte)**: each of the 200 scan lines has a 1-byte control: bit7 = 320(0)/640(1) mode,
  bit5 = fill mode, bit4 = scan-line interrupt, bits0-3 = which of 16 palettes this line uses. SetSCB/GetSCB do one
  line; SetAllSCBs sets all 200; the MasterSCB (Get/SetMasterSCB) is the port's default SCB. The StandardSCB is
  the canonical default (320, palette 0).
- **CLUT (color look-up tables)**: 16 palettes × 16 entries × 1 word (RGB 4:4:4, `$0RGB`). InitColorTable fills a
  caller table with the standard 320 (Table320) or 640 (Table640) palette by mode; SetColorTable/GetColorTable
  move a whole 16-entry palette to/from hardware; SetColorEntry/GetColorEntry do one color. ClearScreen fills the
  screen with a color.
- All these touch the $E0/$E1 SHR registers + the screen bank; they are the hardware floor QuickDraw draws on top
  of (the slab/slice kernels write the linearized pixel bytes; this module controls how those bytes are
  interpreted: mode, palette, on/off).

## DATA MODEL

`$E0C029` (NewVideo, bit7 = SHR enable). SCB array (200 bytes, one per scan line) + MasterSCB. CLUT: 16 palettes ×
16 words. Table320/Table640 = the two standard palettes. MasterSCB bit7 = the global 320/640 selector the
edge_mask_setup + slab routines branch on. ColorTableSize = 32 bytes (16 words).

## INVARIANTS

- 320 = 4bpp 16-color, 4 pixels/byte; 640 = 2bpp but 4 dithered "colors" via palette tricks, 8 pixels/byte — the
  mode bit (SCB bit7 / MasterSCB bit7) is authoritative everywhere (edge_mask_setup, slab kernels, CLUT choice).
- A scan line's palette is bits0-3 of its SCB (1 of 16) — per-line palette is the SHR superpower (the per-line CLUT
  expansion the card exploits).
- GrafOn/Off bracket the 8-bit register access with sep/rep #$30 and restore long mode (the native-mode discipline).
- The 640 standard palette uses the dithered-color convention (the same table CallTable's Get640Colors
  consolidated, per DAL 24-Sep-90 — many managers had copies).
- CLUT entries are `$0RGB` 12-bit; the high nibble is reserved/zero.

## EVIDENCE

env.asm: GrafOn `ora >$E0C029 with bit7` / GrafOff `and #$7F`; GetStandardSCB returns StandardSCB; InitColorTable
branches `bit MasterSCB-1; bmi Do640` choosing Table320/Table640 to fill the caller's table; the Set/Get SCB/Color
entry points; ColorTableSize loops. CallTable consolidation note (Get640Colors/Set640Color, DAL) confirms the
640-palette table is the shared dithered-color table.

## PROVENANCE

GS/OS 6.0.1 QuickDraw II env.asm — QuickDraw II team; DAL (640-color consolidation). (c) Apple 1985-1990. occ. 1.
MODE-S; no Apple code copied. Cross-ref: this is the host-side PRODUCER of exactly the SHR state the card SNOOPS
(the bus-trace/$E1 SHR-write corpus) — a bidirectional-oracle touchpoint.

## IMPL (LAYER 2) — spec-only; the card already DECODES this (the snoop), host-emit on demand

The card's SHR decode consumes SCB+CLUT; an owned host-side env would re-emit these registers. spec-only first.

---
