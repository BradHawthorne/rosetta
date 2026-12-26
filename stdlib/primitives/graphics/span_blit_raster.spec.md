# prim.graphics.span_blit_raster — CANONICAL SPEC (the masked scan-line span pattern-fill, 4 raster-ops)

**CANONICAL PRIMITIVE:** `prim.graphics.span_blit_raster`
**TAGS:** `{level: kernel, form: asm}`  **DOMAIN:** `graphics/`

> MODE-S source-input distillation of GS/OS 6.0.1 QuickDraw II slabs.asm (SlabCopy/SlabOR/SlabXOR/SlabBIC).
> Owned-redrawn. The innermost masked-fill kernel of the QD2 draw substrate — every Frame/Paint/Erase/Fill/Invert
> and every region-clipped fill bottoms out here. NET-NEW (graphics/ was empty). Pairs with the unclipped fast
> path `prim.graphics.unrolled_span_razor`; selected between them by `prim.graphics.slab_path_select`.

## ALGORITHM (language-neutral, owned-redrawn)

A "slab" is one horizontal run of word-aligned pixels on a single scan line, written with a pen pattern through
up to three masks, in one of four raster transfer modes. Inputs live on the manager direct page (so the kernel
keeps NO per-call counters there). One slab routine exists per raster-op; all share one shape:

1. **Phase-correct the pattern** (`SwapPat`): if the run's StartWord is on an odd word boundary, exchange the two
   pattern words (Pat <-> Pat+2) and the two draw-mask words, so the dithered pattern keeps the correct phase
   regardless of where the run starts. Undo the swap symmetrically on every exit (the kernel is pattern-neutral).
2. **Word count**: count = (FinishWord - StartWord) / 2 word-pairs to write (the run is inclusive, word-stride 2).
3. **First word** (always masked by LeftMask): apply the op with Pat, AND LeftMask; if the run is a single word,
   also AND RightMask; then AND the per-word clip-mask `[ScanMaskRef],y` AND DrawMask; combine with dest and store.
4. **Middle words** (the unrolled 2-step inner loop, Pat then Pat+2 alternating): for each, apply the op with the
   alternating pattern word, AND `[ScanMaskRef],y`, AND the matching DrawMask word, combine with dest, store; bump
   the word index by 2; `dex`; the loop is unrolled by two so the Pat/Pat+2 alternation needs no per-iteration test.
5. **Last word** (masked by RightMask): like the first, but with RightMask.

The four ops differ ONLY in how source-pattern-word `P` combines with destination word `D`, all after masking
`P := P AND clip AND draw (AND edge)`:
- **Copy**: `D := (D XOR P_masked-into-the-kept-bits)` — realized as `P EOR D; AND mask; EOR D; STA` so the
  untouched bits of D survive (mask-merge by double-XOR, avoiding a separate read-modify of the kept bits).
- **OR**:  `D := D OR P_masked`.
- **XOR**: `D := D XOR P_masked`.
- **BIC** (bit-clear): `D := D AND NOT(P_masked)` — realized as `P_masked EOR $FFFF; AND D; STA`.

The double-XOR mask-merge (`P EOR D; AND LeftMask; EOR D`) is the load-bearing trick: it writes the masked source
into D while leaving the masked-out bits of D byte-exact, in three ALU ops with one dest read, no scratch.

## DATA MODEL

Direct-page inputs (the slab contract): `LeftMask`/`RightMask` (word masks zeroing untouched left/right pixels —
NOTE these are in the byte-reversed SHR pixel-in-byte order, see `prim.graphics.edge_mask_setup`); `StartWord`/
`FinishWord` (byte offsets, stride 2, into the scan line); `ScanMaskRef` (long ptr to the per-scan-line region
clip-mask buffer, indexed by the word offset); `DestRef` (ptr to the scan line — may address main RAM, not just
the screen, so QD draws off-screen); `Pat`/`Pat+2` (two pattern words, pre-phased); `DrawMask`/`DrawMask+2` (two
words of the pen draw-mask slice). DBR is preset to the bank holding the pixel image. No outputs; clobbers A/X/Y.

## INVARIANTS

- The pen-mask AND clip-mask are applied to the SOURCE before combining with dest — masked-out pixels of D are
  always preserved bit-exact (the mask-merge identity). This is the basis for region/pen-mask-clipped drawing.
- StartWord and FinishWord are EVEN byte offsets; the run is word-pair-aligned; a single-word run ANDs both edge
  masks into the one word.
- `SwapPat` on entry MUST be undone by `SwapPat` on EVERY exit path (Copy/OR/XOR/BIC each have ≥2 exits) — the
  pattern words on DP are a shared resource the caller still owns.
- The kernel keeps no counters on DP during the loop (X holds the count) — re-entrancy-safe w.r.t. DP scratch.
- Word stride is 2 (16-bit), indices are byte offsets; the SHR scan line is pixels-packed-in-bytes, so masks are
  byte-order-reversed (a left-edge mask has its set bits in the LOW byte).

## EVIDENCE

slabs.asm: SlabCopy/SlabOR/SlabXOR/SlabBIC are byte-for-byte the same prologue (`SwapPat`; `lda FinishWord; sec;
sbc StartWord; lsr a; tax`; first-word LeftMask path; `InnerLoop` Pat+2/Pat alternation; DoLastWord1/2 RightMask
tails; `SwapPat; rtl`), differing only at the combine op (`eor`/`ora`/`eor`/`eor #$FFFF;and`). The mask-merge
`eor (DestRef),y / and LeftMask / eor (DestRef),y / sta (DestRef),y` is explicit in SlabCopy. SwapPat tests
`StartWord AND $0002`. Change-log: 9-Sep-88 Steven Glass (use both pat words in all modes, unwound loop), 22-Apr-89
Mensch (SwapPat added as the odd-word pattern-phase fix for arcrot 320/640 fills).

## PROVENANCE

GS/OS 6.0.1 QuickDraw II slabs.asm — Steven Glass (rewrite + unroll, 1988), Mensch (faster addressing + SwapPat,
1989), Dave Good (byte/cycle trims, 1989). (c) Apple 1985-1988. occ. 1 (graphics-domain seed). MODE-S; no Apple
code copied.

## IMPL (LAYER 2) — `graphics/span_blit_raster.macros.asm` (asm kernel, on demand)

One parameterized macro `_SpanBlit &op` expanding the shared shape with the op as a parameter (op ∈
{copy,or,xor,bic}); the four exported entry points are thin `_SpanBlit copy` … instantiations. House format
(`MACRO`/`&lab`/`@locals`/`MEND`); header carries this SPEC + INPUT(DP slab contract)/OUTPUT(none)/CLOBBERS(A,X,Y).
A `tests/` double-expansion case asserts the mask-merge identity (masked-out dest bits unchanged) for each op over
a single-word and a 3-word run.

---
