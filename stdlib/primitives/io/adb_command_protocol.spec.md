# prim.io.adb_command_protocol — CANONICAL SPEC (the ADB micro-controller command-class / response-framing / status-demux protocol)

**CANONICAL PRIMITIVE:** `prim.io.adb_command_protocol`
**TAGS:** `{level: manager, form: spec-only}`  **DOMAIN:** `io/`

> MODE-S owned-redrawn distillation of GS/OS 6.0.1 ADB tool set (Tool $09, the 'SKI tool'). No Apple code copied. The HARDWARE-BUS contract for talking to the single-chip ADB micro-controller (uC); it sits ONE STRATUM ABOVE the byte-level `prim.io.hw_register_handshake` (which it uses to move each byte).

## ALGORITHM (language-neutral)
The ADB micro-controller is driven by a COMMAND-CLASS protocol over the {command, data, status} register triple. Three orthogonal facets compose the protocol:

**(1) COMMAND CLASSES — immediate vs pending.** A command is either IMMEDIATE (completes synchronously: send the command byte via the byte handshake, optionally send a data string, optionally receive a fixed/counted data string — e.g. SendKeyMicroCmd, ReceiveBytes, ReadMemory) or PENDING (fire-and-forget that the micro answers later via an interrupt — e.g. an FDB Talk/Listen poll). A single PENDING-command-in-flight flag (PENDFLG) gates the protocol: at most ONE pending command may be outstanding. Issuing a pending command while one is already pending returns BUSY. Issuing an IMMEDIATE command while a pending one is outstanding is allowed, BUT the immediate command must FIRST drain the pending command's response (see `prim.io.deferred_response_completion`) before it runs, so the two do not interleave on the wire.

**(2) RESPONSE-BYTE FRAMING.** A response stream from the micro is self-delimiting by the MSB of each byte. A byte with MSB=0 is a STATUS byte (OR it into the saved status accumulator and keep reading). A byte with MSB=1 is the RESPONSE-LENGTH byte: its low 3 bits give the count N of data bytes that FOLLOW; its other low bits carry more status (mask the MSB off, OR the rest into status). Then read N+1 follow bytes. The follow bytes arrive on the wire in REVERSE order (last device byte first), so they are stored from the END of the response buffer toward the front (RSPNSBUF,X with X walking down) — which lands them in the buffer in the SAME order the ADB device emitted them. The buffer's first byte is the count.

**(3) STATUS-BYTE DEMUX.** The saved status accumulator (STATUSTMP) carries event bits the micro raises out-of-band during a command: ABORT ($40), DESKTOP-manager ($20 — IGNORED here, because honoring it would require re-emulating the whole interrupt dispatcher), FLUSH ($10), and the response/SRQ bits. At end-of-command (the IMD pass) the saved status is acted on: ABORT -> JSL the abort service vector; FLUSH -> clear the keyboard strobe (if abort-bit) then JSL the flush service vector; the desktop bit is dropped. Status handling is deferred to end-of-command because a command must not be interrupted mid-handshake.

The three facets are woven by the tool calls: STOOL = send-command-string (immediate); RCVTOOL = send-command then receive a counted data string (immediate); RDMEMTOOL = send command + 2 address bytes then receive 1 data byte (immediate, read uC memory); FDBTALK = a 1-byte pending poll command (store completion vector, set PENDFLG, fire, don't wait); FDBRCV = a 2-byte pending command (same, two command bytes).

## DATA MODEL
- the {command-reg, data-reg, status-reg} triple (the byte transport = `prim.io.hw_register_handshake`).
- PENDFLG (PENDBIT=$80 in a FLAGS word) — exactly-one-pending-command gate.
- STATUSTMP — the out-of-band status accumulator; bit masks ABORTBIT=$40, DESKBIT=$20, FLUSHBIT=$10, STATUSBIT=$80 (the response-present MSB).
- RSPNSBUF — a small response buffer; byte 0 = follow-count N, bytes 1..N = the device data stored reverse-of-receive so they read device-order.
- the response framing rule: MSB=0 => status byte; MSB=1 => length byte (low 3 bits = N).
- the uC-status service vectors: IRQ_MICRO (abort), IRQ_FLUSH (flush) — JSL'd in bank 0 at end-of-command.
- error codes: HARDERR=$10, MAXERR=$81 (soft), BUSYERR=$82, NODEVERR=$83, FULLERR=$84 — returned in Y, OR'd with (toolnum<<8) at CALL.

## INVARIANTS
- AT MOST ONE PENDING COMMAND: PENDFLG (PENDBIT) is a binary gate; a second pending request while set returns BUSYERR. (FDBTALK/FDBRCV TSB FLAGS then BEQ proceeds-only-if-was-clear.)
- AN IMMEDIATE COMMAND DRAINS A PENDING ONE FIRST: every immediate command calls CHKDOP at the top; if PENDFLG is set it reads the pending command's response into the buffer and sets RSPNSFLG so the deferred completion runs at IMD. The immediate command must never share the wire with an in-flight pending one.
- RESPONSE FRAMING IS MSB-DELIMITED: a byte with MSB clear is status (accumulate, keep reading); the FIRST byte with MSB set is the length byte (low 3 bits = follow count). Mis-reading a status byte as length desyncs the stream.
- FOLLOW BYTES STORE REVERSE-OF-RECEIVE: the micro emits the response in reverse device order; storing from the buffer END backward re-establishes device order. (READRSPNS: TYX / STA RSPNSBUF,X / DEY toward the front.)
- THE DESKTOP-MANAGER STATUS BIT IS DELIBERATELY IGNORED in the synchronous path (honoring it needs the full interrupt-dispatcher emulation that only the real IRQ path provides) — a documented, intentional asymmetry, NOT a bug.
- STATUS IS ACTED ON ONLY AT END-OF-COMMAND (IMD), never mid-handshake — ABORT/FLUSH service vectors are JSL'd after the wire transaction completes, in bank 0, with the data bank saved/restored.
- READING A FDB RESPONSE IS ATOMIC: 'This event must be atomic: Can't be interrupted & must be completed' (the READRSPNS header) — it runs SEI-bracketed (via INITOOL) so a partial frame can't be interleaved.
- ON A RESPONSE TIMEOUT the pending flag is cleared (ERRRSPNS: TRB FLAGS PENDBIT) so a dead device does not wedge the one-pending gate forever.

## EVIDENCE
STOOL/RCVTOOL/RDMEMTOOL/FDBTALK/FDBRCV read in full: the immediate-vs-pending split (PENDBIT TSB/BEQ in FDBTALK/STRVCTR), CHKDOP draining a pending response before an immediate command (LDA PENDFLAG/BPL EXECMD/JSR READRSPNS/TSB RSPNSFLAG), READRSPNS/GOTRSPNS/RSPNSINT framing (BMI GOTRSPNS for MSB-set length byte; AND #$07 count; reverse-order store STA RSPNSBUF,X DEY), the status demux in IMD (ABORTBIT/FLUSHBIT mask, the 'Ignores the Desktop Manager Bit !' comment with its explanation, JSL IRQ_MICRO / IRQ_FLUSH in bank 0), and the error-code equates. The 'atomic' READRSPNS header and the ERRRSPNS pending-clear-on-timeout are explicit.

## PROVENANCE
Steven Glass + Joe Bo (GS/OS 6.0.1 ADB Tool Set / SKI protocol, Tool $09); (C) Apple 1986-1988. MODE-S owned-redrawn. occ. 1.
