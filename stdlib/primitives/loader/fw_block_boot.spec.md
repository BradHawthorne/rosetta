# prim.loader.fw_block_boot — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.loader.fw_block_boot`
**TAGS:** `{level: manager, form: spec-only}`  **DOMAIN:** `loader/`

> MODE-S owned-redrawn distillation (GS/OS 6.0.1 SmartPort firmware). No Apple code copied.

## LAYER-1 CANONICAL SPEC

**ALGORITHM.** Boot from a block device via the firmware: read block 0 of the boot unit into $800
(a self-referential ReadBlock through the same SmartPort entry), validate the boot block (($800)==1,
($801)≠0), and on success transfer control to $0801 with the slot number in X. On failure: if the boot
was user-requested (PR#n matching MSLOT) emit a pinpoint failure MESSAGE (no-drive/offline/not-bootable,
chosen from the preserved error code) via the $C5 message code, restoring SltRomSel/StateReg around the
text output; otherwise continue the monitor's slot scan (autoscan). A control-panel boot-device check can
force a re-AssignID before the read, and can pre-format a null RAM disk (a COP opcode planted at $BF00).

**DATA MODEL.** BOOTTAB (a canned ReadBlock command: READCMD,$50,0,8,0,0 → blk0→$800); the boot-validate
($800/$801); the message-code ladder (retry-error → message index); BramBuffer+$28 boot device; the
RAMdisk-format COP-at-$BF00 trick (FormSelect/$00BF00).

**INVARIANTS.**
- the boot block is validated (($800)==1 && ($801)≠0) BEFORE jumping to $0801; an invalid block is a
  boot-fail, not a crash.
- the failure path distinguishes user-requested (PR#n == MSLOT) from autoboot: user-requested gets a
  diagnostic message; autoboot silently continues the slot scan.
- the error code preserved in the screenhole (`retry`) selects the failure message (not-bootable / no-drive
  / offline) — the unadulterated device error survives the boot attempt for diagnosis.

**EVIDENCE.** BootCode's self-JSL through bentry + the $800/$801 validate + RTL-with-X=slot; BootErr's
PR#-vs-MSLOT branch + the BEND1/2/3 message-index ladder + SltRomSel/StateReg save around C5Bootm.
Dated: 02-Apr-86 RBM "Fixed PR#5 boot problem when no disk in device"; 18-Dec-86 RBM "save/restore the
STATEREG (CXROM)".

**PROVENANCE.** GS/OS 6.0.1 SmartPort `smartdrvr.aii` BootCode/BootErr/BOOTTAB (Michael Askins,
Ray Montagne, John Arkley). occ. 1. MODE-S, owned-redrawn.

## PROVENANCE
GS/OS 6.0.1 (owned-redrawn distillation; no Apple code copied). occ. 1.
