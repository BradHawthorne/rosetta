# prim.math.calendar_field_arithmetic — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.math.calendar_field_arithmetic`
**TAGS:** `{level: kernel, form: spec-only}`  **DOMAIN:** `math/`

> MODE-S owned-redrawn distillation (GS/OS 6.0.1 A.U.G Control Panel). No Apple code copied.
> ROLE: Table-walk calendar field arithmetic for editing/validating a broken-down date: days-in-month (leap-aware), day-of-year ordinal + days-remaining, and the cross-field clamps a date editor needs -- the field-level calendar logic the seconds-codec does not expose.

## ALGORITHM
DAYS-IN-MONTH: default 31; if the month is in the short-months list {Sep,Apr,Jun,Nov} (a 4-entry compare loop) -> 30; February is special-cased -> 28, or 29 iff (year mod 4 == 0) [as-coded: year 2000 (=100 since 1900) is treated as NOT leap via a cmp #100 branch]. DAY-OF-YEAR ORDINAL: walk a cumulative days-per-month table (31,28,31,30,...) summing full months before the current one, adding the leap-day once past February, plus the day-of-month -> ordinal 1..366; DAYS-REMAINING = (365 + leap) - ordinal, with a 'days til Christmas' variant (subtract to Dec 25). CROSS-FIELD EDIT CLAMPS (used after a spin/roll edit): after a MONTH change, recompute days-in-month and clamp the day to it; after a YEAR change, if the new year is non-leap and the date is Feb-29, fix to Feb-28; after an HOUR change, recompute the AM/PM indicator; per-field wrap on inc/dec uses a field_max table (month=12, hour=24, minute/second=60, year clamped to 1940..2039, day=days-in-month). Field storage quirks are honored: month/day are stored 0-based (-1), so a $80 'stored-minus-one' field-type flag gates the +1/-1 adjust.

## DATA MODEL
cumulative month table cdymonth {31,28,31,30,31,30,31,31,30,31,30,31}; short_months {8,3,5,10} (Sep,Apr,Jun,Nov minus 1); field_max {12,day*,100/-,24,60,(60)}; field_type bytes {$80 month,$80 day,$00 year,$00 hour,$00 min,($00 sec)} ($80=stored-1); year range 40..139 (1940..2039); leap test = year & 3 (year-2000 special branch). 8-byte GS/OS date record {sec,min,hour,year,day,month,null,wday}.

## INVARIANTS
- FEBRUARY IS THE ONLY VARIABLE-LENGTH MONTH AND IS LEAP-GATED: days-in-Feb = 28 + (year&3==0 ? 1 : 0), with the year-2000 branch as-coded; all edit clamps consult days-in-month so an out-of-range day is impossible after an edit. [channel: output (days-in-month)]
- EDITS ARE CROSS-VALIDATED: month/year changes re-clamp day (and fix Feb-29->28), hour changes re-derive AM/PM -- no edit can leave the record internally inconsistent. [channel: output (clamped record)]
- STORED-MINUS-ONE FIELDS: month and day are 0-based in the record; the field_type $80 flag drives the +1 on display / -1 on store so the arithmetic is in natural units. [channel: record-layout]
- YEAR IS RANGE-CLAMPED 1940..2039 WITH WRAP: inc past 2039 wraps to 1940 and vice-versa (the control's supported window). [channel: output]
- ORDINAL ACCOUNTS FOR LEAP ONCE: the day-of-year adds the leap day only when the current month is past February. [channel: output]

## IMPROVEMENT
none

## EVIDENCE
time.aii cdy (cumulative cdymonth walk + leap add past Feb + day, with the cmp #100/year-2000 + and #3 leap test) and cds (days-remaining = leapF+365-cday, 'til Christmas' variant). time.date.ctl get_month_max (short_months loop + Feb year&3 leap), bump_field (field_max wrap, month->clamp day, year->fix Feb29, am_pm toggle), field_type {$80,$80,$00...} + part_to_offset; year range 40..139 in @year/yr_up/yr_dn. div_ten/hex_to_ascii (0-99 -> two ASCII digits by repeated -10) are the small bin->2-decimal helper used by both build_string and roll_field.

## PROVENANCE
Michael V. Stein (time.aii cdy/cds) + Monte Benaresh (time.date.ctl get_month_max/bump_field). (C) Apple 1989-1990. occ. 1 (NEW; table-walk calendar field arithmetic; sibling cross-ref to epoch_calendar_codec's seconds<->components codec).
