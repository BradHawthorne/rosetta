# prim.math.pointer_velocity_ramp — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.math.pointer_velocity_ramp`
**TAGS:** `{level: kernel, form: asm}`  **DOMAIN:** `math/`

> MODE-S owned-redrawn distillation (GS/OS 6.0.1 A.U.G/EasyAccess). No Apple code copied.

### LAYER-1 CANONICAL SPEC

**ALGORITHM (language-neutral).** Convert a *held direction* (a continuously-pressed movement key/control)
into a smoothly-accelerating pixel stream sampled on a fixed timer (a VBL tick), using a **sub-pixel
fixed-point accumulator** so slow speeds (well under 1 pixel/tick) are exact. Three phases, advanced once
per tick while the direction is held:
  1. **DELAY-TO-START** — after the first press, emit NOTHING until `delayTicks` have elapsed (debounces a
     tap from a hold; a tap moves exactly the initial increment and stops). When elapsed, latch
     `delayPassed` and restart the tick timer for the accel phase.
  2. **ACCELERATE** — over `accelTicks`, ramp the per-tick sub-pixel velocity `subDelta` from 0 toward
     `subMax`: every 8 ticks add `subAccel` to `subDelta`, clamped at `subMax`. When `accelTicks` elapse
     (or `accelTicks==0` = "no ramp"), latch `accelPassed` and pin `subDelta = subMax`.
  3. **EMIT (sub-pixel integrate)** — each tick add `subDelta` to a 16.8 fixed accumulator `subTotal`; when
     `subTotal >= 256` (≥ 1 whole pixel), emit `floor(subTotal/256)` pixels (the high byte via `and #$FF00
     / xba`) and KEEP the remainder (`subTotal and #$00FF`). So fractional velocity is never lost.
`subAccel` (the per-8-tick increment) is precomputed at param-load time as `subMax / (accelTicks/8)` via an
unsigned divide (at least 1). All three rate parameters (`delayTicks`, `accelTicks`, `subMax`) are indexed
from BRAM user-preference bytes through three small curve tables (delay 0.25–1.25 s; accel 6.0–0.0 s;
speed 8–180 px/s expressed as `px*256/60` sub-pixels/tick).

**DATA MODEL.** State: `subTotal` (16-bit, 8.8 fixed — low byte = sub-pixel remainder), `subDelta`
(current velocity, sub-pixels/tick), `subAccel` (per-8-tick increment), `subMax` (target velocity),
`delayPassed`/`accelPassed` (phase latches), `lastTick` (the per-phase timer base, vs the global
`TickCnt`). Params (from BRAM, table-indexed): `delayTicks`, `accelTicks`, `subMax`. Convention:
`pxPerSec*256/60` = sub-pixels per 60 Hz tick (the 1/256-pixel unit).

**INVARIANTS.**
- Sub-pixel ACCUMULATION is exact: the remainder (`subTotal mod 256`) is PRESERVED across ticks — a speed
  below 1 px/tick still moves (no truncation-to-zero of slow motion). Emitting drops only whole pixels.
- The DELAY phase debounces tap-vs-hold: nothing moves until `delayTicks` elapse (a single tap = the
  initial fixed increment only, never an accelerated slide).
- ACCEL ramps in QUANTIZED steps (every 8 ticks, `+subAccel`), clamped at `subMax` — never overshoots max.
- `accelTicks == 0` means "no acceleration period": jump straight to `subDelta = subMax` (a valid, fastest
  user setting).
- `subAccel` is computed once at param-load as `subMax / (accelTicks/8)` and floored to ≥ 1 (so the ramp
  always progresses; a 0 would stall acceleration forever). Recompute on any param change.
- Each phase restarts its OWN tick base (`lastTick := TickCnt`) at the transition, so the three timers do
  not interfere.
- The timer is the global free-running tick (`TickCnt`/`$E100DC`); the ramp is robust to missed ticks
  (it compares elapsed against a threshold, it does not count exactly N invocations).

**EVIDENCE.** `CheckMouse`: the 3-phase ladder — `MKDelayPassed` gate (`cmp MKDelayTicks; bcc exit; inc
MKDelayPassed; sta MKLastTick`), the accel branch (`and #$0007; bne speed` = every-8-ticks; `lda SubPixDelta;
clc; adc SubPixAccel; cmp SubPixMax; bcs passed; sta SubPixDelta`), the `passed` pin (`lda SubPixMax; sta
SubPixDelta`), and the sub-pixel emit (`lda SubPixTotal; clc; adc SubPixDelta; sta SubPixTotal; cmp #256;
bcc exit; and #$00FF; sta SubPixTotal` keep remainder; `txa; and #$FF00; xba` → pixels → `BumpMouse`).
`CheckMKeyParams`: `_UDivide (SubPixMax / (MKAccelTicks>>3))` → `SubPixAccel`, `bne ok; lda #1` (floor to 1);
the three BRAM reads (`bpMKeysDelay/Accel/Speed`, `cmp #$FF → default index`, `asl a; tay`) indexing
`MKDelayData/MKAccelData/MKSpeedData`. `MKSpeedData` = `px*256/60` per-tick sub-pixels. `MKDelayData`
(15/30/45/60/75 ticks), `MKAccelData` (360/270/180/90/0 ticks).

**PROVENANCE.** GS/OS 6.0.1 Easy Access `EasyAccess.aii` `CheckMouse`/`CheckMKeyParams`/`MKSpeedData` — Don
J. Brady, Apple 1989-1990. occ. 1.  improvement: `none` (clean, original 1989 design).

### LAYER-2 IMPL (asm, on fold)
House kernel `_PtrVelTick` — IN: state block ptr (subTotal/subDelta/subAccel/subMax/phase latches/lastTick),
the global tick. OUT: A = whole pixels to emit this tick (0 if none). CLOBBERS A/X/Y. Companion
`_PtrVelLoadParams &delayTbl,&accelTbl,&speedTbl` (BRAM-indexed, `_UDivide` the subAccel). The accel-curve
tables are DATA, parameterized (not hard-coded), so a consumer supplies its own rate curves.

---

## PROVENANCE
EasyAccess - Brady/JLM-Mensch/DAL (Apple 1989-91). MODE-S owned-redrawn. occ. 1.
