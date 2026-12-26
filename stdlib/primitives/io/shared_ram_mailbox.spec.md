# prim.io.shared_ram_mailbox — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.io.shared_ram_mailbox`
**TAGS:** `{level: kernel, form: asm}`  **DOMAIN:** `io/`

> MODE-S owned-redrawn distillation (GS/OS 6.0.1). No Apple code copied.

## LAYER-1 CANONICAL SPEC

**ALGORITHM (language-neutral, owned-redrawn).** Two CPUs (host + on-card) coordinate through a small set of
**shared-RAM semaphore cells** that BOTH can read/write (the host through its `$C800` window, the card through
its local `$0000` zero-page — the SAME physical RAM). The protocol is a request/reply handshake with a
distinguished trigger:
- `msg` (host→card command/semaphore): host writes the command number LAST, after marshalling the 9 parameter
  bytes; the card's IdleLoop spins on `msg` bit7 (negative = idle/no-command), and a non-negative value is a
  pending command. The card clears `msg` to $FF when ready for the next.
- `reply` (card→host result/semaphore): card writes $FF (busy), then the result buffer number / error after
  completion; the host spins on `reply` bit7.
- `syncflag` (card↔host streaming rendezvous, see `overlap_pipeline_sync`).
The **DEVICE side** is an infinite IdleLoop: poll `msg`; on a command, dispatch through a patchable hook
(`VectorHook`) to the command body; on completion signal `reply`/clear `msg`; a long-period counter in the loop
drives a periodic housekeeping heartbeat (eject poll). The host side marshals→clears-reply→writes-msg-last→
polls-reply (this host half is the already-distilled `coprocessor_cmd_reply`). Typed control messages reuse the
same cells (e.g. `usertestcmd`, the "set isIIgs" negotiation toggles `h_msg` and waits for the card to ack).

**DATA MODEL.** `msg`/`reply`/`syncflag` (the 3 semaphore cells at card ZP $00/$01/$02 = host `h_msg`/
`h_reply`/`h_syncflag` in the window) + the 9-byte `parms` block (cmdmode/unitno/blocknum/.../xfrcnt) +
`h_error`; the device IdleLoop counter (`r1L`/`r1H`/X) gating the heartbeat; `VectorHook` (the dispatch hook).

**INVARIANTS.**
- the command is TRIGGERED by the LAST write (`msg`), after all parameters are in place — a strict
  write-ordering contract between the two CPUs (mirror of `coprocessor_cmd_reply` invariant).
- the reply cell is pre-set to $FF (busy) before the trigger so a stale reply isn't read as completion.
- bit7 is the semaphore convention on BOTH cells: negative = "not ready / no command", non-negative = ready.
- the device clears `msg`=$FF only AFTER it has consumed the parameters and is ready for the next command (a
  command issued while `msg` is non-negative would be lost).
- the IdleLoop must keep polling even while idle (the heartbeat eject-poll and the re-entry lockout depend on
  the loop running) — the device is never blocked on a single command.
- on warm reset the device `STZ msg` to lock out the host until bringup completes.

**EVIDENCE.** Reset.Init.Idle.aii `IdleLoop`/`CallCmd`/`VectorHook`; Host.aii `SndCmd` (host: clear reply,
write 9 parms, write `h_msg` last)/`return`/`WtRdData` (host: poll reply); the `msg`/`reply`/`syncflag` ZP
equates + their `h_*` host-window aliases; the `CheckGS`→`h_msg`→ack negotiation. Cross-ref: this is the
DEVICE side of `coprocessor_cmd_reply` (which captured the host side from the AD3.5 driver).

## PROVENANCE
John O. Arkley (JOA, card firmware 1991) + Todd Rudin (checksum.c + self-test 1991); disk-codec layer inherits SmartPort/AD3.5 lineage (M.Askins, R.Montagne, G.A.); (C) Apple 1991. MODE-S owned-redrawn, no Apple code copied. occ. 1.
