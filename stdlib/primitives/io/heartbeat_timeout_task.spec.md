# prim.io.heartbeat_timeout_task -- CANONICAL SPEC (the VBL-heartbeat-driven async timeout with count-field-as-flag)

**CANONICAL PRIMITIVE:** `prim.io.heartbeat_timeout_task`
**TAGS:** `{level: structural, form: spec-only}`  **DOMAIN:** `io/`

> MODE-S distillation of the GS/OS 6.0.1 SCSI Manager timeout machinery. Owned-redrawn.
> A transaction that talks to slow/hung hardware must not spin forever. The manager installs a heartbeat
> (VBL-rate) task whose COUNT field is both the reload and the timeout FLAG: the heartbeat decrements it,
> $0000 means timed out. A large timeout is sliced into <=$FFFF heartbeat reloads.

## ALGORITHM (language-neutral, owned-redrawn)

A heartbeat task header is `{link:long, count:word, signature:word($A55A)}` followed by the handler code (an rtl). The header is installed once at startup via _SetHeartBeat and deleted at shutdown via _DelHeartBeat. The COUNT field is the timeout: the system decrements it each VBL; when it reaches $0000 the task is considered timed out (the handler/poller treats count==0 as the fired condition). To arm a timeout: store the desired tick count into the header's count field; to disarm: store $0000 (or let it expire). For a timeout LONGER than $FFFF ticks, getticks slices it: it holds a 32-bit timeout in the SDR; each arm it returns min(remaining, $FFFF) into the heartbeat count and subtracts that from the 32-bit remaining, so a multi-second timeout is delivered in $FFFF-tick blocks until the high word exhausts. A spin-wait variant (wait_for_phase) uses an in-loop 32-bit retry counter (count*$10000) for sub-tick hardware waits where a heartbeat is too coarse.

## DATA MODEL

- the heartbeat task header: `{link:long (system-filled), count:word (timeout/reload), signature:word ($A55A)}`. The $A55A signature is the documented-correct value (the manual's value is wrong -- a harvested bug-fix invariant).
- the 32-bit timeout in the SDR (sdr_timeout) -- the per-target deadline, sliced by getticks.
- the spin retry counter: scratchzpg = wait_phase_rcnt << 16 (a 32-bit budget for sub-tick waits).
- the arbitration timeout (arbtick_count, ~2s) and the transaction timeout (tick_count) -- two instances.

## INVARIANTS

- the count field IS the timeout flag: count==$0000 means fired -- no separate flag word.
- the heartbeat signature is $A55A (the manual is WRONG; using the manual's value mis-installs the task) -- a load-bearing harvested invariant.
- a timeout larger than a word is sliced into <=$FFFF reloads by getticks (the 32-bit deadline survives across multiple heartbeat windows).
- the timeout is ASYNC (the system heartbeat decrements it) -- the transaction does not busy-wait; a hung bus expires the deadline without wedging the CPU.
- the heartbeat is installed exactly once (startup) and deleted on shutdown -- a leaked heartbeat task is a system-death-grade error (the shutdown path treats a failed _DelHeartBeat as fatal).
- the busy-SDR count gates the heartbeat: when no SDRs are busy, tick_count is zeroed (the timeout is disarmed -- no spurious fire while idle).

## EVIDENCE

tout_header / arbtout_header: `dc.l 0 / dc.w count / dc.w $A55A` + `rtl`, with the comment 'manual is wrong A55A signature correct'. `_SetHeartBeat` at startup (tout_header, arbtout_header), `_DelHeartBeat` at shutdown. getticks: `ldy #sdr_timeout+2 / lda [sdr_ptr],y / bne @100`, `@100 sec / sbc #$FFFF / sta / ... / lda #$FFFF`. wait_for_phase: `stz <scratchzpg / lda #wait_phase_rcnt / sta <scratchzpg+2`, `dec <scratchzpg / bne @150 / dec <scratchzpg+2 / beq error`. exit: `dec |busy_sdr_count / bne @100 / stz |tick_count`.

## PROVENANCE

GAA (SCSI Manager 1988-89; the $A55A signature correction). (C) Apple 1988-93. occ. 1 (this piece; 2 in-piece instances arbitration+transaction). MODE-S; no Apple code copied.

## IMPL (LAYER 2)

spec-only first (the heartbeat-timeout contract; the impl is filled when a transport needs an async deadline). Tests: arming N ticks fires after N heartbeats; a >$FFFF timeout slices into blocks; idle (no busy work) disarms; the $A55A signature is asserted in the header.
