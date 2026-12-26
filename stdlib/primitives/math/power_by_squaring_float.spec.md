# prim.math.power_by_squaring_float - CANONICAL SPEC (x^i and x^y power functions)

**TAGS:** `{level: kernel, form: spec-only}`  **DOMAIN:** `math/`

> x^i (integer exponent) by exponentiation-by-squaring when |i| is small; x^y (or large i) via 2^(y*log2 x).
> Negative base is legal only for INTEGER exponents (parity sets the result sign). The full special-case lattice
> (0^0, Inf^neg, 1^Inf, ...) is enumerated. Owned-redrawn.

## ALGORITHM
- **XPWRK (small |i| <= 255):** classic square-and-multiply - seed result=1; for each bit of |i| from the bottom:
  if set, result *= base; then base = base*base (XKLPLOOP). If i<0, reciprocate (1/result); if the squaring over/
  underflowed and i<0, redo with a pre-reciprocated base (XPWRKCLEAR).
- **XPWRBIG / XPWRYOK (large i):** convert i to extended and use the x^y path.
- **XPWRY:** result = 2^(SRC * log2(base)) - LOG2 the base, multiply by the exponent, EXP2. Works because the
  base is forced non-negative first.
- **NEGPWRY:** negative base requires integral y (else NaN/NanPower+Invalid); the parity (y mod 2, found by y/2
  and testing inexact) decides whether to negate the final magnitude.
- **Special lattice:** any^0=1, 0^neg=Inf+DivZero, 0^pos=0, Inf^neg=0, Inf^pos=Inf, 1^Inf=error, 0^0=error.

## INVARIANTS
- **x^i is computed in O(log i) multiplies** (square-and-multiply over the bits of |i|).
- **Negative i => reciprocate**, with an over/underflow-aware retry using a pre-reciprocated base.
- **Negative base is valid only for integral exponent** (NaN+Invalid otherwise); sign comes from y's parity.
- **x^y routed through 2^(y*log2 x)** - reuses log/exp, no separate algorithm.
- **The full IEEE power lattice** (0^0, 1^Inf as errors; Inf/0 base+exp combinations) is exhausted.

## EVIDENCE
XKLPLOOP is textbook binary exponentiation. The threshold (SMALLEXP=255) gates multiply-out vs log/exp. The
parity-via-inexact trick (divide y by 2, test inexact = odd) is the documented integer-test. Matches IEEE-754
section 9.2.1 pow special cases.

## IMPL (LAYER 2)

## IMPL (LAYER-2)
`form: spec-only`. Macro _FloatPowI / _FloatPow. Filled on demand.

## PROVENANCE
GS/OS 6.0.1 tb.sane (owned-redrawn, no Apple code copied). occ. 1.
