# prim.system.context_swap_brackets — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.system.context_swap_brackets`
**TAGS:** `{level: kernel, form: asm}`  **DOMAIN:** `system/`

> MODE-S owned-redrawn distillation (GS/OS 6.0.1 SmartPort firmware). No Apple code copied.

## LAYER-1 CANONICAL SPEC

**ALGORITHM.** Save and restore a borrowed execution context (zero page + slot/ROM configuration) so a
firmware can run with its own DP while leaving the caller's environment intact. The zero-page swap is a
block-move (`MVN`) of ZPSIZE bytes between the live DP (bank $00) and a reserved save area in bank $E1
(`SysSavRam`/`FWSavRam`), in 16-bit m/x with the matching LONGI/LONGA directives. Two paired save areas
exist: one for the SYSTEM's ZP (saved when the firmware enters), one for the FIRMWARE's ZP (saved when the
firmware temporarily restores the system's ZP to open an IRQ window). Around the ZP swap, the slot config
is captured and reset: read/save `SltRomSel`, call the **Slot Arbiter** (`JSL $E10208`) to request the
needed slot (slot 6) and save its returned config word, force the slot internal, then on restore reverse
all three (Slot Arbiter release + SltRomSel restore).

**DATA MODEL.** `MVN Bank00,BankE1` (ZPSIZE-1 count, X/Y = src/dst); save areas SysSavRam/FWSavRam/ENVSAV
at $E114E2; `SltRomSel`($C02D)/`SavRomSel`; the Slot Arbiter vector $E10208 + SavSltArb config word;
`StateReg`($C068) for RAM-config save.

**INVARIANTS.**
- the ZP block-move is 16-bit m/x with LONGI/LONGA ON, and the source/dest banks are explicit in the MVN
  operands (Bank00↔BankE1); the count is ZPSIZE-1 (MVN length is count-1).
- save and restore are SYMMETRIC and NESTED correctly: SysZP saved at entry / restored at exit; FWZp
  saved only inside the IRQ-window excursion / restored after.
- the Slot Arbiter request (acquire) at entry must be paired with a release ($0300 config) at exit, and
  SltRomSel saved/restored around forcing the slot internal — leaking the arbiter or the ROM-select
  corrupts other slots' visibility.

**EVIDENCE.** SavSysZP/ResSysZP/SavFWZP/ResFWZP are the four symmetric MVN brackets; SavSysZP acquires
slot 6 via Slot_Arbiter and ResSysZP releases via $0300; the StateReg is saved around RamDisk calls.
Dated: 09-Nov-88 JOA "Added code to call the new Slot Arbiter to switch slot 6 in/out". Recognized
cross-leg: the DBR/DP save discipline is kin to `prim.system.tool_callframe`, but here the load-bearing
piece is the MVN ZP-swap + Slot-Arbiter pairing (firmware-specific).

**PROVENANCE.** GS/OS 6.0.1 SmartPort `smartdrvr.aii` SavSysZP/ResSysZP/SavFWZP/ResFWZP
(John Arkley 1988, Ray Montagne). occ. 1 (4 symmetric textual instances). MODE-S, owned-redrawn.

## LAYER-2 IMPL — `system/context_swap_brackets.macros.asm` (asm; on demand)
`_SaveZP area`/`_RestoreZP area` (the MVN bracket) + `_AcquireSlot`/`_ReleaseSlot` (the Slot-Arbiter pair).

## PROVENANCE
GS/OS 6.0.1 (owned-redrawn distillation; no Apple code copied). occ. 1.
