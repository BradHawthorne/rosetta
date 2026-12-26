# prim.io.rtmp_bridge_aging — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.io.rtmp_bridge_aging`
**TAGS:** `{level: structural, form: spec-only}`  **DOMAIN:** `io/`

> MODE-S owned-redrawn distillation (GS/OS 6.0.1). No Apple code copied.

`prim.io.rtmp_bridge_aging` — the RTMP router-discovery + bridge-info aging timer

**TAGS:** `{level: structural, form: spec-only}` · domain `io`
**improvement:** none

**LAYER-1 CANONICAL SPEC.** OWNED — NO APPLE CODE COPIED. The Routing Table Maintenance Protocol *stub* a
non-router node needs: learn this node's network number + the local bridge (router) address from received RTMP data
packets, and AGE that knowledge out if no RTMP packet arrives within a timeout.

- `RTMPlisten` (a DDP type-1 socket listener): on a valid RTMP packet, update `thisnet` (our network number) and
  `abridge` (the bridge node to send off-net packets to), and (re)load a 180-second aging timer; if no aging timer
  is installed yet, install one via the ATP quarter-second scheduler (`InstTimCmd`).
- `RTMPTimer` (the aging expiry): when the timer expires, clear `abridge` (the bridge is presumed gone — off-net
  sends now fail `nobridge` until a fresh RTMP packet re-learns it) and clear the timer command.

**INVARIANTS (full):**
- (i1) The aging timeout is 4×180 quarter-seconds = 180 s; it is generously long ("we need 180 s since interrupts
  get turned off so much").
- (i2) `thisnet` 0 = "no network number known" → DDP builds short headers and cannot route off-net; once RTMP
  supplies a non-zero `thisnet` + a bridge, long-header off-net routing is enabled (ties to `ddp_header_dispatch`).
- (i3) The bridge-bit gate (`bridgebit == 8`) qualifies a packet as a real RTMP-data update before it is trusted.
- (i4) Only ONE aging timer is installed (re-arm in place; don't stack timers).

**EVIDENCE:** `ApTalk.aii` — `RTMPlisten`, `RTMPTimer`; `thisnet`/`abridge`/`RTMPTmCmd`/`RTMPTmTimer`.

**LAYER-2 (impl form):** `spec-only` (a small structural state machine + a scheduler timer). install: `wrap-forward`.

**Relevance:** the off-net routing/bridge model any AppleTalk bridge implementation would follow.

---

## PROVENANCE
GS/OS 6.0.1 gsos.drv.atrom (owned-redrawn, no Apple code copied). occ. 1.
