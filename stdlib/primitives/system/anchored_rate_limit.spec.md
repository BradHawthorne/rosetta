# prim.system.anchored_rate_limit — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.system.anchored_rate_limit`
**TAGS:** `{level: manager, form: spec-only}`  **DOMAIN:** `system/`

> MODE-S owned-redrawn distillation (GS/OS 6.0.1 Control Manager). No Apple code copied.
> ROLE: A target-keyed minimum-interval throttle that caps how fast a control can be RE-HIGHLIGHTED. HiliteControl remembers, in two PROC-static cells, the last control it touched (`prevControl`, a long) and a rolling anchor tick (`anchorTime`, a word). On each call it derives a delay: zero for a *different* control or for an ON transition, but a fixed floor ($0040 = 64 in WaitUntil's DelayTime unit of ~1/16 tick, i.e. 4 ticks) when the SAME control is being driven back to the OFF state — then it `_WaitUntil`s from the stored anchor and re-stores the tick WaitUntil hands back as the new anchor. The effect is that consecutive un-highlights of one control cannot outrun a fixed spacing, so the flash/blink of that control has a hard maximum rate; a change of target resets the clock with no wait. The throttle runs BEFORE the highlight draw and independently of whether the draw is later skipped.

## ALGORITHM
On entry HiliteControl does the standard tool setup and dereferences the passed control handle (bail on a null handle). Then the rate-limit block (the 9-Jan-91 addition) runs:

1. Seed the candidate delay in X with 0 (`ldx #0`).
2. Compare the passed control pointer (32 bits, high word then low word) against the static `prevControl`. Any mismatch branches to `@different` with the delay still 0 — a new target imposes no wait.
3. If the target MATCHES the previous one, inspect `newstate`: a non-zero state (an ON / highlight-to-a-part request) branches to `@notZero`, leaving the delay 0. Only when `newstate == 0` (the OFF / un-highlight of the same control) is the delay loaded with `#$0040` (64 in WaitUntil's ~1/16-tick DelayTime units = 4 ticks).
4. `@notZero` / `@different` converge: unconditionally copy the current control pointer into `prevControl` (the target anchor is always refreshed to what we just handled).
5. Call the Miscellaneous Tool Set `_WaitUntil` with (reference = `anchorTime`, delay = X). Both operands are in WaitUntil's DelayTime unit (~1/16 tick). WaitUntil busy-spins until the current time reaches `anchorTime + delay` (returning at once if that instant is already past) and yields the reading (also in 1/16-tick units) at which it returned. Store that returned word back into `anchorTime` — the exit reading becomes the reference for the NEXT call, so the throttle self-re-anchors and never accumulates drift. The floor is NOT literally fixed at `#$0040`: WaitUntil first scales the delay by (battery-RAM location $60 − 1), skipping the scale when $60 holds a machine default ($00 on ROM 1, $FF on ROM 3), then clamps the scaled result to $F000 (= $F00 ticks ≈ 64 s) to avoid tick wrap-around — so the effective spacing is machine/user-tunable via BRAM $60 and only equals the base 4 ticks on a default machine. If interrupts are disabled on entry, WaitUntil returns immediately (no wait, `NewTime = 0`).

Control then proceeds to the actual highlight logic: read the current `CtlHilite` byte, early-exit if the new state already equals the old (no redraw needed), special-case reactivation from the inactive sentinel, write the new highlight flag into the control record, and draw the control through `set2draw`/`drawCtl` inside a saved/restored port. Note the rate-limit and anchor update in step 5 have ALREADY executed by the time that early-exit can fire, so the timing floor is enforced even on calls that draw nothing.

## DATA MODEL
- `prevControl` — a PROC-static `dc.l` (initialized 0): the pointer identity of the last control passed to HiliteControl; the throttle KEY.
- `anchorTime` — a PROC-static `dc.w` (initialized 1): the rolling reference tick. It is both the input reference to `_WaitUntil` and overwritten with WaitUntil's return each call. The initial value 1 sits far in the past, so the very first call for any control never blocks.
- delay (X register, `DelayAmount`): the per-call throttle interval in WaitUntil's ~1/16-tick DelayTime units — `#$0040` (64 units = 4 ticks, before any BRAM $60 scaling) only in the same-control OFF case, else 0.
- inputs: `control` (long, the control handle) and `newstate` (word, the requested highlight part / 0 for off).

## INVARIANTS
- TARGET-KEYED RESET: the throttle only engages when the current control pointer equals the stored `prevControl`; a different target takes the `@different` path with delay 0 and simply re-keys `prevControl`. Switching controls never stalls. [channel: internal (prevControl static vs input pointer)]
- CONDITIONAL FLOOR — SAME CONTROL, OFF ONLY: `DelayAmount` is loaded with `#$0040` (64 sixteenths-of-a-tick = 4 ticks) exclusively when the target matches AND `newstate == 0`; an ON transition (`newstate != 0`) or a fresh target leaves it 0. So it bounds the OFF-cadence of one control (caps blink rate), not the ON cadence. [channel: internal (newstate + pointer match gate)]
- SELF-RE-ANCHORING CLOCK: `_WaitUntil` both consumes `anchorTime` as its reference and returns the tick at which it unblocked; that return is written straight back to `anchorTime`, so each call measures its floor from the PREVIOUS call's exit, not from a fixed origin — no cumulative skew, no free-running counter to reset. [channel: side-effect (WaitUntil timing) -> internal (anchorTime static)]
- ANCHOR ALWAYS ADVANCES, KEY ALWAYS REFRESHES: both `prevControl` (step 4) and `anchorTime` (step 5) are updated on EVERY call, on all paths, regardless of the delay chosen or of whether the later highlight draw is skipped by the equal-state early-exit. [channel: internal (unconditional static writes)]
- THROTTLE PRECEDES DRAW: the wait/anchor block executes before the `CtlHilite` read and its `beq exit` short-circuit, so the timing floor is imposed even when no pixels change. [channel: side-effect (ordering: block-then-maybe-draw)]

## IMPROVEMENT
none

## EVIDENCE
ControlMgr.asm `HiliteControl PROC`. The rate-limit block is the change bracketed by the source comments `*** 9-Jan-91 DAL -- use WaitUntil to max out the blinking speed` and `*** end of 9-Jan-91 DAL`: `ldx #0` seeds the delay; the two-word compare `lda <control+2 / cmp >prevControl+2 / bne @different` and `lda <control / cmp >prevControl / bne @different` is the target-key test; `lda <newstate / bne @notZero` then `ldx #$0040 ;delay amount` is the same-control-OFF floor; labels `@notZero` / `@different` converge to `sta >prevControl+2` / `sta >prevControl` (unconditional re-key); the `pha` (result space) / `lda >anchorTime` / `pha` / `phx` / `_WaitUntil` / `pla` / `sta >anchorTime` sequence is the self-re-anchoring wait. The PROC-static cells are declared at the tail: `prevControl dc.l 0` and `anchorTime dc.w 1`. The subsequent `ldy #CtlHilite ... cmp <newstate / beq exit` early-exit confirms the throttle runs ahead of (and independently of) the draw. (Recovered by the PASS-2 Toolbox DEPTH re-walk; label- and source-verified against ControlMgr.asm — the CR-terminated source was normalized and matched by label, not line number.)

## PROVENANCE
GS/OS 6.0.1 Control Manager (ControlMgr.asm, HiliteControl). Apple 1988-92 (the throttle itself is a dated 9-Jan-91 DAL addition layered onto the original HiliteControl). occ. 1 (NEW; PASS-2 Toolbox DEPTH re-walk 2026-07-07). Cross-refs: `prim.system.min_interval_throttle` (the scrollbar defproc's `move_thumb` WaitUntil(lastScrollTime, MinScrollDelay) — the SAME self-re-anchoring WaitUntil floor but un-keyed / unconditional), `prim.hi.multiclick_detect` (the sibling temporal gate keyed via GetDblTime rather than WaitUntil), `prim.hi.idempotent_visual_set` (the compare-before-set flicker guard HiliteControl's own equal-state `beq exit` also embodies).
