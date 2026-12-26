# prim.io.packet_retry_comreset — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.io.packet_retry_comreset`
**TAGS:** `{level: manager, form: spec-only}`  **DOMAIN:** `io/`

> MODE-S owned-redrawn distillation (GS/OS 6.0.1). No Apple code copied.

## LAYER-1 CANONICAL SPEC

**ALGORITHM (language-neutral, owned-redrawn).** A reliable-delivery wrapper around a lossy packet link: send
(or receive) a packet, and on a handshake/timeout error RETRY a bounded number of times, escalating to a full
bus COM-RESET (re-enumerate device IDs) on exhaustion. `SendCmdPkt`: try once (in case a downstream device was
reset by an FDHD sense); on failure, `ComReset` (rebuild + broadcast an init packet that re-assigns CBUS IDs to
every device) then rebuild the command packet and retry up to 100×, ComReset again, retry again. `SendnPkts`/
`SendAPkts`: the retry COUNT scales INVERSELY with packet size (short packets retry up to 32×, big packets
fewer — `lsr` per 256 bytes — so the worst-case total time stays ~1s); short packets also insert a 5ms inter-
retry delay. `RecvPacket`: retry 5× normally, 60× while formatting (≈3 minutes). `ComReset` itself sends a
warm-reset AssignID to re-sync the whole chain.

**DATA MODEL.** `errcnt` (the retry counter), the size-scaled retry budget (`bytecounth`→`lsr` loop), the
ComReset→AssignID re-enumeration, the per-command-class retry policy (5 normal / 60 format / 32 short / 100
post-reset), the 5ms inter-retry delay.

**INVARIANTS.**
- retry budget scales INVERSELY with packet size so total worst-case time is bounded (~1s) regardless of size.
- the FIRST send tries once before any reset (a downstream device may have been reset by an unrelated FDHD
  sense — a single retry recovers it without a full ComReset).
- on retry exhaustion, escalate to ComReset (re-enumerate IDs) — recover the WHOLE bus, not just the packet.
- format operations get a much larger retry budget (60×, ~3 min) because formatting is slow and worth waiting
  for.
- short packets get an inter-retry delay (5ms) to let a busy device catch up; big packets don't (they're
  already slow).

**EVIDENCE.** SmartBuss.aii `SendCmdPkt`/`SendDataPkt`/`SendnPkts`/`SendAPkts`/`RecvPacket`/`ComReset`/
`AssignID`/`DoRemote`. The size-scaled `lsr a`/`dex` retry loop + the per-class `errcnt` presets.

## PROVENANCE
John O. Arkley (JOA, card firmware 1991) + Todd Rudin (checksum.c + self-test 1991); disk-codec layer inherits SmartPort/AD3.5 lineage (M.Askins, R.Montagne, G.A.); (C) Apple 1991. MODE-S owned-redrawn, no Apple code copied. occ. 1.
