# prim.math.signed_axis_clamp — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.math.signed_axis_clamp`
**TAGS:** `{level: kernel, form: asm}`  **DOMAIN:** `math/`

> MODE-S owned-redrawn distillation (GS/OS 6.0.1 A.U.G/EasyAccess). No Apple code copied.

### LAYER-1 CANONICAL SPEC

**ALGORITHM (language-neutral).** Clamp a 2-D point (x,y) into a rectangle defined by a **clamp record** =
{xLow, xHigh, yLow, yHigh} addressed indirectly (the system mouse-clamp block). For each axis: compare the
value against the low bound, and SEPARATELY against the high bound, using a **signed compare that survives
overflow** — the difference is taken (`val - bound`), and the decision uses BOTH the N flag AND the V flag
(`bvs invert`: when the subtraction overflowed, the sign of the result is inverted, so the branch sense is
flipped). If below low → set to low; if above high → set to high; else leave. The clamp address is fetched
indirectly (from a saved pointer) so the same routine clamps against whatever clamp region the system
currently has.

**DATA MODEL.** Clamp record: 4 words {xLow, xHigh, yLow, yHigh} at `[clampPtr]` (the IIgs mouse-clamp
block via `GetAddr(mouseClamps $000C)`). Working point: (x,y) words. A direct-page stack frame holds the
clamp pointer + the two values during the clamp (so the routine is re-entrant).

**INVARIANTS.**
- The compare is SIGNED-OVERFLOW-CORRECT: it inspects N XOR V (via `bvs invert` flipping the `bmi`/`bpl`
  sense) so a clamp across the signed wrap (e.g. a bound near $8000) is decided correctly — a plain `bmi`
  would mis-clamp a value on the far side of the overflow boundary. (This is the saturation/overflow corner
  the oracle MUST fuzz.)
- Equal to a bound is IN-RANGE (a `beq done` short-circuits before the magnitude branch).
- The clamp BOUNDS are read INDIRECTLY each call (not cached), so a runtime change to the system clamp
  region is honored immediately.
- Each axis is clamped INDEPENDENTLY with the same code (an index selects x vs y in the record + the value),
  so the routine is half the size of two unrolled axes.

**EVIDENCE.** `ClampXY` (DP frame build: `phd; phy; phx; ClampAddr+2/ClampAddr push; tsc; tcd`; `ldx #0;
jsr ClampIt` (X), `ldx #2; jsr ClampIt` (Y)). `ClampIt`: `lda [<clamp],y; sec; sbc <xVal,x; beq done;
bvs invert1; bmi checkHigh` (low test), `clampLow: lda [<clamp],y; sta <xval,x`; the high test mirrors with
`iny×4` to the high word, `bvs invert2; bpl done`, `clampHigh`. The `invert1: bmi clampLow` /
`invert2: bpl clampHigh` are the V-flag overflow corrections.

**PROVENANCE.** GS/OS 6.0.1 Easy Access `EasyAccess.aii` `ClampXY`/`ClampIt` — Don J. Brady, Apple 1989-1990.
occ. 1.  improvement: `none` (the V-flag overflow handling is a correctness feature, not a bug).

### LAYER-2 IMPL (asm, on fold)
House kernel `_ClampPointXY &clampPtr` — IN: x,y in regs/frame, clamp record ptr. OUT: clamped x,y.
The per-axis `_ClampAxis` inner is index-selected (x=offset 0, y=offset 2). The signed-overflow compare
(N with V-correction) is the reusable core.

---

## PROVENANCE
EasyAccess - Brady/JLM-Mensch/DAL (Apple 1989-91). MODE-S owned-redrawn. occ. 1.
