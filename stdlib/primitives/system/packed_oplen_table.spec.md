# prim.system.packed_oplen_table — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.system.packed_oplen_table`
**TAGS:** `{level: kernel, form: asm}`  **DOMAIN:** `system/`

> MODE-S owned-redrawn distillation (GS/OS 6.0.1). No Apple code copied.

## ALGORITHM
Compute a 6502/65816 instruction's length WITHOUT decoding its mnemonic/addressing-mode, using a 4:1 packed table. The opcode's low 2 bits select one of four (length-1) values packed into a single byte; the upper 6 bits (opcode>>2) index the byte. GET6502LEN: save opcode; Y=(opcode AND 3) is the shift-count; X=(opcode>>2) indexes LEN6502OP; load the byte; shift right 2 bits Y times to bring the wanted field to bits1-0; AND #3 -> LENGTH (=bytes-1). 64 bytes encode all 256 lengths. (The 65816 full path consults FMT3 in INSDS instead, because 65816 immediate length is m/x-dependent; this packed table is the length-only fast path / 6502-compat path.)

## DATA MODEL
LEN6502OP[64]: each byte = 4 x (2-bit length-1) for opcodes 4k..4k+3. Output: LENGTH (bytes-1).

## INVARIANTS
- the value stored is length-MINUS-ONE (matching TLEN convention), consistent with the disassembler's length semantics
- a 2-bit field caps length-1 at 3 (length 4) — correct, the longest 65816 instruction is 4 bytes (al,X)
- this is a STATIC table — it cannot express the m/x-dependent immediate width; for 65816 immediates the FMT3 + live-flag path (disasm_65816_table) must be used instead
- opcode>>2 and opcode AND 3 partition the 256 opcodes into 64 bytes x 4 fields with no overlap

## EVIDENCE
GET6502LEN + the LEN6502OP DC.B table read in full in MISC.MON.aii; the >>2 index + AND-3 field-select + 2-bit packing are explicit (the table comment shows the 4-opcodes-per-byte layout).

## PROVENANCE
IIgs ROM Monitor 6502-compat length table (Fern Bachman, Joe Bo 1985-1989). (C) Apple 1985-1989. (occ.1)
