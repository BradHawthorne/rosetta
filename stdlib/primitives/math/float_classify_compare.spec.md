# prim.math.float_classify_compare - CANONICAL SPEC (IEEE total compare + classify)

**TAGS:** `{level: kernel, form: spec-only}`  **DOMAIN:** `math/`

> cmpar produces a 2-byte status (returned via pendingX, then loaded so the processor N/V/Z reflect it) that
> encodes the four ordering outcomes (<, =, >, unordered). class returns the operand's class (normal/denorm/zero/
> Inf/NaN) and sign. Owned-redrawn.

## ALGORITHM
**Compare** (cmpar2): both operands are reduced to a comparable key handling sign, then compared by exponent then
significand word-by-word, padding the shorter significand with zeros. The outcome is encoded as a status byte
pair: $0002=equal, $8080=less, $4040=greater, $0101=unordered (a NaN operand, which also raises Invalid for the
cpx/cmp-signaling variant). The encoding is chosen so the SANE FBxx macros (below) map any IEEE relation onto a
single conditional branch by testing V/N/Z.

**Classify** (class): from the operand tag, build a word whose high bit is the sign and whose low byte is the
class code (the SANE 'class' enum). Used by the elementary functions to branch on operand kind without arithmetic.

**z2x/x2z** are the format-convert opcodes (to/from extended) reusing UnPck/pck.

## INVARIANTS
- **A NaN operand -> unordered ($0101)**; the cpx/cmp(signaling) variant additionally sets Invalid, the plain cmp
  does not (IEEE quiet vs signaling compare).
- **The status encoding is the FBcc contract:** V (overflow) = unordered, N = less, Z = equal - so FBGE =
  BVS(unordered)|BEQ, FBLT = BMI, etc., are exact (see prim.math.fbcc_predicate).
- **Total order over sign+exp+significand**, shorter significand zero-extended before the word compare.

## EVIDENCE
The four status constants ($0002/$8080/$4040/$0101) feed XitFP which loads pendingX so the flags are live for the
caller's FBxx branch. The class enum matches the elems FCINF/FCZERO/FCNORM/FCDENORM codes. Matches IEEE-754
section 5.11 compare (four relations incl. unordered).

## IMPL (LAYER 2)

## IMPL (LAYER-2)
`form: spec-only`. Macro _FloatCompare/_FloatClassify. Filled on demand.

## PROVENANCE
GS/OS 6.0.1 tb.sane (owned-redrawn, no Apple code copied). occ. 1.
