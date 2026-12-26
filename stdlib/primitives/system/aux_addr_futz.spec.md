# prim.system.aux_addr_futz — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.system.aux_addr_futz`
**TAGS:** `{level: structural, form: spec-only}`  **DOMAIN:** `system/`

> MODE-S owned-redrawn distillation (GS/OS 6.0.1 SmartPort firmware). No Apple code copied.

## LAYER-1 CANONICAL SPEC

**ALGORITHM.** Adjust a caller-supplied buffer address + the soft-switch memory state so a block transfer
lands in the intended bank when auxiliary memory (RAMRD/RAMWRT) is switched in. Determine the transfer
direction from the command (a per-command direction bitmap rotated by the command index). If RAMRD/RAMWRT
are active AND the direction implies the futz is needed, "futz": switch to main memory (`TRB` RAMRD/RAMWRT
in StateReg) and, for bank-0/$E0 buffers in the page-0/1 or non-LC range, bump the bank byte to the odd
(aux) alias so the data reaches aux. Restore StateReg after the transfer.

**DATA MODEL.** `StateReg`($C068) RAMRD($20)/RAMWRT($10); the per-command direction word `CmdXfrDir`($1EFC)
rotated by command index; ExtBuff bank/hi/lo bytes; the bank-0/$E0 + page/LC range tests.

**INVARIANTS.**
- the futz only applies when RAMRD/RAMWRT is active AND the direction (host vs device destination)
  requires it — direction is read from the per-command bitmap, not assumed.
- only bank-0 or bank-$E0 buffers outside the language-card range and outside page 0/1 are bank-bumped;
  others are left alone (over-futzing corrupts the address).
- StateReg is saved before and restored after (the switch to main is transient for the transfer only).

**EVIDENCE.** RamDisk's @30 direction rotate + @40/@50 RAMRD/RAMWRT branch + FutzAddr's bank/page tests;
the StateReg PHA/restore bracket around the RamDisk tool call. Distinct from a plain bank-select — it is
the aux-memory destination reconciliation for a DMA-like buffer move.

**PROVENANCE.** GS/OS 6.0.1 SmartPort `smartdrvr.aii` RamDisk/FutzAddr (Ray Montagne, John Arkley).
occ. 1. MODE-S, owned-redrawn.

## PROVENANCE
GS/OS 6.0.1 (owned-redrawn distillation; no Apple code copied). occ. 1.
