# prim.io.media_removal_timeout_sentinel -- CANONICAL SPEC (disk-change inference via per-device decay counter)

**CANONICAL PRIMITIVE:** `prim.io.media_removal_timeout_sentinel`
**TAGS:** `{level: structural, form: spec-only}`  **DOMAIN:** `io/`

> MODE-S source-input distillation of the GS/OS 6.0.1 AppleDisk5.25 driver (the disk2_task VBL service +
> preset_dsw + the read/write disk-switch precheck). Owned-redrawn. The 5.25 drive has NO disk-change line, so
> the driver INFERS a media swap from the absence of recent access, using a per-device decay timer. No byte-copy.

## ALGORITHM (language-neutral, owned-redrawn)

The Disk][ hardware cannot tell software that the user changed disks. GS/OS file systems need a disk-switched
signal to invalidate caches. The driver synthesizes one from a TIME-SINCE-LAST-ACCESS heuristic:

1. **the timer array:** `dsw_timers[14]` -- one word per device (slot x drive), each a count of remaining VBL
   ticks, clamped to 0..60 (60 VBL = 1 second).
2. **decay service (VBL/heartbeat task):** a `$5AA5`-signatured task header installed via _setheartbeat (and
   _intsource to enable VBL IRQs) runs every VBL: for each device, if its timer is nonzero, decrement it. A
   zeroed timer is left at zero. The task self-reschedules (task_counter back to 1).
3. **refresh on access:** after EVERY successful media access (read/write/status/format) the accessing device's
   timer is PRESET back to 60 (preset_dsw). So a device used within the last second has a nonzero timer.
4. **infer at access time:** at the START of a read/write, sample the device's timer. nonzero => accessed
   recently => same disk, proceed. ZERO => no access for >=1 second => ASSUME the disk may have been swapped =>
   return a synthetic disk-switched error (and clear the cached write-protect status), forcing the file system
   to re-validate. Preset to 60 regardless, so the next access starts a fresh window.
5. **lifecycle:** the task is installed once (a global flag guards redundant install); shutdown removes it via
   _delheartbeat and zeroes all timers for a clean warm restart; the last device to shut down owns the removal
   (others return busy).

## DATA MODEL

`dsw_timers[14]` (per-device VBL countdowns, 0..60), the task header {link-long, count-word, $5A,$A5
signature}, task_counter, the vbl_task_flag install guard, the 60-tick (=1s) preset constant.

## INVARIANTS

- the 5.25 has NO disk-change hardware; removal is INFERRED from access recency, never sensed.
- 60 VBL ticks = 1 second is the decay window; a timer at zero at access time => synthetic disk-switched error.
- every successful access refreshes its device's timer to 60 (the window restarts on use).
- the VBL task decrements but never below zero; the $5AA5 signature marks the task header for the heartbeat
  manager (sibling of the $A55A run-queue convention).
- install is idempotent (guard flag); shutdown is reference-counted -- only the LAST device removes the shared
  task, and it zeroes all timers so a warm restart starts clean.
- the heuristic is conservative: a false disk-switched (idle > 1s but same disk) only costs a re-validation, it
  never corrupts data.

## EVIDENCE

disk2_task at AppleDisk5.25.src ~1635-1658 (the per-device `dec dsw_timers,x` loop, the `$5A,$A5` signature,
`inc task_counter`); preset_dsw ~1862-1877 (`lda #60 / sta dsw_timers,x`); the read precheck `lda dsw_timers,x /
bne no_dsw_error` -> else `lda #drvr_disk_sw / sec`; install via `_setheartbeat` + `_intsource` in startup;
removal via `_delheartbeat` + the timer-zeroing loop in shutdn. The 7/27/88 JOA notes tie WP-clearing to the
synthetic disk-switch.

## PROVENANCE

GS/OS 6.0.1 AppleDisk5.25 driver disk-switch simulation -- Ray Montagne (RBM, original VBL scheme), J.O.
Andersen (JOA, the WP-clear-on-disksw coupling 7/88), G.A. Branche (GAB, the restartable rework 9/90). (C)
Apple 1987-1990. occ. 1 in this piece. MODE-S; no Apple code copied.

## IMPL (LAYER 2) -- ON DEMAND

asm/c: a `_change_sentinel` parameterized by {per-device timer array, decay-tick service, preset constant,
synth-error code}; reusable for any removable medium lacking a change line. The decay-counter inference is the
reusable model; the 60-tick/VBL constants are the Disk][ instance.


---
