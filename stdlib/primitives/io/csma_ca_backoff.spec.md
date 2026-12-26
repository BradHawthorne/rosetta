# prim.io.csma_ca_backoff - CANONICAL SPEC (structural / media-access arbitration)

TAGS: {level: structural, form: asm}  DOMAIN: io/

OWNED - NO APPLE CODE COPIED.

## ALGORITHM (language-neutral)
Arbitrate access to a SHARED half-duplex broadcast medium so multiple stations can transmit with minimal collision -- CSMA/CA with an ADAPTIVE exponential backoff driven by recent collision/defer history. Before transmitting a frame:

1. ADAPT THE BACKOFF from history. Keep two 8-bit shift-registers, one of recent COLLISIONS and one of recent DEFERS (1 bit per past transmission attempt). Count the set bits in the collision history; if >=2 collisions in the last 8, the medium is congested -> grow the backoff mask (gBackOff = gBackOff*2+1, i.e. one more bit of random range) and clear the collision history. Otherwise count the defer history; if <2 defers, the medium is quiet -> shrink the backoff (gBackOff = gBackOff/2) and reset the defer history to all-ones. Copy the adapted global backoff to a per-attempt local copy. Age both histories one bit (shift left).
2. WAIT FOR A FREE LINE. Set a max-defer and max-collision retry budget. Loop: sense the carrier (see line-sense below) for a free window; if the line stays busy past a long timeout (TWLFree, ~30ms), the receiver is presumed stuck -> re-arm it and retry. When the line is free, wait an inter-dialog gap (a fixed ~400us) re-checking for busy; if busy during the gap, DEFER (record a defer-history bit, decrement the defer budget, retry).
3. RANDOM BACKOFF. Draw a random number, mask it with the local backoff (so the wait grows with congestion), cap it (here max 15 units), and wait that many ~100us intervals while re-sensing busy. If the line goes busy during the backoff, DEFER.
4. TRANSMIT + CONFIRM. With interrupts off, send the request (an RTS frame, or an address-probe Enq). For a DIRECTED frame, wait for the peer's clear-to-send (CTS); if it arrives, send the data; if not, treat as a probable COLLISION (record a collision-history bit, double the local backoff, decrement the collision budget, retry from step 2). For a BROADCAST frame, don't expect a CTS -- just send after a short line-busy re-check. If the collision budget hits zero -> RetryError (excess collisions); if the defer budget hits zero -> RetryError (excess defers).

LINE SENSE without a dedicated carrier-detect pin: repurpose a hardware MOVEMENT/activity COUNTER (here the Mega-II mouse-position counter) as a line-activity detector -- clear it, wait ~a bit-time, read it; nonzero => activity on the line => busy. This is the clever substrate trick: an unrelated edge-counting register becomes the carrier-sense.

## DATA MODEL
- two 8-bit history shift-registers (collisions, defers), 1 bit per past attempt.
- gBackOff (global adaptive mask) + a per-attempt local copy; the random source (a seed-based LCG).
- retry budgets: max collisions, max defers (here 32 each).
- timing: the free-line timeout, the inter-dialog gap, the backoff interval, the bit-time line-sense window (all calibrated waits).
- the line-activity counter (the repurposed movement counter) + which channel's counter.

## INVARIANTS
- BACKOFF ADAPTS TO HISTORY, NOT JUST THE LAST EVENT: the grow/shrink decision is on the COUNT of set bits in the 8-attempt window (>=2 collisions grow, <2 defers shrink), so the backoff tracks sustained congestion, not a single event. Aging (shift-left) each attempt bounds the window.
- DEFER AND COLLISION ARE DISTINCT, SEPARATELY BUDGETED: a DEFER (line busy before we transmit) and a COLLISION (we transmitted but got no CTS) have separate histories and separate retry budgets; conflating them mis-tunes the backoff.
- SENSE THE CARRIER VIA THE MOVEMENT COUNTER: clear the activity counter, wait one bit-time, read -- nonzero = busy. The counter must be ARMED (mouseMode bit) before use. This is the carrier-detect substitute on hardware lacking a CD line.
- INTERRUPTS OFF FROM RTS THROUGH THE DATA SEND: once the line is won and the RTS goes out, the transmit must not be interrupted (sei) or the inter-frame timing breaks and the peer's CTS window is missed.
- BROADCAST EXPECTS NO CTS: a broadcast (dest = all-ones) skips the CTS wait; a directed frame requires it. Waiting for a CTS on a broadcast hangs.
- A STUCK LINE IS RE-ARMED, NOT SPUN ON: if the free-line wait exceeds its long timeout the receiver is presumed wedged and RecvInit'd before retrying -- the engine self-heals rather than livelocking.
- THE RANDOM BACKOFF IS MASKED BY THE LOCAL COPY AND CAPPED: random & localBackoff, then capped at the max units, so the worst-case wait is bounded even under maximum congestion.

## EVIDENCE
XmitPacket (lap_includes.aii): `lda colHist/jsr BitCount/bcc AdjBk2/beq AdjBk2 ... rol gBackOff/stz colHist` (>=2 cols -> grow); `lda defHist/jsr BitCount/bcs AdjBk3/lsr gBackOff` (<2 defers -> shrink); `asl defHist/asl colHist` (age). BitCount counts set bits and `cpy #2`. WLineBusy clears `|0,x` (the mouse counter), `jsr RTSAddr` (bit-time), re-reads; nonzero -> `sec`/busy. The line-free wait is `ldy #TWLFree ... jsr RecvInit/bra CDSPktWait` on timeout. `ldy #4/jsr WLineBusy/bcs CDSPktWait` is the inter-dialog gap. `lda seed+1/and lBackOff/and #$f` is the masked+capped random backoff. `sei` precedes the RTS; `jsr XmitLAP/lda dest/inc A/beq JustWait` (broadcast skips CTS); `jsr RecvPacket/lda gotCTS/bne TransPkt` else `Collision: rol lBackOff/dec colTries`. `Defer: tsb defHist/dec defTries`. `lda #1/tsb mouseMode` arms the counter.

## PROVENANCE
Ed Lai + Greg Seitz (DDP/aptalk), Greg Seitz (ATP/dispatcher/list-mgr), Peter Richert + Greg Seitz (LAP), Tom Hauser (TGH RevD ROM); (c) Apple 1986-1991. AppleTalk Tool Set #16. MODE-S owned-redrawn. occ. 1.
