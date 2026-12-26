# prim.io.slot_scan_enum — CANONICAL SPEC (ordered slot/drive enumeration with internal/external + firmware-signature probe)

**CANONICAL PRIMITIVE:** `prim.io.slot_scan_enum`
**TAGS:** `{level: structural, form: spec-only}`  **DOMAIN:** `io/`

> MODE-S source-input distillation of the GS/OS 6.0.1 AppleDisk-3.5 driver (Startup's slot/drive scan: NextSlot /
> Is_XSP_slot / the per-unit SmartPort walk). Owned-redrawn. Discovers all attached devices by walking slots in a
> priority order, probing each for the right firmware signature, then walking that controller's unit chain. No
> byte-copy.

## ALGORITHM (language-neutral, owned-redrawn)

A driver supporting up to 8 devices across multiple controller slots discovers them at startup by a two-level
ordered scan, resumable across the multiple startup calls GS/OS makes (one per DIB):

1. **slot order (NextSlot):** a fixed PRIORITY scan order `5int,5ext,7ext,6ext,4ext,2ext,1ext` driven by a
   `scanordermap` table (current slot -> next candidate, -1 = done). Internal slot 5 first; then external slots
   high-to-low. The internal/external distinction is read from the slot-select register (SLTROMSEL bits).
2. **firmware probe (Is_XSP_slot):** for each candidate, check it's set external in the slot register, then read
   the slot's $Cs01/$Cs03/$Cs05/$Cs07 firmware signature bytes ($20/$00/$03/$00 = a SmartPort card) and the
   $CsFB ID byte ($C0 = Extended + Additional SmartPort). Only matching slots proceed. ROM 0 is locked out
   (require Extended SmartPort firmware).
3. **unit walk:** for a matching slot, a unit-0 SmartPort status call returns the device count; then walk units
   1..N issuing a per-unit DIB status, accepting only those whose type/subtype is AppleDisk3.5 or FDHD
   ($C001 / SuperDrive), filling the DIB (slot/unit/id/blockcount/name-suffix) for each.
4. **resumable state:** last_slot / last_drive / slot_count / device_count persist across startup calls so the
   scan resumes where it left off; last_slot negative = exhausted -> drvr_no_dev. Shutdown zeroes them to make
   the driver restartable.

## DATA MODEL

scanordermap (the priority next-slot table), slotreg_bit (per-slot external-bit masks), last_slot/last_drive/
slot_count/device_count/slot_units (the resumable scan cursor), the $Cs01..$CsFB signature bytes, the unit-0 and
per-DIB SmartPort status lists.

## INVARIANTS

- slots are scanned in a fixed PRIORITY order (internal first, then external high-to-low), not numerically.
- each slot is firmware-PROBED by signature bytes before any device call (no blind access to a non-SmartPort
  slot); ROM 0 / non-Extended firmware is locked out.
- the scan is RESUMABLE across GS/OS's multiple per-DIB startup calls via persistent cursor state.
- a slot with SmartPort firmware but no AD3.5/FDHD units is un-counted (dec slot_count) and skipped.
- exhausting the slot order returns drvr_no_dev (or drvr_io_error to force full driver removal on ROM 0).
- shutdown zeroes the cursor so the driver is restartable from memory.

## EVIDENCE

startup / NextSlot / Is_XSP_slot / do_a_slot / do_a_drive in AD3.5.main; scanordermap/slotreg_bit + the cursor
vars in AD3.5.data/AD3.5.main. Dated: 30-Aug-91 JOA (8-DIB external-slot scan), 06-Feb-89 RBM (check $CnFB,
don't install if no Extended SmartPort), 24-Sep-91 JOA (SlotsReg work-var fix).

## PROVENANCE

GS/OS 6.0.1 AppleDisk-3.5 driver startup scan — RBM (class-1 startup), JOA (the multi-slot 8-DIB rework 8/91).
(C) Apple 1988-1991. occ. 1 in this piece; sibling of prim.io.device_probe (the FST-side device walk).
MODE-S; no Apple code copied.

## IMPL (LAYER 2) — ON DEMAND

asm/c: a `_slot_scan order_tbl, probe, unit_walk` enumerator; the priority-order + signature-probe + resumable-
cursor + per-unit-accept shape is the reusable discovery model. Cross-ref prim.io.device_probe (the FST GET_DIB
scan) — same discovery role, hardware-slot variant.


---
