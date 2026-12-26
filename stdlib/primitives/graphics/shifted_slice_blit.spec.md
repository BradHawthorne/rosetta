# prim.graphics.shifted_slice_blit — CANONICAL SPEC (the inter-pixelmap shifted/clipped scan-line blit, fwd/back × 4 ops)

**CANONICAL PRIMITIVE:** `prim.graphics.shifted_slice_blit`
**TAGS:** `{level: kernel, form: asm}`  **DOMAIN:** `graphics/`

> MODE-S distillation of GS/OS 6.0.1 QuickDraw II slices.asm (F/B {Copy,Or,XOR,BIC}Slice + the f-prefixed
> no-shift fast variants). Owned-redrawn. The lowest-level pixel-TRANSFER kernel (source pixelmap -> dest
> pixelmap), as opposed to the pattern-FILL kernel `span_blit_raster`. The engine under CopyPixels/ScrollRect/
> icon/cursor/image blits. NET-NEW. Consumes `prim.graphics.word_pixel_shift`. Orchestrated by
> `prim.graphics.blit_orchestrator`.

## ALGORITHM (language-neutral, owned-redrawn)

A "slice" copies one scan line's worth of pixels from a source word-run to a destination word-run that may be at a
DIFFERENT sub-word bit offset (so the source must be shifted to realign), through a per-word clip mask, in a
raster-op, in a forward (L->R) or backward (R->L) direction (backward is required when src/dest overlap and dest is
to the right — the scroll case). Per destination word:

1. Read the per-word combined clip mask `[ScanMaskRef],y`. If it is all-$FFFF, take the FastWay (no mask-merge).
2. Else compute `CombinedMask` and `NotMaskAndDest = NOT(mask) AND dest` (the kept dest bits), for the merge.
3. Read the next SOURCE word; produce the realigned value:
   `realigned = ShiftStay(src) OR ShiftTemp(previous ShiftOut)`; save this word's ShiftOut into ShiftTemp for the
   next iteration. (This is the carry-chained sub-word shift — the two-function shifter avoids a shift table and
   works a full word at a time.)
4. If the source-invert flag (the 65816 **V/overflow flag** carries it) is set, `EOR #$FFFF` the realigned source.
5. AND CombinedMask, then apply the raster-op against dest (Copy=merge via mask, OR, XOR, BIC=AND NOT), OR with
   NotMaskAndDest, store.
6. Bump src and dest indices by 2; loop until DestIndex reaches DestFinishWord.

The four ops × two directions × {masked, fast-no-mask} give the exported matrix; the f-prefixed routines are the
no-shift fast variants (source and dest at the same bit offset — only a mask-merge + op, no shifter calls). The
backward (B-prefixed) routines walk indices downward and pre-decrement, used by the orchestrator when overlap
direction demands it.

## DATA MODEL

DP slice contract (slice.equs): `SrcRef`/`DestRef` (long ptrs to the two scan lines), `SrcStartWord`/
`SrcFinishWord`/`DestStartWord`/`DestFinishWord` (byte offsets), `SrcIndex`/`DestIndex` (running offsets),
`ScanMaskRef` (per-word clip), `ShiftTemp`/`ShiftTemp2`/`ThisWord` (the shift carry-chain scratch),
`CombinedMask`/`NotMaskAndDest` (merge scratch), `HowFarToShift` (the alignment delta, feeds the shifter). The
source-invert decision rides the V flag at entry. Handles scan lines up to 32K; does NOT bound to scan-line width
(will overflow into the next line if told to — the caller's clip is authoritative). Clobbers A/X/Y + the scratch.

## INVARIANTS

- The ShiftOut carry-chain: each word's out-bits become the next word's stay-OR input via ShiftTemp; ShiftTemp is
  zeroed before the run (`stz ShiftTemp`) so the first word has no spurious carry-in.
- Direction: forward when src/dest don't overlap or dest is left/above; backward when dest is right/below an
  overlapping source — chosen by the orchestrator, not the slice (the slice just is fwd or back).
- The all-$FFFF mask FastWay must produce the SAME pixels as the masked path with an FFFF mask (the fast/slow
  agreement invariant, shared with span_blit_raster).
- The source-invert flag is the V flag (a deliberate ABI: the predraw sets/clears overflow to mean invert/leave);
  porting must preserve "V == invert-source".
- Word stride 2; indices are byte offsets into pixels-in-byte-order scan lines.

## EVIDENCE

slices.asm header: "These are the lowest level pixel transfer routines… do not use shift tables. Instead I use the
two shift subroutines… faster than using shift tables and working only a byte at a time… can handle scan lines as
long as 32K… 'F' paint forwards, 'B' backwards." FCopySlice: `stz ShiftTemp`; per-word `lda [ScanMaskRef],y; cmp
#$FFFF; beq FastWay`; `jsl ShiftOut; sta ShiftTemp2; lda ThisWord; jsl ShiftStay; ora ShiftTemp`; `bvc NotNot1;
eor #$FFFF` (the V-flag invert); merge + `sta (DestRef),y`; `lda ShiftTemp2; sta ShiftTemp` (carry-chain). The 16
exported entry points realize op × direction × fast. Change-log: Jun-4-1986 SEG (fast back-slices).

## PROVENANCE

GS/OS 6.0.1 QuickDraw II slices.asm — QuickDraw II team, SEG=Steve Glass (fast back-slices, 1986). (c) Apple
1985-1987. occ. 1. MODE-S; no Apple code copied.

## IMPL (LAYER 2) — `graphics/shifted_slice_blit.macros.asm` (asm, on demand)

A parameterized `_Slice &op, &dir, &fast` expanding the shared shape (op/dir/fast as params), emitting the 16
entry points; the shifter is `prim.graphics.word_pixel_shift` (jsl ShiftStay/ShiftOut). House format; header
carries the V-flag-invert ABI + the carry-chain invariant. Test: blit a known source at every sub-word offset
0..15 into a dest and assert byte-identity to a reference shift+mask, for each op, fwd and back, masked and fast.

---
