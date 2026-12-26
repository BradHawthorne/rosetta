# prim.hi.scrollbar_value_spinner — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.hi.scrollbar_value_spinner`
**TAGS:** `{level: manager, form: spec-only}`  **DOMAIN:** `hi/`

> MODE-S owned-redrawn distillation (GS/OS 6.0.1 A.U.G Control Panel). No Apple code copied.
> ROLE: Bind a bounded numeric setting to a SCROLL-BAR control (the scroll bar as a value spinner), with an INVERTED axis (top = maximum) and a per-part action proc mapping the scroll regions to value deltas.

## ALGORITHM
A scroll-bar control whose displayed value MIRRORS a bound numeric setting via an INVERTED mapping: controlValue = (max - setting), so dragging the thumb up (controlValue -> 0) raises the setting toward max. The data size is set to max + the view size (here SetCtlParams with viewSize 4 => data size = max+4) so the whole range is reachable. A custom action proc, called by the Control Manager with the hit PART CODE on the stack, maps the five scroll regions to the bound setting: up-arrow(5) -> setting+1; down-arrow(6) -> setting-1; page-up(7) -> setting+4; page-down(8) -> setting-4; thumb-drag(else) -> ABSOLUTE (GetCtlValue, setting = max - value). Every branch CLAMPS into [0,max] (a step past an end pins to the end). On change: store the new setting, recompute the control value (SetCtlValue max-setting), and redraw the KB readout; if unchanged, draw nothing. Two independent spinners (RAM disk via hrc, cache via hcc) share the same action-proc body via twin entry points. The control rect width is resolution-adjusted (640 vs 320 via GetMasterSCB, +scroll320Width to x2 in 320 mode).

## DATA MODEL
scroll-bar template {ctlID, rect, scrollBarControl, maxSize, viewSize, initValue}; controlValue = max - setting; part codes {5 up-arrow, 6 down-arrow, 7 page-up, 8 page-down, else thumb-drag}; page step = 4; action proc registered by SetCtlAction with a (bank+addr) proc ptr; GetCtlValue $1A.. / SetCtlValue / SetCtlParams (data size = max+4, view 4) / SetCtlAction; the hit part + control handle arrive on the stack at handleid/part offsets; scroll320Width=18 widens x2 in 320 mode.

## INVARIANTS
- INVERTED AXIS: controlValue = max - setting (scroll-bar top = the maximum setting); both init and every commit recompute it so the thumb always tracks the setting. [channel: output (control value)]
- FIVE-PART MAPPING WITH CLAMP: up/down = +-1, page = +-4, thumb = absolute; every branch clamps into [0,max] (a step past an end pins to the end). [channel: output (clamped setting)]
- DRAW ONLY ON CHANGE: the control/readout is redrawn only when the new setting != the current setting (no redundant repaint). [channel: side-effect (conditional draw)]
- DATA-SIZE = MAX + VIEW: the scroll-bar data size is max + the view size (the 9-Dec-91 +4 fix) so the full range is selectable. [channel: record-layout]
- RESOLUTION-AWARE WIDTH: the control rect's right edge is widened in 320 mode (GetMasterSCB bit7) so the scroll bar fits either screen width. [channel: output (rect)]

## IMPROVEMENT
none

## EVIDENCE
RamDisk.aii hrc(RAM)/hcc(cache) action procs: part 5 'ina', 6 'dea', 7 'adc #4 / cmp max -> max', 8/@thumb 'GetCtlValue / lda max / sec sbc 1,s'; hrc4/hcc4 'cmp setting beq (no change)' then SetCtlValue(max-setting) + drs/dcs redraw; hrcE callee-pops cleanup. icc scv (SetCtlValue max-size init) + scp (SetCtlParams data size max+4/'inc a x3', view 4) + sca (SetCtlAction hrc/hcc). ccc @320/@640 (_GetMasterSCB / bmi 640 / adc #scroll320Width). RamDiskData.aii ram1/ram2 scrollBarControl templates (maxSize 14, viewSize 1; runtime overrides via scp).

## PROVENANCE
Michael V. Stein (orig 04/01/90), Monte Benaresh (10/28-29/91 thumb-drag absolute + 320-mode), Darryl Lovato (9-Dec-91 the +4 data-size fix). (C) Apple 1990-91. occ. 1 (NEW; no scroll-bar-as-numeric-spinner prim exists). SIBLING of indexed_popup_setting_bind/checkbox_bram_bind in the setting_control_bind family but a distinct CONTROL KIND.
