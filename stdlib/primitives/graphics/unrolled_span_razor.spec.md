# prim.graphics.unrolled_span_razor — CANONICAL SPEC (the unrolled span with computed-entry dispatch — "the Razor Blade of Life")

**CANONICAL PRIMITIVE:** `prim.graphics.unrolled_span_razor`
**TAGS:** `{level: kernel, form: asm}`  **DOMAIN:** `graphics/`

> MODE-S distillation of GS/OS 6.0.1 QuickDraw II slabs.asm (FastSlabCopy/XOR/OR/BIC) + slices.asm
> (fRealFastCopy + fRazorMove "The Razor Blade of Life") + IncrementDataBank. Owned-redrawn. The fast path of the
> draw substrate: taken when clipping is rectangular AND the pen mask is all $FFFF, so no per-word mask access is
> needed. NET-NEW. The general partner is `prim.graphics.span_blit_raster`; selected by `slab_path_select`.

## ALGORITHM (language-neutral, owned-redrawn)

When a run needs NO masking, the cost is one ALU op + one store per word, so the loop overhead (index bump,
counter test, branch) dominates. The technique removes the loop with a **fully-unrolled straight-line code block of
N word-operations and a computed entry point** — jump into the middle of the block so exactly `count` words are
processed, then fall through to a single return. Two realizations appear, both owned here as one primitive with a
`dispatch` parameter:

**A. Jump-table dispatch (FastSlabCopy / fRazorMove).** Build, at assembly time, a fully-unrolled run of
`MaxWordsInRow` (80) identical `STA |offset,y` (or `LDA |off,x / STA |off,y`) instructions, each 3 bytes, ending
at label `EndAddr`. A parallel `JumpTable[k] = EndAddr - k*3` lets the caller execute the last `k` words by
`jsr (JumpTable,x)` with `x = 2*k`. The "Razor Blade of Life" (fRazorMove) is the absolute-indexed copy form:
`LDA |off,x ; STA |off,y` unrolled; the caller pre-loads X = src pointer-bias, Y = dst pointer-bias such that the
fall-through writes words `[off..]`, and computes the entry as `fEndOfChute - (words*3) - 1` pushed for an `rts`.

**B. Arithmetic computed-entry (FastSlabXOR).** Same idea, but each unrolled unit is `TXA ; EOR |off,y ; STA |off,y`
(7 bytes). The entry is computed as `EndXORRazor - count*7 - 1` via `asl;asl;asl;sbc Temp` (count*7) then pushed
and `rts`-dispatched. The pen pattern lives in X (one solid word), broadcast by `txa` each unit.

**Row-chunking for runs > MaxWordsInRow.** A run wider than 80 words is split: process full 80-word rows in a
`rowLoop` (each a full chute execution via `DoEntireRow`), advancing Y by `MaxBytesInRow`; the final partial row
uses the computed entry. The first/last words still take edge masks (LeftMask/RightMask) via the slower mask-merge,
since only the interior is razor-fast; the special-cases doSingleWord / doLastTwo handle ≤2-word runs without the
razor.

**Bank-cross handling (IncrementDataBank).** The razor uses absolute-indexed `|off,Y` with a 16-bit Y; when Y +
DestRef overflows 16 bits the pixel image crosses a bank, so a tiny helper bumps the data-bank register
(`phb; pla; inc a; pha; plb`) — note it never carries into the high byte, so it is a pure bank++.

**Solid-pattern fast-fast path (GoReallyFast).** When `Pat == Pat+2` (a solid color, the common UI case), the
pattern is a single word; the routine switches to the bank-crossing absolute-indexed chute (the true razor) for
maximum throughput; otherwise it uses the DP-indirect `(DestRef),y` unrolled-by-2 loop.

## DATA MODEL

Inputs: same DP slab contract as `span_blit_raster` MINUS the masks (LeftMask/RightMask still used for the two
edge words only; no ScanMaskRef, no DrawMask — the precondition is they are all $FFFF). `Pat`/`Pat+2` the pattern;
`Temp` scratch (destroyed). The unrolled block + JumpTable are assembled-in code/data exported alongside. Clobbers
A/X/Y, Temp, and (transiently) the data-bank register (restored).

## INVARIANTS

- Taken ONLY when `slab_path_select` proved rectangular clip AND pen-mask == all-$FFFF — otherwise the masked
  `span_blit_raster` MUST be used (the razor does no per-word clip).
- The computed entry MUST land on an instruction boundary: the chute is built from FIXED-SIZE units (3 bytes for
  STA/copy, 7 for the XOR unit) so `End - k*unit` is always aligned. Changing the unit size without changing the
  multiplier is a silent corruption (the dated rationale is in the source).
- IncrementDataBank is called exactly when Y+base overflows 16 bits; the bank++ never affects bits 16-23 (the
  image is bank-contiguous within a 64K page window).
- First and last words always go through the edge-mask merge (the razor covers the interior only).
- The 16-Nov-88 fix: the per-row count was off-by-one (drew two-few bytes/row); a 0-word JumpTable entry exists
  for the exact-multiple case. (Harvested invariant: the chunk count is `words` not `words-1`.)

## EVIDENCE

slabs.asm FastSlabCopy: `STAMultiple` macro emits MaxBytesInRow STAs; `MakeJumpTable` emits `dc.w EndAddr-k*3`;
`doLastRow: asl a; tax; lda Pat; jsr (JumpTable,x)`. FastSlabXOR: `EORMultiple` (txa/eor/sta units), `doLastRow`
computes `EndXORRazor - count*7 - 1` and rts-dispatches. slices.asm fRazorMove is the 156-byte absolute-indexed
copy chute; fRealFastCopy computes the entry `(NumDestWords-4)*3` from `fEndOfChute`. IncrementDataBank is the
phb/pla/inc/pha/plb helper. Change-log: 18-Jan-89 Dave Good (remove iny's from special-case loop), 16-Nov-88
Steven Glass (off-by-one row count + 0-word table entry), 3-Feb-89 Dave Good (IncrementDataBank).

## PROVENANCE

GS/OS 6.0.1 QuickDraw II slabs.asm + slices.asm — Steven Glass, Dave Good (the razor cycle-engineering, 1988-89),
Mensch (3/9/89 alt fast-rect entry), SEG (fast back-slices, Jun 1986). (c) Apple 1985-1989. occ. 1. MODE-S; no
Apple code copied.

## IMPL (LAYER 2) — `graphics/unrolled_span_razor.macros.asm` (asm, on demand)

`_UnrolledChute &maxwords, &unit` to assemble the straight-line block + the computed-entry helper, parameterized by
the per-word op (copy/xor) and the max row width; `_RazorDispatch &count` to compute + push the entry. Bundles the
`IncrementDataBank` micro-helper. House format; header carries this SPEC + the alignment invariant prominently.
Test: assert a 1-word, 79-word (just-under-row), 80-word (exact), 161-word (two-rows-plus-1) fill is byte-identical
to the slow path with all-$FFFF masks.

---
