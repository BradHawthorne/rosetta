# prim.system.shared_service_refcount - CANONICAL SPEC (GS/OS-leg)

TAGS: {level: structural, form: spec-only}  DOMAIN: system/
OWNED - NO APPLE CODE COPIED.

## ALGORITHM (language-neutral)
An expensive shared SERVICE (here the Resource Manager + a logged-in converter + an open fork) must be started exactly once when the FIRST user needs it and torn down when the LAST user is done - across multiple, independently-opened/closed users:
  START(): if the service is already up (a 'started' sentinel set) -> return success immediately. Else: start the service, perform its one-time setup (log in the converter, open the fork), record the sentinel (the open resfile number) - idempotent on the already-started path.
  per-user OPEN: increment the user count.
  per-user CLOSE: decrement the user count.
  STOP(): only if the user count is 0 AND no other long-lived user (the main window) is open -> tear down (force-close the fork, shut the service, clear the sentinel). Otherwise leave it running.
The service is thus reference-counted by the live user population, started lazily on first use and stopped eagerly when idle - but NEVER stopped while any user (or a separate long-lived holder) remains.

## DATA MODEL
- the 'started' sentinel: a non-zero service handle/refnum (0 = not started) doubling as the idempotency guard.
- the user count: an integer bumped on open / dropped on close.
- an additional long-lived holder flag (the main window) that also pins the service.

## INVARIANTS
1. START IS IDEMPOTENT: if the sentinel is set, START is a no-op success (so any user may call START defensively). The sentinel IS the open service handle (one value, two jobs).
2. STOP ONLY AT ZERO + NO OTHER HOLDER: tear down iff user count == 0 AND the long-lived holder is absent; a non-zero count OR a live holder pins the service. [DAL 3-Sep-91 'check if we should shut down the Resource Manager'; 6-Feb-92 'keep the data around when ANY of our windows are open'.]
3. TEARDOWN IS FORCING: the fork is closed with the force bit (it may be referenced) and the sentinel cleared so a later START restarts cleanly.
4. COUNT IS BALANCED: every per-user open has exactly one matching close (AdjustNumCDevsOpen +1/-1); an imbalance either leaks the service (never stops) or stops it under a live user (crash). [the orphaned-Control-Panel fixes.]
5. THE GUARDS ARE RE-ENTRANCY-SAFE: START/STOP run with a known bank and do not assume the count is stable across a call that could re-enter (they re-read it).

## EVIDENCE
- CtlPanel.aii StartResourceManager: `clc; lda MainResfile; bne done` (idempotent) -> MMStartUp/OpenResourceFileByID + GetCodeResConverter/ResourceConverter login -> `GetCurResourceFile; sta MainResFile` (sentinel). StopResourceManager: `ldx MainResFile; beq dontStop; lda NumCDevsOpen; bne dontStop; lda MainWindPtr+1; bne dontStop` -> force-close (`ora #$8000`) + ResourceShutDown + `stz MainResFile`. AdjustNumCDevsOpen: +1 on open, -1 on close.
- the 3-Sep-91 + 6-Feb-92 + 8-Jul-91 dated fixes -> invariants 2,4.

## PROVENANCE
- Source: GS/OS 6.0.1 - A.U.G/CtlPanel/CtlPanelNDA/CtlPanel.aii (Start/StopResourceManager, AdjustNumCDevsOpen).
- Authors: David A. Lyons. (c) Apple 1991-1993.
- Leg / piece: GS/OS leg . aug.ctlpanel.core . occ.1
- Owned-redrawn: re-authored; no Apple code copied.
