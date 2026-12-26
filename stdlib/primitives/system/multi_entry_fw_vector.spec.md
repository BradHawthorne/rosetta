# prim.system.multi_entry_fw_vector — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.system.multi_entry_fw_vector`
**TAGS:** `{level: structural, form: asm}`  **DOMAIN:** `system/`

> MODE-S owned-redrawn distillation (GS/OS 6.0.1 SmartPort firmware). No Apple code copied.

## LAYER-1 CANONICAL SPEC

**ALGORITHM.** One firmware code body serves several caller-facing entry points (auto-boot, PR#-boot,
ProDOS block-device, native SmartPort, extended SmartPort) that arrive in DIFFERENT processor states but
must converge to one handler. Each entry sets a packed **mode flag** (here ProFLAG: bit7=ProDOS vs SP,
bit6=boot) by a tiny prologue (a `SEC/CLC` then `ROR A` distinguishes the caller cheaply), then all fall
into the common body. The auto-boot signature bytes (`LDX #$20 / LDX #$00 / LDX #$03`) double as the
required $Cn ROM ID pattern AND the boot entry. The body later branches on the flag to apply
entry-specific behavior (e.g. boot vs return path, ProDOS-vs-SP param layout).

**DATA MODEL.** ProFLAG (bit7 ProDOS/MLI, bit6 boot); the $Cn-page entry layout (signature at $Cn00,
ProDOS entry at a fixed low offset, SP entry); MSLOT=$07F8 (current slot); the entry/return state saved
on stack (PHP/PHB/CYAREG).

**INVARIANTS.**
- the $Cn signature bytes are simultaneously the autoboot ID and the boot entry — they are CONTRACT-fixed
  and may not move (firmware-ID requirement).
- every entry converges to one body via the packed flag; the flag is the SOLE record of which face was
  called (read back at the return to choose boot-return vs normal-return).
- the entry must save and restore caller state (P, DBR, CYAREG/speed) so the diverse callers are unaware
  of the firmware's internal native-mode excursion.

**EVIDENCE.** C5XXcode's SPENTRY/PRODOSENTRY/BOOTCASE5 all reach MAKEFLAG/BC5; the stack diagram in ENTRY
documents the shared frame; the flag is consulted at BOOTCHECK and at SonyRet. Dated: 03-Sep-88 JOA
"Changed C5xx reference to ENTRY so it enters via a jmp vector table … body can be re-assembled without
$C5xx changing" — the indirection that keeps the fixed $Cn face stable across code edits.

**PROVENANCE.** GS/OS 6.0.1 SmartPort `C5XXcode.aii`/`smartdrvr.aii` ENTRY (Michael Askins, Ray Montagne,
John Arkley). occ. 1. MODE-S, owned-redrawn.

## PROVENANCE
GS/OS 6.0.1 (owned-redrawn distillation; no Apple code copied). occ. 1.
