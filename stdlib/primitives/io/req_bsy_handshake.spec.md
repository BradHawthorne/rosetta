# prim.io.req_bsy_handshake — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.io.req_bsy_handshake`
**TAGS:** `{level: kernel, form: asm}`  **DOMAIN:** `io/`

> MODE-S owned-redrawn distillation (GS/OS 6.0.1 SmartPort firmware). No Apple code copied.

## LAYER-1 CANONICAL SPEC

**ALGORITHM.** A two-wire request/busy handshake over the IWM for a half-duplex packet link. The host
asserts **REQ** to signal "ready"; the device asserts **/BSY** to signal "ready/done". Bytes move in
"slow mode" (32 IWM cycles/byte) where the IWM's write-handshake bit (L6) and the read-valid bit gate
each byte: WRITE one byte = spin on `BIT l6clr` until handshake ready, then `STA l6set` (the byte);
READ one byte = spin on `LDA l6clr` until the valid bit, returning A with the bank restored. Send: wait
/BSY low (timeout BSYTO1≈.55ms) → raise REQ → stream sync+preamble+packet → wait /BSY (ack, timeout
BSYTO2≈.12ms) → lower REQ. Receive: prep sense mode → wait /BSY high (with periodic OpenWndw to keep a
sleepy device awake) → raise REQ → spin for PACKETBEG (timeout) → stream in → wait /BSY low → lower REQ.
Each direction has retry/timeout wrappers (`SendPile` 1000×, `RecPack`/data 5×) with a CommReset
(AssignID) on exhaustion. The CPU is throttled to 1 MHz (`AND #$7F` on CYAREG) during busy-polling so the
timeout loop counts real time, then restored.

**DATA MODEL.** IWM soft-switch family at `IWM=$C080` (REQCLR/REQSET=+0/+1, CA1/CA2 +2..+5, LSTRB +6/+7,
MON +8/+9, ENABLE1/2 +10/+11, L6CLR/L6SET +12/+13, L7CLR/L7SET +14/+15), indexed by slot*16 in X and
accessed in bank $E1 (`SetBankE1`); timeouts BSYTO1/BSYTO2/STATMTO; retry counts RC1=1000/RC2=5;
error0 bits NOANSWER/NOMARK/WASRESET/BYTECMP/CSUMERR/NOPACKEND/BUSHOG.

**INVARIANTS.**
- I/O register access is in DATA BANK $E1 (the IIgs I/O bank); the code brackets every burst with
  `SetBankE1` … `PHK/PLB` (back to $FF). Mismatched bank = wrong address space = garbage.
- the CPU is slowed to 1 MHz around any timeout-counted busy poll, then restored (so a fast-mode IIgs
  doesn't blow the byte-cell timing or miscount the timeout) — the CYAREG save/AND #$7F/restore bracket.
- branches in the byte loops MUST NOT cross page boundaries (each is marked in source) — page-cross cycles
  desync the 32-cycle byte cell.
- REQ is raised before the first byte and lowered after the last, in BOTH directions (the handshake frame).
- on a handshake timeout the routine returns carry-SET + an error0 code; the retry wrapper re-sends/re-
  receives, and on exhaustion issues a CommReset to re-sync the bus.

**EVIDENCE.** SendOnePack and ReceivePack are mirror images of the same REQ//BSY frame; WritIWM/RdIWM are
the shared byte primitives; the 1 MHz throttle appears at every busy poll (UBSY1, SD9, OneMS). Dated:
17-Mar-85 MSA "Remove WRREQ while waiting for motor TO", 20-Mar-85 "Retransmit implemented (RecPack) /
Add send data packet retries (5)". The OpenWndw note "Liron gets sleepy if away too long" documents the
device-keepalive invariant.

**PROVENANCE.** GS/OS 6.0.1 SmartPort `smartdrvr.aii` SendOnePack/ReceivePack/WritIWM/RdIWM/SendByte/
OneMS + `equates.aii` IWM map (Michael Askins 1985, Ray Montagne). occ. 1. MODE-S, owned-redrawn.

## LAYER-2 IMPL — `io/req_bsy_handshake.macros.asm` (asm; on demand)
`_IWMWriteByte`/`_IWMReadByte` (the L6 handshake spin) + `_ReqFrame{Open,Close}` + `_SlowPoll` (the 1 MHz
throttle bracket) + `_SetBankE1`. Cycle-counted; the page-no-straddle constraint is a link assertion.

## PROVENANCE
GS/OS 6.0.1 (owned-redrawn distillation; no Apple code copied). occ. 1.
