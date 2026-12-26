# prim.io.thunderclock_yeartable -- CANONICAL SPEC (year-from-(month,day,weekday) ThunderClock decode)

**CANONICAL PRIMITIVE:** `prim.io.thunderclock_yeartable`
**TAGS:** `{level: kernel, form: asm}`  **DOMAIN:** `io/`

> Owned-redrawn study of GS/OS 6.0.1 ProDOS-8 (P8.Drivers/TClock.n + clock.patch).
> The ThunderClock (slot 1, $C108 read / $C10B write) reports month, day-of-week, day-of-month, hour,
> minute -- but NO year. ProDOS reconstructs the year by a calendar trick: given the day-of-week of a
> known date, the year is determined (within a ~7-year window) by which weekday Jan 1 fell on. A 7-entry
> table (one slot per possible Jan-1 weekday, leap years duplicated) maps the computed offset to the year.

## ALGORITHM (language-neutral, owned-redrawn)

1. Send the numeric-mode byte ($A3) to the clock; read its ASCII digit stream into the input buffer
   ($200); preserve+restore the clock's prior mode register.
2. CONVERT each field from ASCII tens/ones to binary: `tens = digit & 7` (no field exceeds 5x); value =
   tens*10 + (ASCII ones - $B0). Process minute..month (5 values, every 3rd buffer byte).
3. Pack month-high-bit + day into DATE low byte (ProDOS date format: bits for month span the byte).
4. YEAR INFERENCE: take month -> index TDAYS (cumulative days-to-start-of-month, mod 256); add the day;
   if past the 256 wrap (Sept 13+), add 3 to correct the mod-256 day count; reduce mod 7 (the
   `SBC #7 / BCS` loop) to get the day-of-week that THIS year's Jan 1 implied; subtract the actual
   reported weekday -> a 0..6 OFFSET; index YRADJ[offset] for the year value.
5. Combine the year with the month-high bit into DATE+1; move hour/minute into the ProDOS time globals.

## DATA MODEL

- TDAYS[12]: cumulative days at the start of each month, MOD 256 (Jan=0..Sept=242, Oct=20 wrap, ...).
- YRADJ[7]: the year-lookup table, one slot per Jan-1 weekday; leap years are DUPLICATED so the table
  spans 6 distinct years over 7 slots. It must be REFRESHED periodically (every ~6 years) -- clock.patch
  is the utility that re-authors it in a shipped P8 image from the user's current-date input.

## INVARIANTS

- The clock gives no year; the year is INFERRED from (month, day, weekday) via the 7-slot table. The
  table is correct only within its authored window and MUST be refreshed (the 2.0.3d1 update did 93-98).
  (This is a maintenance-burden design.)
- TDAYS is MOD 256 (Oct=20 not 273) -- the mod-256 wrap is corrected by the +3 adjust past Sept.
- The mod-7 reduction is an unrolled subtract loop (`SEC ; SBC #7 ; BCS`).
- The clock mode register is saved and restored around the read (non-destructive probe).
- Hard-coded for SLOT 1 ($C108/$C10B).

## EVIDENCE

- TClock.n READCLK/CONVRT/CNVRT3..5; the TDAYS + YRADJ tables (with the mod-256 + leap-dup comments);
  clock.patch (the Applesoft year-table re-author tool, 1991/2-Nov-92 DAL) confirming the refresh design.

## PROVENANCE

- **Source**: GS/OS 6.0.1 ProDOS-8 ThunderClock driver (`TClock.n` + `clock.patch`)
- **Authors**: James R. Huston (JRH) -- the ThunderClock decode 1980-83; Greg Branche (GAB) -- the year-table refresh + clock.patch utility 1991; David A. Lyons (DAL) -- the 93-98 table update 2.0.3d1
- **Owned-redrawn**: re-authored macro form; no Apple bytes copied.
