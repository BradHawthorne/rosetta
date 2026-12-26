# prim.io.pascal_flat_dir_decode — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.io.pascal_flat_dir_decode`
**TAGS:** `{level: structural, form: spec-only}`  **DOMAIN:** `io/`

> MODE-S owned-redrawn distillation (GS/OS 6.0.1). No Apple code copied.

## ALGORITHM
An Apple II Pascal volume has the simplest possible directory: a fixed-size array of 26-byte entries occupying the 4 blocks immediately after the 2 boot blocks (physical blocks 2,3,4,5 = 2KB), entry 0 describing the VOLUME (name, total blocks, file count, date) and entries 1..numFiles each describing one file. The FST caches the ENTIRE directory into the Volume Control Record at mount (build_vcr reads block 2 and block 4 into vcr_directory[1024] and vcr_directory2[1024]) so every later directory operation is a memory walk with zero disk I/O. get_file(N) decodes the N-th entry: offset = vcr_directory + 26*(N) (computed as a +26 accumulate loop, skipping the volume entry), then reads the fixed fields by stride — start_block(+0,W), end_block+1(+2,W, decremented to the inclusive last block), file_type(+4,W), file name (+6: a length byte then up to 15 chars, widened to a length-word + chars in g_fileName), ending_bytes(+22,W = valid bytes in the last block), mod_date(+24,W). It synthesizes the GS/OS view: storage_type=1 (standard file), access=$C3, EOF via the contiguous-extent formula ((end-start)*512 + ending_bytes), and the text-mode type remap. find_file scans the entries BACKWARD (numFiles down to 1, get_file each + strcmp the name) — backward because the most-recently-created files are typically at the end and (more importantly) it's a simple count-down loop. get_dir_entry walks the same array by an entry ordinal (base/displacement relative). The whole model is FLAT: O(numFiles) linear scan, max 77 files (the id_block <=77 gate), no balancing, no allocation map, no chaining — the antithesis of the HFS B-tree, and exactly what makes a Pascal volume cheap to fully cache.

## DATA MODEL
Directory = blocks 2..5 (4 blocks, 2KB) cached as vcr_directory[1024] (blocks 2-3) + vcr_directory2[1024] (blocks 4-5) in the VCR. Entry stride = 26 bytes (Pascal calls it 26; the file name field is the count-prefixed 1+15). Volume entry (entry 0) fields used: name length+name @+6, total_blocks @+$0E, file_count @+$10, date_stamp @+$14. File entry fields: start_block:W @+0, end_block_plus1:W @+2, file_type:W @+4, name {len:byte, char[15]} @+6, ending_bytes:W @+22 (offset +24 within entry incl. the extra name word), mod_date:W @+24. numFiles <= 77 (the id_block gate). The eof_cache (vcr_eof_cache, 4 bytes * 77) caches each text file's decoded eof in the VCR (the 01/02/89 addition).

## INVARIANTS
- Entry 0 is the VOLUME, not a file — file ordinal N maps to entry N (the get_file +26 loop starts AT the file entries, skipping the volume by the initial offset); treating entry 0 as a file returns the volume metadata as a bogus file.
- end_block is stored as last_block+1 (exclusive) and MUST be decremented to the inclusive last block on decode (get_file `dec a`); off-by-one here over/under-reads the file's final block.
- blocks_used = end_block - start_block + 1 (inclusive); EOF = (blocks_used-1)*512 + ending_bytes — the last block holds ending_bytes valid bytes, all prior blocks are full 512.
- numFiles MUST be <= 77 (the id_block gate + the eof_cache sizing); a directory claiming more files than fit in the 4 directory blocks is not a valid Pascal volume.
- The directory is CACHED WHOLE at mount — any operation reads the VCR copy, never re-reads blocks 2..5 (except build_vcr); a swapped/changed disk MUST invalidate the cache (the vcr_swapped state-machine + the date-stamp/file-count re-check in build_vcr enforce this).
- The file name is a count-prefixed byte string (1 length byte + up to 15 chars) on disk, widened to a GS/OS length-WORD + chars by get_file; the width conversion (byte len -> word len) MUST happen or the name compare reads a garbage high byte.

## EVIDENCE
get_file (~4976): `lda #26 / sta temp / @loop cpx #1 / beq next / adc temp / dex / bra @loop` (offset = 26*N) `/ next adc #vcr_directory / tay`, then the fixed-stride field reads `lda [my_vcr],y` start_block, `iny iny lda [my_vcr],y dec a` end_block-1, `iny iny ... file_type`, the 8x word-copy of the 15-char name into g_fileName, `... ending_bytes`, `... mod_date`, then the EOF `_Multiply` by 512. build_vcr (~1496): reads block 2 -> vcr_directory and block 4 -> vcr_directory2 (the two @loop word-copies into the VCR). id_block (~1364): the <=77-files gate (`cmp #78 / bcc isPascal`). find_file (~4892): `lda numFiles / sta currFile / @loop jsr get_file / jsr strcmp / bcc done / dec currFile / bne @loop` (backward scan). The equates define the 26-byte layout (vcr_directory, the entry field offsets). Reasoning: this is the documented Apple Pascal directory format (UCSD-derived: a flat directory of 26-byte entries, entry 0 = volume) faithfully decoded; the whole-cache-into-VCR is the FST's performance choice (a 2KB directory is cheap to hold resident).

## PROVENANCE
GS/OS 6.0.1 Pascal FST get_file/build_vcr/id_block/find_file (Cary Farrier) (occ. 1)
