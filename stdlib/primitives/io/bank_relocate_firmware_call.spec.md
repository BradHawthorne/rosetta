# prim.io.bank_relocate_firmware_call — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.io.bank_relocate_firmware_call`
**TAGS:** `{level: kernel, form: asm}`  **DOMAIN:** `io/`

> MODE-S owned-redrawn distillation (GS/OS 6.0.1). No Apple code copied.

## ALGORITHM
Call a slot's $Cn00 Pascal-1.1 port firmware from ROM bank $FF, working around the rule that $Cn00 firmware is only reachable by an INTRA-bank-0 JSR (it uses bank-relative addressing and cannot be entered by a JSL from another bank). (1) Copy the port's parameters to the bank-$E1 NVR buffer so the Pascal Init uses them instead of the control panel's; (2) read the port firmware's Pascal-1.1 INIT and WRITE entry OFFSET bytes from $Cn0D / $Cn0F, and store the resolved $Cn-page addresses into two page-zero indirect vectors (INIT_JMP, WRITE_JMP); (3) release the $C800 shared expansion ROM space (store the slot's high byte to $07F8 for interrupt re-entry, read CLRROM to disable C800); (4) RELOCATE a small fixed code image (BANK_ZERO_BEG..BANK_ZERO_END) — two thunks ZERO_INIT and ZERO_WRITE, each of which JSRs through one of the page-zero indirect vectors (JMP (INIT_JMP) / JMP (WRITE_JMP)) — byte-by-byte into bank-0 RAM at SER_ZBANK; (5) to invoke, JSL into the relocated thunk: now the actual JSR-to-$Cn00 executes WITHIN bank 0 (legal), the firmware runs, and the thunk RTLs back to the ROM bank. The result is a from-any-bank callable wrapper around non-relocatable $Cn00 firmware, used here to drive Port-1 serial output at 1200 baud for the fail-code report.

## DATA MODEL
the relocatable image BANK_ZERO_BEG..BANK_ZERO_END (the ZERO_INIT/ZERO_WRITE thunks); SER_ZBANK = the bank-0 RAM landing address; INIT_JMP/WRITE_JMP = page-zero indirect vectors pre-filled with the resolved $Cn-page Pascal entry addresses (from the $Cn0D/$Cn0F offset bytes); SLOT_ADDR = the $Cn00 base; the $C800/CLRROM expansion-space control; $07F8 = the slot-bank byte for interrupt safety; PORT_PARMS copied to the $E1 buffer.

## INVARIANTS
- the $Cn00 firmware is NOT JSL-callable — it must be entered by an intra-bank-0 JSR, so the calling thunk MUST physically reside in bank 0; relocating the thunk is the whole technique
- the Pascal-1.1 entry addresses are computed at RUNTIME from the firmware's published $Cn0D (init) / $Cn0F (write) OFFSET bytes, not hardcoded — different slots/firmware revisions place the entry differently; the offset-byte indirection is the Pascal-1.1 protocol contract
- the $C800 expansion space must be RELEASED (CLRROM) and the slot bank byte staged to $07F8 before the call, so an interrupt during the firmware call re-enters the right slot's $C800 space
- the port parameters are copied to the bank-$E1 buffer BEFORE the Init call so the diagnostic's chosen baud (1200) overrides the control-panel settings — the firmware reads its parms from that buffer
- the relocated thunk RTLs (not RTS) back to the ROM bank, because it was entered by a JSL — the entry/return mechanism must be matched (JSL in, RTL out) even though the inner firmware call is a JSR/RTS pair within bank 0

## EVIDENCE
INIT_PORT1 / COUT_PORT1 / DO_INIT / DO_WRITE + the BANK_ZERO_BEG..BANK_ZERO_END image (ZERO_INIT/IJ/ZERO_WRITE/WJ thunks) read in full in DIAG.ROM.SEQ.aii; the PORT_PARMS->BRAMBUFFER copy, the $Cn0D/$Cn0F offset read into INIT_JMP/WRITE_JMP, the CLRROM/$C800 release + $07F8 slot-bank stage, the byte-by-byte relocate to SER_ZBANK, and the JSL-in / RTL-out thunk are explicit. The PORT_PARMS table (baud=1200, 8/1, etc.) is in the same file.

## PROVENANCE
Karl Grabe (KG), J.R. (JR), R.Carr, Ray Montagne (RBM), Gus Andrade (GA), Fern Bachman (FAB), BS Soh, M.S. Askins (MSA); (C) Apple 1985-1989. MODE-S owned-redrawn. occ. 1.
