# prim.hi.taskmaster_event_shell — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.hi.taskmaster_event_shell`
**TAGS:** `{level: hi-behavior, form: spec-only}`  **DOMAIN:** `hi/`

> MODE-S owned-redrawn distillation (GS/OS 6.0.1). No Apple code copied.

## ALGORITHM
The desktop application's heartbeat. (1) Establish wmTaskMask ($001FFFFF = let TaskMaster do EVERYTHING it can) in the shared WmTaskRec. (2) Loop until a Done flag: (a) run IDLE HOOKS first — poll the OOM watchdog (WatchMemory), poll the disk-insert notification queue (HandleDiskInsert), poll the async-request flag (srqQuit set by the request-proc on another thread of control) and act on it; (b) call TaskMaster($FFFF, event) — it dispatches all the ROUTINE interactions internally (title-bar drag, grow, zoom, content click into the active control, menu tracking, DA events, update/activate via the window's draw-proc) and RETURNS only the codes the app must handle; (c) case on the return: wInGoAway -> close the top window, wInMenuBar/wInSpecial -> route the menu selection; everything else was already handled; (d) after each pass, if still running, re-sync menu enable/check state to the new front window (CheckFrontW); (e) SWEEP any deferred TextEdit error (TEGetLastError(fClearError)) that an interaction left pending and report it. The mask is TEMPORARILY narrowed inside modal sub-loops (find/replace set wmTaskMask:=$001F3007) and restored on exit — the one shared WmTaskRec is the rendezvous.

## DATA MODEL
Event: WmTaskRec (shared, app-global) — {what, message, when, where, modifiers, taskData (the menu hi/lo word on a menu hit), taskMask, ...}. Done: boolean (set by the Quit handler). code: the TaskMaster return word (wInDesk/wInMenuBar/wInContent/wInGoAway/wInSpecial/...). Cursor state (Arrow/iBeam ptrs) idled inside CheckFrontW. The wmTaskMask is a field of the SAME record TaskMaster reads.

## INVARIANTS
- wmTaskMask is set BEFORE the first TaskMaster call and is the contract for what the app delegates — $001FFFFF delegates the max; narrowing it (modal sub-loop) MUST be restored on sub-loop exit or the main loop silently stops handling masked interactions.
- Idle hooks run EVERY pass regardless of event — the OOM watchdog and disk-insert poll are not event-driven; skipping them on a busy event stream starves them.
- The async-request flag (srqQuit) is checked and CLEARED in the loop, not in the request-proc — the request-proc (interrupt/cross-process context) only SETS the flag; acting on it from the main loop keeps the quit on the app's own stack/context.
- Only the codes the app handles appear in the case; the DEFAULT is 'TaskMaster already did it' — adding a case for a code TaskMaster handles double-handles it.
- The deferred-TE-error sweep runs at loop bottom because TaskMaster-driven control interaction can leave a TE error with no return path; fClearError reads-and-clears so it is reported exactly once.
- Menu-state re-sync (CheckFrontW) runs only when 'not Done' — re-enabling menus during teardown races the close path.

## EVIDENCE
uEvent.inc.p MainEvent: Event.wmTaskMask := $001FFFFF; Done := false; repeat WatchMemory; ignore := HandleDiskInsert($C000,0); if srqQuitFlag<>0 then begin srqQuitFlag:=0; DoQuitItem end; code := TaskMaster($FFFF,Event); case code of wInGoAway: DoCloseTop; wInSpecial,wInMenuBar: DoMenu end; if not Done then CheckFrontW; lastTEError := TEGetLastError(fClearError,Nil); if lastTEError<>0 then MyErrorWindow(...) until Done. The mask narrow/restore is visible in uMenu.inc.p DoFindDLog/DoReplaceDLog (Event.wmTaskMask := $001F3007 ... := $001FFFFF). Recognized as the OUTER application loop (vs the Dialog Mgr modal_event_pump inner blocking loop) — same TaskMaster engine, opposite ownership (non-modal app-owns vs modal dialog-owns).

## PROVENANCE
GS/OS 6.0.1 Teach uEvent.inc.p MainEvent — Apple, DAL (srqQuit poll 19-Jan-93, OOM watch 25-Aug-92). occ. 1.

## SIGNATURE
MainEvent: set wmTaskMask; repeat { idle-hooks (memory watch, disk-insert poll, async-quit poll); code := TaskMaster($FFFF, eventRec); case code of wInGoAway/wInMenuBar/wInSpecial -> handlers; if not Done then sync-menu-state; sweep deferred TE errors } until Done. TaskMaster HANDLES the routine cases (drag/grow/content/DA) itself; the app only handles what it returns.
