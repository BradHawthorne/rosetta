# prim.math.float_addsub - CANONICAL SPEC (IEEE add / subtract on canonical operands)

**TAGS:** `{level: kernel, form: spec-only}`  **DOMAIN:** `math/`

> Sub = reverse B's sign then Add. Add aligns the two exponents, then adds (same sign) or subtracts (different
> sign) the significands, renormalizes, and rounds. The exceptional-operand lattice is handled first. Owned-redrawn.

## ALGORITHM
1. **Special cases** (by tag): NaN propagates (compare significands, larger wins, set non-signaling); Inf+Inf-same
   = Inf, Inf+Inf-opposite = NaN (NanAdd, Invalid); Inf+finite = Inf; 0+0 = signed-zero by rounding mode; 0+x = x.
2. **Exponent align:** expnX = expnA - expnB. The smaller-exponent operand is shifted right (DnrmC) so both
   significands share an exponent; result C inherits the larger exponent (RtoRXpn copies the other's sign+exp).
   The shift width is bounded by max(lgth, MaxShft) (SBWord) so the sticky bit is preserved.
3. **Combine:** signs EQUAL - add significands; a carry out of the top requires a 1-bit right shift + exponent
   bump (the dropped bit becomes sticky, possibly extending lgth). Signs DIFFER - subtract the smaller magnitude
   from the larger; if borrow, negate it and flip the sign; then NrmlzC (cancellation can leave many leading 0s).
4. **Round/pack** via ck4URO + pck.

## INVARIANTS
- **Sub is Add with B's sign flipped** (one code path, exact).
- **The smaller-exponent operand is the one denormalized** (never lose the larger value's bits).
- **Carry-out on like-sign add => right-renormalize + sticky** (the new low bit is not dropped silently).
- **Catastrophic cancellation handled by full NrmlzC** (unlike-sign near-equal -> normalize the tiny result).
- **Inf - Inf (same magnitude, opposite) = NaN with NanAdd code + Invalid.**
- **0 +/- 0 sign follows the rounding direction** (RD -> -0).

## EVIDENCE
The like/unlike-sign split (z3s2 diffSgn) and the post-subtract negate+NrmlzC are the textbook IEEE add. The
special-case lattice exhausts the 9 tag combinations. Matches IEEE-754 section 6 add/sub incl. signed-zero and
Inf-Inf rules.

## IMPL (LAYER 2)

## IMPL (LAYER-2)
`form: spec-only`. Macro _FloatAdd/_FloatSub over the canonical register file. Filled on demand.

## PROVENANCE
GS/OS 6.0.1 tb.sane (owned-redrawn, no Apple code copied). occ. 1.
