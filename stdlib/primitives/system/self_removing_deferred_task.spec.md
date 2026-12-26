# prim.system.self_removing_deferred_task — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.system.self_removing_deferred_task`
**TAGS:** `{level: structural, form: spec-only}`  **DOMAIN:** `system/`

> MODE-S owned-redrawn distillation (GS/OS 6.0.1 Control Manager). No Apple code copied.
> ROLE: Run reentrancy-unsafe or expensive work "later, when it is safe" — exactly once and coalesced — by handing a statically-allocated, self-deleting task to the OS Run Queue instead of calling the work inline. A producer that mutates shared state (here the scroll-bar page-area gray) schedules the task ONLY when the state actually changed; the task fires from the next `SystemTask` poll (off the originating call stack), does its work once, then removes its own record from the queue. Because a single fixed record address is enqueued, repeated schedules before the next poll collapse into one execution. This replaced an earlier design that called the redraw inline and produced "strange and not-good reentrant" behavior.

## ALGORITHM
A producer routine computes a value and writes it into a shared static cell, comparing against the prior value FIRST; only on a genuine change does it push the task record's address and call `_AddToRunQ` (the change-guard is the coalescing gate — a no-change call schedules nothing). The task record is a statically-allocated Run-Queue entry laid out as {reserved link long, period word = 0 "call as often as possible", `$a55a` validity signature word, system-reserved long, entry code}. When the OS Run Queue next polls it — driven by `SystemTask`, a safe top-level point — the entry pushes the arguments for `RefreshDesktop(0)` and dispatches it; if the dispatcher returns a low-numbered error (carry set and code `< $10`) it pops the two argument words it pushed to keep the stack balanced (paranoia), otherwise it leaves them consumed. The entry then falls straight through into `RemoveRefreshTask`, which pushes the SAME record address and calls `_RemoveFromRunQ`, then `rtl` — so the task deletes itself after a single run (fire-once). Because add and remove both name one fixed record address (`#refreshDeskTask`), a task can be in the queue at most once, so multiple producer calls between two polls coalesce into a single desktop refresh. The owning manager additionally removes the record at both `CtlStartUp` and `CtlShutDown` so a stale queued task can never dangle across a manager start/stop.

## DATA MODEL
- Task record (static, single instance, addressed by one constant so add/remove are idempotent by identity):
  - `+0` reserved link long (maintained by the Run Queue).
  - `+4` period word = `0` ("call as often as possible").
  - `+6` signature word = `$a55a` (validates the structure to the Run Queue).
  - `+8` reserved-for-system long.
  - `+$C` entry: the task body — the deferred call followed by self-removal.
- Shared guard cell (`scroll_color+12`, the default scroll-bar page-area pattern/color): the producer does compare-then-store against it; equality short-circuits the schedule.
- The deferred payload here is `RefreshDesktop(0)` (redraw every desktop scroll bar using the default color table); the payload is incidental — the reusable shape is {change-guarded enqueue} + {$a55a static record} + {self-remove after one poll}.

## INVARIANTS
- FIRE-ONCE VIA SELF-REMOVAL: the task's own body ends by passing its record address to `_RemoveFromRunQ`, so a single `_AddToRunQ` yields exactly one execution no matter how the queue re-polls; the record is gone before it could run twice. [channel: side-effect (run-queue membership)]
- COALESCE, SCHEDULE-ON-CHANGE-ONLY: the enqueue is gated by `cmp >scroll_color+12 / beq @noChange`, so unchanged state schedules nothing, and because the same fixed record is only ever in the queue once, several changing calls before the next poll collapse into one run. [channel: input -> scheduling (guarded)]
- DEFER TO A SAFE TOP-LEVEL POINT: the reentrancy-unsafe work is never called inline; it runs from the Run Queue at the next `SystemTask`, off the producer's call stack — the whole reason the record exists (per the source's own "boneheaded reentrant" note). [channel: internal (control-flow / reentrancy)]
- STATIC $A55A-SIGNED SINGLE-INSTANCE RECORD: the record is fixed, statically allocated, and carries the `$a55a` signature the Run Queue requires; its single fixed address is what makes enqueue/dequeue identity-idempotent. [channel: internal (data structure)]
- DEFENSIVE LIFECYCLE DE-QUEUE: both `CtlStartUp` (via `RemoveRefreshTask`) and `CtlShutDown` explicitly `_RemoveFromRunQ` the record, so no stale task survives a manager start/stop (startup removal also suppresses a spurious full-desktop redraw when launching an app at a different resolution). [channel: side-effect (lifecycle / queue hygiene)]
- STACK-BALANCED ON DEFERRED-CALL ERROR: on a low-numbered dispatcher error from the deferred call the body pops the two argument words it pushed, so a failed deferred call cannot leave the Run Queue caller's stack corrupted. [channel: side-effect (stack integrity)]

## IMPROVEMENT
none

## EVIDENCE
`ComputeScrollColor` proc (export): computes the scroll gray, then at `@storeNewValue` does `cmp >scroll_color+12 / sta >scroll_color+12 / beq @noChange` and, only on change, `pushlong #refreshDeskTask / _AddToRunQ` (the "added 14-Jan-92 DAL -- cause a RefreshDesktop to happen later" block). `refreshDeskTask` record: `dc.l 0` (reserved) / `dc.w 0` (call as often as possible) / `dc.w $a55a` (signature) / `dc.l 0` (reserved for system); `entry` pushes the `RefreshDesktop(0)` args and does `_RefreshDesktop` with the `bcc @fine / cmp #$10 / bcs @fine / pla / pla` error-tolerant "clean up after dispatcher error (paranoia)" path; control falls into `RemoveRefreshTask` = `pushlong #refreshDeskTask / _RemoveFromRunQ / rtl` (the task removes itself). `CtlShutDown` proc: `import refreshDeskTask / pushlong #refreshDeskTask / _RemoveFromRunQ` ("added 15-Jan-92 DAL -- remove my RunQueue task"). `CtlStartUp`: `jsl RemoveRefreshTask` ("3-Jun-92 DAL"), removing the task at startup to avoid redrawing everything once when starting an app at a different resolution. Header design notes (9-Dec-91 .. 3-Jun-92, Dave Lyons) document the switch away from an inline `RefreshDesktop` (which caused reentrant hazards) to this deferred self-removing task fired on the next `SystemTask`. (All labels source-verified in `GSToolbox/ControlMgr/ControlMgr.asm`; the file is CR-terminated so labels are authoritative and line numbers approximate.)

## PROVENANCE
GS/OS 6.0.1 Control Manager (`ControlMgr.asm` — `ComputeScrollColor` / `refreshDeskTask` / `RemoveRefreshTask`). Apple 1988-92 (Dave Lyons, 6.0.1 dev notes 1991-92). occ. 1 (NEW; PASS-2 Toolbox DEPTH re-walk 2026-07-07 — the sparse first pass captured the scroll-color computation but not the deferred-task deferral shape). Cross-refs: Miscellaneous Tool Set Run Queue (`_AddToRunQ` / `_RemoveFromRunQ`), `SystemTask` (the safe poll point that drives the queue), `RefreshDesktop` (the deferred payload here).
