# prim.hi.indicator_fill_control - CANONICAL SPEC (Mac-leg HI behavior)

TAGS: {level: hi-behavior, form: spec-only}  DOMAIN: hi/
OWNED - NO APPLE CODE COPIED.

## ALGORITHM
A thermometer/progress-bar control renders a fraction value/max as a filled portion of an interior rectangle, oriented vertical or horizontal. The pipeline:
  SETUP: clamp value to max; scale to a 0..100 percent via `(value*100)/max` (integer Multiply then LongDivide); resolve the color table (typed_resource_ref) into outline/interior/indicator-fore/indicator-back colors; build three QD patterns (pen=outline, interior=background, indicator) by smearing colors (color_nibble_smear) into 320- or 640-mode pattern words; compute the interior fill rect (control rect inset by 1, with the long axis chosen by the style bit).
  DRAW: FrameRect the outer rect; FillRect the interior with the background pattern; then DrawIndicator = compute pixels = (scaledValue*length)/100 and FillRect the indicator sub-rect (from one end up to `pixels`) with the indicator pattern.
  INCREMENTAL (DoNewValue): compare new vs previous value; if growing, FillRect the newly-covered slice with the indicator pattern; if shrinking, FillRect the vacated slice with the background pattern - so a value change repaints ONLY the delta strip, not the whole bar (and does nothing if the control is invisible).

## DATA MODEL
- record extends the control record with value + data(=max) + colorTableRef.
- derived: Style (0=vert,1=horiz from flag bit 0), SValue (0..100), Length (long-axis pixel span), Pixels (filled px), FillRect (interior), 3 patterns.
- color table = 4 words {outline, interior, indicator-fore, indicator-back}; high bit of word 4 selects dotted-vs-solid indicator.

## INVARIANTS
1. value is CLAMPED to max before scaling (value>=max uses max) - the bar never overfills.
2. DoNewValue repaints only the DELTA between old and new value (grow=fill indicator, shrink=fill background) - O(delta) not O(length); this is the whole point of a separate newValue message vs a full redraw.
3. DoNewValue is a NO-OP when the control is invisible (ctlFlag bit 7) - the 24-Mar-93 DAL fix (Steve Stephenson bug): drawing an invisible control's delta corrupted the screen.
4. 640 mode draws 2-pixel-wide lines (inset the rect by 1 more, pen width 2, pattern doubled); 320 mode is 1-pixel - chosen by MasterSCB bit 7.
5. Draw saves+restores the full pen state and the port (GetPort/SetPort to the control's owner, GetPenState/SetPenState) - the control must not leak draw state to the caller (state-inert except its own pixels).
6. A solid (non-dotted) indicator uses the indicator-BACK color for both fore and back (collapses the 2-color dotted pattern to 1).

## EVIDENCE
- thermodial.aii SetUp: `_Multiply (value*100); _LongDivide (/max) -> SValue`; the 4-word color resolve; the 320 (`IPattern+2 ... sta` 8x8 tiling) vs 640 (`xba` shift) pattern build; the FillRect interior.
- DrawIndicator/EraseIndicator: `CalcPixels` = `(SValue*Length)/100` via Multiply+UDivide; grow vs shrink FillRect with IPattern vs BPattern.
- DoNewValue: `cmp ctrlParam+2 (prev); bcs grow` and the `and #$0080; bne exit` invisible guard (24-Mar-93).
- the 320/640 `inc RectX1; dec RectX2; inc PenWidth` block.

## PROVENANCE
- Source: GS/OS 6.0.1 - `GSToolbox/Sys.Resources/thermodial.aii`.
- Authors: Don Brady (original), Monte Benaresh, Dave Lyons.
- Leg / piece: GS/OS leg . tb.sysresources . occ.1
- Owned-redrawn: re-authored; no Apple code copied.
