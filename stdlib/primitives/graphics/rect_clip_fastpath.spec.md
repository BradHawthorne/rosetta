# prim.graphics.rect_clip_fastpath — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.graphics.rect_clip_fastpath`
**TAGS:** `{level: manager, form: spec-only}`  **DOMAIN:** `graphics/`

> MODE-G owned-redrawn distillation (GS/OS 6.0.1 QuickDraw Auxiliary — `SpecialRect`, special.slabs.asm). No Apple code copied.
> ROLE: The rectangular-clip fast path for a scanline fill+frame engine. When the effective clip reduces to a plain rectangle (the target rect is wholly contained, no non-rectangular region parts to walk), the interior-scanline loop DROPS the per-scanline region "seek" and the per-word region-mask AND, and instead streams identical full-width fill words down consecutive scanlines with nothing but a pointer add and a data-bank reload on 64K carry. The rect's OWN sub-word edge masks (left/right frame) survive; only the arbitrary-region clip mask is bypassed. A single flag (`NonRectRegions`) is the whole gate, shared by the middle-loop dispatcher and by the word-level renderers.

## ALGORITHM
`SpecialRect` fills-and-frames a rect in one pass (frame color on the 0-bits, fill color on the 1-bits of pre-built edge words). At entry it runs the standard clip setup (`SetUpPortRegions` / `BMakeMinRect` / `Init2Regions`) which clamps the rect to `MinRect` and establishes the region-engine global `NonRectRegions`. It then computes the constant per-scanline word layout ONCE (`StartWord`, `FinishWord`, `AlmostFinishWord`, `LeftMask`/`RightMask`, and the color-applied `LeftWords`/`RightWords`) — these do not vary line-to-line because the clip is a rectangle.

The top frame line is drawn (`DrawBlack` if the top edge is unclipped, else `DrawWhite`). Control reaches `DrawMiddle`, which is the fork: `lda NonRectRegions / beq DrawFastMiddle`.

- SLOW path (`DrawMiddleOld`, taken when `NonRectRegions != 0`): per interior scanline it does `SetNextDestRef` (advance the pointer), `jsl Seek2Regions` (re-seek the region so `ScanMaskRef` points at THIS line's coverage mask), then `jsl DrawWhite` — whose `MustClip` branch AND-folds every word through `[ScanMaskRef],y`.
- FAST path (`DrawFastMiddle`, taken when `NonRectRegions == 0`): it computes the interior line count as `Y2 − CurrentY − 1` using a borrow-fold (`lda Y2 / clc / sbc CurrentY` — the cleared carry subtracts the extra 1, folding `CurrentY+1` into one op) and repurposes `CurrentY` as the down-counter. The loop (`DrawFast1`) advances the scanline base with a plain 16-bit add `DestRef += Width`; only when that add CARRIES into the next 64K bank does it branch to `DrawFast3` to `inc DestRef+2` and reload the data-bank register (`pei DestRef+1 / plb / plb`) so `(DestRef),y` stays valid. `DrawFast2` calls `DrawWhite` (which, seeing `NonRectRegions == 0`, takes its `NoClip` branch — no `Seek2Regions` was called and no scan-mask AND is applied), decrements the counter, and repeats. On exhaustion it does one final `SetNextDestRef` and branches straight to `DrawOneLine` — SKIPPING the `Seek2Regions` that the slow `DrawEnd` path performs — because the bottom line likewise needs no region mask.

The bottom line (`DrawOneLine`) draws `DrawBlack` when the bottom edge is unclipped (`Y2 == Rect2+4`), else `DrawWhite`. In every case `DrawWhite`/`DrawBlack` still apply the rect's own `LeftMask`/`RightMask` to the first and last words, so the fast path drops ONLY the region clip, never the rectangle's sub-word frame edges.

## DATA MODEL
- `NonRectRegions` — region-engine global (established by the clip setup at `SpecialRect` entry, not by this file). ZERO ⇒ the effective clip is a plain rectangle / the rect is wholly contained ⇒ fast path eligible. NONZERO ⇒ per-scanline masks vary ⇒ must seek + mask.
- `DestRef` (3-byte long, direct page) — current scanline base pointer into the port's pixel image (`ImageRef`-relative; the SHR screen when drawing to screen). Advanced by `Width` per line.
- `Width` (word) — bytes per scanline (the port pixmap row stride); the fast-path per-line increment.
- `CurrentY` (word) — the current scanline's Y during setup; REPURPOSED in the fast path as the interior-line down-counter, initialized to `Y2 − CurrentY − 1`.
- `Y1` / `Y2` (words) — clipped top / bottom scanline (`Y2` exclusive: interior rows are `Y1+1 … Y2−2`; the last drawn row is `Y2−1`).
- `StartWord` / `FinishWord` / `AlmostFinishWord`, `LeftMask` / `RightMask`, `LeftWords` / `RightWords` — the constant per-scanline word layout + edge frame words (fill color on 1-bits, frame color on 0-bits), reused unchanged by every interior line.
- `ScanMaskRef` — per-scanline region coverage-mask pointer produced by `Seek2Regions`; consumed ONLY by the slow `MustClip` path (`[ScanMaskRef],y`). The fast path never produces or reads it.
- DBR (data-bank register) — saved with `phb` around the whole draw, seeded to the first scanline's bank, and re-synced to `DestRef`'s bank on each 64K crossing.

## INVARIANTS
- SINGLE-FLAG GATE: the entire fast/slow decision is `NonRectRegions == 0`. The SAME flag re-selects `NoClip` vs `MustClip` inside `DrawWhite`/`DrawBlack`, so the dispatcher and the word renderers can never disagree about whether a region mask is in play. [channel: internal]
- NO PER-SCANLINE REGION SEEK ON THE FAST PATH: the interior loop never calls `Seek2Regions` and never AND-folds `[ScanMaskRef],y`; consecutive interior lines reuse one immutable word layout (`StartWord`/`FinishWord`/`LeftWords`/`RightWords`/masks). The final branch to `DrawOneLine` also bypasses `Seek2Regions`. [channel: internal / throughput]
- POINTER-ONLY ADVANCE, BANK RELOAD ON CARRY: each interior line advances `DestRef += Width` as a 16-bit add; the data-bank register is reloaded (`inc DestRef+2`; `pei DestRef+1 / plb / plb`) ONLY on the carry that crosses a 64K bank, keeping `(DestRef),y` addressable without a full 24-bit recompute per line. [channel: side-effect (dest pixmap addressing)]
- RECT EDGE FRAME PRESERVED: dropping the region clip does NOT drop the rectangle's own frame. `DrawWhite`'s `NoClip` branch still applies `LeftMask` to word 1 and `RightMask` to the last word, and `LeftWords`/`RightWords` still carry frame color on their 0-bits — so the fast path is pixel-identical to the slow path for a wholly-contained rect. [channel: side-effect (output pixels)]
- EXACT INTERIOR COUNT: the fast counter `Y2 − CurrentY − 1` (via the `clc; sbc` borrow-fold) draws precisely rows `Y1+1 … Y2−2` — the same set the slow do-while (`bmi DrawMiddleOld`, last line at `Y2−2`) draws — leaving the top frame line and the bottom line (row `Y2−1`, drawn by `DrawOneLine`) to the framed renderers. Fast and slow paths therefore touch the identical scanline set. [channel: internal]

## IMPROVEMENT
none

## EVIDENCE
special.slabs.asm (`SpecialRect PROC`, GSToolbox/QDAux):
- FORK: `DrawMiddle` — `lda NonRectRegions / beq DrawFastMiddle` (with the in-line comment "Check to see if we can draw fast. We can if we are drawing to a rectangular region").
- FAST LOOP: `DrawFastMiddle` — `lda Y2 / clc / sbc CurrentY / sta CurrentY` (comment "subtract (currentY+1) line count"); `DrawFast1` — `lda DestRef / clc / adc Width / sta DestRef / bcs DrawFast3`; `DrawFast2` — `jsl DrawWhite / dec CurrentY / bne DrawFast1`, then `jsr SetNextDestRef / bra DrawOneLine`; `DrawFast3` — `inc DestRef+2 / pei DestRef+1 / plb / plb / bra DrawFast2`.
- SLOW COUNTERPART IT REPLACES: `DrawMiddleOld` — `jsr SetNextDestRef / jsl Seek2Regions / jsl DrawWhite / … / bmi DrawMiddleOld`; and `DrawEnd` — `jsr SetNextDestRef / jsl Seek2Regions` (the seek the fast tail skips).
- WORD-RENDERER GATE: `DrawWhite PROC` and `DrawBlack PROC` both open `lda NonRectRegions / bne MustClip`; the `NoClip` branches omit `[ScanMaskRef],y`, while `MustClip` AND-folds every store through `[ScanMaskRef],y`. `NoClip` still applies `LeftMask` (word 1) and `RightMask` (last word).
- ADVANCE + DBR: `SetNextDestRef` — `lda DestRef / clc / adc Width / … / bcs @1`, `@1 inc DestRef+2 / phb / lda DestRef+1 / sta 0,s / plb` (the slow-path analog of `DrawFast3`); the entry `phb` + `lda DestREf+1 / sta 0,s / plb` seeds the bank, and the closing `plb` restores it.
- PROVENANCE OF THE FAST PATH: the change-history block dated `2/27/89 Konstantin` — "Special case to not call seek region when the rectangle is wholly contained." (Source is CR-terminated; cited by LABEL, source-verified, no line numbers.)

## PROVENANCE
GS/OS 6.0.1 QuickDraw Auxiliary (QDAux — special.slabs.asm, `SpecialRect`). Apple 1986–1989 (file copyright 1986–1989; the rectangular-clip fast path added by the `2/27/89 Konstantin` change). occ. 1 (NEW; PASS-2 Toolbox DEPTH re-walk 2026-07-07 — the founding first pass `prim.graphics.special_rect` NAMED this `DrawFastMiddle` seek-bypass in a single line but never distilled its mechanism: the `Y2 − CurrentY − 1` borrow-fold interior count, the `DestRef += Width` pointer-only advance with a DBR reload on the 64K carry, and the final `DrawOneLine` seek-skip). Cross-refs: `prim.graphics.clip_aware_border` (the split-frame edge-clip logic in the SAME routine, `SpecialRect`'s `ModeIs640`/`ModeIs320` mask setup), `prim.graphics.window_occlusion_clip` (produces the non-rectangular clips this fast path is the escape hatch FROM).
