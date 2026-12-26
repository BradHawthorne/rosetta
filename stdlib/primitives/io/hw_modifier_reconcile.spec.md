# prim.io.hw_modifier_reconcile — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.io.hw_modifier_reconcile`
**TAGS:** `{level: kernel, form: spec-only}`  **DOMAIN:** `io/`

> MODE-S owned-redrawn distillation (GS/OS 6.0.1). No Apple code copied.

`prim.io.hw_modifier_reconcile`  {level: kernel, form: spec-only}  DOMAIN: io/

### LAYER-1 CANONICAL SPEC

**ALGORITHM (language-neutral).** A software shadow of the keyboard modifier state (a soft caps-lock latch,
a sticky-modifier set) can DESYNC from the physical hardware (the user toggles the real caps-lock key while the
on-screen latch thinks otherwise). Reconcile by reading the hardware truth at the two boundary moments:
(1) STARTUP / re-init — read the IIgs modifier-key hardware register directly (`$E1C025`, KEYMODREG; bits =
Apple/Option/Keypad/Repeat/CapsLock/Control/Shift) and if the physical caps-lock is down, pre-set the soft
caps latch sticky+down (so the on-screen state matches reality on open). (2) SHUTDOWN / teardown — the live
register may be stale for caps, so issue an ASYNCHRONOUS ADB `talk register 2` (the keyboard device's LED/
modifier register) with a completion routine, spin on a TickCount-based timeout (a few ticks) waiting for a
done-flag, and in the completion clear the soft caps latch if reg-2 says caps is up. The completion runs in
8-bit mode (ADB completions are entered native-off) and toggles a `done` counter the foreground polls.

**DATA MODEL.** `KEYMODREG` = $E1C025 (byte, the live modifier register). `talk reg2` ADB command (the keyboard
talk-register-2 read). `TickCount` = $E100DC (the global tick for the timeout). `ADBFinished` = the completion
done-flag. The reg-2 bit layout differs from $C025 (r2CapsLock=$20, r2Control=$08, …).

**INVARIANTS.**
- $C025 is the IMMEDIATE register (read synchronously at startup); talk-reg-2 is the ASYNC device register (read
  with a completion + timeout at shutdown) — they have DIFFERENT bit layouts; use each at its correct boundary.
- The async read is bounded by a TickCount timeout (never spin forever waiting on the micro — `improvement:
  suboptimal`-guard).
- The completion routine runs in 8-bit native (ADB enters completions with M/X clear-of-16); it must rep/sep
  around any 16-bit work and signal done via a counter, not a flag the foreground could miss.
- Reconcile clears the SOFT latch to match HARDWARE (hardware is the source of truth for the physical key).

**EVIDENCE.** `Key.a` `KeyStartUp` end (`sep #$20; lda >KEYMODREG; rep #$20; and #kmrCapsLock` → set iCapsLock
kSticky+kDown + modState=kCaps). `KeyShutDown` (`_AsyncADBReceive R2Completion talkR2A2(talk+$22)`; TickCount+3
timeout; spin on ADBFinished). `R2Completion` (8-bit entry, `[<dataPtr],y` reg-2 read, `eor #$FF & r2CapsLock`,
rep #$30 to clear the soft caps latch, sep back, `inc ADBFinished`). `Key.equ` KEYMODREG/kmr* + R2Completion's
r2* bit layout + TickCount.

**PROVENANCE.** GS/OS 6.0.1 Video Keyboard `Key.a` `KeyStartUp`/`KeyShutDown`/`R2Completion` — Don J. Brady,
Apple 1989-92. occ. 1.

## PROVENANCE
GS/OS 6.0.1 aug.videokeyboard (owned-redrawn, no Apple code copied). occ. 1.
