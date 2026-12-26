# prim.math.float_muldiv - CANONICAL SPEC (IEEE multiply / divide / remainder on canonical operands)

**TAGS:** `{level: kernel, form: spec-only}`  **DOMAIN:** `math/`

> Multiply: add exponents, shift-add the significands. Divide: subtract exponents, restoring long division of
> the significands. Remainder: IEEE rem by repeated scaled subtraction with quotient-parity sign. All carry the
> exceptional-operand lattice + round through the engine back end. Owned-redrawn.

## ALGORITHM
**Mul** (BgnMlt): result exp = expnA + expnB (re-biased by -$3ffe). The significand product is the classic
shift-add: for each bit of B's significand (lsr tmpZP), conditionally add A's significand into C, then shift C
right one place (carry-correct), extending lgth + setting a sticky bit when the product widens past SBWord. Final
leading-bit normalize. Special: 0*finite=0, Inf*finite=Inf, 0*Inf=NaN (NanMlt, Invalid).

**Xdiv** (BgnDiv): result exp = expnA - expnB. rtab1X pre-shifts both operands right one bit (so the first
subtract can't overflow) and pads A to B's length. The quotient is produced dvword at a time - a restoring
division: compare the high words, conditionally subtract B from A (restoring by re-adding on borrow), rotate the
quotient bit in, left-shift A; a sticky bit captures a non-zero remainder. Special: x/0 = Inf + DivByZero; 0/0
and Inf/Inf = NaN (NanDiv); Inf/finite = Inf; 0/finite = 0.

**rem** (BgnRem): IEEE remainder - align exponents, repeatedly subtract scaled B from A (dvword3 cycles, doing
2^16 steps when the exponent gap is large), choosing the nearer multiple; the low quotient bits drive the result
SIGN. Special: Inf rem x / x rem 0 = NaN (NanRem).

## INVARIANTS
- **Exponents add (mul) / subtract (div); the significand op is exact then rounded once.**
- **Restoring divide re-adds B on a borrow** (the quotient bit is the success/fail of the trial subtract).
- **A non-zero residue sets a sticky bit** so the final round is correct (mul widening + div remainder).
- **0xInf = NaN(NanMlt), Inf/Inf = 0/0 = NaN(NanDiv), x/0 = Inf+DivByZero, Inf rem _ / _ rem 0 = NaN(NanRem).**
- **rem sign comes from quotient parity**, magnitude is the reduced residue (|rem| <= |B|/2).

## EVIDENCE
The shift-add inner loop of BgnMlt is structurally prim.math.mul_shiftadd (occ-bump); the dvword trial-subtract-
restore is prim.math.div_shiftsub (occ-bump). The remainder's 2^16-step large-gap handling (z15s3) is the
published SANE rem. Matches IEEE-754 section 6 mul/div + 5.3.1 remainder.

## IMPL (LAYER 2)

## IMPL (LAYER-2)
`form: spec-only`. Macros _FloatMul/_FloatDiv/_FloatRem. The inner significand loops reuse the fixed-point
kernels. Filled on demand.

## PROVENANCE
GS/OS 6.0.1 tb.sane (owned-redrawn, no Apple code copied). occ. 1.
