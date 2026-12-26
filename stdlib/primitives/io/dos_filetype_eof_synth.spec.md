# prim.io.dos_filetype_eof_synth — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.io.dos_filetype_eof_synth`
**TAGS:** `{level: structural, form: spec-only}`  **DOMAIN:** `io/`

> MODE-S owned-redrawn distillation (GS/OS 6.0.1). No Apple code copied.

## ALGORITHM
DOS 3.3 directory entries store a file's SECTOR COUNT but not a byte EOF, and the load-address/length live IN-BAND in the file's first data sector (DOS's classic per-type prefix). The FST reconstructs GS/OS metadata per DOS filetype: TEXT (dos_type 0): text files may be SPARSE, so walk the T/S list (ts_list_traverse) to the last allocated sector, read it, and scan from byte $FF downward for the last non-zero byte; EOF = (full prior sectors)*256 + that byte index + the ts_sec_offset anchoring; if a sector is all zero the file ends at the previous sector boundary. 'EASY' types: APPLESOFT and INTEGER (dos_type & $0003) carry a 2-byte length as the FIRST word of the first data sector -> EOF = that word; aux_type is SYNTHESIZED ($0801 = Applesoft program load addr, $0C00 = Integer); BINARY and RELOCATABLE (dos_type & $0014) store the load address as the first word (which becomes the GS/OS aux_type) and the length as the second word. blks_used = data_secs_cnt + ts_secs_cnt (data sectors plus the T/S list sectors themselves). Separately, the READ path computes data_offset — the number of in-band header bytes BEFORE the real data (0 for text, 2 for basic, 4 for bin/reloc) — and skips them so the user sees pure file data and post_process subtracts data_offset from the transfer accounting.

## DATA MODEL
dos_type (the DOS 3.3 filetype byte: bit-masks $0003 basic / $0014 bin-reloc / 0 text). outputs: eof (long), aux_type (word, synthesized or in-band), blks_used (data_secs_cnt + ts_secs_cnt), data_offset (0/2/4 header skip). The length/aux source: text = scan; basic = first word @ offset 0; bin/reloc = first word @ offset 0 (aux) + word @ offset 2 (len).

## INVARIANTS
- EOF is DERIVED, never stored — text by physical scan-for-last-nonzero, easy types by the in-band length header (DOS 3.3 has no directory EOF field).
- text files are SPARSE-tolerant: holes in the T/S list count toward the logical offset; the scan finds the true last byte, and an all-zero final sector means the file ends at the previous boundary.
- aux_type is per-type: SYNTHESIZED for basic ($0801/$0C00 = the canonical load addresses) but READ FROM the file's first word for binary/relocatable (the real load address).
- blks_used counts BOTH data sectors AND the T/S list sectors (the index overhead is part of the file's footprint).
- data_offset (the in-band header length: 2 basic / 4 bin / 0 text) is skipped on READ so the user never sees DOS's length/address prefix — and post_process subtracts it from the byte accounting.
- storage_type is fixed $0001 for ALL DOS 3.3 files (no directories/forks) — the metadata model is flat.

## EVIDENCE
find_eof: the text path (@count walk + the @loop2 backward scan for the last non-zero byte + the ts_sec_offset/eof_scratch byte-offset math), the easy path (mask $FF83 basic-len @0 / $FF84 bin-aux, ldy #$0002 bin-len offset, the $0C00/$0801 aux synthesis), eof_exit returning blks_used = data_secs_cnt + ts_secs_cnt. read's find_offset (data_offset := 0/2/4 by dos_type mask) and post_process (sec / subtract data_offset). storage_type equ $0001.

## PROVENANCE
GS/OS 6.0.1 DOS 3.3 FST find_eof + read find_offset — Monte Benaresh (2/20/92 sparse-text + last-sector fixes). (c)Apple 1988-1992. occ.1. MODE-S, owned-redrawn.

## SIGNATURE
DOS 3.3 stores no EOF; derive it per DOS filetype: TEXT (dos_type==0, possibly sparse) -> walk the T/S list to the last non-zero sector, read it, scan backward for the last non-zero byte = EOF; APPLESOFT/INTEGER (mask $0003) -> 2-byte length header in the file's first data sector (+ synthetic aux: $0801 Applesoft / $0C00 Integer load addr); BINARY/RELOCATABLE (mask $0014) -> the first data sector's first word IS the aux_type (load addr) and the next word is the length; blks_used = data sectors + T/S list sectors. data_offset (bytes of header before real data) = 0 text / 2 basic / 4 bin -> the read path skips it.
