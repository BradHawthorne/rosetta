# prim.io.scc_irq_change_demux -- CANONICAL SPEC (the SCC interrupt handler: channel-demux + RR0-XOR status-line change-detection + EXSTAT/Tx/Rx classify + user completion vector)

**CANONICAL PRIMITIVE:** prim.io.scc_irq_change_demux
**TAGS:** {level: manager, form: spec-only}  DOMAIN: io/

> MODE-S distillation of the GS/OS 6.0.1 Serial Firmware interrupt handler (serialdrvr.aii SerPint). Owned-redrawn. The model of a multi-source UART ISR: identify which channel interrupted, classify the cause (external/status vs transmit vs receive), service it (dequeue->Tx, Rx->enqueue), DETECT which status LINES changed since last time by XOR-ing the status register against its saved value, accumulate the user-watched changes, and after all sources are drained call the application's completion vector for any watched line that changed. Restart-on-each-source to drain multiple causes per entry. No byte-copy.

## ALGORITHM (language-neutral, owned-redrawn)

The ISR is entered (vectored from the system interrupt dispatcher, after AppleTalk declined) with DBR=$E1. It first saves STATEREG (the system does not save it for the handler) and forces main-memory access (and #$8F).

CHANNEL DEMUX (NextInt): read RR3 (the interrupt-pending register) masked by SERFLAG (which channels we own); the pending bits in 3..5 => channel A, else channel B. (X = $C1/$C2, Y = the SCC index.)

If buffering is not enabled for that channel, return carry-set (not ours / nothing to do).

CHANGE DETECT (the 'Dishonesty' mechanism): read RR0 (the current status). XOR with OldRR0 (the saved last value) => the bits that CHANGED. AND with UserInt (the user's mask of which line-changes to report) => the watched changes. OR into the Dishonesty[channel] accumulator. Save the current RR0 (with Rx/Tx-ready forced off) as OldRR0 for next time.

CLASSIFY (one source per pass, then restart):
- EXTERNAL/STATUS: reset zero-count, re-evaluate flow (HardCheck updates the throttle), clear the Ext/Stat interrupt (WR0 command), then fall to a Tx check.
- TRANSMIT: clear the Tx interrupt; if not flow-halted and not awaiting XOFF, DeQueue a char and send it; on underflow with background-printing, call the recharge callback (a virtual Tx interrupt re-loops).
- RECEIVE: GetData (decodes/eats XON/XOFF), EnQueue the char; record the heartbeat time; if the queue crossed the watermark, ChgHS to assert input flow; loop to grab another Rx char if RR0 still shows Rx-ready.

After a source is handled, JMP back to NextInt to re-scan (a single entry drains all pending causes across both channels).

COMPLETION (LastWord, when no more sources): if Dishonesty[A] != 0, JSL CompVect1 (the app's callback); same for Dishonesty[B]/CompVect2. Restore STATEREG, RTL.

## DATA MODEL

- SERFLAG ($E10104): the system-interrupt-handler byte saying which SCC channels/sources this driver owns.
- OldRR0[channel]: the saved previous RR0 for the XOR delta.
- UserInt[channel]: the app's mask of which RR0-line changes to report.
- Dishonesty[channel]: the accumulator of watched changes this ISR entry.
- CompVect1/CompVect2: the per-channel user completion vectors (a JML-target the ISR JSLs).
- the SCC RR0 (status) / RR3 (interrupt-pending) read registers.

## INVARIANTS

- the handler SAVES and restores STATEREG itself (the system does not save it for an interrupt handler) and forces main-memory so the screen-hole state is reachable -- a load-bearing IRQ-context fix (25-Mar-86).
- change-detection is RR0 XOR OldRR0 -- only the BITS THAT CHANGED are candidates; a steady line never re-fires the completion (a true edge detector on the status lines).
- the completion vector is called ONCE per ISR entry per channel, AFTER all sources drained, only if a WATCHED line changed (Dishonesty != 0) -- not per source (so multiple line changes in one entry coalesce to one callback).
- the ISR RESTARTS (re-scans NextInt) after each serviced source so several pending causes (e.g. Tx-empty + Rx-ready on both channels) are all handled in one entry -- preventing a missed interrupt.
- Rx-ready/Tx-ready bits are FORCED OFF in the saved OldRR0 (they toggle every char and would create false 'changes') -- only the slow status lines are tracked for change.
- if buffering is off, the ISR declines (carry set) -- the change-detect/completion machinery only runs in buffered mode.
- the heartbeat timestamp of each enqueued Rx char is recorded (for the QUEUESTATUS 'time since last char' query).

## EVIDENCE

SerPint: StateReg save/`and #$8F`; NextInt reads RR3 (`lda #3 / ReadSCC / and serflag`) and splits channel by `cmp #%00001000 / bge allset1`. AllSet: `lda SCCCmd,y (RR0) / eor OldRR0 / and UserInt / ora Dishonesty / sta Dishonesty` then `and #%11111010 / sta OldRR0` (force Rx/Tx off). The classify: `lsr / bcc mabtx` (Ext/Stat) ... `lsr / bcc itsrcv` (Tx vs Rx). Tx: ClearTxInt -> DeQueue -> SendIt, or FPlusR recharge. Rx: GetData -> EnQueue -> SaveHeartBeat -> ChgHS at overflow. LastWord: `lda Dishonesty+$C1 / beq si2 / JSL CompVect1`. The restart `jmp nextint` after each source.

## PROVENANCE

GS/OS 6.0.1 IIgs Serial Firmware (serialdrvr.aii SerPint) -- Michael Askins (MSA); Apple 1986 (the 25-Mar-86 StateReg-preserve fix, the 24-Mar-86 interrupt-notification add, the 07-May-86 ISR bug fixes). occ.1. MODE-S; no code copied.

## IMPL (LAYER 2) -- ON DEMAND

spec-only first: a scc_irq_change_demux that takes (RR3,RR0) + a user mask + completion hooks, fans to ext/tx/rx handlers, accumulates RR0-XOR changes, restarts until drained, and fires the completion once per channel. Cross-references irq_source_demux (the source-fan) + pluggable_isr_vector (the install). The status-line change-detector any UART-status snoop reuses.
