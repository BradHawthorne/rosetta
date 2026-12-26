# prim.io.lap_csma_link_arbitration — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.io.lap_csma_link_arbitration`
**TAGS:** `{level: manager, form: spec-only}`  **DOMAIN:** `io/`

> MODE-S owned-redrawn distillation (GS/OS 6.0.1). No Apple code copied.

`prim.io.lap_csma_link_arbitration` — the RTS/CTS directed-transmission link handshake

**TAGS:** `{level: manager, form: spec-only}` · domain `io`
**improvement:** none (faithful protocol; the timing fixes are folded as invariants)

**LAYER-1 CANONICAL SPEC.** OWNED — NO APPLE CODE COPIED. The LocalTalk **link-access dialogue** that sits ON TOP
of the raw SDLC frame engine (`sdlc_scc_frame_engine`) and the deferral/backoff carrier-sense (`csma_ca_backoff`),
and BELOW the datagram layer. A directed unicast is a four-frame dialogue; a broadcast is two frames; node-address
acquisition is an enquiry probe.

- **Directed send** (`XmitPacket` → `XmitLAP` RTS): once the line is won (carrier-sense + random backoff in
  `csma_ca_backoff`), send a 3-byte **RTS** control frame `(dest, src, type=$84)`, then wait up to one
  inter-frame-gap (200µs nominal, 400µs tolerated) to **receive a CTS** `(type=$85)` addressed back. On CTS,
  immediately transmit the data frame (no fresh arbitration — the RTS/CTS reserved the line). No CTS ⇒ treat as a
  collision: set a collision-history bit, double the local backoff, retry until the collision-try counter is
  exhausted (then `RetryErr`).
- **Broadcast send**: send the RTS to node $FF, do NOT expect a CTS, wait a short fixed gap (~50µs measured-tuned,
  nominally 200µs) re-checking line-busy, then send the data frame.
- **Receive responder (the RTS→CTS half — the DEFERRED gap)**: in the packet ISR, on a received **RTS** addressed
  to us with a non-empty receive buffer available: mark `needData`, and if unicast send a **CTS** back to the
  RTS's source (via the no-resync fast transmit), then receive the following data frame; if the RTS was a
  broadcast, just arm the receiver for the broadcast data frame. On a received **Enq** (`$81`): reply with an
  **Ack** (`$82`) to the source — this is how another node detects that OUR address is taken.
- **Node-address acquisition** (`TryNode`/`NNTryNode` — the AARP analogue): pick a candidate node number (server
  range $80-$FE vs workstation $01-$7E), send N **Enq** frames TO that address; if ANY Ack/activity comes back
  (`addrUsed`), the node is taken — advance to the next candidate (wrapping within the valid range, skipping $00,
  $FF, and the server/workstation boundary); if silent after maxtries (large for servers, small for clients), claim
  it and persist the node number to battery RAM (`WriteBParam`).

**INVARIANTS (full):**
- (i1) RTS and CTS are **3-byte** LAP control frames; their `type` high bit is SET ($84/$85/$81/$82 all ≥ $80) —
  the ISR uses `BMI` on the type byte to distinguish a control frame from a data frame.
- (i2) The CTS-reply transmit MUST use the **no-sync-pulse** fast path (`fXmitLAP`) — a full re-arbitration here
  would blow the 200µs max inter-frame gap (the source's measured worst case is 202µs at 1MHz; cf. the timing note).
- (i3) A CTS is only sent if there is a **write buffer available** (`curOffset ≠ 0`); otherwise the RTS is dropped
  (we cannot accept the data, so do not invite it). [GWS 2/10/88 fix.]
- (i4) Address-claim Enq retries: server addresses use a larger maxtries than workstation addresses (a server's
  silence must be more certain); the scan never lands on $00, $FF, or crosses the $80 server boundary illegally.
- (i5) A successful claim sets `addrValid`; until `addrValid` is set, ALL received data frames are dropped (an
  un-addressed node must not deliver). [BCast path in `PacketIRQ`.]
- (i6) The whole dialogue runs with interrupts masked around the SCC accesses (the SCC register pointer is shared
  global state); the node-claim Enq loop re-checks `addrUsed` after each probe.

**EVIDENCE:** `lap_includes.aii` — `PacketIRQ` (the RTS/CTS/Enq receive responder), `XmitPacket` (DoEnq/RTS
selection, ChkCTS, Collision), `TryNode`/`NNTryNode` (claim), `fXmitLAP` (no-sync reply). LAP constants
`LAPEnq=$81 LAPAck=$82 LAPRTS=$84 LAPCTS=$85 Broadcast=$FF`.

**LAYER-2 (impl form):** `asm` 65816 kernel (the arbitration is cycle-coupled to the SCC and the speed register);
spec-only until built. install: `wrap-forward` (sits atop the owned sdlc/csma kernels).

**Interoperability note:** this is the **LocalTalk link-access-protocol floor** — the link-access dialogue any
LocalTalk-compatible interface must speak (or bridge) to interoperate with a legacy LocalTalk segment. The RTS/CTS
reserve + the 200µs IFG budget are the timing contract any LocalTalk PHY must honor.

---

## PROVENANCE
GS/OS 6.0.1 gsos.drv.atrom (owned-redrawn, no Apple code copied). occ. 1.
