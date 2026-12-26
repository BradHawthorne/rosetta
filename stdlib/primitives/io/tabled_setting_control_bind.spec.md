# prim.io.tabled_setting_control_bind — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.io.tabled_setting_control_bind`
**TAGS:** `{level: structural, form: spec-only}`  **DOMAIN:** `io/`

> MODE-S owned-redrawn distillation (GS/OS 6.0.1 A.U.G Control Panel). No Apple code copied.
> ROLE: Bind a MIXED set of popup + checkbox CDEV controls to non-contiguous battery-RAM cells via an explicit control-id->cell TABLE (not an affine base), with the popup +1/-1 convention, checkbox 0/1 normalize, and an uninitialized-$FF read-time default -- one init loop loads all, each hit persists exactly one.

## ALGORITHM
A `params` byte table maps 1-based control id -> a BRAM parameter number (arbitrary, non-contiguous). INIT (icc): down-counter over the controls; `lda params-1,x` (the cell), ReadBParam; CLASSIFY by id: a popup (id < 4) gives control value = stored+1 (`ina`); a checkbox (id >= 4) gives 0 if stored==0 else 1 (`tay / beq 0 / lda #1`); SetCtlValue by id (GetCtlHandleFromID + SetCtlValue). The Mouse-Keys controls (ids 10/11/12) are a SEPARATE block: read the named cell; if it reads $FF substitute a per-control default (2/2/6); value = cell+1. HIT (hhm): GetCtlValue; CLASSIFY the hit id -- id>=10 routes to the named mouse-keys cell (value-1); id>=4 checkbox normalizes nonzero->1; id<4 popup subtracts 1; look up the cell (`params-1,x` for ids 1..6) and WriteBParam. The TABLE (vs Monitor's affine id+BASE) lets cells in any order share one loop; the +1/-1 popup convention is identical to indexed_popup_setting_bind.

## DATA MODEL
params dc.b $2c,$2d,$32,$2b,$30,$31 (control-id-1 indexed, controls 1..6); popup/checkbox split threshold = id 4; mouse-keys ids 10/11/12 dispatched to named cells $55/$56/$57; default table {delay 2, accel 2, speed 6}; controls accessed by GetCtlHandleFromID + GetCtlValue/SetCtlValue.

## INVARIANTS
- TABLE, NOT AFFINE: control-id->cell is an explicit byte table so non-adjacent cells ($2C,$2D,$32,$2B,$30,$31) bind in ONE loop -- the distinguishing feature vs the affine indexed_popup_setting_bind. [channel: record-layout (the table)]
- PAIRED +1/-1 FOR POPUPS, 0/1 FOR CHECKBOXES: load adds 1 / store subtracts 1 for popups (must be exact inverses or the setting drifts each round-trip); checkboxes normalize any nonzero to 1. [channel: output (round-trip stability)]
- $FF-DEFAULT ON LOAD ONLY: an uninitialized cell ($FF) loads its default value; the default is NOT written back until the user actually hits the control. [channel: output]
- ONE-HIT-ONE-WRITE: only the hit control is persisted (never a blanket write-back); controls are stateless across opens, always re-derived from BRAM. [channel: side-effect]

## IMPROVEMENT
none

## EVIDENCE
keyboard.aii icc: `ldx #6 / lda params-1,x / tax / jsr rbp / cpx #4 / bcc icc3(popup) ... tay/beq/lda#0(checkbox) / icc3 ina / pha / _GetCtlHandleFromID / _SetCtlValue`; mouse-keys init `jsr rbp / cmp #255 / bne / lda #2(or #6) / ina / _SetCtlValue` for idDelay/idAccel/idSpeed. hhm: `_GetCtlValue / lda data2 / cmp #10 bcs (mouse) / cmp #4 bcs (checkbox normalize) / dea(popup) / ldx data2 / lda params-1,x / tax / jmp wbp`.

## PROVENANCE
Michael V. Stein (keyboard.aii). occ. 1 (NEW; the table-indexed mixed-kind variant -> family-merge with indexed_popup_setting_bind + checkbox_bram_bind).
