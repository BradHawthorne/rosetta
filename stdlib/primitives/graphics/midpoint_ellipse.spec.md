# prim.graphics.midpoint_ellipse — CANONICAL SPEC (integer sum-of-odd-numbers ellipse scan-conversion)

**CANONICAL PRIMITIVE:** `prim.graphics.midpoint_ellipse`
**TAGS:** `{level: kernel, form: spec-only}`  **DOMAIN:** `graphics/`

> MODE-S distillation of GS/OS 6.0.1 QuickDraw II conics.asm (PutOval / StdOval / StdArc / StdRRect inner loop).
> Owned-redrawn. The multiply-free integer ellipse rasterizer used by FrameOval/PaintOval/Arc/RoundRect (and the
> RRect corners). NET-NEW. Emits left/right edges per scan line that feed the slab fill or PutOval (region build).

## ALGORITHM (language-neutral, owned-redrawn)

Scan-convert an ellipse without per-pixel multiply/sqrt, exploiting that a perfect square is the sum of consecutive
odd numbers (`n^2 = 1+3+5+...+(2n-1)`). For each scan line from top to mid (then mirror), maintain the current
left/right edges as fixed-point (16.16) and an accumulator `Square` compared against the radius-squared `Rsqysq`:

- Pre-compute per the aspect ratio: `OddNum := AspectRatio^2`, `OddBump := 2*AspectRatio^2` (the second difference).
- Per scan line, expand the oval: while `Square < Rsqysq` widen — `ORightEdge += 1/2; OLeftEdge -= 1/2;
  Square += OddNum; OddNum += OddBump` (the odd-number progression advances Square by the next odd term scaled by
  aspect²). When `Square > Rsqysq` it backtracks the other way (`-= 1/2`, `Square -= OddNum; OddNum -= OddBump`).
- The ±1/2 edge steps give FREE rounding (the fractional 1/2 absorbs the half-pixel). Each scan line thus yields a
  left/right edge pair = one inside-run; the runs are emitted as slabs (fill) or inversion points (PutOval ->
  region). Top/bottom symmetry mirrors the upper half to the lower.

RoundRect reuses the same engine for the four corners (an OuterOval of corner-radius dimensions); Arc clips the
oval to the start/sweep angle. The 65816 `cmp`-signed caveat is honored: Square/Rsqysq are known non-negative so
UNSIGNED branches (`bcc`) are used for the comparison (the in-source warning).

## DATA MODEL

ZP (conics.equs): `Square` (8 bytes, the running n² accumulator), `Rsqysq` (the target radius²), `OddNum`/`OddBump`
(8 bytes each, the odd-number + its increment), `OLeftEdge`/`ORightEdge` (16.16 fixed edges), `OvalY` (current
scan line), `OOldLeft`/`OOldRight` (previous edges, for run emission), SkipTop/SkipBot (clip). Inputs: the oval
bounding rect (width/height -> aspect ratio); outputs: per-scan-line edge pairs to the fill or region builder.

## INVARIANTS

- Multiply-free: Square advances by adding OddNum (which itself advances by OddBump = 2·aspect²) — NO multiply in
  the per-scanline loop (the whole point). Porting to a target with cheap multiply may simplify but the integer
  exactness must match for golden parity.
- The ±1/2 fixed-point edge step provides rounding; edges are 16.16; the integer pixel edge is the rounded high
  word.
- Square/Rsqysq compared with UNSIGNED branches (both non-negative) — the documented 65816 signed-cmp fence.
- Symmetry: only the upper half is computed; the lower half mirrors — an off-by-one in the mid row shows as a
  1-pixel asymmetry (a classic golden-diff tell).
- Aspect handling makes a non-circular ellipse use aspect²-scaled odd numbers — the same loop covers circle and
  ellipse by the OddNum init.

## EVIDENCE

conics.asm: the More1/While1 loop does `ORightEdge += $8000; OLeftEdge -= $8000; Square += OddNum (4-word add);
OddNum += OddBump (4-word add)`; While1 compares `Square+6 : Rsqysq+2` then `Square+4 : Rsqysq` with `bcc More1`
and the explicit comment "the 65816 cmp instruction doesn't work right… use an unsigned branch." Setup stores
`OddNum := aspect²`, `OddBump := 2·aspect²` (store + rotate). More2/While2 is the backtrack (shrink) path. PutOval
feeds the region builder; StdOval/StdArc/StdRRect share CallOval.

## PROVENANCE

GS/OS 6.0.1 QuickDraw II conics.asm — QuickDraw II team. (c) Apple 1985-1988. occ. 1. MODE-S; no Apple code copied.

## IMPL (LAYER 2) — spec-only; cciigs-C or asm kernel on demand

`graphics/midpoint_ellipse.c` (or .macros.asm) emitting per-scanline edge pairs; the sum-of-odds loop is the
deliverable. spec-only first; impl when owned oval/arc rendering is needed.
