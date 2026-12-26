# prim.hi.alert_stage_ladder - CANONICAL SPEC (Mac-leg HI behavior)

TAGS: {level: hi-behavior, form: spec-only}  DOMAIN: hi/

OWNED - NO APPLE CODE COPIED.

## ALGORITHM (language-neutral)
An ALERT is a stereotyped modal dialog whose RUDENESS ESCALATES with repetition. Each alert template carries a small STAGE TABLE: for stages 1..4 a one-byte behavior vector encoding {sound-number (bits 0-1), draw-the-box? (bit7), which-button-is-default? (bit6)}. A per-tool global remembers the LAST alert ID and its current stage.

Flow (GeneralAlert, shared by Stop/Note/Caution/plain via an icon-id in X):
1. Same-alert detection: if this template's alertID == lastAlertID, advance to the remembered stage; else reset stage to 0 and record this alertID. (Repeating the SAME alert escalates; a different alert starts fresh.)
2. Index the stage table by the current stage -> the stage behavior byte.
3. SOUND: extract the sound number (bits 0-1); call the custom alert sound proc if one is installed, else the standard sound proc (which, in this impl, defers the beep until the next GetNextEvent via SysBeep2 bit14 - so the alert is silent-until-event).
4. DRAW gate: if the box-drawn bit (bit7) is clear, SKIP creating the dialog entirely (early stages may be sound-only) and just bump the stage.
5. Otherwise build the modal dialog from the alert template (DialogFromTemplate), then synthesize and add the ICON item dynamically (see prim.system.fake_handle_struct + the stack-built item template), pick 320- vs 640-mode icon art and an odd-X compensation, set the default button per bit6, run prim.hi.modal_event_pump, close the dialog.
6. Stage bump: increment the remembered stage, saturating at the max (3) - so escalation plateaus, never overflows.

## DATA MODEL
- alert template: boundsRect, alertID (word), stage1..stage4 (4 behavior bytes), itemlist.
- per-tool globals: LastAlertID (word), AlertStage (word, 0..3).
- stage behavior byte: bit7=drawBox, bit6=defaultIsButton2, bits1-0=soundNumber.
- icon id in X selects Stop(1)/Note(2)/Caution(3)/none(0).

## INVARIANTS
- Escalation is keyed on alertID identity: only a REPEAT of the same alert advances the stage; any different alertID resets to stage 0.
- The stage saturates at the top (3) - inc only while < max; never wraps.
- An early stage with drawBox=0 produces sound/feedback WITHOUT a visible dialog (and still advances the stage) - so the box appears only at the configured rudeness.
- The default button is bit6-controlled per stage (stage may move the default from OK(1) to Cancel(2)).
- The same-alert test reads/writes the globals through the WAP-supplied DP - the alert is re-entrant-safe only within the single modal session it owns.

## EVIDENCE
GeneralAlert (Alert.asm) computes the stage-table offset (AlertStage + atstage1), masks sound bits / bit7 (CheckDrawn) / bit6 (SetDef), and saturates the stage at 3 (IncAlertStage cmp #3 bge noerror). Stop/Note/Caution differ ONLY by the icon id loaded into X then 'bra GeneralAlert' - proving one shared ladder. The 24-Sep-90 + 17-Feb-91 DAL sound changes (defer beep to GetNextEvent via SysBeep2 bits) are the source-grounded sound-deferral invariant.

## PROVENANCE
GS/OS 6.0.1 Dialog Manager v3.3 Alert.asm - Jean-Charles Mourey, Steven Glass, David A. Lyons; (c) Apple 1986-1993. occ. 1. Behavior understanding; no Apple code copied.
