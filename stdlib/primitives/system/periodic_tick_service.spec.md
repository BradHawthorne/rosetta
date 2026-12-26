# prim.system.periodic_tick_service — CANONICAL SPEC (tick-delta periodic service + the signatured run-queue)

**CANONICAL PRIMITIVE:** `prim.system.periodic_tick_service`
**TAGS:** `{level: structural, form: spec-only}`  **DOMAIN:** `system/`

> MODE-S source-input distillation of the GS/OS 6.0.1 Desk Manager SystemTask scheduler. Owned-redrawn.
> Cooperative periodic service: fire each registered task whose elapsed-ticks-since-last-service has reached
> its period, with wrap-safe arithmetic and a corruption-guarded intrusive run-queue. No byte-copy.

## ALGORITHM (language-neutral, owned-redrawn)

Every main-loop idle call, the host reads the global TickCount ONCE (IRQ-bracketed for the two-word read), then services TWO task populations against it:

- **the open-accessory population:** walk every open NDA record. Skip if o_Period == $FFFF (opted out). Else compute elapsed = TickCount - o_LastServiced (a 32-bit subtract); if the result is NEGATIVE (the tick counter wrapped — a two-year event), take its magnitude (eor #$FFFF / inc). If elapsed >= o_Period, fire (SendAction DARunCode) and STAMP o_LastServiced := TickCount.

- **the run-queue population:** a singly-linked list rooted at o_TaskQueueHeader of caller-supplied {nextPtr, RunPeriod, $A55A signature, RunService stamp, code...} items (so ANY code — not just an accessory — can get a periodic call). Walk the chain; for each item: skip if RunPeriod==$FFFF; compute the same wrap-safe elapsed vs RunService; if due AND the item's signature word == $A55A (the corruption tripwire — a clobbered/freed item is skipped, never called), fire (ExecuteRunItem) and stamp RunService.

The period semantics are LATE-not-DRIFT-CORRECTING: LastServiced is set to NOW (not to the scheduled time), so a slow loop spaces calls by >= period without accumulating catch-up bursts. Register/unregister (AddToRunQ/RemoveFromRunQ) are dispatched to a queue add/delete that splices the intrusive link.

## DATA MODEL

- per-accessory cadence fields (in the NDA record): o_Period:W ($FFFF=never), o_LastServiced:L (tick stamp).
- run-queue item: {o_NextItemPtr:L, o_RunPeriod:W, o_Signature:W (==$A55A), o_RunService:L, o_RunEntry:code}.
- the shared clock: TickCount read once per pass via o_TickAddress (the host stores the address of the system tick counter at init).

## INVARIANTS

- TickCount is read ONCE per pass, IRQ-bracketed (php/sei...plp) for the two-word atomic read (the fix that changed a cli to sei) — all tasks compare against the same instant.
- elapsed is WRAP-SAFE: a negative 32-bit (now - last) is magnitude-corrected, so a counter wrap does not starve or storm tasks.
- o_Period / o_RunPeriod == $FFFF means NEVER (a sentinel, not a huge interval) — an opted-out task is cheaply skipped.
- LastServiced := NOW on fire (late semantics) — calls are spaced by >= period; a slow host does not accumulate a burst of overdue calls.
- a run-queue item is fired ONLY if its $A55A signature is intact — a corrupted/freed item is skipped (the tripwire makes a dangling queue entry safe, not fatal).
- the queue is intrusive (the link lives in the caller's item) and compaction-irrelevant (caller-owned pointers) — distinct from event_queue's in-pool offset links.

## EVIDENCE

NDACalls.asm SystemTask: the IRQ-bracketed TickCount read into a zp alias; the per-NDA `o_Period cmp #$FFFF beq skip` + the `TickCount sec sbc o_LastServiced` 32-bit subtract + the `bpl IsPos / eor #$FFFF inc` wrap-correction + the `cmp o_Period bcc skip` due-test + the LastServiced stamp; the run-queue walk rooted at o_TaskQueueHeader with the identical delta logic + the `o_Signature cmp #Signature bne skip` ($A55A) guard before ExecuteRunItem. AddToRunQ/RemoveFromRunQ dispatch to AddToQueue($2E03)/DeleteFromQueue($2F03). The Signature equ $A55A + the o_Run* offsets are in Desk.Equates.asm.

## PROVENANCE

GS/OS 6.0.1 Desk Manager — Steven Glass (the periodic-NDA service + the IRQ-read fix), Konstantin Othmer (the run-queue, Sept-Oct 88). (C) Apple 1985-1991. occ. 1. MODE-S; no Apple code copied.

## IMPL (LAYER 2) — ON DEMAND

spec-only: the {read-clock-once, wrap-safe-delta, $FFFF-sentinel, late-stamp, signature-guarded-intrusive-queue} scheduler. Any cooperative background-task cadence (animation ticks, agent polling) re-uses this exact discipline.
