# prim.system.heartbeat_task_chain — CANONICAL SPEC (the VBL countdown-dispatch task chain)

**CANONICAL PRIMITIVE:** `prim.system.heartbeat_task_chain`
**TAGS:** `{level: structural, form: spec-only}`  **DOMAIN:** `system/`

> MODE-S source-input distillation of the GS/OS 6.0.1 Misc Toolset heartbeat (IRQ_Heart + SetHeart/
> DelHeart/ClrHeart, RBM/SEG). Owned-redrawn. A periodic-task scheduler driven by the VBL interrupt:
> each installed task carries a per-tick countdown; when it reaches zero the task is CALLED (and is
> responsible for re-arming its own count). Plus a tick counter and a SAFE source-disable that turns
> the VBL interrupt off only when provably idle. No byte-copy.

## ALGORITHM (language-neutral, owned-redrawn)

The VBL ISR (IRQ_Heart) on each vertical-blank: (1) FIRST clears the interrupt source (moved to the
start by the 31-Mar-88 fix so it can't clear OTHER interrupts cleared at the same address), (2)
increments a 32-bit TickCnt, (3) walks the heartbeat chain (a signed_queue_link list of task nodes,
each `{ link, count:WORD, signature:$A55A, code... }`): for each node, decrement count; if it becomes
zero, DISPATCH the node's code (a far call constructed on the stack: push a return frame, set 8-bit
native, RTL into node+7). The dispatched task is responsible for RESETTING its own count for the next
fire (a count of 0 means 'fire every tick'; the task re-arms). A MIDI poll is interleaved before each
task (the build-flag co-op poll).

INSTALL (SetHeart): splice `JML IRQ_Heart` into the VBL vector (smc_jml_vector_table), validate the new
task's signature, reject if already queued, then signed_queue_link-append it and NIL-terminate.
REMOVE (DelHeart): signed_queue_link-splice the node out, THEN call KillIntsIfCan.

KillIntsIfCan (the conditional source-disable): turn the VBL interrupt OFF only if ALL hold — (1) the
chain is empty, (2) the VBL vector still points at OUR IRQ_Heart (nobody else hooked it), (3) the mouse
is not in VBL-interrupt mode. Only then IntSource(vblDisable). This avoids leaving a costly interrupt
running with no consumers, WITHOUT stealing the source from another owner (the additive-never-subtractive
discipline applied to a shared interrupt).

## DATA MODEL

- task node: signed_queue_link header + `count:WORD` at offset 4 (the per-tick countdown), code at +7.
- HBptr: the chain head; TickCnt: a 32-bit free-running VBL tick counter (GetTick reads it IRQ-safe).
- the dispatch frame: a stack-built return-to-HBentry + the node-code far address (RTL dispatch into
  the task in 8-bit native).

## INVARIANTS

- the interrupt SOURCE is cleared FIRST in the ISR (31-Mar-88 fix) so this handler does not clear a
  different interrupt that shares the clear address.
- a count of 0 fires every tick; a non-zero count counts DOWN and the TASK re-arms it (the scheduler
  never re-arms — re-arm is the task's contract).
- every node's signature is re-checked before dispatch; a mismatch is a fatal damaged-queue
  (hbQueueBadErr -> SysFailMgr).
- TickCnt increments are 16-then-high-word (32-bit) and GetTick reads it IRQ-disabled (a torn read of a
  carrying counter is wrong).
- the source is disabled ONLY when empty AND we still own the vector AND the mouse isn't using VBL —
  never unconditionally (KillIntsIfCan's 3-way guard); install/remove is symmetric and idempotent.
- the task is dispatched in 8-bit native via a stack-built RTL frame (the dispatch is not a JSR — the
  ISR can't assume the task's entry conventions, so it constructs the frame explicitly).

## EVIDENCE

misc.tools.asm IRQ_Heart: `sta ClrVBLint` FIRST, `inc TickCnt`(32-bit), the `lda |4,x / beq NextQueue /
dec |4,x / bne NextQueue` countdown, the stack-built `pea HBentry-1 / ... / rtl` dispatch, `_MidiInputPoll`
before each. SetHeart splices `JML Irq_Heart` into Irq_VBL and signed-links the task. DelHeart splices out
then `jsr KillIntsIfCan`. KillIntsIfCan: `lda HBPtr/ora HBPtr+2/bne CannotTurnOff`, `cmp #IRQ_Heart`
(still ours?), `_ReadMouse / and #%1000` (mouse VBL?), then `_IntSource vblDisable`. The 31-Mar-88 SEG
(clear-source-first) and 26-Jul-88 SEG (KillIntsIfCan) change-log entries attach.

## PROVENANCE

GS/OS 6.0.1 Misc Toolset misc.tools.asm IRQ_Heart/SetHeart/DelHeart/ClrHeart/KillIntsIfCan — Ray
Montagne (RBM, original), Steven Glass (SEG, clear-source-first 31-Mar-88 + KillIntsIfCan 26-Jul-88),
Mark Cecys (MIDI poll interleave). (C) Apple 1985-1988. occ. 1. MODE-S; no Apple code copied.

## IMPL (LAYER 2) — ON DEMAND

spec-only: a periodic-task scheduler {tick++, per-node countdown, call-at-zero(task re-arms), conditional
source-off}. Any periodic work (cursor blink, RTC poll) is a new instance of the same
scheduler; the conditional source-disable is the model for not stealing a shared interrupt.
