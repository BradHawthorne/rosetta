# prim.io.deleted_entry_sentinel — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.io.deleted_entry_sentinel`
**TAGS:** `{level: structural, form: spec-only}`  **DOMAIN:** `io/`

> MODE-S owned-redrawn distillation (GS/OS 6.0.1). No Apple code copied.

## ALGORITHM
DOS 3.3's catalog is fixed 35-byte file-descriptive entries (FDEs), 7 per sector at offset base_fde ($0B). Liveness: the FDE's first byte (fde_ts_link low / the track of the first T/S list sector) is $00 when the slot is past the end of the in-use catalog, and $FF when the file was DELETED (DOS overwrites the track byte with $FF on delete, preserving the name for undelete). load_fde_flag normalizes this: it returns the first byte, but ALSO returns $FF (simulating a deleted entry) when all 30 filename characters are blank ($A0A0 word-compared 15 times) — because a zero-length / all-blank name is effectively an empty slot (the DAL 6-May-93 addition). So a directory scan does one `jsr load_fde_flag; cmp #$FF; beq skip` to pass over BOTH real deletions and blank pseudo-slots, and `beq done` on $00 to stop at end-of-catalog. find_fde computes the address of FDE #n in catalog-sector #k inside the contiguous catalog buffer: offset = cat_strt_off + k*256 + base_fde + n*fde_len, range-checked against max_cat_sec and max_fde.

## DATA MODEL
FDE (dsect): fde_ts_link:word (first byte = liveness sentinel), fde_type:byte (DOS filetype + lock bit), fde_name:30 bytes (high-bit-set ASCII, $A0-padded), fde_sec_used:word. Catalog layout: base_fde=$0B offset to first FDE, max_fde=7 per sector, fde_len = 35, max_cat_sec=15. Sentinels: $00 = end-of-catalog, $FF = deleted, all-$A0 name = empty (-> $FF).

## INVARIANTS
- $FF in the first byte = DELETED (name preserved for undelete), NOT a valid entry — must be skipped, not read.
- $00 in the first byte = past the end of the live catalog — STOP the scan (it is the terminator, distinct from a deletion).
- an all-blank ($A0-padded) 30-char name = a zero-length-name pseudo-deletion -> treated as $FF (DAL 6-May-93) so it is skipped uniformly.
- filename chars are high-bit-set ASCII padded with $A0 (blank) — the comparator masks the high bit (cmp #$A0A0 for blanks; cmp_mask for name match).
- find_fde is bounds-checked (cat sector < max_cat_sec, fde < max_fde) before computing the contiguous-buffer address — an out-of-range index returns an error, never a wild pointer.

## EVIDENCE
load_fde_flag PROC (lda [fde_ptr] / and #$00ff / beq done / cmp #$00ff / beq done / the 15x cmp #$A0A0 blank-name loop returning $FF); find_fde PROC (the cmp #max_cat_sec+1 / cpx #max_fde+1 range checks + the adc #fde_len index walk into vol_buf_ptr); the FDE dsect + base_fde/max_fde/fde_len equates in DOS.FST.Identifiers. DAL 6-May-93 comment block on the blank-name simulation.

## PROVENANCE
GS/OS 6.0.1 DOS 3.3 FST load_fde_flag (Dave Lyons 6-May-93) + find_fde (Monte Benaresh). (c)Apple 1988-1993. occ.1. MODE-S, owned-redrawn.

## SIGNATURE
an FDE (file descriptive entry) is LIVE iff its first byte != $00 (beyond end of catalog) and != $FF (a deleted entry) AND its 30-char filename is not all blanks ($A0 spaces); load_fde_flag returns $FF for any of {first byte $FF, all-blank name} so a caller's single `cmp #$FF` skips both real deletions and the zero-length-name pseudo-deletion; find_fde addresses the n-th FDE in catalog sector k by base_fde + n*fde_len within the contiguous catalog buffer.
