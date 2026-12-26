# prim.io.transient_resource_borrow — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.io.transient_resource_borrow`
**TAGS:** `{level: manager, form: spec-only}`  **DOMAIN:** `io/`

> Owned-redrawn distillation (GS/OS 6.0.1 Control Manager). No Apple code copied.
> ROLE: The Control Manager's un-cached LOAD → USE-ONCE → RELEASE wrapper around a single defproc dispatch. When a control's definition procedure is referenced as a RESOURCE ID (not a built-in, not a resident pointer), the manager loads that code resource into memory, sends it EXACTLY ONE message, and immediately releases it — dropping the residency CLAIM at purge level 3 (purge-not-free), so the defproc holds no *locked* residency between calls: the Memory Manager MAY reclaim the code, or it may linger (purgeable) for warm reuse. The one dispatch's result is stashed in a caller-stack slot ACROSS the release, so the return value survives even though the code and its handle are gone by the time the routine returns. This is the "borrow" tier of the Control Manager's three-way defproc-reference model (built-in resident / resident-pointer / transient-resource).

## ALGORITHM
Reached from `CallByThisID` only after the "special ID" test (low three bytes zero → the built-in `WhereTable` defprocs) has FAILED, i.e. the CtlProc is a genuine resource ID. On entry the stack holds `{message:word, ID:long}`.

1. **Unpack.** Pull `ID low → X`, `ID high → A` and mask off the super-control tag (`and #$7FFF`); pull `message → Y`. The masked long is now the pure resource ID.
2. **Pre-stage the release + reserve the result slot.** Push two dummy words (the 4-byte RESULT slot, filled in later), then lay down the ReleaseResource input frame `{rType = rCtlDefProc, ID(long)}`. The release inputs are staged BEFORE the load so the release can fire with the identical type/ID after the code is gone; the manager holds no handle, only the type/ID pair.
3. **LoadCodeResource(rCtlDefProc, ID).** The `LoadCodeResource` entry point — one of two `_LoadResource` sites in the centralized `LoadResource` PROC (the other, plain `LoadResource`, returns the raw handle un-dereferenced) — issues `_LoadResource`, which returns a handle; that handle is dereferenced ONCE to a code pointer (handle → master pointer, and the master pointer IS the code address). It transiently forces the "prompt, no Cancel" system preferences around the load (restored immediately after) and treats ANY load error as fatal (`CMDieHorribly` → `_SysFailMgr`, system death).
4. **CustomDispatch(message, codePtr).** Invoke the just-loaded defproc EXACTLY ONCE via `jsl long_call`, passing `{message, param, control-handle}` in the standard CDEF ABI, saving and restoring the manager's current `Ctlhand` around the call. Returns a long result in A/X.
5. **Stash the result across the release.** Write the returned long into the pre-reserved stack slot (`sta 7,s` / `sta 9,s`) BEFORE the release runs, so the value lives in the caller's frame and is immune to any memory movement the release causes.
6. **ReleaseResource(rCtlDefProc, ID).** A single centralized `_ReleaseResource` site with purge level `$0003` (most-purgeable) on the same type/ID drops the residency claim so the Memory Manager MAY reclaim the code. Any error is fatal.
7. **Return.** Pull the stashed result back into A/X and `rts`.

## DATA MODEL
- **resource reference:** `{rType = rCtlDefProc (the control-defproc resource type), resourceID = long}`. The ID arrives in the control's `CtlProc` field with the super-control bit (`$8000`) set in its high word; that bit is cleared before the value is used as an ID.
- **message:** word — the CDEF verb (drawCtl / testCtl / calcCRect / …) delivered to the defproc.
- **result:** long — the defproc's return value, carried in a 4-byte stack slot reserved BEFORE the load.
- **release stack frame (top → bottom at the release point):** `{ID low, ID high, rCtlDefProc, result-lo, result-hi}` — the top three words are the ReleaseResource inputs; the bottom two words are the result-carrying slot that outlives the resource.
- **purge level `$0003`:** the ReleaseResource purge-priority argument (highest = most eagerly reclaimable) — a purge-not-free semantics.

## INVARIANTS
- **LOAD-USE-RELEASE, EXACTLY ONCE:** each dispatch to a resource-backed defproc loads the code fresh, sends it ONE message, and releases it — the defproc is never cached across calls; its residency is momentary. [channel: side-effect (Resource/Memory Manager residency)]
- **RESULT SURVIVES THE RELEASE:** the one dispatch's return value is written into a stack slot reserved before the load and stored there BEFORE ReleaseResource runs, so the returned long is intact even though the code resource (and its handle) are purged by the time the routine returns. [channel: internal (stack-frame lifetime vs. resource lifetime)]
- **SAME TYPE/ID FOR LOAD AND RELEASE:** the `{rCtlDefProc, ID}` staged for the release is the identical pair passed to the load (pre-pushed on the stack, not re-derived), so acquire and release are balanced and cannot mismatch or leak — the manager retains no handle, only the type/ID. [channel: internal]
- **SUPER-CONTROL TAG MASKED BEFORE USE:** the CtlProc high-word super-control bit (`$8000`) is cleared (`and #$7FFF`) before the value is treated as a resource ID, so the tag never corrupts the ID passed to Load/Release. [channel: internal]
- **CENTRALIZED FATAL ERROR HANDLING:** the borrow's load (via the `LoadCodeResource` entry) and its release (via `ReleaseResource`) each funnel through one centralized code-resource entry point; ANY Resource Manager error is non-recoverable (`CMDieHorribly` → `_SysFailMgr` system death) by design — this dispatch has no soft-failure path. [channel: side-effect (system death on error)]
- **PURGE-NOT-FREE RELEASE:** the release sets purge level `$0003` rather than force-disposing, so the code MAY linger until the Memory Manager actually needs the space — a warm-reuse opportunity, but with no residency guarantee. [channel: side-effect (Memory Manager purge priority)]

## IMPROVEMENT
none

## EVIDENCE
`ControlMgr.asm`, source-verified by LABEL (CR-terminated source; line numbers drift, labels do not):
- **`NotSpecial`** (cited ~4512-4549): the unpack (`plx` / `pla` / `and #$7FFF` / `ply`), the reserved-4-byte result slot + pre-staged release frame (`pha` / `pha` then `PushWord #rCtlDefProc` / `pha` / `phx`), `jsr LoadCodeResource`, the deref of the returned pointer into A/X + `ply` message, `jsr CustomDispatch`, the result-stash `sta 7,s` / `txa` / `sta 9,s`, `jsr ReleaseResource`, then `pla` / `plx` / `rts`. Header comment: "We get here if we have to load the defProc's code resource."
- **`CallByThisID`**: reaches `NotSpecial` only after the low-word and middle-word zero tests fail (the low-three-bytes-zero "special" IDs dispatch through `WhereTable` to the resident built-in defprocs instead).
- **`RealCMDispatcher`**: routes a super-control whose `ctlMoreFlags & FctlProcRefNotPtr` is set (a resource reference, not a pointer) to `CallByThisID` — vs. `CallByThisPtr` for a resident pointer, vs. `DoOldWay` for old-style built-ins.
- **`LoadCodeResource`**: one of two `_LoadResource` entry points in the shared `LoadResource` PROC (the other, plain `LoadResource`, returns the raw handle un-dereferenced); after `_LoadResource` it dereferences the handle ONCE to a code pointer (`ldy #2` / `lda [TheHandle],y` / `lda [TheHandle]` — the master pointer IS the code address); `GetAndSetPrefs` / `SetPrefsToA` force "prompt, no Cancel" across the load (8-Dec-91 DAL); `bcs CMDieHorribly` → `_SysFailMgr`.
- **`ReleaseResource`** (PROC EXPORT): the single `_ReleaseResource` site with `PushWord #$0003` purge level; header comment: "This is the single place we call LoadResource in the control manager. We use a single entry point to simplify error handling. … Any error results in a system death."
- **`customDispatch`**: saves/restores `Ctlhand` around a `jsl long_call` to the defproc, passing `{message (task#), param, control-handle}`.

(Recovered by the PASS-2 Toolbox DEPTH re-walk; label-cited, source-verified — no bytes lifted.)

## PROVENANCE
GS/OS 6.0.1 Control Manager (`ControlMgr.asm`: `NotSpecial` / `LoadCodeResource` / `ReleaseResource` / `customDispatch`, reached via `RealCMDispatcher` → `CallByThisID`). Apple 1988-92. occ. 1 (NEW; PASS-2 Toolbox DEPTH re-walk 2026-07-07). Cross-refs: `prim.hi.polymorphic_defproc_ref_resolve` (the CtlProc tagged-union resolve that routes a reference here vs. `CallByThisPtr` / the built-in `WhereTable`), `prim.hi.control_class_probe` (non-invasive read of the same CtlProc field). The two sibling defproc-reference tiers — built-in (always resident, `WhereTable`) and resident-pointer (`CallByThisPtr`) — HOLD residency; only this tier borrows-and-releases.
