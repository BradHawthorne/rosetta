# prim.io.scsi_phase_sequencer -- CANONICAL SPEC (the target-driven SCSI bus-phase state machine)

**CANONICAL PRIMITIVE:** `prim.io.scsi_phase_sequencer`
**TAGS:** `{level: kernel, form: spec-only}`  **DOMAIN:** `io/`

> MODE-S distillation of the GS/OS 6.0.1 SCSI Manager OLD-card phase engine. Owned-redrawn.
> After a target is selected, the TARGET drives the transaction by asserting the 3 phase lines (MSG, C/D,
> I/O). The sequencer loops, reads the phase bits, and dispatches to a phase-indexed handler table
> (DataOut/DataIn/Command/Status/MsgOut/MsgIn) until the target signals Message Complete (bus free).

## ALGORITHM (language-neutral, owned-redrawn)

The 3 phase lines encode 8 phases: 000=Data Out, 001=Data In, 010=Command, 011=Status, 100/101=reserved/invalid, 110=Message Out, 111=Message In. These map 1:1 onto a `phase_addr_tbl[8]` of handlers (the two reserved slots route to a bad-phase handler). The main loop (ophase_handler):
1. set a `more_phases` sentinel ($FFFF). Loop while `more_phases != 0`.
2. read the bus status; if NOT (BSY set) -> unexpected bus free -> error exit (clean up the 5380).
3. TOGGLE DMA mode in the 5380 (clear then set the DMA-enable bit) -- this resets a phase mismatch and lets REQ propagate (a hardware quirk of the NCR 5380 + the sandwich chip).
4. wait for REQ asserted; if not yet, loop.
5. read the phase bits (shift the bus-status REQ/I-O/C-D into the low 3 bits), and SET the target command register to MATCH the phase (so the initiator follows the target's lead).
6. NEW-PHASE detection: compare to `current_phase`; if changed, set a `new_phase` flag and save the new phase (the data-chaining code uses this to know when a phase boundary crossed mid-transfer).
7. index `phase_addr_tbl` by the phase bits (via the addr-table dispatch, callrtn) and call the handler.
8. loop. The MsgIn handler clears `more_phases` on Message Complete, ending the transaction.

`wait_for_phase` is the targeted variant: wait (with a ~196608-iteration retry counter = count*$10000) for a SPECIFIC requested phase; return C=0/V=0 if the wanted phase arrived, C=0/V=1 if a DIFFERENT phase arrived (go along with it), C=1 if the phase lines never changed (timeout). `get_phase` returns the current phase + V=1 if bus-free + C=1 if an invalid SEL-asserted state. `match_phases` is the bare 'copy target's MSG/C-D/I-O into the initiator target command register' step.

## DATA MODEL

- the phase bits: `(bus_status >> 2) & 7` = {MSG, C/D, I/O}.
- `phase_addr_tbl[8]`: DataOut, DataIn, Command, Status, BadPhase, BadPhase, MsgOut, MsgIn (order is load-bearing -- the phase bits index it directly).
- `more_phases:W` (loop sentinel; cleared by MsgIn-complete or an error).
- `current_phase:W` ($FFFF=invalid initial), `new_phase:W` (set when phase changed).
- the retry counter: `scratchzpg = wait_phase_rcnt << 16` (a 32-bit spin budget).

## INVARIANTS

- the TARGET drives the sequence -- the initiator follows by reading phase lines and matching its target command register; the initiator never picks the next phase.
- the phase_addr_tbl order MUST mirror the SCSI phase-bit encoding (the bits ARE the index) -- reordering it breaks every transfer.
- the DMA-mode toggle before each REQ-wait is mandatory on the OLD card (clears a latched phase mismatch); omitting it hangs the bus.
- unexpected bus-free (BSY deasserted mid-sequence) is an error, not a normal end -- only MsgIn-complete ends the loop cleanly.
- new_phase is set ONLY on a phase boundary so data-chaining instructions know to re-fetch their geometry.
- every exit (clean or error) cleans up the 5380 registers (ozap_5380) so the bus is left in a known state.

## EVIDENCE

ophase_handler: `ldx #$FFFF / stx |more_phases`, `lda |more_phases / beq exit`, `and #bsy++sel / beq errexit`, the DMA toggle `lda >modereg,x / and #dmaenable--$FF / sta / ora #dmaenable / sta`, `and #req / beq @100`, `lsr/lsr / and #$0007`, `sta >targcmdreg,x`, `cmp |current_phase / beq @125 / sta |current_phase / dec |new_phase`, `adc #phase_offset/2 / jsr callrtn`. phase_addr_tbl: `dc.w oscsi_data_out/data_in/osend_cmd/oscsi_status/obad_phase/obad_phase/oscsi_msg_out/oscsi_msg_in`. wait_for_phase: `and #$0007 / pha`, the retry `lda #wait_phase_rcnt / sta scratchzpg+2`, `cmp |phase_hold / beq @100`, `sep #$40` (V), `cmp 1,s / bne @100`, `rep #$40`. match_phases: `lda >curbusstat,x / lsr/lsr / and #7 / sta >targcmdreg,x`.

## PROVENANCE

GAA (SCSI Manager OLD-card sequencer 1988). (C) Apple 1988-93. occ. 1 (this piece). MODE-S; no Apple code copied.

## IMPL (LAYER 2)

spec-only first (a hardware state machine; the impl is filled when a transport models target-driven phasing). When filled: an asm loop reading the phase bits, a phase-indexed handler table, the DMA-toggle, new-phase detection. Tests: a Data-In then Status then MsgIn-complete sequence ends the loop; an unexpected bus-free errors; a phase change sets new_phase.
