# prim.io.btree_node_offsets — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.io.btree_node_offsets`
**TAGS:** `{level: structural, form: asm}`  **DOMAIN:** `io/`

> MODE-S owned-redrawn distillation (GS/OS 6.0.1). No Apple code copied.

## ALGORITHM
A self-describing variable-length-record packing for a fixed-size block: records are laid down front-to-back starting after the 14-byte node descriptor; a parallel directory of 2-byte record offsets is laid down back-to-front from the LAST two bytes of the node. offset[i] (the start of record i) lives at byte (node_size - 2 - 2*i). Record i's byte span is therefore [offset[i], offset[i+1]) — so record i's SIZE = offset[i+1] - offset[i] needs no length field, and there is always one extra offset (the free-space pointer) past the last record. Insertion at index k: shift records k..end up by the new record's size (bt_mov_rec_rt), shift the offset entries, write the new offset. The free space is the gap between the forward record region and the backward offset region; an insert fits iff (free-space-pointer + new-record-size + 2) <= (offset-region-low). All offset words are stored big-endian on disk (xba after load) — an HFS-on-disk byte-sex artifact the 65816 normalizes on read.

## DATA MODEL
Node (512B): nd descriptor[0..13]; record area [14..]; offset table at the tail. bt_get_offset(idx) -> start offset of record idx. bt_get_rec_addr(idx) -> {A0=ptr to record, D0=record size = next_offset - this_offset}. nd_num_recs counts records; there are nd_num_recs+1 offsets (the +1 is the free-space watermark).

## INVARIANTS
- offset[i] is MONOTONICALLY NON-DECREASING in i (records are stored in key order, front to back); a non-monotone offset table is a corrupt node (bt_bad_node).
- offset[nd_num_recs] is the free-space watermark; record-size of the last record = watermark - offset[last], and an insert's fit test uses the watermark.
- offsets are big-endian on disk; every read does `lda; xba` to native — a missed swap silently mis-addresses every record.
- the offset region and the record region must not overlap (free space >= 0); enforced by the bt_wont_fit check before any insert.

## EVIDENCE
bt_get_offset (hfs.fst.btree ~8691): `asl |d0 (idx*2); sec; lda node_size; sbc idx*2; sbc #2 (node_size-2-2*idx); + node base; lda [ptr]; xba (big-endian)`. bt_get_rec_addr (~8783): gets offset[idx] and offset[idx+1], `record size = next - this`, `ptr = node base + this`. Confirmed by equ nd_* descriptor layout (14B) and the leaf/index record models packed after it. This is the canonical HFS/Mac B-tree node layout.

## PROVENANCE
GS/OS 6.0.1 HFS FST bt_get_offset/bt_get_rec_addr (Cary Farrier, after Bill Bruffey's 68k node format) (occ. 1)

## SIGNATURE
node = [14B descriptor | records packed forward ... free | <- offset table growing backward from node_size-2]; offset[i] at node_size-2-(2*i); record[i] bytes = node[offset[i] .. offset[i+1]); bt_get_offset: asl idx; addr=node_size-2-2*idx; load word, xba (big-endian on-disk)
