# prim.system.epoch_calendar_codec — CANONICAL SPEC (epoch-seconds <-> calendar via leap-cycle integer divide)

**CANONICAL PRIMITIVE:** `prim.system.epoch_calendar_codec`
**TAGS:** `{level: kernel, form: spec-only}`  **DOMAIN:** `system/`

> MODE-S source-input distillation of the GS/OS 6.0.1 Misc Toolset clock<->calendar conversion
> (RdTimeHex/WrTimeHex, Ray Montagne 1986-87). Owned-redrawn. A pure integer (no FP, no per-day
> table walk) bidirectional codec between a 32-bit seconds-since-epoch count and a broken-down
> Y/M/D/H/M/S/weekday calendar, built entirely from 16/32-bit shift-subtract divides + a linear
> month interpolation. No byte-copy.

## ALGORITHM (language-neutral, owned-redrawn)

DECODE (seconds -> calendar): given N = seconds since the epoch (1-Jan-1904 00:00:00),
- DN = N div 86400 (days elapsed); HMS = N mod 86400 (seconds in the current day) — one 32-bit divide.
- YearsGone = (DN*4) div 1461 (1461 = 4*365+1), exploiting that the 4-year leap cycle is exactly 1461
  days and the formula is exact only when the LEAP year is the FIRST of the four; the *4 makes the
  divide land on a year boundary. Year = YearsGone + base.
- DayOfYear = ((DN*4) mod 1461) div 4. Month/Day from DayOfYear is recovered WITHOUT a per-month table
  walk by a LINEAR INTERPOLATOR: restart the day count at March (so the Feb-29 glitch is at the END of
  the cycle, not the middle), then Month = ((DOY*128)+71) div 3919 (+ the Jan/Feb offset), and
  Day = (DOY*128 residue) div 128. Leap is `Year mod 3 == 0` relative to the cycle base (NOT mod 4 —
  the base year makes mod-3 select the leap member of the 4-cycle).
- Hours = HMS div 3600; Minutes = (HMS mod 3600) div 60; Seconds = HMS mod 60 — two more divides.
- Weekday = ((DN + 5) mod 7) + 1 (the +5 because 1-Jan-1904 was a Friday).

ENCODE (calendar -> seconds): the inverse, validated first (Day vs MonthLen[Month], leap-aware, with
the Feb=29 special row). DaysGone = ((YearsGone*1461)+3) div 4 (the +3/div4 rounds the leap fraction);
plus the elapsed-month days via the inverse interpolation ((Month*3917)+52) div 128 (again March-based
with the +59/+60 Jan+Feb constant), plus Day. Seconds = DaysGone*86400 + Hours*3600 + Minutes*60 +
Seconds, accumulated as 32-bit (86400 = 43200*2; the *43200 then *2 keeps the multiply in 16x16).

The magic constants (128/71/3919 decode, 128/52/3917 encode) are a fixed-point linear fit to the
month step-function — they replace a 12-entry cumulative-days table and a search with two multiplies
and a shift. The whole codec is interrupt-bracketed (php/sei...plp) and run in bank $E1 (the system
clock data area ClkRData/ClkWData).

## DATA MODEL

- input/output epoch count: 32-bit seconds (ClkRData on read, ClkWData on write).
- broken-down record: bytes {Second, Minute, Hour, Year(rel base), Day(0..30), Month(0..11), null, Weekday(0..6)} — note the FIELD ORDER is Sec/Min/Hour then Year/Day/Month, not calendar order.
- MonthLen[0..12]: days-per-month with index 12 = February-leap (29); the validation table.
- constants: 86400 (s/day), 1461 (4*365+1), 3919/71/128 (decode month interp), 3917/52/128 (encode month interp), 5 (1904-Friday weekday offset), base year 1904.

## INVARIANTS

- the 4-year leap cycle is EXACTLY 1461 days and the formula is exact ONLY because the base year (1904) is leap and FIRST of the four — leap is tested `year mod 3` relative to the cycle, never `mod 4` of the absolute year (a subtle but load-bearing detail; using mod 4 of the absolute year would misplace the glitch).
- the month step-function is recovered by a LINEAR fixed-point interpolation (mul + shift), not a cumulative-days table search — restart at March so the variable-length Feb is at the cycle end.
- the divides are unsigned shift-subtract (`prim.math.div_shiftsub` / IntMath LongDiv/UDivide) — no SANE, no FP; the codec is exact integer.
- ENCODE validates Day against MonthLen[Month] (leap-aware via the index-12 row) and returns badInputErr BEFORE writing — a malformed calendar never corrupts the clock.
- weekday = ((days + 5) mod 7) + 1 is 1-based (1=Sunday) with the +5 fixed by the epoch's known weekday.
- the whole conversion runs IRQ-off in bank $E1 (the clock data is shared with the firmware tick path).

## EVIDENCE

misc.tools.asm RdTimeHex: the `ToLDivide` of N by $00015180 (86400) -> DN/HMS; `(DN*4) div $05B5` (1461) -> YearsGone; the `((DOY*128)+71) div $0F4F` (3919) month interpolation with the `cmp D3 / blt JanFeb / inc D4 inc D4` March-restart; the `((DN+5) mod 7)+1` weekday. WrTimeHex: the symmetric `((YearsGone*1461)+3) div 4` (the `lsr/ror` by-4), the `((Month*3917)+52) div 128` (Div128 7x lsr/ror), the `*43200 *2` day-to-seconds; the MonthLen[y] validate with `ldy #12` on Feb-leap. The constants and the `Year mod 3` leap test are explicit file literals. RBM 1986; the 18-Feb-87 wrong-error-code fix attaches to WrTimeHex.

## PROVENANCE

GS/OS 6.0.1 Misc Toolset misc.tools.asm RdTimeHex/WrTimeHex — Ray Montagne (RBM), 1986; error-code fix 18-Feb-87. (C) Apple 1985-1988. occ. 1. MODE-S; no Apple code copied.

## IMPL (LAYER 2) — ON DEMAND

spec-only: a pure-integer bidirectional codec {epoch32 <-> {y,mo,d,h,mi,s,wd}} parameterized by epoch base + leap policy. DIRECTLY reusable as an external-RTC -> GS/OS clock bridge: any hardware RTC's seconds count feeds this codec to satisfy ReadTimeHex/WriteTimeHex byte-identically.
