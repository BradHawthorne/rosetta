# prim.hi.cdev_dynamic_rect — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.hi.cdev_dynamic_rect`
**TAGS:** `{level: hi-behavior, form: spec-only}`  **DOMAIN:** `hi/`

> MODE-S owned-redrawn distillation (GS/OS 6.0.1). No Apple code copied.

## ALGORITHM
On the host's RectCDEV message (data1 = a Rect ptr the CDEV may modify in place), compute the bottom edge by hardware probes: (a) call doInit (if it failed, fixed minimal height = 32). (b) Probe ROM version via _FWEntry($FE1F) -> if NOT ROM3, full size (both checkboxes, height 47). (c) On ROM3, read the control-panel JUMPER via _ReadKeyMicroMemory($E8) bit6: if the jumper is active, show only the top checkbox (height 34); else full size (47). Write the chosen bottom into the rect via the passed pointer. The CDEV's visible feature set (which checkboxes appear) is thus gated on real hardware (ROM rev + jumper), so the panel layout reflects machine capability.

## DATA MODEL
data1 = Rect ptr; bottom field @ offset 4. _FWEntry $2403 (call $FE1F) returns Y=ROM version; _ReadKeyMicroMemory $0B09 reads key-micro RAM (loc $E8) -> bit6 = control-panel jumper active. heights {32 init-fail, 34 one-box, 47 two-box}.

## INVARIANTS
- RECT IS MODIFIED IN PLACE via the passed pointer (the host owns the rect; the CDEV only writes bottom). [channel: record-layout (rect)]
- FEATURE VISIBILITY FOLLOWS HARDWARE: a checkbox appears only if the ROM/jumper combination supports its feature (programmer-CDA box hidden when the jumper says so). [channel: output (chosen height)]
- INIT-FAILURE => MINIMAL RECT: if doInit failed, the panel collapses to the base height (no controls assumed). [channel: output]

## EVIDENCE
doRect.aii: jsl doInit; bne @initOkay else lda #32; _FWEntry ($FE1F via $2403) -> cpy #3 (ROM3?); bne @FullSize; ReadKeyMicroMemory ($0009 -> loc $E8 IsPanelActive) and #$0040 (bit6 jumper); beq @FullSize; lda #34 (one box) else lda #47 (two boxes); sta [@rect],y (bottom). ReadLocation dc.l $00E8.

## PROVENANCE
Greg Branche / Darryl Lovato (29-Oct-92 checkbox sizing). occ. 1 (NEW; HW-conditional HI layout; HW-bus lens: FWEntry ROM probe + key-micro jumper read).
