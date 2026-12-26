# prim.math.argument_reduction - CANONICAL SPEC (transcendental argument range reduction)

**TAGS:** `{level: kernel, form: spec-only}`  **DOMAIN:** `math/`

> Reduce a large transcendental argument into the small interval where the rational/polynomial approximation is
> valid, while remembering the discarded part (quadrant for trig, integer exponent for exp) so the result can be
> reconstructed via the function's periodicity / scaling identities. Owned-redrawn.

## ALGORITHM
- **Trig (TRIGREDUCTION):** r = T REM (pi/2) using the engine's REM (which returns a low quotient byte). The
  quotient q is accumulated into D2_TEMP. After computing sin/cos of the reduced |r|<=pi/4, q mod 2 selects
  sin-vs-cos and q mod 4 selects the sign (the identities sin(q*pi/2 + r) = +/-sin/+/-cos r). Cos pre-adds 1 to q;
  tan uses q mod 2 to negate-and-reciprocate.
- **Exp (SPLIT):** for e^T write T = K*ln2 + F: compute F = T REM ln2, then K = (T - F)/ln2; evaluate 2^(F/ln2) in
  the unit interval and scale by 2^K.
- **Exp2 (SPLIT2):** for 2^T split T into integer part K (round-to-integral) and fraction; evaluate 2^frac and
  scale by 2^K.

## INVARIANTS
- **REM gives both the reduced value AND the quotient** (low byte) - the quotient drives the reconstruction.
- **Trig reduced argument |r| <= pi/4**; q mod 2 picks the co-function, q mod 4 the sign.
- **Exp split keeps the integer part exact** (round-to-integral) so the final 2^K scale is lossless.
- **Inexact from the reduction is cleared** before the approximation (don't double-count) - CLRINEXACT after SPLIT.
- **Approximate-pi/2 reduction** (not exact pi) bounds accuracy for huge arguments - a documented SANE limit.

## EVIDENCE
The sin/cos/tan identity comments enumerate exactly the q-mod-2/mod-4 cases. SPLIT/SPLIT2 are shared by EXPR/
EXP2R/EXP1R/EXP21R. Matches the standard Cody&Waite range reduction (here with approximate pi/2 + integer
exponent split).

## IMPL (LAYER 2)

## IMPL (LAYER-2)
`form: spec-only`. Macro family _TrigReduce / _ExpSplit. Filled on demand.

## PROVENANCE
GS/OS 6.0.1 tb.sane (owned-redrawn, no Apple code copied). occ. 1.
