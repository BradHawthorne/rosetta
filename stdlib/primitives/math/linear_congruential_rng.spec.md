# prim.math.linear_congruential_rng - CANONICAL SPEC (Park-Miller / Schrage minimal-standard RNG)

**TAGS:** `{level: kernel, form: spec-only}`  **DOMAIN:** `math/`

> The portable multiplicative linear-congruential generator NextT = (7^5 * T) mod (2^31 - 1), computed in
> floating point (extended precision) so the 35-bit product never needs a 64-bit integer. T is an integer
> strictly between 0 and 2^31-1. Owned-redrawn (Schrage 1979 / Park-Miller minimal standard).

## ALGORITHM
NextT = ARand * T mod (2^31-1), where ARand = 7^5 = 16807 and the modulus = 2^31 - 1 (a Mersenne prime). The SANE
form: multiply T by the constant ARand (FPKARAND), then take the floating REMAINDER modulo PRand (FPKPRAND) - the
engine's REM does the mod. If the result came out negative, add 2^31-1 to fold it into [1, 2^31-1]. Because the
whole thing runs through SANE float (53+ bit significand), the exact integer product and remainder are
representable without a software 64-bit multiply.

## INVARIANTS
- **Multiplier 7^5 = 16807, modulus 2^31-1** - the Park-Miller 'minimal standard' constants (full period 2^31-2,
  all-distinct).
- **State stays in (0, 2^31-1)** - the negative-fold guarantees the closed range (never 0, never the modulus).
- **Computed in float so no 64-bit integer mul/mod is needed** (the engine's exact REM substitutes).
- **Deterministic + portable** - same sequence from the same seed on any SANE.
- **Period 2^31 - 2.**

## EVIDENCE
FPKARAND and FPKPRAND are the extended-precision constants for 16807 and 2^31-1 (their exponents $400D/$401D match
2^14-ish magnitudes). The source cites 'Schrage, ACM TOMS Vol 5 No 2, 1979'. This IS the canonical Park-Miller
minimal-standard generator.

## IMPL (LAYER 2)

## IMPL (LAYER-2)
`form: spec-only`. Macro _RandNext (one mul + one rem + a conditional fold). Filled on demand; trivially also
realizable as a pure-integer Schrage on the 65816 if SANE is not present.

## PROVENANCE
GS/OS 6.0.1 tb.sane (owned-redrawn, no Apple code copied). occ. 1.
