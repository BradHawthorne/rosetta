# prim.io.literal_entry_mode — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.io.literal_entry_mode`
**TAGS:** `{level: structural, form: spec-only}`  **DOMAIN:** `io/`

> MODE-S owned-redrawn distillation (GS/OS 6.0.1). No Apple code copied.

## ALGORITHM
Two interactive deposit modes that write a stream of values to memory starting at the current address. HEX (':' prefix): repeatedly GETNUMFF a hex group, HEXENTRY3 converts the nibble count to a byte count (DIGITCNT/2, round up if odd, cap to the last 4), and MOVINST1-stores the bytes at PC (cross-bank aware: when PCH would wrap $FF, FIXPC + INCBANKS advance the bank). ASCII LITERAL ('"' prefix): each subsequent character is ASCFILTER-masked (the user-set filter, default $FF) and STORBYTE'd, terminating on CR ($8D) or a closing quote, again with the $xxFF bank-cross fixup. Both feed PCYTOA3 (PC + Y -> the store address) and STORBYTE, and both advance the shared PC so successive lines append.

## DATA MODEL
PCL/PCH/BANKS (the deposit cursor), DIGITCNT (nibble count), ASCFILTER (the ASCII mask), the IN buffer (the typed line). MONMODE flags store-vs-assemble.

## INVARIANTS
- an ODD number of hex nibbles is rounded UP to a whole byte (the high nibble of the last byte is 0) — a half-typed byte is not silently dropped
- the deposit is cross-bank: a store at $xxFF correctly advances into bank $xx+1 (FIXPC detects the wrap, INCBANKS bumps BANKS) — the 24-bit address space is contiguous to the deposit
- ASCII literal applies the user's ASCFILTER mask (default $FF = no filter) so the deposit can be forced to e.g. high-bit-clear ASCII
- the modes share the running PC so multiple ':' or '"' lines APPEND contiguously (the cursor persists across lines)
- a closing quote OR a CR terminates the ASCII literal — both are line terminators (you need not quote-close at end of line)

## EVIDENCE
HEXENTRY/HEXENTRY3/ASCLITERAL/ASCLITERAL1/LITERALASC read in full in DISASM.MINIASM.aii; the odd-nibble round-up, the $xxFF INCBANKS cross-bank fixup, the ASCFILTER mask, and the dual CR/quote terminator are explicit.

## PROVENANCE
IIgs ROM Monitor data-entry modes (Fern Bachman, Joe Bo 1985-1989; cross-bank for the 65816). (C) Apple 1985-1989. (occ.1)
