# prim.system.irq_deferred_bottomhalf — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.system.irq_deferred_bottomhalf`
**TAGS:** `{level: kernel, form: spec-only}`  **DOMAIN:** `system/`

> MODE-S owned-redrawn distillation (GS/OS 6.0.1 System Call Manager). No Apple code copied.
> ROLE: The kernel's deferred-procedure-call / interrupt "bottom half" — a self-removing hook spliced into the main IRQ vector that regains control AFTER the chained (original) handler completes, so heavy work runs in normal context with interrupts ENABLED rather than in interrupt context.

## ALGORITHM
The routine patches itself into the system IRQ vector (three `jmp >00000000` sites pointed at the ORIGINAL handler). On each interrupt it first discriminates IRQ from BRK (`bvs` bypass on non-IRQ; in emulation mode it tests the B flag). For a genuine IRQ it fabricates a SYNTHETIC interrupt-return frame (`phk; pea our_return; php`) and jumps to the original vector — so the original handler's RTI/RTL "returns" into `our_return` instead of leaving interrupt context. At `our_return` it UN-INSTALLS itself (remove_int_vec), checks a work-queue head (signal_head, negative = empty) and a system-busy flag (sys_busy_flag), and ONLY THEN — with interrupts now re-enabled — runs the deferred work (dispatch_signal). It exits via a native RTI, or in emulation mode via a known bank-0 RTI instruction ($00C072). Re-arming is driven from the QUEUE side, not the dispatch side: the PRIMARY re-arm is install_int_vec, called on the signal-queue path (s_signal — the "announce a signal to GS/OS" routine — immediately after a signal record is enqueued); the heartbeat task (signal_beat) is only a periodic (~60-tick) BACKUP re-arm. install_int_vec is idempotent (a patch_state flag makes it a no-op when the hook is already installed), so the hook fires exactly once per interrupt and never re-installs recursively.

## DATA MODEL
- three patched jump sites (int_patch_1/2/3) -> the original IRQ vector.
- the synthetic frame pushed before chaining: bank (phk) + our_return address (pea) + status (php).
- signal_head (work-queue head; high bit set = empty) + sys_busy_flag (defer if the system is busy).
- patch_state (install/remove idempotence guard: install_int_vec / remove_int_vec no-op when the hook is already in the target state).
- re-arm sources: install_int_vec on the queue path (s_signal, after the record is enqueued) = PRIMARY; signal_beat (beat_count = 60 heartbeats) = periodic BACKUP.
- exit: native RTI, or emulation `jmp >bank_0_rti` ($00C072).

## INVARIANTS
- BOTTOM HALF RUNS WITH INTERRUPTS ENABLED: the hook regains control only AFTER the chained handler's RTI/RTL (via the synthetic our_return frame), so the deferred work executes in normal context, not interrupt context. [channel: side-effect (execution context)]
- SELF-REMOVING, QUEUE-REARMED (HEARTBEAT-BACKED): our_return un-installs the hook (remove_int_vec) BEFORE doing work, so it stays removed until another signal is queued. PRIMARY re-arm = install_int_vec on the signal-queue path (s_signal, right after the signal record is enqueued); signal_beat is only a periodic (~60-heartbeat) BACKUP re-arm. install_int_vec is idempotent (patch_state guard), so the hook fires exactly once per interrupt, never recursively. [channel: side-effect (install/uninstall)]
- IRQ-VS-BRK DISCRIMINATED, GATED ON QUEUE + BUSY: deferred work runs only if signal_head is non-empty AND sys_busy_flag is clear; a BRK, an empty queue, or a busy system is a clean pass-through. [channel: input (guards)]
- MODE-AWARE RETURN: native mode exits via RTI; emulation mode routes through a known bank-0 RTI ($00C072). [channel: HW-bus/ABI]

## IMPROVEMENT
none

## EVIDENCE
SCM.src interrupt_patch proc (L1744): int_patch_1/2/3 = three patched `jmp >00000000` to the original vector; native path `phk; pea our_return; php` before chaining; is_emul_mode tests `and #b_flag` for BRK; our_return (L1810) `jsr remove_int_vec`, `lda |signal_head; bmi`, `lda >sys_busy_flag; bne`, `clc; jsr dispatch_signal`; emulation_exit `jmp >bank_0_rti` ($00C072). RE-ARM PATH: install_int_vec (L3941) is the actual re-installer — `lda |patch_state; bne exit` (idempotent), then patches int_patch_1/2/3 from the live `intmgrv` and stuffs `interrupt_patch` back into `intmgrv`. Its TWO callers: (1) s_signal (L12706) `jsr install_int_vec` immediately after `queue_signal` enqueues the signal record = the PRIMARY re-arm (fires whenever a signal is queued); (2) signal_beat (L1693) `jsr install_int_vec`, gated on non-empty queue + not-busy with `beat_count equ 60` = the periodic BACKUP re-arm. our_return's own comment (L1834) confirms the design: it removes the patch "so we won't go thru this again until another signal gets queued up." (Recovered by the PASS-2 kernel DEPTH re-walk; routine LABELS grep-anchored in the CR-terminated source, line numbers verified against the LF-normalized view.)

## PROVENANCE
GS/OS 6.0.1 System Call Manager (gsos.os / SCM.src, interrupt_patch / our_return / install_int_vec / s_signal / signal_beat). Apple 1988-90. occ. 1 (NEW; the interrupt bottom-half / deferred-procedure-call pattern — recovered by the PASS-2 kernel DEPTH re-walk, 2026-07-06; the sparse first pass did not capture it).
