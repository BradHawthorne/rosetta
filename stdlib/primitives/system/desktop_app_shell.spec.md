# prim.system.desktop_app_shell — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.system.desktop_app_shell`
**TAGS:** `{level: manager, form: spec-only}`  **DOMAIN:** `system/`

> MODE-S owned-redrawn distillation (GS/OS 6.0.1). No Apple code copied.

## ALGORITHM
A GS/OS desktop application is a fixed lifecycle bracket. (1) TLStartUp establishes the Tool Locator for this user. (2) The app seeds its own globals BEFORE any tool is up — critically MyMemoryID := MMStartup (the per-app Memory-Mgr user ID every later NewHandle is tagged with). (3) A VERSION GATE: GetVersionGS, mask $7FFF (strip the prototype/beta high bit), compare to a required floor ($0402 = System 6.0.1) — too-old aborts to a pre-toolbox text alert because the real alert path isn't up yet. (4) StartupTools(userID+$0100, RefIsResource, ref(toolTableID)) — the 6.0.x ONE-CALL tool bringup that reads a #rToolStartup resource listing every tool+version the app needs (replacing the hand-rolled per-tool StartUpTools list). (5) GUARD on _ToolErr=0: only if the whole tool set came up does the app install its surfaces (request-proc, OOM watcher, menus, windows) and enter the loop. (6) Teardown is the exact mirror in reverse: remove hooks, ShutDownTools(refDescriptor, initRef) (handing back the startup ref so the toolbox unwinds exactly what it brought up), TLShutDown. The run is bracketed by a SysPrefs save/restore (GetSysPrefsGS -> stash -> set app preference -> ... -> SetSysPrefsGS(old)) so the app's environment change (here: enable mount dialogs) is scoped to its lifetime.

## DATA MODEL
InitRef: the opaque ref returned by StartupTools, fed back to ShutDownTools (RefIsResource|RefIsHandle descriptor). MyMemoryID: word, the Memory-Mgr user ID (MMStartup), threaded into EVERY NewHandle. theVersion: VersionRecGS {pCount; version} — version is BCD-ish, & $7FFF before compare. SysPrefsRecGS {pCount; preferences:word} — the saved/restored environment word. The StartupTools tool-table is a RESOURCE (rToolStartup, id passed by ref), not inline code.

## INVARIANTS
- MyMemoryID MUST be captured (MMStartup) BEFORE the first NewHandle — every app allocation is tagged with it so ShutDownTools/DisposeAll can reclaim the app's heap by owner-ID. A NewHandle before MMStartup leaks across the owner partition.
- The version gate masks $7FFF before comparing — the top bit is a non-release marker; comparing the raw word mis-judges prototype ROMs.
- The body runs ONLY under _ToolErr=0 from StartupTools — a partial tool bringup must NOT install hooks or enter the loop (the missing tool would fault mid-event). On failure the app goes straight to the version/complain path and tears down only what TLStartUp brought up.
- ShutDownTools is given the SAME ref StartupTools returned (RefIsResource here) — the toolbox unwinds EXACTLY its own bringup; passing a mismatched descriptor double-frees or leaks tool state.
- SysPrefs is save-modify-restore: the OLD value is captured before the app's change and written back unconditionally on exit, so the app's environment edit never persists past its run (additive-and-reversible to the system).
- Teardown order mirrors setup (LIFO): hooks removed before tools shut down, tools before TLShutDown — a hook left installed past ShutDownTools dangles into freed tool state.

## EVIDENCE
teach.p main: TLStartUp; InitGlobals (uGlobals.inc.p: MyMemoryID := MMStartup); GSOSVersionOkay (band($7fff,version) >= $0402); InitRef := StartupTools(MyMemoryID+$0100, RefIsResource, ref(1)); if _ToolErr=0 then { GetSysPrefsGS; save oldSysPrefs; SetSysPrefsGS($8000); InstallMyRequestProc; InitMemWatcher; SetUpMenus; SetupWindows; MainEvent; CloseMemWatcher; AcceptRequests(nil,MMStartUp,nil); SetSysPrefsGS(oldSysPrefs) } else ComplainAboutSysVersion(_toolErr); ShutDownTools(RefIsHandle,InitRef); TLShutDown. Recognized as a manager-level SHAPE distinct from the OS's own manager_lifecycle_fanout (that fan-out is the toolbox dispatching BootInit/Startup/Shutdown to managers; THIS is one application driving that machinery from the top). The version-floor + one-call-resource-tool-startup is the 6.0.x-modern bringup that every desktop app instantiates.

## PROVENANCE
GS/OS 6.0.1 Teach main (teach.p, uGlobals.inc.p) — Apple, DAL (request-proc + SysPrefs scoping). occ. 1 (expect bump from any other sample app distilled).

## SIGNATURE
main: TLStartUp; app InitGlobals (MMStartup -> MyMemoryID); version-gate (GetVersionGS & $7FFF >= floor); StartupTools(userID|$0100, RefIsResource, ref(toolTableID)) one-call tool bringup; on _ToolErr=0: install app hooks, run main event loop, teardown hooks; ShutDownTools(RefIsHandle|RefIsResource, initRef); TLShutDown. SysPrefs save/restore brackets the run.
