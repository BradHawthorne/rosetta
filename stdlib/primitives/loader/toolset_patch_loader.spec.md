# prim.loader.toolset_patch_loader — CANONICAL SPEC (RAM toolset/patch loader: unload-old, load-new, install via SetTSPtr)

**TAGS:** {level: structural, form: spec-only}  DOMAIN: loader/

> MODE-S distillation of GS/OS 6.0.1 LineEdit le.loader.asm + the FakeGetLEDefProc dynamic-segment trick. Owned-redrawn. The standalone loader stub that installs a RAM toolset (or patch) into the live dispatch tables, AND the lazy dynamic-segment load that brings a tool's defproc in only when first asked for.

## ALGORITHM (language-neutral, owned-redrawn)
INSTALL (le.loader.asm, a tiny standalone S16 run at install time): set DBR; UNLOAD any previous instance of this tool via UserShutdown(userID); InitialLoad the new tool file by pathname (returns the starting address of its function-pointer table); SetTSPtr(systemCall=0, toolNumber, tableAddr) to point the toolset's dispatch slot at the loaded table; SetDefaultTPT (make this the default tool-pointer-table so the patch survives a tool-table reset); Quit. A load failure routes to SysFailMgr with a diagnostic string. The optional `brk 17` gate (checked via a hardware switch read) is a debug entry.
LAZY DEFPROC LOAD (FakeGetLEDefProc, the $24 toolset call): the LineEdit defproc lives in a SEPARATE dynamic OMF segment (TheProc, -lseg:dynamic in the makefile); the real GetLEDefProc address is only resolved when a client first calls the get-defproc toolset entry — the call triggers the System Loader to bring the dynamic segment in, then returns its address. So the (rarely used, sizable) defproc costs nothing until needed.

## INVARIANTS
- UNLOAD-then-LOAD ordering: the old instance is UserShutdown BEFORE the new InitialLoad, so a re-install replaces cleanly (no two copies of the toolset resident).
- SetTSPtr installs the table by toolNumber; SetDefaultTPT makes it the DEFAULT so it is re-installed after any GrowTables/reset (the patch is durable, not transient) — the additive, survive-a-reset property.
- InitialLoad returns the START address of the function table; that exact address is what SetTSPtr points the dispatcher at (the table IS the toolset's FPT — see prim.io.call_dispatch self-describing slot table).
- The defproc's dynamic segment is loaded LAZILY at first get-defproc call (FakeGetLEDefProc), not at toolset startup — a load-on-demand contract honored by the System Loader.
- A failed load is fatal-with-diagnostic (SysFailMgr) — install must not half-install a tool.

## EVIDENCE
le.loader.asm's UserShutdown/InitialLoad/SetTSPtr/SetDefaultTPT/Quit sequence + the SysFailMgr error path + the brk-17 debug gate; le.asm's FakeGetLEDefProc $24 slot; the makefile's `-lseg:dynamic TheProc` segment + the 15-May-89 SEG change-log ('made the defproc a dynamic segment loaded automatically when the GetLEProc address call is made').

## PROVENANCE
GS/OS 6.0.1 LineEdit le.loader.asm — Steven Glass (the dynamic-segment defproc loader). (c) Apple 1989-1992. occ. 1. MODE-S; no Apple code copied.

## IMPL (LAYER 2) — ON DEMAND
spec-only; the install stub on demand; drives prim.system.dispatch_table_install (SetTSPtr) + prim.loader.omf_segheader (the dynamic-segment load).
