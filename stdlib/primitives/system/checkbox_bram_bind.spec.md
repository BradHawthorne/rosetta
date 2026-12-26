# prim.system.checkbox_bram_bind — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.system.checkbox_bram_bind`
**TAGS:** `{level: kernel, form: spec-only}`  **DOMAIN:** `system/`

> MODE-S owned-redrawn distillation (GS/OS 6.0.1). No Apple code copied.

## ALGORITHM
A parallel table per checkbox: {CheckLocation(BRAM addr), CheckBitMask(the bit), CheckStripMask(~bit for clearing), CheckNegateMask(invert sense)}. INIT (InitCheckBoxes): for each box, ReadBParam(location) & CheckBitMask ^ CheckNegateMask -> 0/1, SetCtlValueByID. HIT (HandleCheckbox): the control already toggled; GetCtlValue -> new state; ReadBParam(location); AND CheckStripMask (clear the bit); if checked OR CheckBitMask; ^ CheckNegateMask; WriteBParam(location). The negateMask lets a checkbox represent the INVERSE of a stored bit (checked == bit clear). Checkbox control IDs are $00C1, $00C2 (ID-indexed via SetCtlValueByID raw tool $3C10).

## DATA MODEL
per-box {location:word, bitMask:word, stripMask:word, negateMask:word}; control IDs $00Cx; SetCtlValueByID = raw tool $3C10; GetCtlValue/$1A10; ReadBParam/WriteBParam. Boxes: $C1 'Show startup icons' (loc $5F bit1), $C2 'Enable programmer CDAs' (loc $59 bit7, INVERTED via negateMask).

## INVARIANTS
- READ-MODIFY-WRITE PRESERVES OTHER BITS: HIT strips only this bit (StripMask) then re-sets it, so other bits in the BRAM byte are untouched. [channel: side-effect (only target bit changes)]
- INVERTED SENSE IS DECLARATIVE: a NonzeroNegateMask flips both the INIT read and the HIT write so 'checked' can mean the bit is CLEAR. [channel: output (control value)]
- INIT AND HIT ARE INVERSES through the same table: init(read)->control, hit(control)->write use the identical {strip,bit,negate} so the round-trip is stable. [channel: record-layout (table symmetry)]

## EVIDENCE
InitCheckBoxes/HandleCheckbox.aii: CheckLocation dc.w $005F,$0059; CheckStripMask $FFFD,$FF7F; CheckBitMask $0002,$0080; CheckNegateMask $0002,$0000; ReadBParam & bit ^ negate -> SetCtlValueByID ($3c10); HIT GetCtlValue, ReadBParam, AND strip, OR bit if set, EOR negate, WriteBParam. rControlList(1){1,$C1,$C2}; rControlTemplate $C1/$C2 checkControl.

## PROVENANCE
Darryl Lovato 29-Oct-92. occ. 1 (NEW; sibling of indexed_popup_setting_bind -> family setting_control_bind).
