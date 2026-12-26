# prim.math.float_sqrt - CANONICAL SPEC (correctly-rounded IEEE square root)

**TAGS:** `{level: kernel, form: spec-only}`  **DOMAIN:** `math/`

> Square root of a canonical operand: halve the exponent (pre-shifting the significand when the exponent is odd),
> then extract the root significand one bit at a time by the schoolbook 'try-bit' method, accumulating a sticky
> bit for correct rounding. Owned-redrawn.

## ALGORITHM
1. **Special cases:** sqrt(-x)=NaN(NanSqrt,Invalid) for finite negative; sqrt(+0)=+0, sqrt(-0)=-0, sqrt(+Inf)=+Inf;
   a NaN passes through.
2. **Exponent:** result exp = (expnB + bias) / 2. Because the exponent halves, if it is ODD the significand is
   pre-right-shifted one bit (rtB1) so an integer halving is exact.
3. **Bit-by-bit root** (z18s8..z18s17): maintain a trial root FrctC with a moving mask bit. At each step, set the
   candidate bit (OR the mask), compare/subtract the candidate from the running remainder FrctB; if the subtract
   succeeds, keep the bit and add the mask back (the '2*root' update); else restore. Shift the mask down; widen
   lgth as the root grows.
4. **Sticky:** any non-zero residue after the last bit sets a sticky bit (z18s18) so the final NrmlzC + round is
   correctly rounded.

## INVARIANTS
- **Odd exponent => pre-shift the significand** (so exp/2 is exact and the radicand is in [1,4)).
- **The try-bit keep/restore is the digit-recurrence** (each accepted bit subtracts (2*partial+bit)*bit).
- **Residue -> sticky** so sqrt is correctly rounded (the IEEE requirement, not merely approximate).
- **sqrt(-finite) = NaN(NanSqrt)+Invalid; sqrt(+/-0)=+/-0; sqrt(+Inf)=+Inf.**

## EVIDENCE
The moving-mask subtract/restore loop is the classic binary digit-by-digit sqrt; the rtB1 odd-exponent
prehandling + the trailing sticky make it IEEE-correctly-rounded (the SANE guarantee). Sibling of the IntMath
int_sqrt which uses the odd-number-summation trick for INTEGERS - same problem, different data model.

## IMPL (LAYER 2)

## IMPL (LAYER-2)
`form: spec-only`. Macro _FloatSqrt. Filled on demand.

## PROVENANCE
GS/OS 6.0.1 tb.sane (owned-redrawn, no Apple code copied). occ. 1.
