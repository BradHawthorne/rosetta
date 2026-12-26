# prim.hi.control_dirty_flag_probe — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.hi.control_dirty_flag_probe`
**TAGS:** `{level: structural, form: asm}`  **DOMAIN:** `hi/`

> MODE-S owned-redrawn distillation (GS/OS 6.0.1). No Apple code copied.

## ALGORITHM
A document window's 'modified since save' state is the fRecordDirty bit in the embedded TextEdit control's ctlFlag field. The probe: (1) get the control handle by ID from the window (GetCtlHandleFromID(window, MainWindowID=$1000)); (2) double-deref the handle to a control-record pointer; (3) read/clear the FLAG field at the known control-record offset ($10 = ctlFlag); for TEST, mask fRecordDirty($40) and return boolean; for RESET, AND with the complement and store back. The same bit is touched from Pascal as theTERec^^.ctrlFlag with bAND/bOR(fRecordDirty) — e.g. Save toggles it off, a cancelled save restores it, import sets it. It is the canonical 'is this control's content dirty' accessor riding the standard control-record layout.

## DATA MODEL
Control handle (from GetCtlHandleFromID). ctlFlag: the control-record flag field at offset $10 (the prim.hi.control_record model). fRecordDirty = $40 (the TE-control dirty bit). MainWindowID = $1000 (the window's single content control).

## INVARIANTS
- The flag lives at a FIXED control-record offset ($10 = ctlFlag) — this is the frozen control_record layout; a different offset reads an unrelated field.
- fRecordDirty = $40 is a single bit within ctlFlag — masking the whole field instead of the bit mis-tests when other ctlFlag bits (ctlInVis etc.) are set.
- The control is fetched BY ID ($1000) from the window each time (not cached) — the window's content control is the canonical TE record; caching the handle risks staleness across control rebuilds.
- RESET reads-modify-writes (preserve the other ctlFlag bits, clear only $40) — storing a bare 0 or a bare $40 clobbers ctlInVis/other state.
- The dirty bit is set on content change (import/edit) and cleared on successful save; a cancelled save must RESTORE it (the Save flow re-ORs it on cancel) — losing the bit loses the 'unsaved changes' guard at close.

## EVIDENCE
FindNext.asm TestChangeFlag (GetCtlHandleFromID window,$1000; deref; ldy #$10; and #fRecordDirty($40); set Result) and ResetChangeFlag (and #ResetfRecordDirty($FFBF); store). uWindow.inc.p / uMenu.inc.p read/write theTEHandle^^.ctrlFlag via bAND/bOR(fRecordDirty) on save/cancel/import. Recognized as a UNIQUE structural accessor riding the control_record model (occ-bump control_record).

## PROVENANCE
GS/OS 6.0.1 Teach FindNext.asm (TestChangeFlag/ResetChangeFlag) + uWindow/uMenu ctrlFlag toggles — Apple. occ. 1 (relates to prim.hi.control_record).

## SIGNATURE
TestChangeFlag(window)->bool: GetCtlHandleFromID(window,$1000) -> deref to control ptr -> read ctlFlag at offset $10 -> and #fRecordDirty($40) -> bool. ResetChangeFlag(window): same path -> and #~fRecordDirty -> store back. Mirrored in Pascal as bAND/bOR(theTERec^^.ctrlFlag, fRecordDirty).
