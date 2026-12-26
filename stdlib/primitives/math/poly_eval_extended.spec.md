# prim.math.poly_eval_extended - CANONICAL SPEC (extended-precision Horner polynomial evaluation)

**TAGS:** `{level: kernel, form: spec-only}`  **DOMAIN:** `math/`

> Evaluate P(x) for an extended-precision x by Horner's recurrence, each multiply-then-add being a SANE engine
> call. The coefficient table is self-describing (degree word + coefficients) and the read pointer ADVANCES past
> the table so consecutive tables (e.g. a numerator P then a denominator Q) evaluate from one cursor. Sibling of
> the fixed-point poly_eval. Owned-redrawn.

## ALGORITHM
Table layout: a leading word N (degree) then (N+1) extended (10-byte) coefficients, leading-term first.
RESULT := C0; for j in 1..N: RESULT := RESULT*x + Cj. The driver:
- copies the result-address, coefficient-table-address (OP1_ADDR), and argument-address into direct-page pointer
  cells;
- seeds RESULT with C0 (a z2x convert-to-extended copy);
- POLYLOOP: FMUL RESULT,x then FADD RESULT,C[j], advancing OP1_ADDR by one extended each step (the pointer's 3rd
  byte is the DBR so it addresses a ROM constant), counting down D0_TEMP = degree.
- On exit OP1_ADDR points just past the table, so a following POLYEVAL on the adjacent table needs no re-init.

## INVARIANTS
- **Horner = N FMAs**, numerically the standard minimal-op polynomial evaluation.
- **Self-describing table** (degree word) so one evaluator serves any degree.
- **Pointer advances past the table** - the rational-approx idiom (P then Q) reuses the cursor; the load-bearing
  trick that makes POVERQ cheap.
- **Every FMA goes through the SANE engine** (extended precision, correctly rounded each step).
- **Coefficient tables live in ROM** (addressed with DBR as the high byte).

## EVIDENCE
POLYEVAL is called by every elementary function via POVERQ (P/Q = two consecutive POLYEVALs). The coefficient
tables (LOG21P/Q, EXP21P/Q, SINP/Q, COSP/Q, TANP/Q, ATANP/Q) all begin with a degree word matching their DC.B
count. Sibling of prim.math.poly_eval_fixed (IntMath) - same recurrence, fixed vs extended data.

## IMPL (LAYER 2)

## IMPL (LAYER-2)
`form: spec-only`. Macro _PolyEvalExt &resultPtr,&coefTbl,&argPtr. Filled on demand.

## PROVENANCE
GS/OS 6.0.1 tb.sane (owned-redrawn, no Apple code copied). occ. 1.
