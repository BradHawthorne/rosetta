# prim.system.linked_field_layout_patch — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.system.linked_field_layout_patch`
**TAGS:** `{level: structural, form: spec-only}`  **DOMAIN:** `system/`

> MODE-S owned-redrawn distillation (GS/OS 6.0.1 A.U.G Control Panel). No Apple code copied.
> ROLE: A self-describing FIELD-LAYOUT descriptor (parallel position arrays + a bidirectional navigation link list) that is loaded from one of N base tables and RUNTIME-PATCHED to add/remove fields and re-derive geometry -- declarative UI reconfiguration by table surgery, not branchy code.

## ALGORITHM
Each layout is a base table {string_size, part_left[N], part_right[N], part_next[N], part_prev[N], first_field, last_field}: part_left/part_right give each field's character span in the fixed-pitch display string; part_next/part_prev form a doubly-linked list threading the fields in left-to-right visit order (0 = no neighbor). One of three base tables (MM/DD/YY, DD/MM/YY, YYYY/MM/DD) is selected by BRAM $34 and COPIED to direct page (set_up_table/2: word-copy table_length bytes). Then PATCH per the control's runtime config: (1) DATE-ONLY -- shrink string_size by the time-portion width (computed from the right-position deltas), null the right-link of the last date field, set last_field to it. (2) TIME-ONLY -- complement-add the hour char-offset across all time fields to slide them left (re-derive part_left/part_right), null hour's left-link, set first_field=hour, last_field=am_pm. (3) 24-HOUR -- drop the AM/PM field: shrink string_size by 3 (space+2 chars), null the right-link of the field before AM/PM, decrement last_field. The result is a coherent navigable field list with correct positions for the active configuration, derived by relinking + position-arithmetic on a copied base table.

## DATA MODEL
base format table (in code, td.ctl.tables): string_size:word; part_left/part_right/part_next/part_prev: field_count words each (6 or 7 with seconds, assembly-time); first_field/last_field:word. part_next/part_prev hold part-codes (0=none). DP copy = dp.format_table. field_count toggled by the 'seconds' assembly define. Three tables verified equal-length at assembly (aerror on mismatch).

## INVARIANTS
- THE LINK LIST IS THE NAVIGATION TRUTH: L/R arrow + TAB movement and hit-test ordering follow part_next/part_prev; a field is 'removed' by nulling the neighbor link that points at it (not by deleting the entry). [channel: record-layout (link consistency)]
- POSITION ARITHMETIC IS DERIVED, NOT STORED PER-CONFIG: time-only slides positions by the complement of the hour offset; date-only/24hr shrink string_size by computed deltas -- the active geometry is recomputed from the base, so one base table serves all configs. [channel: output (field positions)]
- BASE TABLES ARE EQUAL-LENGTH BY CONSTRUCTION: the three format tables are asserted equal length at assembly so the same copy/patch code is layout-agnostic. [channel: record-layout]
- SECONDS IS A COMPILE-TIME DIMENSION: the field_count (6 vs 7) and the second field's presence are set by the 'seconds' define, so the same patch logic handles both widths. [channel: record-layout]

## IMPROVEMENT
none

## EVIDENCE
td.ctl.tables: format1/2/3 PROCs each emit string_size, part_left/right/next/prev (with the 'if seconds=1' insertions), first_field/last_field; table_length asserted equal across the three. time.date.ctl set_up_table/set_up_table2: word-copy to dp.format_table; @date_only (shrink string_size via part_right deltas, stz part_next of last date field, set last_field); @time_only (eor #$FFFF complement-add of hour offset across part_left/part_right in @time_loop, stz part_prev+hour_index, first_field=part_hour); @24 (string_size-3, stz part_next of minute/second, dec last_field).

## PROVENANCE
Monte Benaresh (ArchiverGS custom control), 26-Aug-89. (C) Apple 1989. occ. 1 (NEW; the runtime-patched self-describing field-layout descriptor).
