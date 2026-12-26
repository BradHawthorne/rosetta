# prim.io.scsi_bus_arbitration -- CANONICAL SPEC (the priority-arbitrate + select-with-identify NCR-5380 protocol)

**CANONICAL PRIMITIVE:** `prim.io.scsi_bus_arbitration`
**TAGS:** `{level: kernel, form: spec-only}`  **DOMAIN:** `io/`

> MODE-S distillation of the GS/OS 6.0.1 SCSI Manager arbitrate/select. Owned-redrawn.
> To own the SCSI bus an initiator ARBITRATES (asserts its ID priority, wins if it is the highest ID
> asserting), then SELECTS the target (posts both IDs + an IDENTIFY message, waits for the target's BSY).

## ALGORITHM (language-neutral, owned-redrawn)

ARBITRATE (arbitrate_phase):
1. point DP to the 5380 register window (io_offset). Start a ~2s arbitration timeout heartbeat.
2. write the initiator's priority (a 1-bit-per-ID bitmask) to the output data register; clear the phase bits.
3. loop until timeout: set the MODE register's ARBITRATE bit; wait for bus-free (a bit in the initiator command register); wait ~2.2us (settle); check ARBITRATION-LOST; if not lost, read the current data lines, EOR your priority -- if nobody else is asserting (result==0) you tentatively win; else compare priorities, if a higher ID is on the bus, retry.
4. on win: assert SELECT + ATN (set_icmd_bits). Clear the timeout. Success (C=0). On timeout -> arbit_phase_err (C=1).

SELECT (Select_phase):
1. clear the reselect-ID register; post (initiator priority | target priority) on the output data register; set up an IDENTIFY message to send.
2. assert the data bus (set_icmd_bits databuson); clear the ARBITRATE bit (trb modereg); deassert BSY.
3. wait for the target to assert BSY (chk_sel_tout); on success clear SEL (the initiator now controls the target). On failure run sel_abort_wait (wait the select-abort time, re-check BSY).
4. on success: turn off the data bus, mark select-ok (C=0). On failure: remove ATN + the data bus, set sel_phase_err, let the bus go free (C=1).

## DATA MODEL

- the priority bitmask: 1 bit per SCSI ID (init_priority, target_priority) -- higher bit = higher priority.
- the NCR 5380 registers (via io_offset): outdatareg, modereg (ARBITRATE bit), initcmdreg (SELECT/ATN/BSY/databuson bits + ARBITRATION-LOST), currdata (the live data lines).
- the arbitration timeout heartbeat: arbtout_header {link, arbtick_count, $A55A signature} -- count field $0000 = timed out.
- IDENTIFY message byte (msg_out_byte) -- the SCSI message that selects a logical unit.

## INVARIANTS

- arbitration is PRIORITY-RESOLVED: the highest asserting ID wins; a lower-priority initiator that detects a higher ID retries -- never proceeds.
- the ~2.2us settle delay after asserting ARBITRATE is required by the SCSI standard (bus settle time); the 4 NOPs encode it.
- SELECT posts BOTH IDs (initiator | target) -- the target recognizes its own bit and responds with BSY.
- the timeout is heartbeat-driven (not a spin count) so a hung bus cannot wedge the manager forever -- a ~2s arbitration timeout and a select-abort window both bound the wait.
- on any failure the bus is left FREE (ATN + data bus removed) -- a failed select must not leave the bus asserted (it would block every other initiator).
- SELECT clears the ARBITRATE bit before waiting for BSY -- you cannot select while still arbitrating.

## EVIDENCE

arbitrate_phase: `lda |init_priority / sta <outdatareg`, `lda #<arbitrate / sta <modereg`, `bit <initcmdreg / bvc @10` (bus-free wait), 4 `nop` (settle), `lda #<arbitlost / and <initcmdreg / bne @10`, `lda <currdata / eor |init_priority / beq @30 / cmp |init_priority / bcs @10`, `lda #select++atn / jsr set_icmd_bits`. arbtout_header `dc.w $A55A`. Select_phase: `lda |init_priority / ora |target_priority / sta <outdatareg`, `lda #identify_msg / sta |msg_out_byte`, `lda #<databuson / jsr set_icmd_bits`, `lda #<arbitrate / trb <modereg`, `jsr chk_sel_tout`, the fail path `lda #sel_phase_err`.

## PROVENANCE

GAA (SCSI Manager 1988). (C) Apple 1988-93. occ. 1 (this piece). MODE-S; no Apple code copied.

## IMPL (LAYER 2)

spec-only first (the 5380 bus protocol; the impl is filled when a transport arbitrates a shared bus). Tests: a win posts SELECT+ATN; a higher-priority ID on the bus -> retry; an arbitration timeout -> arbit_phase_err; a select with no target -> sel_phase_err + bus left free.
