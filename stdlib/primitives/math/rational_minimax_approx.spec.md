# prim.math.rational_minimax_approx - CANONICAL SPEC (P(s)/Q(s) rational minimax evaluation)

**TAGS:** `{level: structural, form: spec-only}`  **DOMAIN:** `math/`

> Every SANE elementary function reduces, after argument reduction, to a rational minimax approximation
> R(s) = P(s)/Q(s) over a small interval. POVERQ evaluates Q(s) then P(s) from two coefficient tables placed
> adjacently in memory (so the advancing poly-eval cursor does both), then divides. Owned-redrawn.

## ALGORITHM
Given s = T*T (for trig/log/exp the approximation is in the SQUARE of the reduced argument):
1. Compute s = T*T (W).
2. POLYEVAL Q(s) into Y using the Q coefficient table; the cursor advances exactly to the P table (Q is laid out
   immediately before P), so POLYEVAL P(s) into X needs no re-pointing.
3. Divide X/Y = P/Q.
T2POVERQ additionally returns T^3 (for the T + T^3*P/Q trig forms). The per-function wrappers (LOGAPPROX, EXAPPROX,
SINGUTS, COSGUTS, TANGUTS, ATANGUTS) wrap POVERQ with the reconstruction algebra:
- log2(1+S) = R*P(R^2)/Q(R^2) where R = S/(2+S).
- 2^T-1 = (2*T*P(T^2))/(Q(T^2) - T*P(T^2)).
- sin T = T - T*S*(P/Q); cos T = 1 - S/2 + S^2*(P/Q) (two branches by S vs 1/4); tan, atan similarly.

## INVARIANTS
- **Q precedes P in memory** so one advancing cursor evaluates both (the load-bearing layout invariant; the
  comment 'depends on placement of Q coef table immediately before P' makes it explicit).
- **Approximation is in s = T*T** for the odd/even-symmetric functions (halves the polynomial degree).
- **Denorm/zero filtered before POVERQ** to avoid spurious inexact/underflow (LOGAPPROX special-cases tiny).
- **The coefficient tables are minimax-fitted constants** (extended precision, fixed) - owned data, redrawn.
- **Reconstruction algebra is per-function** but the P/Q core is shared.

## EVIDENCE
The 12 coefficient tables each begin with their degree word; POVERQ is called by all six elementary families. The
adjacency requirement is documented in-source. Matches the Cody&Waite / Hart rational-minimax method for
elementary functions.

## IMPL (LAYER 2)

## IMPL (LAYER-2)
`form: spec-only`. Macro _RationalPQ &coefBase over poly_eval_extended. The coefficient corpus is owned data.
Filled on demand.

## PROVENANCE
GS/OS 6.0.1 tb.sane (owned-redrawn, no Apple code copied). occ. 1.
