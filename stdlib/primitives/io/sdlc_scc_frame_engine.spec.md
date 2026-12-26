# prim.io.sdlc_scc_frame_engine - CANONICAL SPEC (kernel / bit-synchronous serial frame engine)

TAGS: {level: kernel, form: asm}  DOMAIN: io/

OWNED - NO APPLE CODE COPIED. Behavior SPEC of the idiom; re-stated in our own words.

## ALGORITHM (language-neutral)
Drive a Zilog-SCC-class (8530) serial communications controller in SDLC/HDLC bit-synchronous mode to transmit and receive framed packets. The peripheral is reached through a PAIR of host ports per channel: a CONTROL/STATUS port and a DATA port. The defining access protocol is the WRITE-REGISTER-POINTER two-step: to write internal write-register N you write N to the control port, then write the value to the SAME control port; to read internal read-register N you write N to the control port, then read the control port. (Register 0 is reached directly, no pointer write.) This indirection is the SCC's analog of an address latch.

INITIALIZATION is a fixed (register#, value) STRIP played byte-by-byte into the control port: disable receiver interrupts, no external interrupts, set SDLC mode, disable receiver, enable transmitter, reset underrun, reset transmit-CRC, disable transmitter, set the SDLC flag pattern ($7E), set FM0 (bi-phase) transmission encoding, set the clock source, set baud-rate divisor low/high, set FM mode on the phase-locked loop, set search/hunt mode on the PLL, enable first-character interrupts. The strip ORDER is load-bearing (mode bits must be set before the receiver/transmitter are enabled).

TRANSMIT a frame (XmitBegin/XmitOne/XmitBDS/XmitEnd):
1. SYNC + FLAGS: disable receiver; pulse the RTS line (enable drivers, then disable, then re-enable with transmitter) to produce the carrier sync pulse; delay long enough for two SDLC flag bytes to be sent; reset the transmit-CRC generator; send the first data byte; reset the underrun latch. (A 'fast' variant fXmit OMITS the sync pulse -- used when replying immediately to a peer who just sent us a frame, because the line is already keyed.)
2. BODY: for each byte, poll the control port's Tx-buffer-empty bit, then write the byte to the data port. The body is fed from a scatter/gather buffer-descriptor list (see autoincr/BDS), so one logical frame spans several physical buffers.
3. TRAILER (XmitEnd): send the last byte; wait for the underrun (signals the hardware has consumed the data and will now emit the auto-appended CRC); wait for Tx-empty again (the CRC bytes have gone out); delay for the terminating flag; disable the transmitter but keep drivers on and delay for the ABORT sequence (forces a clean frame end); turn the drivers off; fall through to RecvInit.

RECEIVE (RecvInit/RecvBytes/RecvPacket):
- RecvInit arms the channel: disable receiver, reset errors, enable first-char interrupts, set slave-receive + enter-hunt (the SCC searches for the next opening flag).
- RecvBytes reads one byte (single-byte mode) OR streams until end-of-frame (multi-byte mode): poll Rx-available; on a byte, FIRST check read-register-1 for the end-of-frame / overrun / CRC-error status bits (point the register pointer to 1, read it, mask), then read the data byte. End-of-frame is signalled by the residue/EOF bit; a CRC or overrun bit sets the error. In multi-byte mode each data byte is also fed to the running packet checksum (see net checksum) and stored to the receive buffer; a full buffer is its own error.
- Each byte read has a per-byte timeout (a dex loop); a frame has an inter-frame-gap timeout for the first byte. A timeout returns a TimeOut error rather than hanging.

The ERROR MODEL is a single pktError byte with a LOCK bit: once a frame completes (EOF seen with no error) the lock bit is set so a late spurious error does not overwrite a good result; a real error sets the high bit and is recorded only if not locked.

## DATA MODEL
- per channel: a control/status port and a data port (the two are adjacent; data = control+2 here).
- the internal register file is reached by the write-register-pointer two-step; register 0 is direct.
- the init STRIP: an array of (reg#, value) bytes (some entries are a bare value following a pointer already set).
- status bits consumed: Tx-buffer-empty, Rx-available, end-of-frame/residue, overrun, CRC-error, underrun, Hunt.
- timing constants: inter-frame gap, per-byte timeout, two-flag delay, last-flag delay, abort delay (all cycle-counted dex loops -- machine-speed dependent, see the calibrated-wait caveat).
- pktError: bit7 = error present, bit0 = lock (frame complete, ignore further errors).

## INVARIANTS
- WRITE-REGISTER-POINTER IS TWO WRITES TO THE SAME PORT: to set write-register N you write N then the value, both to the control port; reading read-register N is write-N-then-read-control. Register 0 needs no pointer. Skipping the pointer write targets register 0 by accident.
- INIT ORDER IS FIXED: SDLC mode, FM0, flag pattern, and clock must be programmed BEFORE the receiver/transmitter are enabled and BEFORE hunt mode is entered. The strip encodes the order; re-ordering breaks framing.
- RESET TX-CRC BEFORE THE FIRST BYTE, READ THE UNDERRUN AFTER THE LAST: the CRC generator is reset at frame start (ResTxCRC) and the hardware auto-appends the CRC after the last byte -- detected by waiting on the underrun then Tx-empty. Sending the trailing flag + abort AFTER the CRC is what cleanly ends the frame.
- THE FAST PATH SKIPS THE SYNC PULSE: an immediate reply (CTS-after-RTS, Ack-after-Enq) must NOT re-send the sync pulse (fXmitLAP) because the carrier is already keyed; a normal originate (XmitBegin) MUST send it. Using the wrong one corrupts timing.
- CHECK STATUS BEFORE DATA ON EVERY RECEIVED BYTE: read-register-1 (EOF/overrun/CRC) is examined BEFORE the data byte is consumed, because the status describes the byte about to be read; reading data first loses the frame boundary.
- PER-BYTE + INTER-FRAME TIMEOUTS ARE MANDATORY: a stuck/half-arrived frame must time out (the dex loops), or the engine hangs the machine; on timeout RecvInit re-arms the channel.
- THE PKTERROR LOCK BIT PROTECTS A GOOD FRAME: once EOF-no-error sets the lock, subsequent error bits are discarded -- the frame already succeeded.
- HUNT/SEARCH MODE BETWEEN FRAMES: after every frame (or error) the receiver is re-armed into hunt mode so it resynchronizes on the next opening flag.

## EVIDENCE
SCCTable (lap_includes.aii) is the (reg#,value) strip: `DC.B 4,SDLCMode / DC.B 7,SDLC / DC.B 10,SetFM0 / DC.B 11,ClocksA / DC.B 12,BaudRate / DC.B 13,0 / DC.B 14,FMMode / DC.B 14,SrchMode / DC.B 1,EnbRxInt`. XmitBegin pulses RTS (`lda #5/sta(sccReg)/lda #EnbRTS/sta(sccReg)` ... `EnbTxRTS`), delays T2Flags, `lda #ResTxCRC/sta(sccReg)`, sends the first byte to sccDat, `lda #ResetUnd`. XmitOne polls `lda(sccReg)/and #TxEmpty/beq`. XmitEnd waits `Underrun` then `TxEmpty`, delays TLastFlag, disables tx keeping drivers (EnbRTS), delays TAbort, drivers off (DisTxRTS), falls into RecvInit. RecvInit plays `#3/#DisRx/#ResetErr/#ReEnbInt+3/#EnbRxSlv+EnterHunt`. RecvBytes points reg-1 (`sta(sccReg)/lda(sccReg)/and #$A0`) for EOF/overrun before reading sccDat; the pktError lock is `lda pktError/and #1/bne NoRecord` and `lda #1/sta pktError` on clean EOF. The per-byte TByte and inter-frame TIFGap dex loops are the timeouts.

## PROVENANCE
Ed Lai + Greg Seitz (DDP/aptalk), Greg Seitz (ATP/dispatcher/list-mgr), Peter Richert + Greg Seitz (LAP), Tom Hauser (TGH RevD ROM); (c) Apple 1986-1991. AppleTalk Tool Set #16. MODE-S owned-redrawn. occ. 1.
