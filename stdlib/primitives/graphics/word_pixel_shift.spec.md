# prim.graphics.word_pixel_shift — CANONICAL SPEC (the 0-15-bit raster-word shifter, in/stay pair)

**CANONICAL PRIMITIVE:** `prim.graphics.word_pixel_shift`
**TAGS:** `{level: kernel, form: asm}`  **DOMAIN:** `graphics/`

> MODE-S distillation of GS/OS 6.0.1 QuickDraw II shifts.asm (ShiftStay/xShiftStay + ShiftOut/xShiftOut).
> Owned-redrawn. The sub-word bit-alignment shifter that lets a blit move a source whose pixel column is not a
> multiple of the word width (the unaligned-copy enabler). NET-NEW. Consumed by `prim.graphics.shifted_slice_blit`
> and the cursor pre-shift (`prim.graphics.saveunder_cursor`). A SHIFT-DISTANCE jump table = a `call_dispatch`
> sibling (code-table trampoline) — BUMP `prim.io.call_dispatch` occ, but the per-distance hand-optimized shifters
> are a UNIQUE graphics kernel.

## ALGORITHM (language-neutral, owned-redrawn)

A source raster word must be shifted right by 0..15 pixel-positions and split into two contributions to the
destination: the bits that **stay** in the current destination word, and the bits that **shift out** into the next
destination word. Two entry points, both indexed by `HowFarToShift` (0..15, ×2 = a word jump-table index):

- **ShiftStay(word) -> word**: returns the part of `word`, shifted right by d, that remains in the SAME destination
  word — masked so only the in-word bits survive.
- **ShiftOut(word) -> word**: returns the part of `word` that has shifted OUT of the current word into the next —
  i.e. the carry contribution to be OR'd into the next destination word.

For each distance d, the routine is HAND-OPTIMIZED to the cheapest 65816 sequence for that exact rotation, rather
than a generic d-step loop: small d use `lsr/ror` chains; mid d use `xba` (byte-swap) to do the 8-bit bulk move
then a few `lsr`/`asl`; each ends with an `AND #mask_d` selecting the bits that belong in this half. The key is
that the SHR scan line stores pixels in BYTE order within a word (the same byte-reversed convention as the edge
masks), so the masks and the xba shortcut are chosen to keep the visual pixel order correct after the shift. The
two halves are recombined by the caller: `dest_word := ShiftStay(src) OR previous_ShiftOut`.

## DATA MODEL

IN: A = source word, `HowFarToShift` (0..15) on DP. OUT: A = the stay-bits (ShiftStay) or out-bits (ShiftOut),
masked. The `x`-prefixed entries (xShiftStay/xShiftOut) take the distance in X instead of re-reading DP (the caller
that already has it). 16 jump-table targets per entry (Shift0..Shift15). Clobbers A, X (the index). Returns via
`rtl` (the targets are reached by `jmp (Table,x)`).

## INVARIANTS

- ShiftStay(d) and ShiftOut(d) are COMPLEMENTARY: `ShiftStay(w,d) OR (ShiftOut(w,d) placed in the next word)`
  reconstructs the full d-shifted source with no bit lost or duplicated. The per-distance masks partition the 16
  bits exactly.
- Shift0: ShiftStay returns the word unchanged; ShiftOut returns 0 (nothing crosses) — the no-shift identity.
- The byte-reversed SHR pixel order is baked into every mask constant; the shifters are NOT generic logical
  shifts — porting to a non-byte-reversed framebuffer requires re-deriving the masks (a documented fence).
- The `xba`-based mid-distance shortcuts depend on the 8-bit boundary; correctness of Shift8..Shift15 hinges on
  the byte-swap moving exactly one byte.

## EVIDENCE

shifts.asm: both PROCs are `ldx HowFarToShift; jmp (Table,x)` over a 16-entry `DC.W ShiftN` table; each ShiftN is a
distinct hand-rolled sequence (e.g. ShiftStay Shift8 = `xba; and #%1111111100000000; rtl`; Shift11 =
`xba; lsr a×3; and #%0001111100000000`). ShiftOut has the mirror set (Shift8 = `xba; and #%0000000011111111`).
Annotated bit-diagrams in-source ("123456789ooooooo initial bits" …) document the partition. A commented-out
alternate Shift7 (`GOTO .skip`) records a cycle-tuning iteration.

## PROVENANCE

GS/OS 6.0.1 QuickDraw II shifts.asm — QuickDraw II team (GS ROM 2.0). (c) Apple 1985-1987. occ. 1. MODE-S; no
Apple code copied.

## IMPL (LAYER 2) — `graphics/word_pixel_shift.macros.asm` (asm, on demand)

Two entry points `_ShiftStay`/`_ShiftOut` (and X-variants) with the 16-target tables; or, for the modern target, a
single parameterized barrel-shift macro `_PixelShift &dir, &dist` that emits the cheapest sequence per (dir,dist)
— the table is the deliverable shape. House format; header carries the byte-reversed-order FENCE. Test: assert the
complementary identity over all 16 distances and a sweep of source words (each bit reconstructs exactly once).

---
