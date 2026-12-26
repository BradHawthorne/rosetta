# prim.io.event_queue — CANONICAL SPEC (the free-list circular event queue)

**CANONICAL PRIMITIVE:** `prim.io.event_queue`
**TAGS:** `{level: structural, form: spec-only}`  **DOMAIN:** `io/`

> MODE-S source-input distillation of the GS/OS 6.0.1 Event Manager (toolset 6) em.asm queue. Owned-redrawn.
> The input-side STATE model FOUNDATIONAL to every HI manager — GetNextEvent is what feeds FindControl /
> the click-grid. No byte-copy.

## ALGORITHM (language-neutral, owned-redrawn)

A bounded, interrupt-safe event store with a fixed-size element pool and a singly-linked occupancy chain. STARTUP sizes the pool from a caller word (clamped to [1, MaxQ=3639]; 0 -> DefaultQ=20; element1 reserved-never-used so it is `QSize+1` elements), block-allocates `(QSize+1)*EvtQSize` bytes (EvtQSize=18 = 16-byte event record + 2-byte link) page-aligned/unpurgeable, and FREE-MARKS every element by storing $FFFF into its event-code field (offset EvtOffset=2); the reserved first element is marked $EEEE (used). The pool is referenced through a LOCKED handle deref into a DP pointer (QPtr) bracketed by LockQ/UnLockQ (set/clear the handle attribute lock-bit, then re-deref) so a compaction cannot move the pool mid-operation.

POST (producer): scan the pool linearly for the first element whose code==$FFFF (free); on a FULL pool, recycle by unlinking the OLDEST (QHead) element instead of failing. Write the event record fields, then EnQueue (append to the tail of the occupancy chain: link-field-of-prev-tail := new, QTail := new; first insert sets both QHead and QTail). GET (consumer): walk the QHead->link chain, skip elements whose code is not in the caller's event-mask (and, for button calls, whose message != WhichButton), copy the matched record out, and DeQueue it (relink around it: head-delete updates QHead, last-delete zeroes QTail, mid-delete relinks predecessor). FLUSH: walk the chain; for each element whose code is in the event-mask but not the stop-mask, free-mark + DeQueue; a stop-mask hit halts and returns that code. Every mutator runs with IRQ disabled (php/sei … plp) because the producers are ISRs.

The occupancy chain is an INTRUSIVE singly-linked list keyed by the in-pool element offset (a 16-bit link, NOT an address) so the chain survives a handle move; an out-of-range code (>=16) found during a walk is a corrupted-queue fatal (`QError`/`HError` -> SysFailMgr).

## DATA MODEL

- element: `{ link:WORD (offset of next, 0=end), event-record: 16 bytes {code:W, message:L, when:L (ticks), where:L (global Y,X), modifiers:W} }`, EvtQSize=18, EvtOffset=2.
- queue head DP record: `QHandle:L, QPtr:L (locked deref), QSize:W, QHead:W (offset of first), QTail:W (offset of last)`.
- free-mark sentinel = $FFFF in the code field; reserved-element sentinel = $EEEE.

## INVARIANTS

- the link is an in-pool OFFSET, never a pointer, so the chain is compaction-stable; only LockQ's deref produces an address, and only between Lock/UnLock.
- element index 1 is RESERVED and never allocated (QSize is bumped by 1 at startup); this keeps offset 0 usable as the chain terminator.
- every queue mutation is bracketed IRQ-off (the producers are interrupt handlers); a non-bracketed access is a race (the 29-Jun-88 TickCount fix is the cautionary precedent in this file).
- a full pool RECYCLES the oldest event rather than dropping the newest (Post unlinks QHead) — except AutoKey, which is dropped when the live count exceeds AutoKeyLimit (the 30-Jun-88 fix; default limit 0 = no auto-repeat until the app raises it; auto-key also dropped entirely unless the queue is empty per the 27-Feb-87 fix... superseded by the limit).
- a code field whose value is >=16 (EvtSize check) signals pool corruption -> fatal SysFailMgr ($0681 QError damaged queue / $0682 HError damaged handle).
- SysEventMask gates POST (an event whose mask bit is clear is rejected with code-1 at post time); the per-call event-mask gates GET; the stop-mask gates FLUSH.

## EVIDENCE

em.asm EMStartUp QLoop free-marks every element with $FFFF then $EEEE the reserved one; PostEvent's GetFreeOne @Loop is the linear free-scan with the QHead-recycle fallback; EnQueue/DeQueue are the intrusive-link append/unlink; LockQ/UnLockQ set/clear bit15 of the handle attribute word then re-deref to QPtr; GetOSEvent's GetEvent loop is the mask-filtered chain walk + DeQueue; FlushEvents is the stop/event-mask walk; the `cmp #16 / bcc OK / _SysFailMgr` guard appears in PostEvent, FlushEvents, GetOSEvent (the corruption tripwire). MaxQ=3639, DefaultQ=20, EvtQSize=18 are file equates.

## PROVENANCE

GS/OS 6.0.1 Event Manager v3.0 em.asm — Cheryl Ewy (queue + auto-key), Steven Glass (AutoKeyLimit, IRQ-safety). (C) Apple 1985-1992. occ. 1. MODE-S; no Apple code copied.

## IMPL (LAYER 2) — ON DEMAND

spec-only: a C/asm bounded intrusive-link event store; the free-scan/recycle/En/De/mask-filter operations are the parameterized core.
