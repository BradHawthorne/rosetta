# prim.io.memdump_walk — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.io.memdump_walk`
**TAGS:** `{level: structural, form: spec-only}`  **DOMAIN:** `io/`

> MODE-S owned-redrawn distillation (GS/OS 6.0.1). No Apple code copied.

## ALGORITHM
Display a memory range as the canonical hex+ASCII dump with cross-bank awareness and interactive flow control. For each row: PRADDR prints the current address (bank:addr); save the row-start in A4; emit hex bytes (READBYT1 -> PRBYTEFF) separated by blanks until NXTA1 hits the row boundary (DSPCOUNT yields a width mask AND'd with A1L) or a bank edge; then re-walk the row from A4 emitting each byte as ASCII (ORA #$80; non-printable < $A0 or == $FF -> '.'), with an 80-vs-40-column column-wrap fixup (UPFF to back up a line on the last column). CROSS-BANK: NXTA1 returns carry on a $xxFF->$xx+1 00 wrap; the walk saves/restores the end-address (A2) and increments BANKS, stopping when BANKS reaches HIGHBANK (the user's end bank). PAUSE: XRDKBD is polled each row — ctrl-S spins until another key (pause/resume), ctrl-X cleans the cross-bank stack and returns (abort).

## DATA MODEL
A1 (current addr) / A2 (end) / A4 (row-start) / BANKS / HIGHBANK (cross-bank cursor + end bank); DSPCOUNT -> the row-width mask; the printable test ($A0..$FE).

## INVARIANTS
- the SAME bytes are emitted twice per row (hex then ASCII) — the row-start (A4) must be restored before the ASCII pass or the two columns desync
- cross-bank is explicit: NXTA1's carry signals a bank wrap, and the walk re-bases A1=0/A2=$FFFF per bank, terminating at HIGHBANK — a dump that ignores banks would loop forever or read the wrong bank
- non-printable bytes render as '.' (< $A0 after ORA #$80, or == $FF) — the ASCII column is a readability aid, not a faithful byte view (the hex column is authoritative)
- every row polls the keyboard so a long dump is interruptible (ctrl-X) and pausable (ctrl-S) — an uninterruptible dump of a 16MB space is unusable interactively
- the row width comes from DSPCOUNT (mode-dependent: 8 in 40-col context) AND'd with the low address, so rows align to natural $xx0/$xx8 boundaries

## EVIDENCE
XMEMORY read in full in MISC.MON.aii; the dual hex/ASCII pass, the NXTA1 cross-bank carry + BANKS/HIGHBANK walk, the printable '.' substitution, and the ctrl-S/ctrl-X polling are explicit.

## PROVENANCE
IIgs ROM Monitor examine-memory (Fern Bachman, Joe Bo 1985-1989; cross-bank extensions for the 65816 address space). (C) Apple 1985-1989. (occ.1)
