# prim.io.serial_fw_status_poll -- CANONICAL SPEC (Pascal-1.1 firmware status query: char-available / queue-depth)

**CANONICAL PRIMITIVE:** `prim.io.serial_fw_status_poll`
**TAGS:** `{level: kernel, form: asm}`  **DOMAIN:** `io/`

> MODE-S distillation of the Pioneer 4200 driver (HW-bus lens). Owned-redrawn.
> To learn whether an input byte is available on a serial port WITHOUT consuming it (so a higher read never blocks), a client issues a Pascal-1.1 firmware STATUS call to the serial card's published firmware entry: either InQStatus (queue depth, when buffering is on) or GetPortStat (a status word whose bit-0 = char-available), via the GS/OS _FWEntry trap.

## ALGORITHM (language-neutral, owned-redrawn)
1. choose the call: if buffering is enabled, want `$1604` (InQStatus); else `$0603` (GetPortStat). (The byte encodes {paramCount, commandCode}.)
2. MyFWCall: store the {paramCount, commandCode} word into the command list head; push 4 result words (space), push the 24-bit command-list pointer, push the firmware ROUTINE address, `_FWEntry`; pop the pushed args back off.
3. read the result: for InQStatus, MyCmdList+4 = number of chars in the receive queue (Z flag = empty); for GetPortStat, AND the status word with bit-0 (char-available).
4. return Z = no-char-available / NZ = a char is ready.

## DATA MODEL
- MyCmdList: {paramCount:b, commandCode:b, result:w, ...} -- the Pascal-1.1 firmware parameter list.
- ListPtr:L (24-bit pointer to MyCmdList), RoutineAddr (the firmware entry, resolved at startup).
- BufrngFlg (selects InQStatus vs GetPortStat).

## INVARIANTS
- the call is NON-DESTRUCTIVE: it reports availability/queue depth, never consumes a byte.
- the {count,code} byte encodes the Pascal-1.1 firmware protocol header (paramCount high, commandCode low).
- _FWEntry needs a 24-bit list ptr + the resolved routine address pushed; the same 4 result-word slots are popped after.
- the buffering mode chooses which firmware call has the meaningful answer (queue depth vs a status bit).

## EVIDENCE
CkRxChar/MyFWCall at P4200.aii ~1004-1075: `lda #$1604`/`#$0603`, `jsr MyFWCall`, the push of 4 result words + ListPtr bytes + RoutineAddr + `_FWEntry`, `lda MyCmdList+4`/`and #$0001`. The history note 'D20 added calls to the serial firmware routines to determine if data is available before doing a read to prevent hanging'.

## PROVENANCE
GS/OS 6.0.1 A.U.G/MediaCtl P4200.aii -- Dan Hitchens (DDH), 1989-1991. (C) Apple 1989-1991. occ. 1.

---
