# prim.io.firmware_native_bridge — CANONICAL SPEC (full-native -> emulation-mode firmware call bridge)

**CANONICAL PRIMITIVE:** `prim.io.firmware_native_bridge`
**TAGS:** `{level: kernel, form: spec-only}`  **DOMAIN:** `io/`

> MODE-S source-input distillation of the GS/OS 6.0.1 Misc Toolset FwEntry/MonEntry/ToMainSide
> (RBM/Konstantin Othmer). Owned-redrawn. The bridge that lets 16-bit full-native GS/OS code call an
> 8-bit emulation-mode Apple-II firmware entry point: it marshals 8-bit A/X/Y, switches the stack to
> page 1, drops to emulation mode, dispatches, and — for $Cn00-space calls — arbitrates the slot
> ROM-select and steps the system clock down to slow mode, restoring everything on return. No byte-copy.

## ALGORITHM (language-neutral, owned-redrawn)

MonEntry/FwEntry(entryPoint, A, X, Y) -> A, X, Y, P:
1. SLOT ARBITRATION (MonEntry): if the entry is in $C000..$C7FF (the slot Cn00 firmware space), call the
   slot arbiter requesting the DEFAULT configuration ($0200), SAVING the previous config; otherwise GET
   the current config without changing it ($8000) — symmetric so the restore path is uniform. On return,
   RESTORE the saved config ($0300, the saved X).
2. SLOT SPEED (FwEntry): if the entry resolves to $C0xx-$C7xx, decode the slot number; if that slot is
   EXTERNAL (read RDC3ROM / SltRomSel), force the system to SLOW mode (clear the speed bit in CYAReg) —
   external cards can't run at fast speed. Internal slots stay fast.
3. MODE/STACK SWITCH (ToMainSide): save the native 16-bit register state, save the 16-bit native stack
   pointer, and if the stack is not already in page 1, relocate it to $01xx (emulation needs a page-1
   stack). Build a return frame, drop to 8-bit native then emulation mode (xce), disable internal CxROM
   (SetSlotCXRom) so the slot's own ROM is visible, and RTL into the firmware entry.
4. RETURN: on firmware return, re-enable the correct CxROM (internal vs external by the saved select),
   go fast again, restore the native stack pointer + DBR + DP, and return A/X/Y/P (8-bit, zero-extended)
   to the 16-bit caller.

The whole thing is a careful symmetric save/restore of {slot config, system speed, CxROM select, stack
page, processor mode} around a single emulation-mode JSR.

## DATA MODEL

- inputs: entry-point address (the firmware Cn00 or monitor routine), A/X/Y (8-bit, passed through).
- the saved context: { slot-arbiter config (X), CYAReg speed, StateReg, CxROM select (RDCXROM), native
  SP, DBR, DP }.
- system registers touched: CYAReg (speed), SltRomSel/RDC3ROM (slot internal/external), SetSlotCXRom/
  SetIntCxROM, the slot arbiter at $E10208.

## INVARIANTS

- a $Cn00-space call goes through the slot arbiter to the DEFAULT config and RESTORES the caller's config
  on return (Konstantin Othmer 17-Nov-88) — so a firmware call never leaves the slots reconfigured;
  EXCEPT a direct FwEntry (text tools) deliberately skips arbitration (the documented exception).
- an EXTERNAL slot forces SLOW system speed for the duration (external cards are timing-sensitive);
  internal stays fast — the speed is restored exactly on return.
- the stack is moved to page 1 for the emulation-mode call and the native SP is restored byte-exact
  afterward (the 16-bit SP is saved on the emulation stack — 'strange but necessary').
- CxROM is switched to expose the slot's own ROM during the call and restored to the saved internal/
  external select afterward (no permanent CxROM change).
- A/X/Y/P are zero-extended 8-bit on the way in and out (the firmware is an 8-bit world); the 6502 P is
  masked to the meaningful flag bits.
- every state change is SYMMETRIC (save on entry, restore on exit) — the bridge is transparent to the
  caller's environment (additive-never-subtractive on the machine state).

## EVIDENCE

misc.tools.asm MonEntry: the `cmp #$C000 / bcc / cmp #$C7FF / bcs` Cn00 test, `lda #$0200 / jsl
slot_arbiter / phx` (default+save) vs `lda #$8000` (get-only), and `lda #$0300 / jsl slot_arbiter`
restore. FwEntry: the slot decode (`and #$07`, RDC3ROM/SltRomSel internal-external), `trb CyaReg` slow-
set, the page-1 stack relocation (`lda MNEMSTKPTR / tcs`), the `xce` to emulation, `SetSlotCXRom`.
ToMainSide: the `SystemSpd` slow mask, `SetSlotCXRom`/`SetIntCxROM` restore by the saved select. The
17-Nov-88 Othmer slot-arbiter change-log + the text-tools exception note attach.

## PROVENANCE

GS/OS 6.0.1 Misc Toolset misc.tools.asm FwEntry/MonEntry/ToMainSide — Ray Montagne (RBM, original native
bridge), Konstantin Othmer (slot arbiter 17-Nov-88). (C) Apple 1985-1988. occ. 1. MODE-S; no Apple code
copied.

## IMPL (LAYER 2) — ON DEMAND

spec-only: the symmetric save/restore {slot config, speed, CxROM, stack page, mode} around an emulation-
mode firmware JSR. It is the IIgs-side contract a slot device sees — any slot card living in the same Cn00
space this bridge arbitrates must respect the slot-speed + slot-arbiter discipline in its firmware-call
interaction.
