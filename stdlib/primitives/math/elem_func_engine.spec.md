# prim.math.elem_func_engine - CANONICAL SPEC (the elementary-function dispatch front, riding on the FP engine)

**TAGS:** `{level: manager, form: spec-only}`  **DOMAIN:** `math/`

> The second SANE engine: log/exp/power/trig/financial/random. It pops operand addresses, CLASSIFIES them,
> handles NaN precedence, brackets the computation in a procentry/procexit ENVIRONMENT save/restore, dispatches
> by opcode to a per-function routine, and stores the result - all single-entry/single-exit by routing its final
> exit back through the FP engine's back end. Owned-redrawn.

## ALGORITHM
1. **Entry:** busy-flag++, save DP/DBR (shares the FP engine's zero-page register file). Pop the 6-byte return +
   the opword; opword>>1 indexes ADDR_TAB (how many operand addresses to pop: 1/2/3) and ELEMSTAB (the per-
   function routine).
2. **Operand fetch + classify:** COPY_EXTEND copies each pointed-to extended operand into a DP work slot;
   CLASSIFY returns its class (Inf/Zero/Norm/Denorm/NaN) + sign. One/two/three-address calls fake a Source2 =
   Dest copy so the downstream code is uniform.
3. **NaN precedence:** if either source is a NaN, route through floating-add so the engine's NaN-precedence picks/
   propagates the right NaN (and touches a signaling NaN); else convert/move and continue.
4. **Env bracket:** DOPROCENTRY saves the caller's environment + sets the default (so internal rounding/flags
   don't leak); RESULTDELIVERED restores it, signals only the deserved exceptions, stores the result, then exits
   via the FP back end (procexit) - 'SANE looks like one entry, one exit'.
5. **Sub-call layer (CALLx_SANE/CHECKOP):** the function bodies invoke FP arithmetic via typed shims: CALL_SANE
   (2-arg ext), CALLI_SANE (2-arg, result integer), CALL1_SANE (1-arg ext), CALL1V_SANE (1 immediate int arg),
   CALL0_SANE (0-arg env call), CALL_ELEMS (recursive elem call). CHECKOP resolves an operand INDEX (into the
   OPERAND table of F_* slots) to a full 4-byte address, distinguishing DIRECT-PAGE operands (indices 0..18 or
   92..98 -> D + offset) from ROM CONSTANTS (else -> 0,DBR,offset). The F_* equ space + the OPERAND DC.W table are
   the indirection that lets every routine name operands/constants by symbol.

## INVARIANTS
- **Single entry/single exit via the FP back end** (procexit) - the halt mechanism sees one exit.
- **NaN precedence delegated to floating-add** (never re-implemented).
- **Environment saved at procentry, restored at procexit; internal flag churn does not leak.**
- **CHECKOP's DP-vs-ROM split is index-ranged** (0..18, 92..98 are DP; the rest ROM) - the load-bearing operand-
  resolution invariant; mis-ranging addresses the wrong memory.
- **One/two-address calls synthesize Source2=Dest** so all bodies are 3-address-uniform.
- **klh 8Nov86/24Nov86 classify fix** is load-bearing (the CLASS_2 D/B save).

## EVIDENCE
ADDR_TAB and ELEMSTAB are parallel 16-entry tables (LN..RANDOM). The OPERAND table's F_* offsets match the DP-
equate layout. The KLUGE* helpers are the de-duplicated common call sequences (the 'Apr 3 1985 CRL clean up
redundant code' note). Matches the Apple Numerics elems (Elems816) toolset contract.

## IMPL (LAYER 2)

## IMPL (LAYER-2)
`form: spec-only`. Large dispatch front; SPEC + the CHECKOP resolver + the OPERAND table are the deliverable.
Filled on demand.

## PROVENANCE
GS/OS 6.0.1 tb.sane (owned-redrawn, no Apple code copied). occ. 1.
