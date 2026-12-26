# prim.io.format_offset_dispatch_table -- CANONICAL SPEC (runtime field-offset retargeting for a multi-format reader)

**CANONICAL PRIMITIVE:** `prim.io.format_offset_dispatch_table`
**TAGS:** `{level: structural, form: spec-only}`  **DOMAIN:** `io/`

> MODE-S source-input distillation of the GS/OS 6.0.1 High Sierra FST (`set_file_system`, Bryan Atsatt).
> Owned-redrawn. ONE codebase reads TWO on-disk layouts (High Sierra '86 and ISO-9660) that differ ONLY by
> the byte-offsets of their fields. Instead of branching at every access (`if iso then ldy #x else ldy #y`),
> the FST copies the right offset table into a single mutable **offset record** at mount, and every field
> access reads `ldy field_offset_var` -- the format choice is made ONCE and amortized across all later reads.

---

## ALGORITHM (language-neutral, owned-redrawn)

Two on-disk formats share a structure (volume descriptor, directory record, path-table entry) but place each
field at different offsets. The reader keeps a single **active offset table** (`file_sys_table`): a flat
record of N words, one per field-of-interest (volume-name start/len, blocks-used, block-size, path-table
size/location, root-dir, create/mod dates+lengths, dir flags, path-table extent-location / len-di / di-offset
/ xar-len). Two **constant** offset tables exist -- one per format (`hs_offsets`, `iso_offsets`) -- laid out in
the SAME field order.

At mount, after the format is identified (see `prim.io.volume_descriptor_scan`), a one-shot copier
(`set_file_system`) tests the format flag and block-copies the matching constant table into the active table
(a backward word-loop). Thereafter EVERY field access in the whole FST is `ldy <field>` (a variable load of
the active offset) then `lda [base],y` -- never a literal offset, never a per-access format branch. The format
asymmetry is **erased** at the data-access layer: the rest of the code is format-agnostic.

This is the data-access dual of `prim.io.call_dispatch` (a jump-table indexed by call#) -- here a **field
table** indexed by format, resolved once. It generalizes to any N-format reader: add a third constant table
and one more flag arm.

## DATA MODEL

- `file_sys_table` -- the active offset record, N words (here 16), mutated only by the copier.
- `hs_offsets` / `iso_offsets` -- the per-format constant tables, identical field order, selected by a flag.
- The format flag (`state_flag` bit-0: ISO-vs-HS) -- set during volume identification.
- Every consumer reads `ldy <field_name>` (a label resolving to the active table) -- uniform indirection.

## INVARIANTS

- **Resolve once, read many.** The format dispatch happens exactly once per mount (`set_file_system` is
  called only from `build_vcr`, only from `id_disk`); all later accesses are unconditional variable loads.
- **Identical field order.** The two constant tables MUST list fields in the same order -- the copier is a
  blind block move; a mis-ordered table silently corrupts every access. (The field-name labels into the
  active table double as the contract that pins the order.)
- **Active table is per-FST-instance, not per-volume-record.** It is mutable global FST state reflecting the
  *currently-serviced* volume's format; a re-entrant call that switches volumes must re-run the copier (the
  FST is single-threaded per call, so the mount-time copy suffices).
- **Field set is the intersection of what the reader needs**, not the whole on-disk record -- only offsets the
  FST actually reads are tabled (volume/dir/path-table fields), keeping the table small (16 words).

## EVIDENCE

`set_file_system`: `ldy #file_sys_len` then a backward 2-step word-loop copying `hs_offsets,y`/`iso_offsets,y`
into `file_sys_table,y`, arm-selected by `state_flag AND iso_bit`. The active-table field labels
(`vol_id_start`, `dir_file_flags`, `pt_len_di`, ...) are `DS.B 2` slots; the constant tables (`hs_offsets`,
`iso_offsets`) are `DC.W vol_*_0` / `DC.W vol_*_1` in identical order. Every reader (build_vcr, find_directory,
search_path_tbl, get_dir_info, ...) uses `ldy <field>` indirection. Distinct from `prim.io.metadata_xlate`
(value translation) -- this is *structural-offset* retargeting.

## PROVENANCE

GS/OS 6.0.1 High Sierra FST (`set_file_system`/`file_sys_table`/`hs_offsets`/`iso_offsets`) -- Bryan Atsatt.
(C) Apple 1987-1992. occ. 1. MODE-S; no Apple code copied.

## IMPL (LAYER 2) -- ON DEMAND

spec-only: a small struct of N field-offset words + a `select_format(flag)` memcpy from one of K constant
tables. A CD/ISO mount, and any future multi-revision-format reader (e.g. an HFS-vs-HFS+ field map,
or a Joliet third arm), is a direct instance; the parameter is K (number of formats) and N (field set).
