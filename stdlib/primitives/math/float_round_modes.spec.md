# prim.math.float_round_modes - CANONICAL SPEC (IEEE directed rounding: nearest-even / up / down / toward-zero)

**TAGS:** `{level: kernel, form: spec-only}`  **DOMAIN:** `math/`

> ck4URO = 'check Underflow, Round, Overflow' - the single point where an extended intermediate is narrowed to
> the destination precision under the active rounding mode, with correct guard/round/sticky and IEEE
> overflow/underflow. Rnd2Int is the same machinery for round-to-integral. Owned-redrawn.

## ALGORITHM

1. **Rounding precision (RP).** EnvWrd bits 6..7 may force a precision narrower than the dest format; min(RP,fence)
   selects the working precision.
2. **Underflow check.** If expnC < MinExp[fmt], the value is denormalized (DnrmC) down to MinExp before rounding -
   gradual underflow.
3. **Guard/round/sticky.** At the boundary the LSB, the ROUND bit (first dropped) and STICKY (OR of remaining
   dropped bits) are extracted (StkBtLp ORs every trailing word).
4. **Direction** (EnvWrd bits 14..15 = RN/RU/RD/RZ):
   - RN (nearest, ties-to-even): round up iff round-bit AND (sticky OR lsb).
   - RU (upward): round up iff sign + and any dropped bit.
   - RD (downward): round up (in magnitude) iff sign - and any dropped bit.
   - RZ (toward zero): never round up.
   Rounding up adds 1 at the LSB; a carry-out forces a 1-bit right-renormalize + exponent bump.
5. **Inexact/Underflow** set when any bit is dropped; underflow only for a subnormal narrow-format result.
6. **Overflow** (OvrflCk): expnC > MaxAdj[fmt] -> set Overflow+Inexact and deliver, per direction, either
   Infinity (RN, or RU/+, or RD/-) or the format's MAXIMUM finite value (MaxVal, all-ones significand).

**RndTbl** is a small LUT consulted by ScaleIt: scaling a value by a power of ten must flip the EFFECTIVE
rounding direction with the sign of the scale and the operand; RndTbl-8,x XOR EnvWrd does that compensation so a
single scale path serves all sign/direction combinations.

## INVARIANTS
- **Ties-to-even in RN** uses lsb as the tie-breaker (round up only if lsb already 1).
- **Directed modes are sign-aware** (RU toward +Inf, RD toward -Inf; in MAGNITUDE the test inverts).
- **Gradual underflow:** subnormals produced by DnrmC, not flushed.
- **Overflow delivers Inf OR MaxFinite by mode+sign** (RZ and wrong-sign RU/RD give MaxFinite).
- **Inexact set whenever ANY bit is dropped**, even with no round-up.

## EVIDENCE
The RN/RU/RD/RZ four-arm code in both ck4URO and Rnd2Int is structurally identical (the same RndNr/RndUp
lattice), confirming one rounding model. RndTbl = 24 bytes = 12 (sign x dir x iscale-sign) 2-byte entries.
Matches IEEE-754 section 4 rounding incl. the FixRound INT_MAX corner the IntMath leg harvested (cont.9).

## IMPL (LAYER 2)

## IMPL (LAYER-2)
`form: spec-only`. The guard/round/sticky + 4-mode kernel is a parameterized macro _FloatRound &mode,&prec.
Filled on demand.

## PROVENANCE
GS/OS 6.0.1 tb.sane (owned-redrawn, no Apple code copied). occ. 1.
