# prim.system.toolcall_save_restore_frame — CANONICAL SPEC (port/clip/region save -> work -> restore with a counted staged-cleanup ladder)

**TAGS:** {level: structural, form: spec-only}  DOMAIN: system/

> MODE-S distillation of GS/OS 6.0.1 LineEdit StdEntry/StdExit + AExit/BExit/CExit. Owned-redrawn. The reusable 'set up a graphics editing context, do work, then unwind in EXACT reverse with per-stage error capture' bracket. Distinct from prim.system.tool_callframe (the WCM busy/DBR/DP dispatcher frame): this is the GRAPHICS-STATE + RESOURCE acquisition/release frame with a counted error-unwind ladder.

## ALGORITHM (language-neutral, owned-redrawn)
ENTRY (StdEntry): save the param strip-size; clear the error count; LOCK+deref the record handle and the line handle to DP pointers; save the current GrafPort; SetPort to the record's port; NewRgn (a temp clip region); GetClip into a saved-clip handle; ClipRect to the view rect; intersect (SectRgn) the saved clip with the view clip so editing is bounded. Each acquisition that can fail increments an error count and JUMPS INTO the unwind ladder at the matching stage (so a failure at stage k unwinds exactly stages k-1..0 already done — no over-release).
EXIT/UNWIND (StdExit -> AExit -> BExit -> CExit), a fall-through ladder where each stage is also an entry point the failure paths jump to:
- AExit: SetClip (restore original clip)
- BExit: DisposeRgn (free the temp clip region)
- CExit: SetPort (restore original port); UnLockLine; UnLockRec
Then if the error count is nonzero, pop exactly that many staged error codes off the stack and return the error; else return success. The error count is the bookkeeping that makes the staged unwind exact.

## INVARIANTS
- Acquisition and release are STRICTLY paired and LIFO: a failure at any acquisition jumps into the unwind at precisely the stage that releases what was already acquired (NewRgn failure -> CExit only; GetClip failure -> BExit; ClipRect/SectRgn failure -> AExit). Over- or under-release corrupts the port/region state.
- The error count is incremented per failed stage and decremented per popped error on exit — exit pops EXACTLY as many error codes as were pushed (the counted-unwind invariant).
- The original GrafPort and clip are ALWAYS restored on exit, success or failure (the bracket guarantees no leaked port/clip even on error).
- The record + line handles are locked for the duration (so their dereferenced pointers stay valid across compacting calls) and unlocked exactly once on exit.
- StdEntry2 is a re-entry that skips the record-handle fetch (the handle already in the DP) — used by LETextBox which built the record itself.

## EVIDENCE
StdEntry's lock+SetPort+NewRgn+GetClip+ClipRect+SectRgn sequence with per-step inc ErrFlag + jmp {C,B,A}Exit, StdExit's AExit/BExit/CExit fall-through, the ErrFlag count-and-pop exit, StdEntry2's skip-fetch entry.

## PROVENANCE
GS/OS 6.0.1 le.asm — Cheryl Ewy, Steven Glass, Harry Yee. (c) Apple 1986-1989. occ. 1 (xsub: the same save/restore bracket recurs in TextEdit and other drawing toolsets). MODE-S; no Apple code copied.

## IMPL (LAYER 2) — ON DEMAND
spec-only; an asm/C bracket on demand (acquire-ladder + counted-unwind). Sibling of prim.system.tool_callframe.
