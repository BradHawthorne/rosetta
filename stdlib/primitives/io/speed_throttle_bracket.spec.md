# prim.io.speed_throttle_bracket -- CANONICAL SPEC (the IIgs fast/slow CPU-speed bracket around timing-critical bus I/O)

**CANONICAL PRIMITIVE:** `prim.io.speed_throttle_bracket`
**TAGS:** `{level: kernel, form: spec-only}`  **DOMAIN:** `io/`

> MODE-S distillation of the GS/OS 6.0.1 SCSI Manager slow_down/millisec_delay. Owned-redrawn.
> Some bus hardware has timing the fast (2.8MHz) IIgs CPU violates. The manager saves the current speed,
> forces slow (1MHz), does the timing-critical work, then restores -- and its calibrated millisecond delay
> assumes the slow clock.

## ALGORITHM (language-neutral, owned-redrawn)

slow_down: read the system speed register (CYAREG); save its current value; clear bit-7 (the fast/slow bit; 0 = slow ~1MHz); write it back. restore_cya: write the saved value back. The bracket wraps any I/O whose timing the fast clock would break. millisec_delay is the calibrated busy-wait: it saves CYAREG, forces slow, runs a `dex/bne` inner loop (millisec_count iterations = 1ms at slow speed) nested in a `dey/bne` outer loop (Y = millisecond count), then restores CYAREG -- it disables interrupts (sei) for the duration so the timing is exact. Because the inner count is calibrated to the SLOW clock, the routine MUST slow the system first or the delay is ~3x short.

## DATA MODEL

- CYAREG (the IIgs speed register): bit-7 = fast(1)/slow(0).
- the saved speed (cyareg_hold / a stack save) for symmetric restore.
- millisec_count: the calibrated inner-loop count for 1ms at slow speed.
- the delay count in Y (1..65536 ms; $0000 = 65536).

## INVARIANTS

- the bracket is symmetric: the ORIGINAL speed is saved and restored -- the system is left at whatever speed it was (never forced fast).
- the calibrated delay assumes the SLOW clock -- it slows the system itself before counting, so the millisecond is accurate regardless of the caller's speed.
- interrupts are disabled (sei) across the calibrated delay -- an interrupt mid-loop would lengthen the delay unpredictably.
- the speed change is a global side effect (CYAREG is system-wide) -- the bracket must be short and balanced so other code is not left running slow.

## EVIDENCE

slow_down: `lda >cyareg / sta <cyareg_hold / and #<%01111111 / sta >cyareg`. millisec_delay: `sei`, `lda >cyareg / pha / and #<%01111111 / sta >cyareg`, `ldx #millisec_count / dex / bne millis_del_loop / dey / bne delay_millisec`, `sta >cyareg` (restore), `plp`.

## PROVENANCE

GAA (SCSI Manager 1988). (C) Apple 1988-93. occ. 1 (this piece). MODE-S; no Apple code copied.

## IMPL (LAYER 2)

spec-only first (a hardware-timing bracket; the impl is filled when a GS-side timing-critical path needs it). Tests: the bracket restores the original speed; the calibrated delay yields ~N ms at slow speed; interrupts are masked across the delay.
