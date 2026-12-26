# prim.io.request_reply_error_char -- CANONICAL SPEC (char-device request/reply with a first-char error sentinel + dual-ABI write)

**CANONICAL PRIMITIVE:** `prim.io.request_reply_error_char`
**TAGS:** `{level: structural, form: asm}`  **DOMAIN:** `io/`

> MODE-S distillation of the Pioneer 4200 driver. Owned-redrawn.
> Write a command string to a character device, then (if a reply is expected) read the reply line and classify it: the device signals an error by making the reply's FIRST CHARACTER a known ERROR character. The write entry accepts either a P-string or a GS/OS string (a flag selects), and fabricates a tool-entry stack frame so the same routine is callable from assembly or Pascal.

## ALGORITHM (language-neutral, owned-redrawn)
1. ENTRY normalization (ExtraRTL): push an extra RTL (so the final RTL returns to the true caller), inc the driver busy flag, save DP/DBR, reserve the DP frame -- i.e. synthesize the same frame a toolbox dispatch would, so the body runs identically whether reached by jsr (asm) or by the Pascal tool ABI.
2. resolve the source: if the GS/OS-string flag is set, buffer = ptr+2, count = the length WORD at [ptr]; else (P-string) buffer = ptr+1, count = the length BYTE at [ptr] (masked to 8 bits).
3. `_WriteGS` the command bytes.
4. if NeedWait is set, `jsr` the reply read (line_read_timeout_terminated); on success, read the reply's FIRST char (ReceiveStr+1), mask off the high bit, and compare to ErrorChr -- if equal, return DevRtnError (carry set); else success.
5. exit: clear NeedWait + the GS-string flag back to defaults; dec the busy flag (via the dynamic-pop exit).

## DATA MODEL
- GSOSFlag:W (0=P-string), NeedWait:W (await reply?), ErrorChr:W (the sentinel, default 'E'=69), ReceiveStr (reply buffer).
- the synthesized frame: extra RTL + saved DP/DBR + reserved DP window.

## INVARIANTS
- the FIRST reply char (post-mask) IS the success/error verdict (== ErrorChr -> DevRtnError) -- the device's line protocol convention.
- the write accepts BOTH string ABIs via one flag (no duplicate entry).
- the fabricated frame makes the routine ABI-uniform (asm jsr or Pascal tool call) -- the extra-RTL trick returns cleanly through the synthesized prologue.
- NeedWait + GSOSFlag are auto-reset to defaults on exit (one-shot per call).
- the busy flag is inc'd on entry / dec'd on the dynamic exit -> non-reentrant section guarded.

## EVIDENCE
MCWritePStr2/ExtraRTL at P4200.aii ~1100-1170: the extra-RTL + IncBusyFlg + frame setup, the GSOSFlag branch (length word vs byte), `_WriteGS`, `lda NeedWait`/`jsr MCReadPStr`, `lda ReceiveStr+1`/`and #$7F`/`cmp ErrorChr`/`bne nwError`/`lda #DevRtnError`. ErrorChr defaults to 69 ('E').

## PROVENANCE
GS/OS 6.0.1 A.U.G/MediaCtl P4200.aii -- Dan Hitchens (DDH), 1989-1991. (C) Apple 1989-1991. occ. 1.

---
