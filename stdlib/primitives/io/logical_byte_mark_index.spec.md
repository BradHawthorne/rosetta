# prim.io.logical_byte_mark_index — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.io.logical_byte_mark_index`
**TAGS:** `{level: kernel, form: asm}`  **DOMAIN:** `io/`

> MODE-S owned-redrawn distillation (GS/OS 6.0.1). No Apple code copied.

## ALGORITHM
Because the ASCII text codec (prim.io.pascal_text_dle_codec) expands DLE runs and NULL padding on decode, a file's LOGICAL byte length and any logical position do NOT correspond to a fixed physical byte offset — you cannot seek to logical byte K by computing K/512. dle_setup solves this with a one-time pre-scan that builds a per-block logical-mark index in the FCR's tail region. fcr_examine (the setup_fcr mode) walks every physical block of the file from fcr_start_block; for each block it (a) records the running decoded eof as that block's START mark into the table slot at fcr_end + (logical_block# * 8), where logical_block# = (physical_block - start_block)/2 scaled to 2 longs/block, then (b) scans the block's bytes through the codec accounting — a normal byte adds 1 to the decoded eof, a DLE pair adds (count-32) to the decoded eof, a NULL adds 1 (decodes to a space) — handling the last block by counting only (512 + ending_bytes) or fcr_ending_bytes; (c) records the post-block decoded eof as that block's END mark in the slot+4. After all blocks, the grand total decoded eof is written to fcr_eof. The examine_file mode is the lightweight variant: same codec accounting but ONLY to produce the total decoded eof (g_eof), no per-block table — used when only the eof is needed (e.g. get_file_info on a text file). To later seek/read logical byte K, a consumer binary/linear-searches the {start_mark,end_mark} table for the block whose [start,end) contains K, then reads that physical block and decodes forward to the intra-block offset. The index is the codec's inverse-map enabler.

## DATA MODEL
The index lives at the FCR TAIL (fcr_end onward): an array of {start_mark: long, end_mark: long} per logical block, indexed by logical_block# = (physical_block - f_start_block)/2, addressed as fcr_end + logical_block#*8 (the source uses lsr;asl;asl;asl = /2 then *8 to turn a physical block delta into the 8-byte-stride table offset). g_eof / fcr_eof = the total decoded length. Inputs: f_start_block/f_end_block/f_ending_bytes (the file's physical extent), the codec accounting constants (dle bias 32). The table size is bounded by the file's block count (the FCR was sized fcr_end + 2*longs*blocks at build_fcr for text files).

## INVARIANTS
- The decoded eof accounting MUST mirror the read codec EXACTLY (NULL adds 1, DLE adds count-32, normal adds 1) — if the index and the read codec disagree on a byte's decoded length, a seek lands at the wrong logical position.
- Each block's {start_mark, end_mark} MUST be the decoded positions BEFORE and AFTER that block, so the table is monotonic non-decreasing and contiguous (block[i].end == block[i+1].start) — a gap or overlap breaks the search-for-the-containing-block.
- The last physical block is accounted by fcr_ending_bytes (or 512+ending_bytes for the 1K-record check), not a full 512 — over-counting the tail inflates the eof and lets a seek run past real data.
- fcr_eof MUST equal the last block's end_mark (the grand total) — get_eof and the read eof-bound check both read fcr_eof and would mis-bound otherwise.
- logical_block# = (physical - start)/2 (Pascal text is 2-block records) — the /2 then *8 stride MUST match how the FCR table was sized at open, or the index writes outside the FCR.

## EVIDENCE
dle_setup PROCNAME (~3268): the setup_fcr/examine_file mode select; fcr_examine builds the table — `@ok lda block_num / sec / sbc f_start_block / lsr a / asl a / asl a / asl a / clc / adc #fcr_end / tay` (physical-block-delta -> 8-byte-stride table offset) then `lda g_eof / sta [my_fcr],y` (start mark) ... after the char scan `... adc #fcr_end+4 / tay / lda g_eof / sta [my_fcr],y` (end mark); the char accounting `@char_loop ... beq @increment (NULL+0 path actually adds via @add_it) / cmp #dle_char / bne @add_it / iny / lda [io_buffer],y / sbc #32 / adc g_eof` (DLE run += count-32) `/ @add_it ... adc #1` (normal +=1); the `@finis ldy #fcr_eof / lda g_eof / sta [my_fcr],y` final eof write; the examine variant computes g_eof only. The revision history 01/02/89 'Added eof cache for text files into the vcr' confirms the eof-is-cached-because-it's-expensive-to-recompute motivation. Reasoning: this is the standard solution to seeking in a variable-length-decoded stream (build a block->logical-position map on open) — the same shape as a gzip random-access index, here for the Pascal DLE codec.

## PROVENANCE
GS/OS 6.0.1 Pascal FST dle_setup/fcr_examine (Cary Farrier) (occ. 1)
