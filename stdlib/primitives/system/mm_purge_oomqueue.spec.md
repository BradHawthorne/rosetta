# prim.system.mm_purge_oomqueue — CANONICAL SPEC (purge-level escalation + FirstOOMPtr callback queue + two-phase retry)

**CANONICAL PRIMITIVE:** `prim.system.mm_purge_oomqueue`
**TAGS:** `{level: manager, form: spec-only}`  **DOMAIN:** `system/`

> MODE-S source-input distillation of the GS/OS / IIgs Memory Manager XUserPurge/DoPurge/OOM-queue. Owned-redrawn.

## ALGORITHM (language-neutral)

When an allocation cannot be satisfied even after compaction, the manager escalates reclamation in stages. First it asks registered clients to free memory voluntarily: an OUT-OF-MEMORY QUEUE of caller-installed routines (rooted at FirstOOMPtr) is walked, each routine called with the size still needed and a RETRY value (0 = the manager has not yet done anything; 1 = a later attempt). The two-phase retry lets a client free cheap caches first and expensive memory only on the second ask. Total AmountFreed is accumulated; UserPurge returns carry=1 (worth retrying) iff enough was freed. If the voluntary pass is insufficient, DoPurge reclaims PURGEABLE blocks in ascending purge-LEVEL order (1 then 2 then 3) — a block's purge level is a priority the owner set via SetPurge. A purged block keeps its handle (moved to PurgeList) so the owner can detect the purge (addr becomes nil) and RestoreHandle/reload. The queue header carries a QueueSignature ($A55A) so a corrupted queue is detected (OOMQueueDamaged $0209) rather than followed into garbage. UserPurge runs BOTH before and after compact+purge (the retry distinguishes the calls).

## DATA MODEL

OOM queue header = {TaskLink:long, TaskFlags:word, TaskSignature:word(=$A55A), TaskEntry:long}; FirstOOMPtr roots it. UserPurge frame: {RetryValue, SizeNeeded:long, CurPtr:long, AmountFreed:long}. Purge level in the handle attr (Attr_Purge=$0300, 2 bits). PurgeList = the head for purged-reservable handles.

## INVARIANTS

- purge order is by ascending level; SetHandleSize makes a handle temporarily UNpurgeable so a resize is not undercut (rev 2.00 fix #4).
- a purged block keeps its handle (on PurgeList) — purge is REVERSIBLE via RestoreHandle; only DisposeHandle frees the handle record.
- the OOM queue is integrity-checked by QueueSignature before traversal (OOMQueueDamaged on a bad signature).
- UserPurge is called before AND after the manager's compact/purge, distinguished by the retry value (0/1) as a mask — client routines must be idempotent to a double ask (Steve Glass 02/16-Oct-88).
- the restart routine must NOT throw out valid handles (rev 2.00 fix #1; SaveID $00FF survives a hard reset).

## EVIDENCE

mm.asm XUserPurge {RetryValue,SizeNeeded,CurPtr,AmountFreed} frame, the FirstOOMPtr empty-queue early-out, the retry-mask reset, the NextOne loop summing AmountFreed; AddToOOMQueue/DeleteFromOOMQueue (_AddToQueue/_DeleteFromQueue, InvalidHeader/NotInQueue); mm.equates QueueSignature=$A55A, OOMQueueDamaged=$0209, Attr_Purge=$0300, PurgeList; rev 2.00 fixes + the dated UserPurge before/after rationale.

## PROVENANCE

GS/OS / IIgs Memory Manager XUserPurge/DoPurge/AddToOOMQueue — Rich Williams (purge-in-ROM + restart fix rev 2.00, 1986); Steven Glass (OOM-queue + two-phase retry + signature, Sept-Oct 1988); David A. Lyons (PendingSysBeep2 interaction, 17-Sep-91). occ. 1. MODE-S; no Apple code copied.

## IMPL (LAYER 2) — ON DEMAND

spec-only: a C policy + asm queue-walk on demand; stays delegated until heap-delta + silicon (rule 5).

---
