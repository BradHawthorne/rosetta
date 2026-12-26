# prim.io.glitch_safe_mode_write — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.io.glitch_safe_mode_write`
**TAGS:** `{level: kernel, form: asm}`  **DOMAIN:** `io/`

> MODE-S owned-redrawn distillation (GS/OS 6.0.1 SmartPort firmware). No Apple code copied.

## LAYER-1 CANONICAL SPEC

**ALGORITHM.** Write a value to a hardware mode register that is corrupted by indexed-store address-bus
glitches. The IWM Rev A latches a FALSE byte one cycle before the real indexed store; if that false value
enables the timer it pops the motor on for the full timeout, locking out further mode changes. The safe
write is a **read-verify retry**: only store the mode when the readback does NOT already match the target,
and after storing, re-read and loop until the observed value (low 5 bits) equals the target. Preconditions:
motor OFF (`MONCLR`), mode-register access armed (`L6SET`). A companion "speed-up" idiom writes the magic
`$2B` mode to accelerate the Disk-II motor timeout, waits for motor-off, then restores mode $00.

**DATA MODEL.** target mode in Y; slot*16 in X; `L7SET`/`L7CLR` (mode write/read), `L6SET` (arm),
`MONCLR` (motor off); the readable mode is the low 5 bits only (`AND #$1F`); IWMMODE=$07 (no timer / async
/ latch); the magic speed-up value $2B.

**INVARIANTS.**
- never store the mode while the motor is on (mode writes are ignored, and a timer-enabling false byte
  pops the motor) — arm only after `MONCLR`.
- store ONLY when readback ≠ target, then spin-verify on the low-5-bit readback (the false-byte hazard
  makes a blind store unsafe).
- the speed-up restore sequence must wait motor-off (`L7CLR AND #$20`) before setting mode back to $00.

**EVIDENCE.** SetIWMode's comment block documents the exact false-byte hazard; RestoreIWM uses the $2B
speed-up + wait-off + SetIWMode($00) sequence. Dated origin: 22-Jul-85 MSA "Add Phoenix Motor off patch".

**PROVENANCE.** GS/OS 6.0.1 SmartPort `smartdrvr.aii` SetIWMode/RestoreIWM/WaitIWMOff (Michael Askins 1985).
occ. 1. MODE-S, owned-redrawn.

## LAYER-2 IMPL — `io/glitch_safe_mode_write.macros.asm` (asm; on demand)
`_SafeModeWrite reg, target` = arm + readback-compare + conditional-store + spin-verify loop.

## PROVENANCE
GS/OS 6.0.1 (owned-redrawn distillation; no Apple code copied). occ. 1.
