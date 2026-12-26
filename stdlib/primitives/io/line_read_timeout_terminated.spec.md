# prim.io.line_read_timeout_terminated -- CANONICAL SPEC (non-hanging device line read: tick-deadline + masked terminator + cap)

**CANONICAL PRIMITIVE:** `prim.io.line_read_timeout_terminated`
**TAGS:** `{level: kernel, form: asm}`  **DOMAIN:** `io/`

> MODE-S distillation of the Pioneer 4200 driver. Owned-redrawn.
> Read a reply line from a character device into a buffer, stopping on the FIRST masked-match of a terminator char OR a max-char cap OR a tick-deadline timeout -- WITHOUT ever blocking the system (the underlying _ReadGS would hang until a char arrives, so each iteration first POLLS char-available via firmware).

## ALGORITHM (language-neutral, owned-redrawn)
Inputs: dest ptr, term char, term mask, timeout (ticks), max chars, a P-string-vs-GS/OS-string flag.
1. compute the DEADLINE: read the current tick (`_GetTick`), add `timeout`; set an `over_flag` if the add carried past $FFFFFFFF (so the rollover compare is correct).
2. loop `GetAnother`: poll char-available (CkRxChar = serial_fw_status_poll); if none, read the current tick and compare to the deadline (honoring over_flag for the high-word rollover) -- if past, return TimeOutErr; else retry the poll.
3. when a char IS available, `_ReadGS` one byte; store it at the current buffer index; AND it with `term mask` and compare to `term char` -- if equal, the line is complete (count the terminator, done).
4. else bump the index + chars-read; if chars-read >= max, done (cap reached).
5. on done: if P-string mode, write the chars-read count into the length byte; return A = chars-read, carry = (chars-read<1) as the error indication.

## DATA MODEL
- TermChar:W, TermMask:W (default $7F to strip the high bit), TimeOut:W (ticks), Max_Chars:W, Buff_Index:W, Chars_Read:W, GSOS_Str flag, Test_Tick:L (deadline), over_flag:W.
- the dest buffer (P-string or GS/OS-string).

## INVARIANTS
- NEVER calls _ReadGS unless a char is known available (the poll gate) -> no system hang even with a no-wait-incapable serial driver.
- the deadline compare handles the 32-bit tick ROLLOVER via over_flag (add-carry detected) -- a naive compare would mis-time near $FFFFFFFF.
- the terminator is matched AFTER masking (TermMask), so a high-bit-set CR still terminates.
- max-chars caps the buffer; the terminator is counted into chars-read.
- P-string mode back-patches the length byte; GS/OS mode leaves a length-word caller convention.

## EVIDENCE
MCReadPStr2 at P4200.aii ~895-1000: GetTick/add/over_flag, the Try_Read/NoCharRx tick compare, GotAChar store + `and TermMask`/`cmp TermChar`, the Max_Chars cap, Time_over -> TimeOutErr. The driver-history note 'D49 fixed timeout bug where it would timeout periodically when it shouldnt' = the rollover fix evidence.

## PROVENANCE
GS/OS 6.0.1 A.U.G/MediaCtl P4200.aii -- Dan Hitchens (DDH), 1989-1991. (C) Apple 1989-1991. occ. 1.

---
