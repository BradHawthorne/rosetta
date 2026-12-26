# prim.math.fbcc_predicate - CANONICAL SPEC (floating compare-result conditional-branch macros)

**TAGS:** `{level: kernel, form: asm}`  **DOMAIN:** `math/`

> After a SANE compare leaves an ordering status in the processor flags, these macros branch on the IEEE relation
> - including the UNORDERED (NaN) case - by testing the V/N/Z bits. Owned-redrawn.

## ALGORITHM
The compare encodes: V (overflow flag) = UNORDERED, N (negative) = LESS, Z (zero) = EQUAL, and 'greater' is the
absence of all three. Each predicate is then a 1-3 instruction branch. Examples (exact from source):
- FBGE x = BVS x (unordered) ; BEQ x (equal) - i.e. NOT-less.
- FBLT x = BMI x. FBLE x = BMI x ; BEQ x. FBGT x = BVS x.
- FBUGT x = BVS x ; BMI *+4 ; BNE x (unordered OR strictly-greater).
- FBULE x = BMI x ; BEQ x ; BVC x. FBULT x = BMI x ; BVS *+4 ; BNE x.
- FBNE x = BMI x ; BVS x ; BNE x. FBPLUS x = BPL x.

## INVARIANTS
- **Unordered is first-class:** the 'U' variants branch on V (the NaN/unordered bit); the plain ordered variants
  treat unordered as not-taken (IEEE quiet-compare semantics).
- **One macro = one logical relation** so call sites read like high-level if (a < b).
- **The macros assume the SANE compare-status flag encoding** (V=unordered, N=less, Z=equal) - inert without a
  preceding _FloatCompare.

## EVIDENCE
The 10 macros are a complete relation set over {<,<=,=,!=,>,>=} plus the three unordered-aware forms. Their
bit-tests are the exact dual of the compare's $8080/$4040/$0002/$0101 status. Matches IEEE-754 section 5.11's
predicates collapsed to the practical subset SANE callers use.

## IMPL (LAYER 2)

## IMPL (LAYER-2)
`form: asm`. The macros ARE the impl - a parameterized _FBcc &rel,&target family (house MACRO/&lab/MEND form),
authored from the spec, double-expanded in tests. Best-fit form for a tiny branch idiom.

## PROVENANCE
GS/OS 6.0.1 tb.sane (owned-redrawn, no Apple code copied). occ. 1.
