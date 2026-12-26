# prim.io.suffix_type_map — CANONICAL SPEC (filename-suffix -> (filetype, auxtype) translation table)

**CANONICAL PRIMITIVE:** `prim.io.suffix_type_map`
**TAGS:** `{level: structural, form: spec-only}`  **DOMAIN:** `io/`

> Owned-redrawn study of the GS/OS 6.0.1 MS-DOS FST `get_file_type` (Bryan Atsatt, 1987; DAL
> auxtype 1992). A foreign FS that stores no native filetype is given GS/OS types by a
> RULE TABLE matched on the filename EXTENSION: each record = a suffix string + a filetype byte + an auxtype
> word, searched first-match-wins. The producer that feeds `prim.io.metadata_xlate`'s reconcile. No byte-copy.

## ALGORITHM (language-neutral, owned-redrawn)

The map is a self-describing variable-length table: a size word, then a sequence of records each
{ascii-suffix, $00, filetype:byte, auxtype:word}, terminated by a single $00. `get_file_type` (when
map_enable_flag is set) walks the records; for each it finds the record string's length, and if that length
fits within the filename it compares the suffix against the TAIL of the filename (`filename.text-1,x`
backward) case-sensitively. FIRST MATCH WINS — so the table is ordered with the most common suffixes first
(an efficiency convention stated in the source). A hit returns filetype in X and auxtype in A; exhausting the
table returns the UNKNOWN type ($00 / aux $0000). map_enable_flag=0 short-circuits to unknown (the user can
disable the whole mechanism). Directories bypass the map entirely (a directory has type $0F).

The default table (`default_map`, built by a `Translate '.EXT',type,aux` macro) maps the common DOS suffixes:
.TXT/.BAT/.ASC/.C/.H/.PAS/.ASM/.LST/.COB/.FOR/.DOC/.SRC -> $04 (text), .BIN -> $06, .GIF -> $C0 aux $8006,
plus .DOX/.ME. It is COPIED into a heap buffer at startup (map_buffer_vp) so it can be REPLACED at runtime by
the FSTSpecific tunable mechanism (`prim.io.fst_specific_tunable`) — the default is a seed, not a fixed law.

## DATA MODEL

- map: { size:word ; record* ; $00 } where record = { suffix:ascii, $00, filetype:byte, auxtype:word }.
- the heap copy: map_buffer_vp (alloc'd + filled from default_map at startup), map_ptr (deref'd per use).
- map_enable_flag (1=on); filename in GSStr255 {length:word, text:bytes}.
- the Translate macro = the authoring form (suffix, filetype, auxtype) -> one record.

## INVARIANTS

- first-match-wins -> the table MUST be ordered most-common-first (the documented performance contract).
- the match is against the filename TAIL (the extension), length-gated (a record longer than the filename is
  skipped before comparing) so a short filename can't false-match a long suffix.
- map_enable_flag=0 yields UNKNOWN for everything (a clean global disable).
- a no-match yields the UNKNOWN type ($00/$0000), never an error.
- directories are excluded (they have a fixed type, never suffix-classified).
- the default map is a heap COPY (replaceable), not the ROM constant directly — the seed/override split.
- 11-Aug-92 DAL widened each record with an auxtype word; readers must step records by suffix+$00+type+aux
  (the additive field — old 2-byte-stride readers would desync, hence the whole-table version is replaced).

## EVIDENCE

MSDos.Subs.aii `get_file_type`: the `map_enable_flag beq exit` disable, `deref_map`, the `record_loop`
length-find + `cpx filename.length / bcs next_record` length gate + `match_loop` backward `cmp
filename.text-1,x`, the `iny` to filetype then `iny` to auxtype (DAL's widened stride), the unknown-$00 fall
through. MSDos.Data.aii `default_map` + the `Translate` macro emitting {suffix,$00,type,aux} records,
$00-terminated; startup copies it into map_buffer_vp.

## PROVENANCE

GS/OS 6.0.1 MS-DOS FST (`get_file_type`/`default_map`) — Bryan Atsatt (1987-89), David A. Lyons (DAL,
11-Aug-92 auxtype + new suffixes; 24-Mar-93 .DOX/.ME). (C) Apple 1987-1992. Owned-redrawn; no Apple code copied.

## IMPL (LAYER 2) — ON DEMAND

spec-only: a first-match suffix->(type,aux) table walker parameterized by {record layout, match direction,
enable flag}. It is reusable for foreign-FS classification; the runtime-replaceable table is the user
customization seam.
