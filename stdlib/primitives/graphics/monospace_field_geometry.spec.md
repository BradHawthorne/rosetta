# prim.graphics.monospace_field_geometry — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.graphics.monospace_field_geometry`
**TAGS:** `{level: kernel, form: spec-only}`  **DOMAIN:** `graphics/`

> MODE-S owned-redrawn distillation (GS/OS 6.0.1 A.U.G Control Panel). No Apple code copied.
> ROLE: Character-cell <-> pixel geometry for a fixed-pitch display string broken into fields: map a char index to a pixel x, derive a field's enclosing rect (for hit-test / hilite), invert a field's rect, and place mode-aware (320/640) icons -- the geometric backbone of a segmented fixed-pitch control.

## ALGORITHM
CHAR-TO-PIXEL (calc_c_coord): x = ctlRect.left + string_h_pos + (charIndex * cwidth), computed by repeated-add of cwidth (a multiply-by-char-width without a MUL opcode), cwidth being CharWidth('0') under numeric-spacing FontFlags (so all digits are equal width). FIELD RECT (set_field_rect): left = calc(part_left[field]); right = calc(part_right[field]) OR, when a 'include whitespace' flag is set, calc(part_left[next field]) so the rect spans the trailing space up to the next field (used for hit-testing so clicks in the gap still land); top/bottom = the control rect's top/bottom. FIELD INVERT (invert_part): build the field rect inset 1-2px from the control edges, push the AM/PM field's right edge out 1px (a special-case), InvertRect it to hilite/un-hilite. ARROW RECT (set_arrow_rect) + ICON DRAW: arrows sit at arrowPos rel to ctlRect.left; their width (arrow_width) and the icon rowBytes are HALVED in 320 mode vs 640, read from GetMasterSCB's mode bit, and the PixelMap is drawn via PPToPort. All geometry is relative to the control rect so the control is position-independent.

## DATA MODEL
cwidth (CharWidth '0' under numeric FontFlags #2); string_h_pos=3, string_v_pos=2 (frame insets); arrow_width=20, icon_width=5 bytes; temp_rect (scratch). GetMasterSCB $1704 bit7=640; CharWidth $A804; InvertRect $5604; PtInRect $4F04; PPToPort $D604. part_left/part_right from the (patched) layout table.

## INVARIANTS
- FIXED PITCH IS THE WHOLE TRICK: every glyph is cwidth wide (numeric-spacing FontFlags forces equal digit width), so char-index*cwidth is an exact pixel position and fields map to contiguous cell ranges. [channel: output (pixel x)]
- HIT RECT MAY INCLUDE TRAILING WHITESPACE: the long_field_flag widens a field's hit rect to the next field's left so gap-clicks still select the field; it auto-resets after use. [channel: output (hit area)]
- GEOMETRY IS CONTROL-RELATIVE: all x/y are computed from ctlRect so the control draws/hit-tests correctly at any position. [channel: record-layout]
- MODE-AWARE WIDTHS: arrow width + icon rowBytes are halved in 320 vs 640 (GetMasterSCB), so the same icon data serves both resolutions. [channel: output (geometry per mode)]
- AM/PM RIGHT EDGE +1: the am/pm field's invert rect is pushed 1px right (a deliberate visual fix). [channel: output]

## IMPROVEMENT
none

## EVIDENCE
time.date.ctl calc_c_coord (repeated-add cwidth + ctlRect.left + string_h_pos); set_field_rect (calc part_left/part_right or next-field-left under long_field_flag, then ctlRect top/bottom, stz long_field_flag); invert_part (calc left/right, am/pm +1 carry, inset top/bottom, InvertRect); set_arrow_rect + draw_arrow_icon (arrowPos+left, arrow_width halved in 320 via 'bit arrows-1' SCB test, PPToPort); init: CharWidth '0' -> cwidth, GetMasterSCB -> icon rowBytes 320/640.

## PROVENANCE
Monte Benaresh (ArchiverGS custom control), 1989. (C) Apple 1989. occ. 1 (NEW; monospace field cell<->pixel geometry; sibling cross-ref to hilite_invert_hook for the rect-invert).
