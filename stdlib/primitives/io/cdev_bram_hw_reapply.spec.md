# prim.io.cdev_bram_hw_reapply — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.io.cdev_bram_hw_reapply`
**TAGS:** `{level: structural, form: spec-only}`  **DOMAIN:** `io/`

> MODE-S owned-redrawn distillation (GS/OS 6.0.1 A.U.G Control Panel). No Apple code copied.
> ROLE: The DEFERRED hardware re-apply contract: a settings CDEV that changes a persisted HARDWARE setting writes ONLY battery-RAM and raises the updateSSfromBRAM flag; the Control-Panel host re-programs the live hardware from BRAM (firmware ToBRAMSetup) after every hit -- so the CDEV never touches the ADB/$C02x registers itself.

## ALGORITHM
DECLARE: the CDEV ORs updateSSfromBRAM (bit 14 = $4000) into its rCDEVFlags. ACT: each HitCDEV handler persists the chosen value into the relevant BRAM cell (-> kbd_setting_bram_map) and does nothing to the live hardware. RE-APPLY (host): after running the handler the host inspects the CDEV's flags; if updateSSfromBRAM is set it enters the firmware battery-RAM setup routine (ToBRAMSetup at $E10094) with CARRY SET, which re-reads the relevant BRAM cells and reprograms the live hardware. For the keyboard this is where the ADB key-micro auto-repeat speed/delay + the keyboard-translation soft-switches ($C02x KMSTATUS path) are actually programmed -- entirely inside firmware, opaque to the CDEV. The host runs the SAME whole-config re-apply on plug-in-window close (CDevCloseProc), not only after each hit; ToBRAMSetup re-reads ALL of BRAM (a whole-config commit, not a single-cell writethrough), so any changed keyboard/display/sound/port cell takes effect immediately, not at next boot. The contract: {CDEV writes BRAM + sets the flag bit} || {host owns the BRAM->live-hardware reprogram}. This is the OPPOSITE of an immediate self-write-through (where the CDEV would poke the register itself).

## DATA MODEL
updateSSfromBRAM = bit 14 ($4000) of the rCDEVFlags word (cdev.h). Host consumer (CtlPanel.aii SetupFromBRAM): `lda theFlags / and #$4000 / beq skip / sec / jsl ToBRAMSetup`. ToBRAMSetup equ $E10094 = the firmware 'configure hardware from battery RAM' entry; SEC = the 'invoked from the control panel' mode.

## INVARIANTS
- WRITE-BRAM-ONLY, FLAG-THE-REAPPLY: the CDEV mutates only BRAM and the flag bit; it MUST NOT poke the live keyboard register itself -- the host/firmware owns that. [channel: side-effect (no direct HW write)]
- RE-APPLY IS PER-HIT AND FLAG-GATED: the host calls ToBRAMSetup after every HitCDEV ONLY when updateSSfromBRAM is set; flag-clear CDEVs (e.g. SetStart) get no re-apply. [channel: side-effect (conditional firmware call)]
- THE FIRMWARE OWNS THE ADB/$C02x PATH: the actual key-micro / KMSTATUS programming is inside ToBRAMSetup, not the CDEV -- the CDEV stays hardware-agnostic and portable across keyboard hardware. [channel: HW-bus (delegated)]
- SEC-ENTRY CONVENTION: ToBRAMSetup is entered with carry set (the from-control-panel mode); the host clears bank-forcing per the 27-Jan-92 patch. [channel: input convention]

## IMPROVEMENT
none

## EVIDENCE
Keyboard.r: `rCDEVFlags(1){ wantHit+wantInit+wantCreate+wantAbout+updateSSfromBRAM, ... }`. cdev.h: `updateSSfromBRAM equ 16384`. CtlPanelNDA/CtlPanel.aii: `ToBRAMSetup equ $e10094`, comment 'call ToBRAMSetup after every HitCDEV', SetupFromBRAM `lda theFlags / and #updateSSFromBRAM / beq @didBRAM / sec / jsl ToBRAMSetup`. keyboard.aii hhm/wbp do ONLY WriteBparam, never a live-register store.

## PROVENANCE
Michael V. Stein / Darryl Lovato (the keyboard CDEV declaration) + David A. Lyons (CtlPanel.aii host consumer, 27-Jan-92). occ. 2 (the deferred-host-reapply settings contract; complement of live_register_setting_writethrough). FOLDS `bram_commit_to_system` (David A. Lyons) — the system/host-side half of this same bidirectional contract (check the updateSSfromBRAM bit → whole-config ToBRAMSetup commit; the CDevCloseProc close-trigger + the pre-6.0d66 bank-0-force history came from that entry). It was an over-mint of this contract's host side and is retired here (PASS-2 W9 OVER-MINT drain, 2026-07-06).
