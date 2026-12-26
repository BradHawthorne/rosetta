# prim.io.rom_slot_entry_patch — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.io.rom_slot_entry_patch`
**TAGS:** `{level: structural, form: asm}`  **DOMAIN:** `io/`

> MODE-S owned-redrawn distillation (GS/OS 6.0.1). No Apple code copied.

## LAYER-1 CANONICAL SPEC

**ALGORITHM (language-neutral).** Firmware entry points the driver must call live at the SAME physical-port
ROM address differ by ROM version × slot. Rather than test the ROM version on every call, the driver patches
the OPERAND of a fixed `jsl $000000` (and the operand bytes feeding firmware soft-switch addresses) ONCE at
install to the address matching the live machine. The selection is a small decision matrix: ROM 0/1 →
one address; ROM 03 → branch on AppleTalk slot (slot 1 vs slot 2) to two different $Cn addresses. The patched
JSL then dispatches with zero per-call overhead.

**DATA MODEL.** the decision: `RomVers` (0/1/2-meaning-03), `AtalkSlot` (1/2). Outputs patched into
`QsetupPatch+1/+2`, `QpascalPatch+1/+2` (the JSL operand low+bank) and the firmware soft-switch high bytes.
ROM-specific values: ROM0 $004B/$034B/$FF4B; ROM1 $C7D8/$C7DC/$00C7; ROM03 slot2 $C2D8/$C2DC/$00C2; slot1
$C1D8/$C1DC/$00C1.

**INVARIANTS.**
- The patch is done ONCE at install (the comment is explicit: "Instead of checking the ROM version here for
  each call, we patch a JSL at init time"). The per-call path is unconditional.
- The matrix is ROM-version FIRST (0/1 share a value), then slot for ROM03 — the order matters (ROM03 is the
  only multi-slot case).
- The patched operand includes the BANK byte (+2), not just the low word — a cross-bank firmware entry.
- The fall-through is deliberate (ROM2_Port1 just falls through the last check) — new ROM checks insert before
  it.

**EVIDENCE.** RPM `rpmSInstall` ROM-check ladder: `cmp #0002 / bcs ROM2 / cmp #0001 / beq ROM1`; each arm
`sta QsetupPatch+1` / `sta QpascalPatch+1` then `DoneROMCheck: sta QsetupPatch+2`. ATStart `DoneROMCheck`
selects $C7AE/$C2AE/$C1AE by the same matrix.

## PROVENANCE
Greg Seitz (gws, ATPatch/ASP/PAP/RPM/ZIP/PFI/ATStart 1986-87); Tim G.H. (TGH, GS/OS+ROM03 port); Mark S. Day (MSD, 6.0.x maint); par (LAP); JCM (PFI). PFI/FI filing layer = ParaMIS Corp, Thomas Eager 1986-87 (third-party-licensed, credited). (C) Apple/ParaMIS 1986-91. MODE-S owned-redrawn. occ. 1.
