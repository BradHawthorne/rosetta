# prim.io.packed_datetime_codec — CANONICAL SPEC (the MS-DOS packed date/time bit-field codec)

**CANONICAL PRIMITIVE:** `prim.io.packed_datetime_codec`
**TAGS:** `{level: kernel, form: spec-only}`  **DOMAIN:** `io/`

> MODE-S source-input distillation of the GS/OS 6.0.1 MS-DOS FST time routines (Greg Branche, MSD).
> Owned-redrawn. A reversible codec between a broken-out calendar time and the MS-DOS on-disk packed form:
> two 16-bit words holding {year:7, month:4, day:5} and {hour:5, minute:6, second/2:5}. The kernel beneath
> the FS-level date-reconcile policy (`prim.io.metadata_xlate`). No byte-copy.

## ALGORITHM (language-neutral, owned-redrawn)

**PACK (`convert_time`, after `get_time` reads the GS clock via MiscTools $0D0003):**
- DATE word = `day | (month<<5) | ((year-80)<<9)`. year is taken relative to 1900 (IIgs clock) and re-based
  to 1980 (MS-DOS epoch) by `-80`; it is shifted to the top 7 bits via `xba` + `asl` (a byte-swap then a
  single shift = <<9). month occupies bits 5..8, day bits 0..4.
- TIME word = `(second>>1) | (minute<<5) | (hour<<11)`. SECONDS ARE HALVED (MS-DOS stores 2-second
  granularity), minute is shifted <<5, hour <<11 (via `xba`+`asl`*3). Returned in X (date) / Y (time) and
  stored at pro_time.

**UNPACK (`unpack_time`):** the exact inverse with VALIDITY CLAMPING — every extracted field is range-checked
and an out-of-range field forces the WHOLE timestamp to `zero_date` (= unknown):
- day = date & $1F, rejected if >= 32 (0 is also unknown); month = (date>>5)&$0F, rejected if >= 13; year =
  ((date>>8)>>... &$7F) + 80 (re-based to the 1900 IIgs epoch).
- second = (time & $0F)<<1 (un-halve), rejected if >= 60; minute = (time>>5)&$3F, rejected if >= 60; hour =
  (time>>11)&$1F, rejected if >= 24. Any rejection -> all fields zeroed (a corrupt/zero on-disk stamp reads
  back as cleanly unknown, never as a wild date).
- the day-of-week is COMPUTED, not stored (see below).

**DAY-OF-WEEK (`dow_convert`, a compact Zeller-style):** dow = (year + leap_years_since_1900 + month_offset[m]
+ day) mod 7, mapped into [1..7]. leap_years = year>>2; a leap year in Jan/Feb subtracts one
(the leap-day-not-yet-elapsed correction). month_offset is an 11-entry table (`wkmon`). The mod-7 is done by
repeated `sbc #7` until < 8 (cheap, no divide).

## DATA MODEL

- packed: DATE word {year-1980:7 @bit9, month:4 @bit5, day:5 @bit0}; TIME word {hour:5 @bit11, minute:6 @bit5,
  second/2:5 @bit0}.
- broken-out: hours/minutes/seconds/year(rel-1900)/month/day/day_of_week (the FST's calendar globals).
- wkmon[1..12] month-offset table; the 4087-style mod-7 by repeated subtract.
- epochs: on-disk = 1980; IIgs clock = 1900 (the -80/+80 re-base is the bridge).

## INVARIANTS

- seconds are stored HALVED (2s granularity); pack must `>>1`, unpack must `<<1` — losing this halves/doubles
  every timestamp.
- the year is double-re-based: on-disk is rel-1980, the IIgs clock/Misc-Tools is rel-1900 (-80 on pack, +80 on
  unpack).
- unpack CLAMPS: any field out of its calendar range forces the entire stamp to unknown(0) — a partial bogus
  field never leaks a wild date (the FS-level `unset != epoch` policy depends on this clean-unknown).
- day-of-week is derived (Zeller), not stored; the leap-year Jan/Feb correction is load-bearing.
- the bit shifts use `xba` (byte-swap) as a free <<8 before the residual `asl`s — the IIgs-idiomatic wide shift.

## EVIDENCE

MSDos.Subs.aii `convert_time`: day->pro_time, month `asl*5`, year `sec sbc #80 / xba / asl` into the top 7
bits; second `lsr a` (halve), minute `asl*5`, hour `xba/asl*3`. `unpack_time`: the `and #$001F`/`cmp #32`
day, `>>5 &$0F`/`cmp #13` month, year `xba lsr &$7F adc #80`; second `<<1 cmp #60`, minute `>>5 &$3F cmp
#60`, hour `>>11 &$1F cmp #24`, every `bcs zero_date`. `dow_convert`: `lsr*2` (year>>2 leap count), the
Jan/Feb leap correction `cpx #03 / bcs`, `adc wkmon-1,x`, the `@stim016 sbc #7 / cmp #8 / bcs` mod-7.

## PROVENANCE

GS/OS 6.0.1 MS-DOS FST MSDos.Subs.aii (`pack_time`/`convert_time`/`unpack_time`/`dow_convert`) — Greg Branche
(GAB); Mark Day (MSD, 27-Jan-92 valid-date clc). (C) Apple 1987-1992. occ. 1. MODE-S; no Apple code copied.

## IMPL (LAYER 2) — ON DEMAND

asm/spec-only: a bit-field pack/unpack pair + a Zeller dow, parameterized by {field widths, epoch offset,
second-granularity}. Directly reusable for any packed-calendar FS (ProDOS dates, FAT, modern exFAT) by
re-parameterizing the field map.

---
