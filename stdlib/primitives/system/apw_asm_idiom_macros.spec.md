# prim.system.apw_asm_idiom_macros — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.system.apw_asm_idiom_macros`
**TAGS:** `{level: kernel, form: asm}`  **DOMAIN:** `system/`

> MODE-S owned-redrawn distillation (GS/OS 6.0.1). No Apple code copied.

## ALGORITHM
A set of AsmIIGS/APW macros that capture recurring 65816 code-gen patterns: ATCall &parm -> {ldx #<&parm; ldy #^&parm; jsl $E11014} (the AppleTalk/PFI fixed-vector client call). PushLDP &parm -> {pei &parm+2; pei &parm} (push a DP long, high word first - the PEI-based PushLong for direct-page operands). pstr &parm -> save the current STRING setting, set STRING pascal, dc.b &parm, restore - emit a length-PREFIXED Pascal string regardless of the ambient string mode. gstr &parm -> set STRING asis, dc.b len-lo,len-hi,&parm (a 2-byte length word + bytes, subtracting 2 for the surrounding quotes via &len()), restore - emit a GS/OS length-word string. The long-branch family: each `bXXl &parm` emits the INVERSE short branch over a `brl &parm` (e.g. beql -> {bne *+5; brl &parm}) so a conditional can reach beyond the +/-127 short-branch range without the author minting a skip label.

## DATA MODEL
macro inputs: a symbol (ATCall/PushLDP/the branches) or a string literal (pstr/gstr). ATCall hard-codes $E11014 (== $01FCA4, the .AFPn/PFI entry). pstr/gstr use the assembler &setting('STRING')/&len() reflection. The long branches assume `brl` is 3 bytes so the inverse short branch is `*+5` (2-byte branch + 3-byte brl).

## INVARIANTS
- ATCall is the single source of the $E11014 client-vector address - every AFP/ASP/NBP/ATalk call site goes through it (uniformity = the session_call_client carrier).
- pstr/gstr are STRING-mode-INDEPENDENT: they save and restore &setting('STRING') so a file may mix Pascal and GS strings without a global mode flag - the portable-literal guarantee.
- gstr's length math subtracts 2 because &len() counts the surrounding quotes - a documented off-by-the-quotes correction.
- The long-branch macros invert the condition to branch AROUND a brl (*+5) - so the EMITTED reach is full-bank while the SOURCE reads as an ordinary conditional; no author-minted skip labels.
- PushLDP pushes high word THEN low word (pei +2 first) so the long lands little-endian-correct on the stack - matching PushLong's byte order via two PEIs.

## EVIDENCE
AppleShareEqu.aii the macro block (ATCall, PushLDP, pstr, gstr, beql/bnel/bvcl/bccl/bcsl/bpll/bmil) used across AppleShare.aii (ATCall SPGetStatus/ATGetInfo/lookup; gstr SystemSetup/ATInit/ASharePrep; pstr GuestUAM/ClearTextUAM/...; bnel/beql/bvcl exit jumps) + AutoLogon.aii + globals.aii.

## PROVENANCE
GS/OS 6.0.1 A.U.G AppleShareCDEV AppleShareEqu.aii (Mark Day/MSD 1991). The author-ergonomic 65816/APW macro idiom pack (fixed-vector thunk + DP-long push + mode-independent string emit + invert-around-BRL long branches). occ.1 (pervasive within the piece).
