# prim.system.machine_capability_gate - CANONICAL SPEC (GS/OS-leg)

TAGS: {level: structural, form: spec-only}  DOMAIN: system/
OWNED - NO APPLE CODE COPIED.

## ALGORITHM (language-neutral)
Decide whether a candidate (a plug-in, feature, driver) may run on THIS machine, in two stages:
  1. STATIC THRESHOLD: read the machine's hardware/ROM identity (firmware ID entry -> a ROM version in a register) and compare it against the candidate's declared minimum-machine field. If ROM < required -> REJECT (this hardware is too old).
  2. DYNAMIC SELF-VETO (optional): if the candidate opted in (a wantMachine capability bit), CALL the candidate's own admission entry (MachineCDEV) passing zero data; a ZERO return means 'I have decided I should not run here' -> REJECT. A non-zero return -> ADMIT. The candidate can probe anything it likes (specific firmware, installed hardware, other software) that the host cannot enumerate generically.
A rejection at either stage is CLEAN and SILENT: close any resource the probe opened, conditionally shut the shared service, and DO NOT raise a user-visible error (a machine that simply doesn't apply is not an error).

## DATA MODEL
- the HW identity: a ROM/firmware version word read via the firmware ID entry (here FWEntry($FE1F) returns it in Y).
- the candidate's static field: a minimum-machine byte in its flags record.
- the dynamic veto: a callback (message MachineCDEV) returning a boolean-ish long (0 = veto).

## INVARIANTS
1. STATIC BEFORE DYNAMIC: the ROM threshold is checked first (cheap, no load); the self-veto runs only if the static gate passed AND the candidate opted in - so a too-old machine never even loads/calls the candidate's code.
2. SELF-VETO IS OPT-IN: only candidates with the wantMachine bit are asked; others are admitted on the static gate alone (the bit must be read LIVE for the active candidate - the 20-Aug-91 'always use the CORRECT flags word' bug).
3. REJECT IS SILENT + CLEAN: a veto closes the candidate's fork and conditionally stops the shared service, and surfaces NO error (the 3-Sep-91 'does not display an error after MachineCDEV returns 0' fix).
4. THRESHOLD COMPARISON IS >= (admit on equal): ROM == required is admitted (`bcc ok; beq ok`).

## EVIDENCE
- CtlPanel.aii CheckMachine: FWEntry(IDRoutine $FE1F) -> Y = ROM version; `sep #$20; lda flagMachine; cmp @ROMVersion; bcc ok; beq ok` (static); then `lda theFlags; and #wantMachine; beq didMachine; ... jsl CallTheCDev (MachineCDEV); pla/ply; bne didMachine; ... sec (don't display)` (dynamic veto).
- CDEVMgr.pii: `FWEntry(...,$FE1F)` -> YTemp = ROM#; `if YTemp < FlagH^^.machine then ... dec count`; `if wantmachine: Disp(machineCDEV); if scr=0 dec count`.
- the 3-Sep-91 + 20-Aug-91 dated fixes -> invariants 2,3.

## PROVENANCE
- Source: GS/OS 6.0.1 - A.U.G/CtlPanel/CtlPanelNDA/CtlPanel.aii (CheckMachine), CtlPanelIntfs/CDEVMgr.pii.
- Authors: David A. Lyons, Michael V. Stein. (c) Apple 1990-1993.
- Leg / piece: GS/OS leg . aug.ctlpanel.core . occ.2
- Owned-redrawn: re-authored; no Apple code copied.
