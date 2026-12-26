# prim.system.os_switch_chain — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.system.os_switch_chain`
**TAGS:** `{level: structural, form: spec-only}`  **DOMAIN:** `system/`

> MODE-S owned-redrawn distillation (GS/OS 6.0.1). No Apple code copied.

## LAYER-1 CANONICAL SPEC

**ALGORITHM (language-neutral).** A resident extension that must reconfigure itself when the machine changes
operating environment (ProDOS-8 ↔ ProDOS-16 ↔ GS/OS) chains the OS-switch vector ($E100AC). At install it
saves the old switch vector (`ourchain`) and installs `jml switchcode`; on every launch the switch handler
reads the switch-kind ($E100BC), sets naming/device-table flags accordingly (P16: long naming + device-table
disabled; P8: short naming + device-table enabled), notifies the sub-layer (PFI) of the new OS via a
RamDispatch call, then `jmp`s the saved old chain so all chained handlers run.

**DATA MODEL.** `osswitch`=$E100AC (the switch vector), `switchkind`=$E100BC (P8/P16 selector). `pnaming`
parm = {dirFlag, $33, nameFlag} for the PFI naming call; `pvectors` = the SetFIVectors block re-issued on a
P8 switch ($C0 = set-P8-active). `ourchain` = saved predecessor.

**INVARIANTS.**
- Save-old-then-install + tail-`jmp ourchain` = additive chain (every prior switch handler still runs).
- The switch handler is RE-ENTRANT-SAFE (phb/php/phk/plb prologue, plp/plb epilogue) — it runs in arbitrary
  caller context.
- Naming/device-table flags are derived purely from switchkind; the same handler serves all three OSes.
- The PFI notification ($37 SetFIVectors with $C0=P8-active) is re-issued on each switch so the filing layer
  tracks the active OS.

**EVIDENCE.** ATStart `switchcode`: saves `osswitch`→`ourchain`, installs `ourinit`(jml switchcode); reads
`switchkind`, branches `switch_p8`/`switch_p16`, issues `pnaming`/`pvectors` via RamDispatch, `jmp ourchain`.

## PROVENANCE
Greg Seitz (gws, ATPatch/ASP/PAP/RPM/ZIP/PFI/ATStart 1986-87); Tim G.H. (TGH, GS/OS+ROM03 port); Mark S. Day (MSD, 6.0.x maint); par (LAP); JCM (PFI). PFI/FI filing layer = ParaMIS Corp, Thomas Eager 1986-87 (third-party-licensed, credited). (C) Apple/ParaMIS 1986-91. MODE-S owned-redrawn. occ. 1.
