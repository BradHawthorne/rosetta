# prim.math.float_normalize - CANONICAL SPEC (significand normalize / denormalize with sticky)

**TAGS:** `{level: kernel, form: spec-only}`  **DOMAIN:** `math/`

> NrmlzC: shift a significand LEFT until its leading bit is 1, decrementing the exponent (word-granular first,
> then bit-granular). DnrmC: shift RIGHT by N (exponent alignment / underflow), accumulating a STICKY bit so no
> precision is silently lost. Owned-redrawn.

## ALGORITHM
**Normalize** (NrmlzC): if the leading word is zero, slide whole words up (lsr a = word-count, move FrctC+2->FrctC)
and subtract 16 from the exponent per word; then bit-normalize (BgnNrmC: rol the significand one bit, dec exponent)
until bit 15 of the leading word is set. A fully-zero significand short-circuits to ZrRslt (a signed zero whose
sign honors the rounding direction: RD gives -0).

**Denormalize** (DnrmC): given a right-shift count in expnX (clamped to MaxShft[fmt]): do the BIT part (expnX & 15
ror's, choosing the <9 vs >=9 direction for fewer shifts) then the WORD part (expnX>>4 whole-word moves), and as
each non-zero word falls off the right end, OR a STICKY bit into the surviving LSB so later rounding sees that
bits were lost. TailOff then strips trailing zero words to minimize lgth.

## INVARIANTS
- **Leading-bit guarantee:** after NrmlzC, bit 15 of Frct[0] is 1 (unless the value is zero).
- **Exponent compensates every shift:** left shift => exp--, right shift => exp++ (whole-word = +/-16).
- **No silent bit loss on right shift:** any 1 shifted past the working width becomes the sticky bit.
- **Shift count clamped** to MaxShft[fmt] (a far-larger shift = full underflow).
- **Zero result picks its sign from the rounding mode** (RD -> -0), not from operands.

## EVIDENCE
NrmlzC is called from add/sub (after a cancelling subtract), from div, and standalone (an exported entry). DnrmC
is called by add/sub (exponent align) and by ck4URO (underflow). The word-then-bit two-phase structure matches the
textbook normalize; the sticky-on-denorm is the IEEE inexact source.

## IMPL (LAYER 2)

## IMPL (LAYER-2)
`form: spec-only`. Two macros _FloatNormalize / _FloatDenormalize &count. Filled on demand.

## PROVENANCE
GS/OS 6.0.1 tb.sane (owned-redrawn, no Apple code copied). occ. 1.
