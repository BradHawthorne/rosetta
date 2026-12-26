# prim.system.calibrated_busy_wait — CANONICAL SPEC (clock-slowdown calibrated millisecond busy-wait)

**CANONICAL PRIMITIVE:** `prim.system.calibrated_busy_wait`
**TAGS:** `{level: kernel, form: spec-only}`  **DOMAIN:** `system/`

> MODE-S source-input distillation of the GS/OS 6.0.1 AppleDisk-3.5 driver (WAITMS/WAIT2MS). Owned-redrawn.
> A cycle-counted busy-wait that FORCES the CPU to a known clock so the delay is real-time-accurate regardless of
> the machine's fast/slow state. No byte-copy.

## ALGORITHM (language-neutral, owned-redrawn)

A pure instruction-count delay loop is only accurate if the CPU clock is known. On the IIgs the clock is
variable (1MHz / 2.8MHz / accelerated). WAITMS therefore:

1. SAVE the speed register (CYAREG, $E0C036), then CLEAR its high bit to FORCE 1MHz for the duration.
2. run a nested count loop tuned so the inner body is ~1020 1MHz-cycles per outer iteration (the comments carry
   the per-instruction cycle counts `;(2)/(3)` used to tune it), repeated `A` times -> A milliseconds (+~0.7%).
3. RESTORE the saved CYAREG. WAIT2MS just doubles via a nested call.

The accuracy caveat is explicit: if the loop code straddles a page boundary the branch timing changes and the
delay drifts — a layout sensitivity shared with the timing-critical read loops.

## DATA MODEL

msdelayctr (the outer millisecond counter), the saved CYAREG; the two inner constants (102 inner, the 1020-cycle
tuning).

## INVARIANTS

- the CPU clock is FORCED to a known rate (1MHz via CYAREG) for the wait, then restored — the delay is
  machine-speed-independent.
- the loop is cycle-tuned (the body is hand-counted to ~1020 1MHz cycles); changing the loop changes the
  calibration.
- page-straddling the loop degrades accuracy (a layout note, not enforced).
- A=0 is a near-zero wait; the count is the millisecond count.
- the saved speed register MUST be restored on every exit path (no early return that leaks the slowdown).

## EVIDENCE

WAITMS/WAIT2MS in AD3.5.drivsubs; the cycle-count comments and the CYAREG save/force/restore are explicit. Used
by recal (TK0Wait), motoron (100ms spin-up), and the address-field timeouts.

## PROVENANCE

GS/OS 6.0.1 AppleDisk-3.5 driver WaitMS — GA/RBM (the IIgs-speed-aware delay). (C) Apple 1988-1991. occ. 1 in
this piece. MODE-S; no Apple code copied.

## IMPL (LAYER 2) — ON DEMAND

asm: a `_busy_wait_ms` macro that forces the speed register, runs the tuned loop, and restores; the FORCE-KNOWN-
CLOCK + cycle-tune is the reusable technique (the constants are the IIgs instance). Modern code prefers a timer,
but the pattern is the spec for any hard-real-time short delay on variable-clock hardware.


---
