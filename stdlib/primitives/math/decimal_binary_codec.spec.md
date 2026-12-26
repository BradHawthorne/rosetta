# prim.math.decimal_binary_codec - CANONICAL SPEC (binary float <-> SANE Decimal record)

**TAGS:** `{level: manager, form: spec-only}`  **DOMAIN:** `math/`

> B2D converts a binary float to a Decimal record {sgn, exp, sig:string} honoring a DecForm (FLOAT/FIXED style +
> digit count). D2B is the inverse. Both pivot on a floor-log10 estimate + power-of-ten scaling so the significant
> digits land in an integer, then formatted/parsed in decimal. Owned-redrawn.

## ALGORITHM
**B2D:** (1) special-case 0/Inf/NaN (emit '0'/'I'/'N' + the NaN hex code). (2) fplog10 estimates floor(log10|x|)
by multiplying the unbiased binary exponent + a few fraction bits by log10(2) (a fixed-point dot product). (3)
from DecForm + ilog, compute the number of significant digits len (clamped to 28) and the binary scale iscale =
len - ilog - 1. (4) ScaleIt multiplies x by 10^iscale (via the ten/ten15/tableX power-of-ten builder - a repeated-
squaring over the XTable LUT of 10^0..10^16) so the wanted digits become an integer; rounding direction is
sign/scale-compensated through RndTbl. (5) Rnd2Int rounds to that integer. (6) I2ASCII converts the integer
significand to BCD (a binary->BCD double-dabble in SED mode) then to an ASCII digit string; the loop retries with
ilog++ if the rounded value carried an extra digit.

**D2B:** parse the Decimal record's significand as a big integer (multiply-by-10-accumulate, overflow handled by
widening words rtWord), set a synthetic binary exponent, normalize, then ScaleIt by 10^(-exp) to apply the
decimal exponent. NaN/Inf strings produce the tagged values.

**DecStr** routes (by opcode) to Str2Dec/CStr2Dec (string->Decimal, the FSM scanner = a separate primitive) or
Dec2Str (Decimal->string formatter, FLOAT 'e' notation / FIXED notation with '?' on field overflow).

## INVARIANTS
- **The Decimal record is the pivot** {sgn:byte, exp:int16, sig:Pascal-string<=28}; both directions go through it.
- **floor-log10 is an ESTIMATE corrected by retry** (ilog++ + re-loop if rounding produced a carry digit).
- **Power-of-ten scaling is correctly rounded** via RndTbl sign/scale compensation (not a naive multiply).
- **Significand capped at 28 digits** (SigDigLn); excess digits become an exponent adjustment, not lost.
- **Binary->BCD uses double-dabble in SED mode**; the reverse is multiply-by-10-accumulate.

## EVIDENCE
The XTable holds exactly 10^0..10^16 as extended constants; tableX squares/multiplies them to reach any power.
The retry on carry (inc ilog; jmp b2dLoop) is the standard Steele&White-style correction. Matches the Apple
Numerics Decimal<->Binary (Num2Dec/Dec2Num) contract.

## IMPL (LAYER 2)

## IMPL (LAYER-2)
`form: spec-only`. Large; the SPEC + the XTable + the scaling kernel are the deliverable. Filled on demand (a
printf/atof for a card-resident SANE).

## PROVENANCE
GS/OS 6.0.1 tb.sane (owned-redrawn, no Apple code copied). occ. 1.
