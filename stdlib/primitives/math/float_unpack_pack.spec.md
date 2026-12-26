# prim.math.float_unpack_pack - CANONICAL SPEC (format-agnostic float load <-> canonical fraction)

**TAGS:** `{level: kernel, form: spec-only}`  **DOMAIN:** `math/`

> UnPck: read an operand in ANY external format (int/lng/sgl/dbl/ext/comp) and produce the canonical wide
> {tag,sign,expn,lgth,Frct}. pck: the inverse - round (via ck4URO) then store the canonical C-register to the
> destination format with the right bias, implicit-bit, and saturation. Owned-redrawn.

## ALGORITHM

**UnPck** branches on the format index `fence`:
- **Fixed formats** (Lng/Int/Comp): copy 2's-complement words in; if negative, negate-into-magnitude (signB=1);
  left-justify by stripping leading zero words (each empty word advances the word count + a synthetic exponent
  bias lgth*8 + $3ffe); a Comp all-ones fraction is the Comp-NaN special.
- **Floating formats** (Sgl/Dbl/Ext): peel the sign bit (asl;rol signB), strip it from the exponent. For Dbl/Sgl,
  RIGHT-shift the packed fields by ShftDS to word-align the significand, RESTORE the IMPLICIT leading 1 (or set
  the denormal tag + bump exponent if stored exp=0), then re-bias with ExpAdj. exp==MaxExp routes to NaNInf: a
  fraction with only the leading bit set = Infinity (tag -2); else a NaN - the non-signaling bit ($4000)
  distinguishes quiet (-3) from signaling (-4), and a signaling NaN is promoted to quiet + sets Invalid. TailOff
  strips trailing zero words to the minimal lgth.

**pck** (after ck4URO rounded): if the C tag is zero/Inf/NaN, stuff the format's canonical zero/Inf/NaN pattern
(ZIN/LdMxXp); else re-pack: for floats reverse the ShftDS word-align + drop the implicit bit + subtract ExpAdj;
for fixed types convert magnitude back to 2's-complement and clamp at MaxAdj (integer overflow -> max-negative +
Invalid, the 26Feb87 fix).

## INVARIANTS
- **Implicit-bit symmetry.** Float UnPck RESTORES the hidden leading 1; pack DROPS it. A denormal (stored exp 0)
  is the exception: no implicit bit, tag=1.
- **Bias is per-format and applied exactly once** (ExpAdj/MaxExp/MinExp/MaxAdj indexed by format).
- **Integer overflow on narrowing sets Invalid + delivers max-negative** (MxNgI, klh 26Feb87) - not a wrap.
- **A signaling NaN read is promoted to quiet + raises Invalid** (no silent sNaN propagation).
- **Comp large-value conversion** (12 Dec 88): FrctB+2..+8 zeroed before a Comp unpack to stop garbage.

## EVIDENCE
The DT tables are self-consistent across the 8 formats. The dated fixes (26Feb87 int-overflow; 12Dec88 comp/NaN)
are the regression invariants. Matches IEEE-754 encode/decode (hidden bit, bias, denormal, NaN/Inf) for sgl/dbl +
the Apple 80-bit extended.

## IMPL (LAYER 2)

## IMPL (LAYER-2)
`form: spec-only`. Reusable as a parameterized macro family _FloatUnpack &fmt / _FloatPack &fmt driven by the
format-table row. Filled on demand.

## PROVENANCE
GS/OS 6.0.1 tb.sane (owned-redrawn, no Apple code copied). occ. 1.
