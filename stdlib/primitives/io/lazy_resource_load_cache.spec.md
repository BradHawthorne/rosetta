# prim.io.lazy_resource_load_cache - CANONICAL SPEC (manager behavior)

TAGS: {level: manager, form: spec-only}  DOMAIN: io/

OWNED - NO APPLE CODE COPIED.

## ALGORITHM (language-neutral)
A single-slot, demand-loaded cache for an external code/data resource (here: the current printer driver and the current port driver), with selection-change detection, a wait-cursor bracket, an absent-resource stub fallback, and a balanced load/unload lifecycle. It is the 'load it the first time someone needs it, keep it until the selection changes, and never leave a dangling pointer' primitive.

LOAD (load-current):
1. Pre-check the dependency invariant (here: a printer needs a matching port present; IsPortThere) -- abort to the stub fallback if violated.
2. Read the persisted SELECTION (config store) to learn WHICH resource is current, and copy it into the internal 'current name' (selecting the AppleTalk vs direct-connect variant as a side policy).
3. Build the resource PATHNAME (fixed sub-path + current name) and load it via the system loader (InitialLoad); on VolumeNotFound, prompt insert-disk and retry; on any other error, fall to the stub.
4. On success: stash the loaded-ID flag (now nonzero), cache the entry pointer, and record the loaded name as 'in memory' (the change-detection key). Run any per-load startup (the port driver's PrDevStartup).
5. On failure: install the stub pointer, set the sticky error (missing-driver), force the loaded-ID flag to 0 (so the NEXT call retries the load) -- never leave a -1 that reads as 'loaded'.

UNLOAD (unload-current): if the loaded-ID is zero, nothing to do. Else run any per-unload shutdown (PrDevShutDown -- BEFORE the unload, or it reloads), UserShutDown the loaded-ID, and on success clear both the loaded-ID flag and the in-memory name; on failure install the stub.

CHANGE-DETECTION (did-change): compare the 'current name' (just read from config) against the 'in-memory name' (what is actually loaded); unequal => the user re-selected => the caller unloads so the next call re-loads the new one. This is how a config edit propagates without an eager reload.

## DATA MODEL
- per-slot: loaded-ID flag (0 = unloaded; nonzero = the loader user-ID), cached entry pointer, in-memory name (pstring), current name (pstring, refreshed from config).
- the wait-cursor bracket: save the app cursor, set wait during the (slow) load, restore after -- ONLY when a load actually happens (the 22-Jul-88 fix: not on every call).
- the stub pointer + sticky error (shared with null_object_stub / driver_dispatch_seam).

## INVARIANTS
- DEMAND-ONLY: the resource is loaded on the first call that needs it (the seam's zero-ID gate), not at startup -- startup only builds the INVENTORY (typed_dir_enum), not the loaded resource.
- NO DANGLING POINTER: every exit (success, load-fail, unload-fail) leaves the entry pointer valid -- a real driver or the stub, never zero/-1. The loaded-ID is the truth; a failed load forces it to 0 so a retry re-loads (the 1-Jun-89 -1-reads-as-loaded fix).
- BALANCED LIFECYCLE: a per-load startup hook is matched by a per-unload shutdown hook, and the shutdown runs BEFORE the unload (else the unload reloads the driver -- the 3-Apr-89 fix).
- CHANGE VIA NAMES, NOT POINTERS: re-selection is detected by comparing persisted-name vs loaded-name (case-folded), so the cache survives config edits and reloads lazily only the slot that changed.
- CURSOR BRACKET ONLY ON ACTUAL LOAD: the wait cursor is shown only when a load/unload truly occurs, and the app's original cursor is always restored (the 27-Jul-88 + 22-Jul-88 fixes).

## EVIDENCE
LoadCurrentPrinter/Port (printmgr.asm) read the setup (ReadSetupFile), SetCurrent{Printer,Driver}, build the path (CopyString DriverSubPath + AppendString CurrentName), LoadSomething (InitialLoad with VolumeNotFound->InsertDisk retry), then sta PrinterDriverID/sta DispatchAdr + CopyString CurrentName->PrinterInMem. PrinterError/PortError install Dummy* + MissingDriver + zero the ID. UnloadCurrentPort does _PrDevShutDown then UnloadSomething(_UserShutDown). DriverChanges EqualStrings CurrentName vs *InMem. The dated fixes (1-Jun-89 -1, 3-Apr-89 shutdown-before-unload, 22/27-Jul-88 cursor) are the source-grounded invariants.

## PROVENANCE
GS/OS 6.0.1 Print Manager v3.2 printmgr.asm (LoadCurrent*/UnloadCurrent*/DriverChanges) - Luc Barthelet/VersionSoft, Steven Glass, Suki Lee (the lifecycle hardening 1989), Harry Yee; (c) Apple 1986-1993. occ. 1. Behavior understanding; no Apple code copied.
