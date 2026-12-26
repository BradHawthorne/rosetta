# prim.io.stepper_seek — CANONICAL SPEC (delta-step stepper-motor head positioning + recalibrate)

**CANONICAL PRIMITIVE:** `prim.io.stepper_seek`
**TAGS:** `{level: kernel, form: spec-only}`  **DOMAIN:** `io/`

> MODE-S source-input distillation of the GS/OS 6.0.1 AppleDisk-3.5 driver (Seek/Recal/SendSteps). Owned-redrawn.
> Positions a floppy head to a target cylinder by counting open-loop step pulses, with a closed-loop recal to a
> physical reference (track 0). No byte-copy.

## ALGORITHM (language-neutral, owned-redrawn)

A stepper-motor head has no absolute position sensor except a track-0 detent. SEEK to a target cylinder works by
DELTA-STEPPING from a SOFTWARE-CACHED current position:

1. **online check:** if the cached `cur_cyl[drive]` is "unknown" (high bit set), the position is untrusted ->
   RECAL first.
2. **direction + count:** delta = cur_cyl - target. delta==0 -> done. Sign of delta selects direction
   (`DIRINADR`/`DIROUTADR`, written via the link's write_bit); magnitude is the step count (negative delta is
   two's-complemented to a positive count for the inward case).
3. **SENDSTEPS(count):** for each step: write_bit(STEP0ADR) to pulse, then BUSY-WAIT on the drive's step
   handshake (IWM_sense) before the next pulse; after the last step, a fixed ~150us settle delay (Sony /READY is
   invalid for 150us post-step).
4. **interrupt window:** exactly ONE interrupt is allowed per seek/track (cli;nop;sei) so the system isn't
   starved during a multi-track read — but only if IRQs weren't already disabled by the caller.
5. **ready wait:** poll /READY (L7CLR bit) with a ~700ms timeout; timeout -> drvr_off_line.
6. **commit:** write the target into `cur_cyl[drive]`. The cache is the seek's only memory; a wrong seek
   (detected at read-address time) REWRITES cur_cyl to the cylinder actually found, so the next delta self-heals.

RECAL: step OUT `recaltrks` (80) pulses unconditionally, then poll /TK0 with a per-track timeout; on /TK0 set
cur_cyl=0. This is the absolute re-reference when the cached position is lost.

## DATA MODEL

`cur_cyl[drive]` (the software position cache, high-bit=unknown), `cyl` (target), `drive`, `irq_state` (caller's
IRQ-disable snapshot), the step/direction/ready/TK0 4-bit drive addresses.

## INVARIANTS

- the head position is a SOFTWARE CACHE, not a sensor; every seek is a delta from it; a detected mis-seek
  rewrites the cache to the found cylinder (self-healing convergence).
- cur_cyl high-bit-set => position untrusted => force a recal before stepping.
- exactly one IRQ window per seek (only if the caller had IRQs enabled), so seeking does not starve the system.
- /READY is invalid for 150us after a step pulse — a fixed settle delay is mandatory.
- ready-wait timeout (~700ms) returns drvr_off_line, not a hang.
- recal is the ONLY absolute re-reference (track-0 detent).

## EVIDENCE

SEEK/SENDSTEPS/RECAL in AD3.5.drivsubs; the self-heal rewrite at @SEEKERR in Read_tracks (AD3.5.read). Dated:
24-Mar-89 JOA "enable interrupts once each time seek must move the head to a new cylinder."

## PROVENANCE

GS/OS 6.0.1 AppleDisk-3.5 driver Seek/Recal — GA/RBM (initial), JOA (the IRQ-window + multi-track rework 3.0b01).
(C) Apple 1988-1991. occ. 1 in this piece. MODE-S; no Apple code copied.

## IMPL (LAYER 2) — ON DEMAND

asm: a `_stepper_seek` routine parameterized by the cached-position table + the 4 drive addresses, on top of
`prim.io.iwm_serial_link`. The DELTA-FROM-CACHE + SELF-HEAL model is the reusable behavior; the IWM is the
substrate.


---
