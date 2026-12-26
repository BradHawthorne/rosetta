# prim.math.halt_vector_trap - CANONICAL SPEC (exception-triggered user halt-handler dispatch)

**TAGS:** `{level: kernel, form: spec-only}`  **DOMAIN:** `math/`

> When a floating operation raises an exception whose HALT is enabled, SANE transfers control to a user-installed
> handler address (the Halt Vector) by fabricating a return frame and RTL-ing into it - so the handler runs as if
> the FP call had jumped to it, and can inspect/repair the result. Owned-redrawn.

## ALGORITHM
TrpHd1 (the back-end trap head): mask the raised flags (tmpflgs & $1F) against the enabled exceptions in EnvWrd.
If any enabled exception fired AND a HaltVect is non-zero, call HaltMech. setHV builds the transfer: load the
3-byte HaltVect (stored as address-1, the RTL bias), decrement it (handling the carry into the high word), push
the two high bytes, push a dummy DBR byte, store the two low bytes - forming a stack frame that RTL dispatches to
HaltVect-1+1 = the handler. The handler runs, then control resumes. getTV/setTV read/write the 2-long Halt Vector.
If no halt fires, the raised flags are just OR-ed into EnvWrd (sticky) and the call exits.

## INVARIANTS
- **Halt fires only on (raised AND enabled)** - a raised-but-disabled exception is merely sticky.
- **The vector is stored as address-MINUS-1** (the 65816 RTL +1 bias) and dispatched via a fabricated RTL frame -
  the same idiom as defproc_handoff / tail_dispatch_thunk.
- **Carry into the high word is handled** when decrementing the vector (noCryHV).
- **A zero Halt Vector = no handler**, exceptions stay sticky only.
- **The handler sees the result + the environment**, enabling trap-and-repair (IEEE trap handler model).

## EVIDENCE
The setHV/HaltMech fabricated-frame is structurally identical to the WindMgr defproc_handoff longCall and the
Desk Mgr tail_dispatch_thunk (occ-bump cross-ref). The 11Aug86 'Halt vector mechanism fixed' dated note is the
regression invariant. Matches IEEE-754 section 8 (alternate exception handling / traps).

## IMPL (LAYER 2)

## IMPL (LAYER-2)
`form: spec-only`. Macro _FPHaltDispatch. Filled on demand.

## PROVENANCE
GS/OS 6.0.1 tb.sane (owned-redrawn, no Apple code copied). occ. 1.
