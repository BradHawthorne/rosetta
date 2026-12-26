# prim.io.hw_env_save_bracket — CANONICAL SPEC (slot/video hardware-environment save/mutate/restore bracket)

**CANONICAL PRIMITIVE:** `prim.io.hw_env_save_bracket`
**TAGS:** `{level: structural, form: spec-only}`  **DOMAIN:** `io/`

> MODE-S source-input distillation of the GS/OS 6.0.1 AppleDisk-3.5 driver (enable_slot6/restore_slot6 +
> Iff_set_mode). Owned-redrawn. To touch the internal IWM (which lives behind slot-6's video/slot soft switches)
> the driver must SAVE the surrounding hardware context into the DIB, mutate it, and restore it exactly — a
> precise bracket around shared softswitch state. No byte-copy.

## ALGORITHM (language-neutral, owned-redrawn)

The internal 3.5 IWM shares hardware with the slot-6 video/disk subsystem. Direct access requires reconfiguring
three soft switches that other subsystems also own — so the access is BRACKETED:

1. **enable (save+mutate):** read CYAREG ($E0C036), SLTROMSEL ($E0C02D), DISKREG ($E0C031) and store all three
   into per-DIB save slots (`dib_en_save`, 4 reserved words in each DIB). Then mutate: clear CYAREG's slot-6
   motor-detector bit, enable the internal IWM in SLTROMSEL, set DISKREG's EN35 bit. Also derive `drive` =
   dib_hw_unit-1.
2. **operate:** the disk operation runs with the IWM exposed.
3. **restore:** write the three saved values back from the DIB in reverse order — leaving the slot-6 environment
   EXACTLY as found, so video/other-slot owners are undisturbed.

A companion `Iff_set_mode` is a GUARDED mutation: it changes the IWM mode register ONLY IF the IWM's
drive-timer is not running (reading status bit 5) — because setting the mode while the timer runs would hang.
This is the "mutate-only-if-safe-to" idiom layered on the bracket.

## DATA MODEL

`dib_en_save` (4 words per DIB: CYAREG/SLTROMSEL/DISKREG + spare), the three softswitch registers, `drive`
(derived). The DIB is the SAVE STORE so the bracket is per-device and re-entrant across devices.

## INVARIANTS

- the surrounding shared hardware (CYAREG/SLTROMSEL/DISKREG) is saved into the DEVICE'S OWN DIB before mutation
  and restored exactly — the bracket leaves no global side effect.
- save store is per-DIB, so two devices' brackets don't collide (re-entrancy by ownership).
- restore is in reverse order of save (DISKREG/SLTROMSEL/CYAREG) — ordering can matter when switches interact.
- a mode mutation is GUARDED by the hardware-busy flag (Iff_set_mode mutates only if the timer is off) — never
  mutate shared hardware into a hang.
- every operate-path must reach the restore (the multi-block error paths explicitly run restore_slot6 before
  returning).

## EVIDENCE

enable_slot6/restore_slot6/Iff_set_mode/set_iwm_mode/phases_off in AD3.5.drivsubs; the dib_en_save 4-word
reservation in every DIB (AD3.5.data); the error-path restore calls in multi_blkrd (AD3.5.read). Dated:
26-Feb-89 RBM (two longa fixes at end of Shutdn — an environment-restore correctness fix).

## PROVENANCE

GS/OS 6.0.1 AppleDisk-3.5 driver slot-6 bracket — GA/RBM. (C) Apple 1988-1991. occ. 1 in this piece. MODE-S; no
Apple code copied.

## IMPL (LAYER 2) — ON DEMAND

asm/c: a `_hw_env_bracket save_store, switches[]` enter/exit pair + a `_mutate_if_safe flag` guarded write; the
save-into-owner-state + restore-exact + guard-by-busy-flag is the reusable shared-hardware discipline. Broadly
relevant: any code path that touches IIgs slot/video soft switches must honor this bracket.
