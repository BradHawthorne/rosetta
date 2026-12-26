# prim.io.pap_print_session — CANONICAL SPEC (a PAP printer-connection session: open-by-name, keepalive-read, write-command, status-poll, close)

**CANONICAL PRIMITIVE:** prim.io.pap_print_session
**TAGS:** {level: manager, form: spec-only}  DOMAIN: io/

> Source-input distillation of the GS/OS 6.0.1 Namer CDEV's PAP printer dialogue (namer.aii otp/rfp/stp/wtp/ctp + rename.aii cls/wfp, MVS 1990). Owned-redrawn. The application-side SESSION over PAP (Printer Access Protocol): establish a connection to a named network printer, keep a read constantly posted so the printer is never blocked sending status, write command data, poll status, detect a spooler, and close cleanly.

## ALGORITHM (language-neutral, owned-redrawn)

1. STATUS-FIRST (locate + identify): before opening, STATUS the named printer tuple (PStatus) to confirm it exists and read its identity — name resolution + reachability in one call. [stp/stpE.]
2. OPEN BY NAME: copy the resolved name pointer into the open block; OPEN (POpen, async) the connection -> a refnum; the open block carries the status buffer. [otp.]
3. CONTINUOUS-READ KEEPALIVE: keep a READ (PRead) ALWAYS posted on the connection (its data discarded) so the printer never has to WAIT to send unsolicited status — a read is re-issued whenever the previous completes. This is the load-bearing keepalive discipline. [rfp/rfpE: 'keep a constant read coming from the printer so there is never a time when the printer is waiting to send status'.]
4. WRITE COMMANDS: WRITE (PWrite) the command buffer (the rename command, a PostScript snippet, a query) to the refnum, with an eofbyte flag marking the last chunk. [wtp.]
5. STATUS POLL: STATUS (PStatus) polls progress; the caller spins on the papBusy sentinel (see async_poll_completion_retry) until done, and KILLS any in-flight NBP lookup first (the connection and the name-lookup share the AppleTalk stack). [stp -> knl then PStatus.]
6. SPOOLER DETECTION: write a vendor query ('is this a spooler?') and read the reply's first bytes; a spooler answers differently from a real printer (here the reply does/doesn't begin with the letters of 'false') — used to refuse renaming a spooler. [cls.]
7. WAIT-FOR-PRINTER MODAL: while OPEN is in flight, run a modal 'looking for the printer...' dialog whose filterproc lets the user CANCEL; the open result's papBusy sentinel drives the wait. [wfp.]
8. CLOSE: UNLOAD/close all printer connections (PAP unload) on every exit path (success, error, user-cancel). [ctp.]

## DATA MODEL
- the connection: a refnum (from POpen) + the per-op param blocks (open/read/write/status/close), each {async, command, result (papBusy sentinel = $08ff), iocomp, refnum, buf...}.
- the keepalive read: a fixed read buffer (readbuff) constantly re-posted, its data ignored.
- the command buffer: the device-command bytes (built per device — ORIGINAL data; see the rename flow).
- the status buffer: the printer's status reply.
- the spooler-detect query + its reply-prefix test.

## INVARIANTS
1. KEEPALIVE READ ALWAYS POSTED: a read is kept continuously in flight on the connection (re-issued on completion) so the printer is never blocked waiting to send status — the defining discipline of a PAP client. [rfp.]
2. STATUS BEFORE OPEN: the printer is STATUSed (located/identified) before the connection is opened — open targets a confirmed-reachable name. [stp before otp.]
3. KILL NBP BEFORE A PAP CONNECTION OP: an in-flight name lookup is killed before a status/open (the lookup and the connection contend for the AppleTalk stack). [stpE `jsr knl`.]
4. CLOSE ON EVERY EXIT: the connection is unloaded/closed on success, error, AND user-cancel — no leaked connection. [ctp on all rtp/wfp exit paths.]
5. EOFBYTE MARKS THE LAST CHUNK: a write sets eofbyte=1 on the final chunk so the printer knows the command is complete. [wtp/riw/rlw eofbyte.]
6. SPOOLER IS DETECTED, NOT ASSUMED: a vendor query distinguishes a real printer from a spooler before a rename is attempted (a spooler cannot be renamed). [cls.]

## EVIDENCE
- popen_pblk{POpen, async, refnum, prname, statbuf=readbuff}; pread_pblk{PRead, refnum, buflen=512, bufptr=readbuff}; pwrite_pblk{PWrite, refnum, buflen, bufptr, eofbyte}; pstat_pblk{PStatus, prname, statbuf}; punload_pblk{$27 unload}.
- rfp: `lda pread_pblk.result/cmp #PapBusy/beq rfp1` (don't re-issue if still reading) else set refnum/buflen=512/re-issue PRead via $e11014 — the keepalive.
- otp: copy pstat name -> popen name; POpen via $e11014.
- stp/stpE: status the printer tuple; `jsr knl` first; spin `cmp #papbusy/beq`.
- cls: PWrite the spquery '%%?BeginQuery rUaSpooler...'; PRead; test readbuff for 'af' (not 'false') => spooler.
- wfp: _ModalDialog 'Looking for the printer...'; `lda popen_pblk.result/cmp #papbusy/beq wfp`; user-cancel -> ctp+sec.
- ctp: punload_pblk via $e11014 (close all connections).

## PROVENANCE
GS/OS 6.0.1 AppleTalk Namer CDEV — Michael V. Stein, 1990. PAP transport: Lai/Seitz/Richert/TGH (the AppleTalk tool set). (c) Apple 1990-1992. CROSS-REF prim.io.buffered_stream_pump (the PAP producer ring), prim.io.client_login_session (the session sibling). No Apple code copied.

## IMPL (LAYER 2) — ON DEMAND
spec-only. A C `PAPSession{ open(name), keepRead(), write(buf,eof), status(), isSpooler(), close() }` on demand; the asm form is the $e11014 PAP param-block plumbing + the keepalive re-post. A network-printer UI consumes this.
