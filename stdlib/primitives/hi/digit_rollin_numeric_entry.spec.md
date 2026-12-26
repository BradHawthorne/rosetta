# prim.hi.digit_rollin_numeric_entry — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.hi.digit_rollin_numeric_entry`
**TAGS:** `{level: manager, form: spec-only}`  **DOMAIN:** `hi/`

> MODE-S owned-redrawn distillation (GS/OS 6.0.1 A.U.G Control Panel). No Apple code copied.
> ROLE: Type-to-edit a fixed-width numeric field by rolling the typed digit into the ones place: the new value = (old ones place * 10 + typed digit), range-clamped/wrapped per field, with the hour 12/24+AM/PM and stored-minus-one quirks honored -- the keystroke path of a numeric spinner field.

## ALGORITHM
On a numeral key ($30..$39) while a numeric field is active (month and AM/PM are excluded): take the field's current value, split it via div_ten into tens(X)/ones(Y). The ROLL: rebuild value as (old-ones * 10) + typed-digit -- i.e. the previously-typed digit shifts left into the tens place and the new digit enters the ones place, so successive keystrokes 'scroll' a 2-digit field (e.g. type 1 then 2 -> 12). Then field-specific RANGE handling: YEAR (<40 -> +100 to reach 19xx/20xx window, then Feb-29 fixup); DAY (clamp to days-in-month, with 0 -> day 1); HOUR (compare against a 12 or 24 limit set from the format flag; in 12-hour mode track an AM/PM adjust of +12; wrap 12->0 within range); MINUTE/SECOND (>=60 -> use the bare typed digit). Apply the stored-minus-one field_type adjust on store. Then rebuild the display string and redraw the field inverted; if the edited field cascades (year -> day), redraw the dependent field too.

## DATA MODEL
number (typed digit), old_field (the non-target byte preserved), field_index (record offset), part_code, hour_adjust (0/12), hour_limit (12+1 or 23+1), hour_flag (24hr in high bit). div_ten (repeated -10 -> X=tens,Y=ones). field_type $80 = stored-1. Excludes part_month (name field) and AM/PM (toggle field).

## INVARIANTS
- DIGITS ROLL IN FROM THE RIGHT: each numeral shifts the prior digit into tens and lands in ones (a 2-digit scrolling entry), not a full re-type; the field is always a valid in-range value after each keystroke. [channel: output (rolled value)]
- PER-FIELD RANGE IS ENFORCED ON ENTRY: each field clamps/wraps to its own domain (day->days-in-month, hour->12/24, min/sec->60, year->1940..2039) so a typed digit can never produce an invalid date. [channel: output]
- NON-TARGET BYTE PRESERVED: the field's sibling byte in the 16-bit access (old_field) is OR'd back so the write touches only the target field. [channel: record-layout]
- MONTH AND AM/PM ARE NOT DIGIT-EDITABLE: the month is a name field and AM/PM is a toggle; numerals are ignored there (handled by arrows instead). [channel: output (no-op on those fields)]
- HOUR HONORS 12/24 + AM/PM: in 12-hour mode the entry maps through hour_adjust(+12 for PM) and wraps 12->0; in 24-hour mode it clamps to 23. [channel: output]

## IMPROVEMENT
none

## EVIDENCE
time.date.ctl roll_field: sbc #$30 -> number; exclude part_month/part_am_pm; div_ten; @recalc (old-ones*10 + number); @check_range per part_year(+100, Feb-29)/part_day(get_month_max clamp, 0->1)/part_hour(hour_limit, hour_adjust, 12->0 wrap)/minutes_seconds(>=60 -> digit); field_type $80 dec adjust; ora old_field; store; build_string; draw_field inverted; year->draw part_day.

## PROVENANCE
Monte Benaresh (ArchiverGS custom control), 1989. (C) Apple 1989. occ. 1 (NEW; the digit-roll-in fixed-field numeric entry; composes with segmented_datetime_control).
