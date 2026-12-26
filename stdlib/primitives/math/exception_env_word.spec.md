# prim.math.exception_env_word - CANONICAL SPEC (IEEE floating-point environment: sticky flags + rounding + halts)

**TAGS:** `{level: structural, form: spec-only}`  **DOMAIN:** `math/`

> One 16-bit ENVIRONMENT WORD packs the five sticky exception flags (invalid/underflow/overflow/divzero/inexact),
> the rounding DIRECTION (RN/RU/RD/RZ), the rounding PRECISION (extend/dbl/sgl), and the per-exception HALT
> enables. The procentry/procexit bracket lets a routine run with a clean default environment and merge only its
> DESERVED exceptions back into the caller's. Owned-redrawn.

## ALGORITHM
EnvWrd bit layout (the source comment 'rr-xdoui RR-XDOUI' = rounding-dir, rounding-prec, halts, exceptions):
- bits 0..4 = sticky exceptions {Invalid=1, Underflow=2, Overflow=4, DivZero=8, Inexact=$10};
- bits 8..12 (high byte) = the per-exception HALT enables (a halt fires if a raised exception's enable is set);
- bits 6..7 = rounding PRECISION (RP); bits 14..15 = rounding DIRECTION.
Operations: SetEnv/GetEnv (whole word); SetException (OR a flag in); TestException (mask + report); ProcEntry
(SAVE the current env to a caller pointer, then SET the default = clear flags + RN + extend); ProcExit (read the
accumulated flags, RESTORE the saved env, and OR ONLY the flags the inner computation legitimately raised back in
- then fire halts). The elems CLEARX/FORCEX/TESTX helpers are typed wrappers (one per flag) over GetEnv-modify-
SetEnv.

## INVARIANTS
- **Exceptions are STICKY** (OR-accumulated, cleared only explicitly) - IEEE flag semantics.
- **procentry saves + defaults; procexit restores + merges deserved** - a library call does not leak its internal
  inexact/underflow into the caller, but DOES surface a real overflow.
- **A halt fires only if the raised exception's enable bit is set** (HaltVect mechanism, below).
- **Rounding direction + precision live in the SAME word** as the flags (one get/set touches all state).
- **The 'DANGER' fix** (elems): procentry must record the env into save_env (not the uninitialized old_env) so
  procexit restores the right value - a load-bearing correctness note.

## EVIDENCE
The RR-XDOUI mnemonic + the FBxx exception equs (invxcp/unfxcp/ovfxcp/dvzxcp/inexcp) pin the bit layout. The
CLEARX/FORCEX/TESTX triple in elems is one-per-flag. Matches IEEE-754 section 7 (flags) + section 4 (rounding) +
the SANE ProcEntry/ProcExit environment-access calls.

## IMPL (LAYER 2)

## IMPL (LAYER-2)
`form: spec-only`. A small record + accessor macros _FPGetEnv/_FPSetEnv/_FPProcEntry/_FPProcExit. Filled on
demand.

## PROVENANCE
GS/OS 6.0.1 tb.sane (owned-redrawn, no Apple code copied). occ. 1.
