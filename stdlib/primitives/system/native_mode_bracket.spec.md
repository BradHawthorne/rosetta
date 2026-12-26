# prim.system.native_mode_bracket — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.system.native_mode_bracket`
**TAGS:** `{level: kernel, form: asm}`  **DOMAIN:** `system/`

> MODE-S owned-redrawn distillation (GS/OS 6.0.1 SmartPort firmware). No Apple code copied.

## LAYER-1 CANONICAL SPEC

**ALGORITHM.** Cross the 65816 emulation↔native boundary while preserving the carry flag (which `XCE`
swaps with the e-bit). The idiom: to ENTER native from an e=1 caller carrying a meaningful C, do
`XCE` (save C into e, set native) … work … set up the result C, `SEC; XCE` (back to emulation) so the
caller's C semantics survive. On entry the firmware also forces `SEP #$30` (8-bit m/x), forces the data
bank to a known value (PHB then push-00-PLB or PHK/PLB), and clears decimal mode (`CLD`). On exit it
reverses: restore DBR, restore P (PLP), and translate the internal error into carry.

**DATA MODEL.** the e-bit / C interplay (XCE swaps them); m/x width via REP/SEP #$30; DBR via PHB/PHK/PLB;
the LONGI/LONGA assembler directives tracking the live width.

**INVARIANTS.**
- C must be deliberately set/cleared BEFORE an `XCE` whenever the post-XCE e-state or the caller's C
  matters — XCE is not state-neutral (it exchanges C and e).
- enter native with a known DBR and 8-bit m/x and decimal CLEARed; restore all three on exit.
- the assembler width-tracking directives (LONGI/LONGA ON/OFF) must mirror every REP/SEP #$30 or the
  assembler mis-sizes immediates.

**EVIDENCE.** BC5 does `XCE / CLC / XCE` to "save carry for mode switch … switch mode & restore carry";
SA2/@99 rebuild carry from the error code on exit; CLD appears at BENTRY ("Don't want decimal mode!!").
Recognized cross-leg: this is the firmware twin of the toolbox `tool_callframe`'s DBR/DP discipline, but
here the load-bearing part is the e/C XCE interplay.

**PROVENANCE.** GS/OS 6.0.1 SmartPort `C5XXcode.aii` BC5 / `smartdrvr.aii` BENTRY/SA2 (Michael Askins,
Ray Montagne, John Arkley). occ. 1 (within-file the XCE-carry bracket recurs at entry, OpenWndw, BootErr).
MODE-S, owned-redrawn.

## PROVENANCE
GS/OS 6.0.1 (owned-redrawn distillation; no Apple code copied). occ. 1.
