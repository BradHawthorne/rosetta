# prim.system.reentrant_host_state - CANONICAL SPEC (GS/OS-leg, single-host serves many re-entrant instances)

TAGS: {level: structural, form: spec-only}  DOMAIN: system/
OWNED - NO APPLE CODE COPIED.

## ALGORITHM (language-neutral)
A host implemented with SINGLETON working state (ONE shared call vector, ONE flags buffer, ONE 'active instance' pointer, ONE current-resource-file) must nonetheless serve MULTIPLE concurrently-open instances, AND those instances can RE-ENTER the host (an open instance calls GetNextEvent / TaskMaster, which dispatches an event to a DIFFERENT instance, which uses the same singletons). To stay correct without making the state per-instance, the host VIRTUALIZES the singletons around every re-entrant boundary:
  - SAVE: before dispatching into an instance (or before any call that can pump events), push the whole singleton bundle {activeWindow, activeResFile, callVector, flagsBuffer} onto the stack.
  - RESTORE: after the call returns, pop the bundle back - so whatever re-entrant activity ran in between left the singletons exactly as this level had them.
  - REBIND: when control legitimately switches to a different active instance, RECONSTRUCT the singletons from THAT instance's durable per-instance record (here the window refcon: resFileNum, codePtr, the flags). So the singletons are a CACHE of the active instance's record, re-derivable at any switch point.
The durable per-instance state lives attached to each instance (the window refcon); the singletons are transient and always either save/restored (across re-entry) or rebuilt (across a switch). This lets a small, simple, single-vector host behave like N independent instances.

## DATA MODEL
- the SINGLETON bundle (saved as one unit): {activeWindowPtr:long, activeResFileNum:word, callVectorOperand:3 bytes, flagsBuffer:fixed block}.
- the DURABLE per-instance record (the source of truth on a switch): the window refcon = {resFileNum, codePtr, itemPtr, ...}.
- save = LIFO push of the bundle; restore = LIFO pop; rebuild = copy from the refcon into the singletons.

## INVARIANTS
1. SAVE/RESTORE BRACKETS EVERY RE-ENTRANT CALL: any host call that may pump events (so a different instance may run) is bracketed; an unbracketed re-entry corrupts the active instance's view. [DAL 16-Apr-91 'CDev puts up a modal dialog that calls GetNextEvent, must not confuse another open CDev'; 29-Sep-91 'RunQueue task was not calling Push/PopGlobalStuff'.]
2. THE BUNDLE IS SAVED AS ONE UNIT: all four singletons travel together (a partial save desynchronizes vector vs flags vs window). The 8-Jul-91 'no longer trashes memory when closing an orphaned Control Panel' fix is a consequence of completing the bundle.
3. SWITCH => REBUILD FROM THE DURABLE RECORD, never trust the stale singleton: on activating a different instance, the singletons are re-derived from its refcon (SetupCDevGlobals), not assumed.
4. THE DURABLE RECORD IS THE TRUTH: per-instance state lives in the refcon (survives any re-entry); the singletons are a derived cache. Losing the singletons (after deep re-entry) is recoverable by a rebuild; losing the refcon is not.
5. POP IS EXACT-INVERSE OF PUSH: same fields, same order reversed (the FlagsBuffer is pushed high-to-low and popped low-to-high) - any asymmetry leaves the stack/state skewed.

## EVIDENCE
- CtlPanel.aii PushGlobalStuff: pushes TheCDevWindow(+2,+0), CDevResNum, JumpToCDev+2,+1, then the FlagsBuffer high-to-low; PopGlobalStuff pops the exact inverse. SetupCDevGlobals: GetWRefCon -> reload CDevResNum + JumpToCDev+1/+2 from owbResFileNum/owbCDevCodePtr. GetDeskWindowPtr: re-fetch the active NDA window.
- the dated fixes (16-Apr-91, 8-Jul-91, 29-Sep-91) each cite a missing/partial bracket as the bug -> invariants 1,2.

## PROVENANCE
- Source: GS/OS 6.0.1 - A.U.G/CtlPanel/CtlPanelNDA/CtlPanel.aii (Push/PopGlobalStuff, SetupCDevGlobals).
- Authors: David A. Lyons. (c) Apple 1991-1993.
- Leg / piece: GS/OS leg . aug.ctlpanel.core . occ.1
- Owned-redrawn: re-authored; no Apple code copied.
