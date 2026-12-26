# prim.io.dos_shortname_canon — CANONICAL SPEC (the MS-DOS 8.3 short-name canonicalizer + matcher)

**CANONICAL PRIMITIVE:** `prim.io.dos_shortname_canon`
**TAGS:** `{level: structural, form: spec-only}`  **DOMAIN:** `io/`

> MODE-S source-input distillation of the GS/OS 6.0.1 MS-DOS FST name layer (Greg Branche). Owned-redrawn.
> Turns a free-form path component into the fixed 11-byte MS-DOS directory key (8 name + 3 extension,
> space-padded, no dot) and matches it against on-disk entries with the FAT comparison rules. The
> canonicalize+match engine beneath the JUDGE-level `prim.io.filename_judge`. No byte-copy.

## ALGORITHM (language-neutral, owned-redrawn)

**(1) CANONICALIZE (`setup_name`): one path component (`:`-delimited, NUL-terminated) -> the 11-byte key.**
Scan the component up to the next `:` delimiter or NUL. Letters a..z/A..Z pass; a `.` SWITCHES from the
8-char NAME field to the 3-char EXTENSION field, first SPACE-FILLING the name field out to 8 ($20). Any
character in the FAT illegal-set (`. ; , = + / " [ ] | < > space tab`) is a syntax error. Characters beyond
the 8 (name) or 3 (extension) are SILENTLY TRUNCATED. At the delimiter/NUL the remaining field is space-padded
to a full 11 bytes. The result is the fixed-width upper-padded key `search_name[11]` (+ search_length). The
last component flags `path_searched` (so the caller knows it reached the leaf).

**(2) MATCH (`check_name`): the 11-byte key vs an on-disk entry name.** A case-INSENSITIVE compare done by
XOR + `AND $DF` (clearing bit 5 makes 'a'/'A' equal), 11 bytes. The first byte has a SPECIAL CASE: an entry
whose stored first byte is $05 is treated as $E5 for the compare (because $E5 is the on-disk DELETED marker,
so a real leading-$E5 filename is stored as $05 to disambiguate). A clever `dc.b $b0` (BCS opcode) is used to
fall through SEC vs CLC compactly (the match-flag trick).

**(3) ENTRY SCAN (`check_block`): walk a directory block's 16 entries.** Per entry: first word `..` (the
parent dummy) -> skip; first byte $00 -> END OF DIRECTORY (stop); first byte `.` (the self dummy) -> skip;
first byte $E5 -> deleted/inactive -> skip (and, if searching for a FREE slot, remember the first such);
otherwise compare the name AND verify the entry is NOT a volume-label (attribute $08) before declaring a hit.
The scan also tracks the LATEST mod-date across entries (so a directory can report its newest child's date as
its own).

## DATA MODEL

- key: `search_name[11]` (8 name + 3 ext, $20-padded, upper, no embedded dot), `search_length`.
- delimiters: `:` (GS/OS) component separator; NUL end; `.` name/ext switch.
- illegal set: `. ; , = + / " [ ] | < > $20 $09`.
- on-disk markers: $00 = end-of-dir; $E5 = deleted; $05 = a real leading-$E5 (escaped); $2E (`.`/`..`) = self/parent dummies.
- dir entry = 32 bytes; 16 per 512 block.

## INVARIANTS

- the canonical key is FIXED 11 bytes, space-padded, with NO dot — the dot is a field switch, not stored.
- the case-fold is `AND $DF` (XOR then clear bit 5), valid because it equates the ASCII letter case pair.
- the on-disk $E5 deleted-marker is escaped to $05 for a genuine leading-$E5 name; the matcher restores it ONLY
  for the first byte (the disambiguation rule).
- $00 first-byte halts the scan (end of directory); $E5 skips (and may be a reusable free slot); `.`/`..` skip.
- a matching name that is a VOLUME LABEL ($08) is NOT a file hit (the 09/01/92 GAB fix — a label name could
  otherwise shadow a file).
- over-length fields TRUNCATE silently (not an error) — MS-DOS 8.3 hard truncation, distinct from JudgeName's
  head+".."+tail correction.

## EVIDENCE

MSDos.Subs.aii `setup_name`: the `cmp #delimiter`/`#'.'` field switch, the `@space_fill cpx #8` name pad,
`do_extension cpx #11` ext pad, the `illegal_chars` table scan, the `cpx #8/#11 bcs @truncate` silent
truncation. `check_name`: `cmp #$05 ... lda #$E5` first-byte un-escape, `eor search_name,x / and #$DF` case
fold, the `dc.b $b0` SEC/CLC fall-through. `check_block`: `cmp #'..'`/`#'.'` dummy skips, `beq check_done`
($00 end), `cmp #$E5` deleted skip + `chk_need_free`, the post-match `and #vol_label / bne next_entry`
volume-label reject, `save_latest_mod`.

## PROVENANCE

GS/OS 6.0.1 MS-DOS FST MSDos.Subs.aii (`setup_name`/`check_name`/`check_block`) — Greg Branche (GAB,
incl. the 09/01/92 volume-label + multi-block-subdir fixes). (C) Apple 1987-1992. occ. 1. MODE-S; no Apple
code copied.

## IMPL (LAYER 2) — ON DEMAND

spec-only: a canonicalize(field-split,pad,illegal-set,truncate) + a match(case-rule,deleted-escape) engine.
The parameterization (field widths, case rule, deleted marker)
generalizes to LFN/VFAT (a long-name overlay over the same 8.3 key) and to other FSTs.
