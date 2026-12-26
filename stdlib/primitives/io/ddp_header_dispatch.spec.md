# prim.io.ddp_header_dispatch — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.io.ddp_header_dispatch`
**TAGS:** `{level: manager, form: spec-only}`  **DOMAIN:** `io/`

> MODE-S owned-redrawn distillation (GS/OS 6.0.1). No Apple code copied.

`prim.io.ddp_header_dispatch` — DDP short/long datagram header build + receive demux

**TAGS:** `{level: manager, form: spec-only}` · domain `io`
**improvement:** bugfix-encoded (the maxDDPp1=600-not-587 ROM-2 patch + the 7-Oct-91 $FFFF-end-of-WDS overflow fix)

**LAYER-1 CANONICAL SPEC.** OWNED — NO APPLE CODE COPIED. The Datagram Delivery Protocol layer: it chooses and
builds the **short** (5-byte) or **long** (13-byte) DDP header on transmit, and on receive **canonicalizes** every
packet to long form before demuxing it to a socket listener. This is the deferred "short/long header dispatch" gap.

- **Transmit header choice** (`DoWrtDDP`): if the destination network number is 0 (local) OR equals our own
  network, build a **short** header — length(10b) + dest-socket + src-socket + DDP-type, LAP type byte = 1, and
  NEVER checksum a short packet. Otherwise build a **long** header — length + DDP-checksum(16b) + dest-net +
  src-net + dest-node + src-node + dest-socket + src-socket + DDP-type, LAP type byte = 2; the destination MAC is
  the bridge node if we have one, else the (same-net) destination node; if neither net-number nor bridge is known,
  fail `nobridge`.
- **Scatter-gather length** (`wddp_4` loop over the WDS): sum the data-fragment lengths from the write-data
  structure (a list of `(len, addr)` entries terminated by a `$FFFF` length), accumulate into the header length
  field (big-endian), enforce the per-form max (`maxDDPps=592` short / `maxDDPp1=600` long), and (long only)
  fold each fragment into the running checksum.
- **Receive demux** (`ShortDDP`/`LongDDP`): first `checkLength` (the header's claimed length, masked to 10 bits,
  must equal the LAP-reported buffer length). `ShortDDP` reads the 5-byte header then **promotes** it to the
  13-byte long layout in place (zero net numbers, copy src/dst node from the LAP header, zero the checksum).
  `LongDDP` reads the 13-byte header, verifies the checksum if present, filters by net number (0 or our net),
  accepts if addressed to our node OR broadcast ($FF), then looks up the destination socket in the listener table
  and tail-calls its handler; socket 0 is never deliverable; no listener ⇒ discard.

**INVARIANTS (full):**
- (i1) AppleTalk is **big-endian** ("opposite of 6502 convention"): every multi-byte header field is byte-swapped
  (`XBA`) on store/load. The 10-bit length lives in the low 10 bits of a big-endian 16-bit field.
- (i2) Short DDP is **never** checksummed (no net numbers to protect); long DDP checksum is optional (0 = absent).
- (i3) The DDP checksum, when computed, is **never stored as 0** — a computed 0 is substituted with $FFFF (0 is
  reserved to mean "no checksum"). [see `rotate_add_datagram_checksum`.]
- (i4) Receive canonicalization: ALL accepted packets are converted to long form before the socket listener runs,
  so a listener only ever parses one header layout. [Design note in `looklist`.]
- (i5) `checkLength` rejects any packet whose LAP length ≠ the DDP-claimed length (truncation/corruption guard).
- (i6) maxDDP is 600 (long) / 592 (short); the original ROM had a bad 587 constant — patched. [ROM-2 fix.]
- (i7) `$FFFF` is the WDS terminator AND the "too large" sentinel; the 7-Oct-91 fix added the explicit overflow
  check (BCS @toobig) so a length-field overflow no longer leaks past as a bogus end-of-list.

**EVIDENCE:** `ApTalk.aii` — `DDPWrite`/`DoWrtDDP` (wrtshort/wrtlong), `ShortDDP`/`LongDDP`/`checkLength`,
`calcchksum`. Constants `DDPShort=1 DDPLong=2 maxDDPps=592 maxDDPp1=600`; header offsets sd*/ld*.

**LAYER-2 (impl form):** `asm` 65816 kernel (header field packing + the byte-swap convention); spec-only until
built. install: `wrap-forward` over the LAP write.

**Relevance:** the datagram-format contract for any AppleTalk interop; the long-header
net/node routing fields are what a bridge would rewrite.

---

## PROVENANCE
GS/OS 6.0.1 gsos.drv.atrom (owned-redrawn, no Apple code copied). occ. 1.
