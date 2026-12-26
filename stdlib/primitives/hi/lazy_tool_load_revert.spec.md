# prim.hi.lazy_tool_load_revert — CANONICAL SPEC (load+start a heavyweight toolset only when a feature is invoked, and revert it exactly on close)

**CANONICAL PRIMITIVE:** prim.hi.lazy_tool_load_revert
**TAGS:** {level: hi-behavior, form: spec-only}  DOMAIN: hi/
OWNED - NO APPLE CODE COPIED.

> Owned-redrawn distillation of the GS/OS 6.0.1 General control panel's About-box tool loader (general.aii ham/stt/dom, Michael V. Stein 1990). The reusable technique: a transient feature (here the About text, which needs the Font Manager + TextEdit) loads + starts up those toolsets ONLY when the feature is invoked, tracks per-tool what it had to LOAD vs merely START, and on the feature's exit UNWINDS exactly and only what it did — leaving the toolset population identical to before. The cost (RAM + startup time) is paid only by users who open the feature.

## ALGORITHM (language-neutral, owned-redrawn)

For each heavyweight toolset T the feature needs, on FEATURE-ENTER (here AboutCDEV):
1. QUERY ACTIVE: ask T's Status (FMStatus/TEStatus). If already ACTIVE (some other client started it), record nothing for T and use it as-is (do NOT start or load — you must not shut down a tool you didn't start).
2. QUERY LOADED: if not active, ask whether T's code is present (the Status carry / a load query). If NOT loaded: LoadOneTool(T) inside a LOAD-OR-ALERT-RETRY loop (on load error, show an alert; if the user gives up, abort the feature; if retry, loop) and set the LOADED flag for T (so revert will UnloadOneTool it).
3. ALLOCATE THE TOOL'S WORK PAGE: many toolsets need a caller-supplied direct-page/work buffer. NewHandle one page ($100) with the locked+fixed+fixed-bank+page-aligned attributes ($C005); on OOM, fall back to the degraded feature (here GeneralAbout2, the 'not enough memory' box) instead of failing.
4. START: T.Startup(memID, dpAddr) inside a START-OR-ALERT-RETRY loop; set the STARTED flag for T (so revert will Shutdown it). A memory-manager-class error aborts to the degraded path; any other error re-alerts.
Then build the feature's content.

On FEATURE-EXIT (here a deactivate event, or CloseCDEV), REVERT in the mirror order, gated by the flags:
5. if STARTED(T): T.Shutdown.
6. if LOADED(T): UnloadOneTool(T).
7. dispose every work handle allocated in step 3; zero the handle cells.
8. clear all started/loaded flags. The toolset population is now identical to before feature-enter.

## DATA MODEL
- per-needed-toolset T: a STARTED flag (we called T.Startup) and a LOADED flag (we LoadOneTool'd T) — TWO independent booleans, because 'started' and 'loaded-by-us' are different reversions (Shutdown vs UnloadOneTool) and either may be true without the other.
- per-toolset a work-page handle cell (0 = none allocated), the memID + DP address it was started with.
- the load/start retry result: an alert-window return code (give-up vs retry).

## INVARIANTS
1. NEVER SHUT DOWN WHAT YOU DIDN'T START: if Status says T is already active on entry, do not Startup and do not set STARTED — so revert leaves it running for its real owner. (ham: `FMStatus; beq ...; ... TEStatus; bne textIsActive`.)
2. STARTED vs LOADED ARE SEPARATE REVERSIONS: Shutdown undoes Startup; UnloadOneTool undoes LoadOneTool; the two flags are independent and each gates its own revert step (stt does FMShutDown iff fontF, UnloadOneTool($1b) iff font2F, TEShutdown iff textF, UnloadOneTool($22) iff text2F).
3. SYMMETRIC + IDEMPOTENT REVERT: revert runs in mirror order and clears its flags, so a second revert (e.g. deactivate fires twice) is a no-op (`stz fontF/font2F/textF/text2F` at the end).
4. LOAD/START FAILURE IS RECOVERABLE, NOT FATAL: a load/start error shows an alert and offers retry; the user may give up (abort the feature cleanly) — the CDEV never dies. OOM for the work page falls back to a DEGRADED feature, not an error.
5. WORK PAGES ARE LOCKED+FIXED+PAGE-ALIGNED: the toolset DP buffers are NewHandle'd $C005 (locked, fixed, fixed-bank, page-aligned) — a toolset's direct page must not move, so it is fixed; disposed on revert.
6. REVERT IS TRIGGERED BY DEACTIVATE, NOT ONLY EXPLICIT CLOSE: the feature reverts on the window's DEACTIVATE event (hem: ActivateEvt + the deactivate modifier -> stt+dom) as well as CloseCDEV — so switching away tears the transient tools down promptly.

## EVIDENCE
- general.aii ham: `FMStatus/beq ham1` (skip if FM inactive — don't touch); `bcc ham3` (already loaded); `inc font2F` (mark we loaded it); the LoadOneTool($1b) with `bcc ham3 / jsr daw / tax/beq ham7(quit) / bra ham2(retry)` load-or-alert-retry loop; the NewHandle $C005 one-page work buffer (`bcs ham6` OOM->ham14 GeneralAbout2 degraded); `FMStartup` then `inc fontF`; the parallel TextEdit block (TEStatus/LoadOneTool $22/text2F, TEStartup/textF).
- general.aii stt: `lda fontF/beq; FMShutDown` then `lda font2F/beq; UnloadOneTool $1b` then `lda textF/beq; TEShutdown` then `lda text2F/beq; UnloadOneTool $22` then `stz fontF/font2F/textF/text2F`.
- general.aii dom: dispose tehdl + fmhdl handles, stz the cells. hem: ActivateEvt + (modifiers lsr; bcc=deactivate) -> `jsr stt / jmp dom`. ctc (CloseCDEV): `jsr stt / jmp dom`.

## PROVENANCE
GS/OS 6.0.1 General control panel — Michael V. Stein, 03/01/90. (c) Apple 1990. occ. 1. CROSS-REF prim.io.tool_version_probe (the LoadOneTool/UnloadOneTool bracket), prim.system.shared_service_refcount (the lifecycle-balance sibling). Owned-redrawn; no Apple code copied.

## IMPL (LAYER 2) — ON DEMAND
spec-only. A C / asm helper family on demand: `WithTransientTool(toolNum, statusFn, startupFn, &startedFlag, &loadedFlag, &workHdl)` for enter + a mirror `RevertTransientTool` — the started/loaded ledger is the load-bearing state. Optional/heavyweight sub-panels can consume this so they cost nothing until opened and leave the machine pristine on close.
