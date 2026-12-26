# prim.system.oom_reserve_watchdog — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.system.oom_reserve_watchdog`
**TAGS:** `{level: manager, form: spec-only}`  **DOMAIN:** `system/`

> MODE-S owned-redrawn distillation (GS/OS 6.0.1). No Apple code copied.

## ALGORITHM
An application cooperates with the Memory Manager's out-of-memory escalation by (1) holding a RESERVE handle ($4000 here) it can sacrifice, and (2) registering a callback in the OOM queue so the MM calls it when it can't satisfy an allocation. The callback (MyOOM) is fronted by a QUEUE-ENTRY HEADER record placed immediately before it in memory: {long for the queue-mgr link; word version; word $A55A = the queue-entry signature the MM scans for}. On invocation the callback checks the STAGE param — it acts only at stage<>0 (the MM has already tried everything cheaper) AND only if it hasn't ALREADY freed the reserve (an OOMFlag guard), then DisposeHandle(reserve), set OOMFlag, and report the bytes freed so the MM credits the relief. Separately, the application's event loop polls WatchMemory every pass: if OOMFlag is set, try to RE-RESERVE; if that still fails, warn the user ONCE (a flag prevents alert spam), PurgeAll + CompactMem to recover purgeable/fragmented space, and retry the reserve. Teardown disposes the reserve (if still held) and RemoveFromOOMQueue.

## DATA MODEL
ReserveHndl: Handle ($4000 sacrificial block). OOMFlag: boolean (reserve currently freed / app under pressure). OOMFlagChanged: boolean (the warned-once latch). The queue entry: a RECORD with the {link:long, version:word, signature:$A55A} header DIRECTLY before the MyOOM proc (the MM walks the queue by these headers). MyOOM ABI: (stage:word, bytesNeeded:long) -> bytesFreed:long, pascal frame.

## INVARIANTS
- The $A55A signature word in the queue-entry header is mandatory — the Memory Manager identifies valid OOM-queue entries by it; a wrong/absent signature means the callback is never called.
- The header MUST sit immediately before the proc in memory (the record is the proc's prefix) — the MM computes the proc entry from the header address.
- The callback acts ONLY at stage<>0 — acting at stage 0 frees the reserve before the MM has tried its own cheaper recovery (purge/compact), wasting the reserve.
- The not-already-freed guard (OOMFlag) prevents double-DisposeHandle of the reserve across repeated callbacks in one pressure episode.
- The callback MUST return the bytes it freed — the MM uses the value to decide if the allocation can now proceed; returning 0 after freeing makes the MM think nothing was recovered.
- WatchMemory warns ONCE per pressure episode (OOMFlagChanged latch) and clears the latch when pressure lifts — re-warning every event-loop pass spams the user.
- CloseMemWatcher MUST RemoveFromOOMQueue before the proc's memory is reclaimed — a queue entry pointing at freed code is a fault on the next OOM.

## EVIDENCE
uUtils.inc.p InitMemWatcher/WatchMemory/CloseMemWatcher (ReserveHndl := NewHandle($4000); AddToOOMQueue(@MyOOMRtn); per-pass WatchMemory re-reserve + warn-once + PurgeAll + CompactMem; RemoveFromOOMQueue). MacRez.asm MyOOMRtn RECORD {dc.L 0; dc.W 0; dc.W $A55A} + MyOOM PROC (stage gate, OOMFlag guard, DisposeHandle reserve, return $4000). Recognized as the CLIENT side of the prior mm_purge_oomqueue (which is the MM's FirstOOMPtr/$A55A producer) — distinct enough to be its own consumer primitive (the app's reserve-and-register policy).

## PROVENANCE
GS/OS 6.0.1 Teach uUtils.inc.p + MacRez.asm (MyOOMRtn/MyOOM) — Apple, DAL (WatchMemory 25-Aug-92). occ. 1.

## SIGNATURE
InitMemWatcher: ReserveHndl := NewHandle($4000); OOMFlag := (_toolErr<>0); AddToOOMQueue(@MyOOMRtn). MyOOMRtn: a queue-entry header {dc.L 0 (qmgr link); dc.W 0 (version); dc.W $A55A (signature)} + a proc that, on stage<>0 and not-already-freed, DisposeHandle(ReserveHndl), sets OOMFlag, returns $4000 freed. WatchMemory (per event-loop pass): if OOMFlag try re-reserve; if still OOM warn once + PurgeAll + CompactMem + retry. CloseMemWatcher: dispose reserve + RemoveFromOOMQueue.
