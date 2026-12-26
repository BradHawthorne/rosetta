# prim.io.flow_control_arbiter -- CANONICAL SPEC (the unified hardware (DCD/DSR/DTR) + software (XON/XOFF) bidirectional flow-control state machine)

**CANONICAL PRIMITIVE:** prim.io.flow_control_arbiter
**TAGS:** {level: manager, form: spec-only}  DOMAIN: io/

> MODE-S distillation of the GS/OS 6.0.1 Serial Firmware flow control (serialdrvr.aii HardCheck = output gate, ChgHS = input handshake, GetData/FlagOBB = software XON/XOFF). Owned-redrawn. A bidirectional flow controller that gates OUTPUT on transmit-ready + the handshaked modem lines, and asserts/deasserts INPUT flow (via the DTR line and/or XON/XOFF characters) when the receive buffer crosses a watermark -- all driven by a single flags bitfield. No byte-copy.

## ALGORITHM (language-neutral, owned-redrawn)

The flow state lives in two flag bytes per port: FLAGS {DSRHS=handshake-on-DSR, X=XON/XOFF enabled, WAITX=awaiting-XON (output halted)} and SERMODE2 {DCDHS=handshake-on-DCD, INFLO=input-halted, OUTFLO=output-halted}.

OUTPUT GATE (HardCheck, called before every transmit): read RR0 (the SCC status: DCD, DSR/CTS, TxRDY). Compute readiness: TxRDY must be set; if DSRHS, the DSR/CTS line must be asserted; if DCDHS, the DCD line must be asserted. Carry-set = go. As a SIDE EFFECT it updates OUTFLO in SERMODE2 to reflect the current line state (so the rest of the driver knows output is throttled) WITHOUT being confused by TxRDY alone (TxRDY toggles every char; the handshake lines are the real throttle). Additionally, software XON/XOFF: when an XOFF is received, set WAITX (halt output); an XON clears it -- the transmit loop checks WAITX and stalls.

INPUT HANDSHAKE (ChgHS, called from the Rx ISR at the queue watermark): given a desired direction (C=1 halt input / C=0 resume), and only if it actually changes INFLO (idempotent): flip INFLO. If hardware handshake (DSRHS), toggle the DTR bit in WR5 and re-write WR5 (drop DTR to tell the peer to stop). If software handshake (X), send an XOFF (to halt) or XON (to resume) out the SCC, waiting for TxRDY first and clearing the resulting Tx interrupt.

SOFTWARE XON/XOFF detect (GetData): an incoming byte equal to XON clears WAITX (resume output); equal to XOFF sets WAITX (halt output); either is EATEN (not delivered to the app). A non-flow byte with the one-byte-buffer mechanism (FlagOBB) is stashed so a peeked XON/XOFF is not lost.

## DATA MODEL

- FLAGS: {ECHO, GENLF, X (XON/XOFF en), KEY, MASKLF, DSRHS, WAITX, COMM}.
- SERMODE2: {NFLAG, BFRNG, DCDHS, CHRBUF, CRSTUFF, INFLO, OUTFLO, BRP}.
- RR0 status bits: TxRDY (bit2), DCD (bit3), DSR/CTS (bit5) -- the EOR #$2C in HardCheck flips their sense to test 'asserted'.
- XON ($11/$91) / XOFF ($13/$93) characters.

## INVARIANTS

- output readiness = TxRDY AND (not DSRHS OR DSR-asserted) AND (not DCDHS OR DCD-asserted) -- the handshake lines are AND-gated only when their enable bit is set (an unhandshaked line never blocks).
- OUTFLO is updated from the handshake-line state, NOT from TxRDY (which oscillates) -- the throttle reflects the slow signal, not the fast one (the comment 'The outflow bit is NOT changed due to the Tx ready line' is the load-bearing distinction).
- ChgHS is IDEMPOTENT: it only acts if the requested INFLO differs from the current -- re-asserting an already-asserted halt does nothing (no duplicate XOFF, no DTR glitch).
- the input handshake is asserted at the queue's 1/4-from-full watermark (the DeQueue/EnQueue V flag) -- BEFORE the buffer overflows, giving the peer time to stop (back-pressure before loss).
- a received XON/XOFF is EATEN (never delivered) and toggles WAITX; the one-byte buffer (FlagOBB/CHRBUF) preserves a real char that had to be peeked to check for XON/XOFF.
- in AppleTalk mode the SCC flow path is bypassed (output goes to ATOut, no XON/XOFF stop).

## EVIDENCE

HardCheck: getstat / eor #$2C / the DSRHS test (`bit #DSRHSMask`/`bit #%00100000`/HCNoGo), the DCDHS test (`bit #DCDHSMask`/`bit #%00001000`), the TxRDY test (`bit #%00000100`), and the OUTFLO update (`lda sermode2 / and #OutFloMask~ / bcs hcout / ora #OutFloMask`). ChgHS: the `eor sermode2 / and #InFloMask / beq donothin` idempotence; the DTR flip (`lda WR5 / eor #$80 / WriteSCC`); the XON/XOFF send (`bcs ch4 / lda #NewXOff : NewXOn / sta SCCData`). GetData: `cpy #xon / and #WaitXMask~ / bra gdeat` and `cpy #xoff / ora #WaitXMask`. FlagOBB stashes the peeked char + sets CHRBUF.

## PROVENANCE

GS/OS 6.0.1 IIgs Serial Firmware (serialdrvr.aii HardCheck/ChgHS/GetData) -- Michael Askins (MSA); Apple 1986-87 (the 23-Apr-86 DCD-option handshake bug fix; the 13-Jan-87 XON/XOFF status fix). occ.1. MODE-S; no code copied.

## IMPL (LAYER 2) -- ON DEMAND

spec-only first: a flow_control_arbiter that exposes outputReady(status,flags)->bool (+ updates the throttle flag) and setInputFlow(halt,flags) (idempotent; emits DTR or XON/XOFF) + onRxByte detecting XON/XOFF; pairs with ring_buffer_queue's watermark. A general back-pressure model any buffered serial transport reuses.
