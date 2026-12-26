# prim.system.fw_zp_screenhole_map — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.system.fw_zp_screenhole_map`
**TAGS:** `{level: structural, form: spec-only}`  **DOMAIN:** `system/`

> MODE-S owned-redrawn distillation (GS/OS 6.0.1 SmartPort firmware). No Apple code copied.

## LAYER-1 CANONICAL SPEC

**ALGORITHM.** Lay out a slot firmware's volatile state as (a) a borrowed direct-page RECORD of temps
that the firmware SAVES on entry and RESTORES on exit (because DP belongs to the caller), plus (b) a set
of PERSISTENT scratch cells in the IIgs "screenholes" — the per-slot reserved bytes ($E10FB0… on the
GS) that survive across calls and across the borrowed-DP swap. The DP record is a contiguous
`RECORD`/`DS` field layout (CHECKSUM, command-passing area, packet pipeline next1..7, buffer ptrs) sized
to a documented extent ($40..$62); the rest of page ($63-up) is RESERVED for RAM/ROM-disk drivers and
MUST be preserved for ABI stability. The screenhole map assigns named persistent cells (ProFlag, Retry,
NumDevices, RamUnit/RomUnit, ReMap, IntEnbl, …) at fixed absolute addresses.

**DATA MODEL.** `SMART_ZPAGE RECORD $40` … `ENDR` (ZPSIZE); the EQU/ORG screenhole block at $E10FB0
(EQUSECT/ENDSECT) with per-cell offsets; the cross-machine screenhole table (//e/$478 vs //c vs //gs/$E10FB0)
documenting where each cell lived; the reserved $63-up DP band.

**INVARIANTS.**
- the DP record is the CALLER's page borrowed; the firmware must SAVE it (to a reserved save area) on
  entry and RESTORE on exit (the context-swap brackets, CANDIDATE 11).
- DP bytes $63..end are reserved for RAM/ROM-disk drivers and MUST remain in the layout for ALL future
  versions (a frozen-ABI constraint, documented in the //gs Firmware Ref).
- the screenhole cells are PERSISTENT across calls (they hold NumDevices/ReMap/Power between invocations);
  they are the firmware's only durable state.

**EVIDENCE.** equates.aii's SMART_ZPAGE RECORD + the explicit "DS.B $63-* ; saved zpg for drivers to use"
+ the screenhole comment table mapping //e/$478 → //gs/$E10FB0. The DP is saved/restored via MVN
(CANDIDATE 11). Dated: 03-Aug-88 JOA "Moved zeropage save and interrupt off code before zero page used".

**PROVENANCE.** GS/OS 6.0.1 SmartPort `equates.aii` SMART_ZPAGE/screenhole map (Michael Askins,
Ray Montagne, John Arkley). occ. 1. MODE-S, owned-redrawn.

## PROVENANCE
GS/OS 6.0.1 (owned-redrawn distillation; no Apple code copied). occ. 1.
