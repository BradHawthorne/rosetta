# prim.system.derived_global_resync — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.system.derived_global_resync`
**TAGS:** `{level: kernel, form: asm}`  **DOMAIN:** `system/`

> MODE-S owned-redrawn distillation (GS/OS 6.0.1). No Apple code copied.

## LAYER-1 CANONICAL SPEC

**ALGORITHM (language-neutral).** A periodic-IRQ service derives a global from a hardware clock (here:
`startcount` = the low byte of the real-time-clock seconds, used by a 1/4-second IRQ to know when a real
second has elapsed). If the clock is written out-of-band (ToWriteTime), the derived global goes stale and the
timer service mis-fires. The fix is a TAIL-PATCH on the clock-write entry that, inside a full
interrupts-disabled window (php/sei...plp), calls the original write, then re-reads the new clock value and
updates the derived global — so the global and the clock are atomically consistent. The whole window must be
SEI: an interrupt landing after the clock changes but before the global updates would mis-measure elapsed time.

**DATA MODEL.** `startcount`=$E1DE6A (derived 1/4-sec global), `CLKWDATA`=$E103E5 (clock seconds during
WriteTime), `ToWriteTime`=$E10088 (the patched vector). The patch: save orig vector, install
`jml MyWriteTime`; MyWriteTime = php/sei/jsl orig/bcc/lda CLKWDATA/sta startcount/plp/clc/rtl.

**INVARIANTS.**
- The interrupts-off window spans the ENTIRE patch (call-orig + re-read + update) — not just the update
  (22-Oct-90 MSD fix: an IRQ between clock-change and global-update mis-fires timers).
- The derived global is updated only on a SUCCESSFUL clock write (bcc); a failed write leaves it (carry
  preserved on the error path).
- The patch is a TAIL-patch (call original FIRST, then adjust) — additive, original behavior preserved.

**EVIDENCE.** ATPatch `MyWriteTime` (`php/sei/jsl jToWriteTime/bcs WriteTimeErr/lda CLKWDATA/sta startcount/
plp/clc/rtl`); the 1-Mar-90 + 22-Oct-90 MSD comments (the whole-window-sei invariant). The companion
PatchInit moves init parms ROM→RAM and clears the $E1 timer-globals.

## PROVENANCE
Greg Seitz (gws, ATPatch/ASP/PAP/RPM/ZIP/PFI/ATStart 1986-87); Tim G.H. (TGH, GS/OS+ROM03 port); Mark S. Day (MSD, 6.0.x maint); par (LAP); JCM (PFI). PFI/FI filing layer = ParaMIS Corp, Thomas Eager 1986-87 (third-party-licensed, credited). (C) Apple/ParaMIS 1986-91. MODE-S owned-redrawn. occ. 1.
