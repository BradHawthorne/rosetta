# prim.system.mini_assembler_encode — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.system.mini_assembler_encode`
**TAGS:** `{level: structural, form: spec-only}`  **DOMAIN:** `system/`

> MODE-S owned-redrawn distillation (GS/OS 6.0.1). No Apple code copied.

## ALGORITHM
A mini-assembler is the algebraic INVERSE of the table-driven disassembler, reusing its decode tables. Input: a typed line '$addr: MNE operand'. (1) NAME->packed: NXTCH reads 3 chars, ASL/SBC-validates each into the A2L/A2H packed index by shifting 5 bits at a time (the same '?'-relative $BF packing the disassembler unpacks). (2) ADDRESSING-MODE parse: scan the operand against CHAR1[X]/CHAR3[X] (the '(' '#' '$' '[' bracket sets) to build the format mask in LMNEM, marking long-addr (bit6) when CHAR3 matched; GETNUMFF parses the hex value, DIGITCNT/2 -> byte count, and the # of digits sets the 8/16-bit immediate-display mode (MPVAL/XPVAL). (3) OPCODE SEARCH: GETOP linearly walks all 256 opcodes top-down (DEC A1H), running each through INSDS3 to get its mnemonic index, comparing the packed MNEMR/MNEML against the typed name; on a name match it checks the addressing-mode FORMAT and the operand byte-length agree (TESTLEN), with a special branch-relative path (REL) and an 8/16-bit-immediate fallback. (4) RELATIVE: REL/BRANCHLONG compute the signed displacement = target - (PC+len), 1-byte for Bxx / 2-byte for BRL+PER (PER is encoded AS a BRL). (5) STAMP: MOVINST/MOVINST1 deposit the opcode+operand bytes (cross-bank aware via EXTENDBNK/BANKS), re-disassemble the just-entered line for confirmation, and FIXPC to the next address.

## DATA MODEL
shares FMT1/FMT2/FMT3 + CHAR1/CHAR2/CHAR3 + MNEML/MNEMR with disasm_65816_table; working: A1H=opcode-search cursor, A4H/A4L=packed typed name, LMNEM/RMNEM=format accumulator, DIGITCNT=nibble count, A2L bit6=long-addr flag, EXTENDBNK/BANKS=cross-bank operand. MONMODE selects assemble vs immediate-store.

## INVARIANTS
- the mini-assembler MUST reuse the disassembler's FMT/MNEM tables — re-encoding from a private table would desync the two (a name the disassembler prints but the assembler can't parse is a table bug)
- PER is encoded as a BRL (both take a 16-bit PC-relative displacement) — the only opcode whose ASSEMBLY mnemonic and ENCODING family diverge
- the operand byte-count comes from the typed DIGIT count (rounded up, capped at 4), NOT from the opcode's nominal length — so an 8-bit-immediate vs 16-bit-immediate is disambiguated by how many digits the user typed (sets MPVAL/XPVAL display mode too)
- opcode search is LINEAR over 256 entries (no reverse index) — O(256) per line, acceptable for an interactive assembler; a name+mode+length triple must all match
- long-addressing ([d], al) is marked by CHAR3 (the bracket set) matching instead of CHAR1, setting format bit6

## EVIDENCE
GETOP/NXTCH/NXTCH2/TESTLEN/REL/BRANCHLONG/MOVINST/MOVINST1 read in full in DISASM.MINIASM.aii; the shared-table reuse (LDA >FMT2,X / >MNEMR,X / >CHAR1,X in BOTH the disassembler OUTOPC and the assembler NXTCH), the digit-count operand sizing, and the PER-as-BRL special case are all explicit.

## PROVENANCE
IIgs ROM Monitor mini-assembler (Fern Bachman 1985-87, Joe Bo 1987-89; from Ed Lai's 65C02 mini-assembler). (C) Apple 1985-1989. (occ.1)
