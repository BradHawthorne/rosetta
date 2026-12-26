# prim.io.iso_path_table_search -- CANONICAL SPEC (the ISO-9660 / High-Sierra path-table directory locator)

**CANONICAL PRIMITIVE:** `prim.io.iso_path_table_search`
**TAGS:** `{level: structural, form: spec-only}`  **DOMAIN:** `io/`

> Source-input distillation of the GS/OS 6.0.1 High Sierra FST (`search_path_tbl`, Bryan Atsatt).
> Owned-redrawn. The ISO-9660/High-Sierra **path table** is a flat array of variable-length records, one per
> directory on the volume, each naming a directory's first-extent location + its parent record number. To
> resolve a directory path, the FST walks the path table matching directory-name components and following
> the parent linkage -- a name->extent lookup over a packed, even-aligned, parent-linked record array.

---

## ALGORITHM (language-neutral, owned-redrawn)

The path table is a contiguous run of entries; each entry is `{len_di, xar_len, extent_location,
parent_record_number, directory_identifier[len_di]}` with the field offsets format-dependent (HS vs ISO --
resolved through `prim.io.format_offset_dispatch_table`). Records are **2-byte aligned**: an entry whose
identifier length is odd carries a pad byte, so the stride to the next entry is
`fixed_entry_len + len_di + (len_di & 1)`.

The search walks entries by record number (record 1 = the root, always skipped -- it has no name):
  (1) advance `entry_offset` by the current entry's padded stride; bump the record number,
  (2) stop at end-of-table (`entry_offset >= path_table_size`, carry set = not found),
  (3) compare the target component: first the **length** (`len_di` vs the target name length) as a fast
      reject, then a byte-for-byte identifier compare,
  (4) on a name match, gate on a **start-record** floor (the caller passes the record number it is searching
      *forward from*, so a re-search for the next same-named directory skips records at-or-below the start --
      this disambiguates duplicate directory names by tree position), then
  (5) on success return the entry offset, the matched record number, and the **parent record number** (read
      from the entry) so the caller can verify the directory's lineage.

The parent linkage is what makes a flat table a tree: each entry carries its parent's record number, so a
full path is resolved by matching each component AND checking that the matched entry's parent is the
previously-matched directory's record (the caller's job; this primitive supplies the per-component match +
the parent number).

## DATA MODEL

- path table: a `path_table_size`-byte run of variable-length entries (handle-backed; can exceed 8K).
- entry: `len_di` (id length), `xar_len`, extent location, parent record number, identifier[len_di], pad.
- record numbering: 1-based; record 1 = root (skipped). The caller tracks a `start_record` floor.
- the field offsets are format-dependent (HS suffix-0 / ISO suffix-1) via the active offset table.

## INVARIANTS

- **2-byte alignment.** Entry stride pads odd identifier lengths up to even -- `len + (len&1)`. (Source
  4/8/88: "Fixed bugs in search_path_tbl ... which assumed path table offsets and were wrong for ISO 9660.")
- **Root is record 1 and is always skipped** (it has no directory identifier).
- **Length-first reject.** Compare `len_di` to the target length before the byte loop (cheap reject of the
  common mismatch).
- **start-record floor disambiguates duplicate names** -- a re-search from a higher start record finds the
  *next* directory of that name deeper in the sequence; combined with the parent-record check this resolves
  the actual tree path, not just the first name match.
- **Parent linkage is the tree.** The returned parent record number is how the caller verifies lineage; the
  path table itself is flat.
- **Format-offset indirection.** All field reads go through the active offset table; HS and ISO place
  `len_di`/`di_offset`/`xar_len`/`extent` at different offsets.

## EVIDENCE

`search_path_tbl`: init record 1 / offset 0; `next_entry` adds `pt_entry_len + length + (length&1 ->inc)` to
`entry_offset`; `cpy path_table_size / bcs exit` end check; length compare `cmp string_buffer` then identifier
`check_loop`; `start_record` floor (`cmp record_number / bcs next_entry`); returns entry_offset (A),
record_number (X), parent record (`pt_parent_dir` -> Y). Offsets `pt_len_di`/`pt_di_offset`/`pt_parent_dir`
are the active (format-dependent) table fields. Change-log 4/8/88 + 6/6/89 (boundary-condition fix) are the
load-bearing dated fixes. Distinct from `prim.io.pathname_parse` (splits a path STRING into components) and
`prim.system.sorted_index_bsearch` (the path table is NOT sorted -> linear walk).

## PROVENANCE

GS/OS 6.0.1 High Sierra FST (`search_path_tbl`/`pt_*` equates) -- Bryan Atsatt; the ISO-offset fix + boundary
fix by Bryan Atsatt (BPA). (C) Apple 1987-1992. No Apple code copied.

## IMPL (LAYER 2) -- ON DEMAND

spec-only: a path-table walker parameterized by the (format) field-offset table; returns (offset, record#,
parent#). An ISO directory resolution uses it; a Joliet/UCS-2 path table is the same walk with a
wide-character identifier compare (a new compare arm).
