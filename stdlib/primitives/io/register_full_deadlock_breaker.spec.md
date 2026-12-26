# prim.io.register_full_deadlock_breaker — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.io.register_full_deadlock_breaker`
**TAGS:** `{level: kernel, form: asm}`  **DOMAIN:** `io/`

> MODE-S owned-redrawn distillation (GS/OS 6.0.1 A.U.G/EasyAccess). No Apple code copied.

### LAYER-1 CANONICAL SPEC

**ALGORITHM (language-neutral).** Break a hardware "register-full blocks interrupts" deadlock with a slow
polling task. A hardware status register has a "data-full" flag (bit 7) that normally triggers an interrupt;
the ISR reads the data register, which clears the flag. But when those interrupts are DISABLED (a control
bit clear), the data is never read, the full-flag stays set, and — because the device only updates status on
a CHANGE — NO further status changes can be signalled (a second device sharing the status/SRQ line is now
starved). A low-frequency VBL task breaks the wedge: each ~½ second, if the full-flag is set AND the
relevant interrupt is disabled, READ the data register(s) to clear the flag (honoring any data-valid/
not-contaminated sub-bits and the multi-axis ready sequence), un-wedging the line. The task re-arms its own
tick counter each run.

**DATA MODEL.** A heartbeat-task header `{link:long, count:word, sig:$A55A}` + the handler. The status
register (`KMSTATUS $C027`: bit7 = mouse-register-full, bit6 = mouse-int-enabled, bit1 = Y-data-ready) and
the data register (`MOUSEDATA $C024`, read twice for X then Y, with a contamination check via the rotated
low bits). Task period ~30 ticks (½ s).

**INVARIANTS.**
- ONLY DRAIN WHEN INTERRUPTS ARE OFF: if the interrupt is enabled (bit-6 set) the normal ISR will service
  it — the task must NOT race the ISR (it checks `cmp #$40; bcs exit`).
- HONOR THE DATA-VALID / CONTAMINATION BITS: the low status bits flag whether the latched data is valid;
  a contaminated read is discarded (`ror a; ror a; bcs exit`) so the breaker never injects garbage.
- DRAIN THE FULL MULTI-PART READ: the X read alone may not clear the full-flag if a Y datum is pending —
  re-check the ready bit and read the second register too (the `KMSTATUS and #$02` Y-ready re-check).
- THE TASK IS SLOW (½ s) on purpose: it is a SAFETY NET for a rare wedge, not a hot path — it must not
  add per-frame cost.
- The task header carries the `$A55A` signature word the heartbeat manager validates (occ-bump
  `heartbeat_task_chain` / `signed_queue_link`).

**EVIDENCE.** `KMSTATUSTask`: `lda >KMSTATUS; bpl exit (no data); and #$7F; cmp #$40; bcs exit (int
enabled)`; `ror a; ror a (set c from valid bit); lda >MOUSEDATA; tax; bcs exit (contaminated)`; `lda
>KMSTATUS; and #$02; beq exit (no Y); lda >MOUSEDATA; tay (drain Y)`; `lda #taskTicks; sta >TaskCount`.
The header `TaskHeader dc.l 0 / TaskCount dc.w 30 / dc.w $A55A`. The long doc comment explains the exact
hang mechanism (mouse moved while mouse-interrupts disabled → full-flag stuck → SRQ can't fire → keyboard
completion never runs → system "hangs").

**PROVENANCE.** GS/OS 6.0.1 Easy Access `EasyAccess.aii` `KMSTATUSTask` — Don J. Brady, Apple 1989-1990.
occ. 1.  improvement: `bugfix-encoded` (works around the key-micro/system mouse-register-full hang).
compat_tier: apple2-firmware.

> Bus-relevant: any layer snooping `$C024-$C027` (mouse/key data + status) must understand this same
> register-full/interrupt-enable interlock to model the IIgs ADB lane faithfully — a HARDWARE-BUS contract,
> not a software idiom.

---

## PROVENANCE
EasyAccess - Brady/JLM-Mensch/DAL (Apple 1989-91). MODE-S owned-redrawn. occ. 1.
