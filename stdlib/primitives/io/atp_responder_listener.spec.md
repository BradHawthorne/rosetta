# prim.io.atp_responder_listener — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.io.atp_responder_listener`
**TAGS:** `{level: manager, form: spec-only}`  **DOMAIN:** `io/`

> Owned-redrawn distillation (GS/OS 6.0.1 SetupFiles). No Apple code copied.

**TAGS:** `{level: manager, form: spec-only}` · domain `io`
**improvement:** none (faithful protocol responder).
**compat_tier:** gsos-internal

**LAYER-1 CANONICAL SPEC.** OWNED — NO APPLE CODE COPIED. A long-lived **ATP responder loop** that answers
network info-probe requests (the IIgs "Snitch", answering the Mac `Inter•Poll` admin tool). The reusable shape:

- **Arm once**: OpenATPSocket → store the assigned socket number into ALL the call blocks (RegisterName, GetReq,
  SendResp, RelATPCB), then issue an **asynchronous** `GetATPRequest` whose completion vector is the listener.
- **On each request (the completion routine `ATPComplete`)**: check the request result (ignore $102 timeout-ish);
  **match the command byte** in the ATP user-bytes — if it is the expected command (here `==1`), build and
  `SendATPResponse`; if NOT, issue a `RelATPCB` (release-control-block) for the foreign packet so the transaction
  is cleanly abandoned. EITHER way, **re-queue** a fresh `GetATPRequest` so the listener stays armed (the early
  0.13A fix: a non-matching command used to forget to re-queue → the responder went deaf).
- **Build the response packet** (`BuildPacket`): assemble the info payload (here: AppleTalk ROM version, P16/GS-OS
  version string with a prototype-bit `'P'` marker, OS-loaded name, the currently-selected network printer name,
  the AppleShare FST version) into a fixed BDS-described response.

**INVARIANTS (full):**
- (i1) **Always re-queue the GetATPRequest** — every exit path (matched, ignored, error) re-arms the listener;
  a path that forgets makes the responder permanently deaf (the 0.13A bug).
- (i2) **Foreign packets are RELEASED, not just ignored** — a command ≠ the expected one gets a `RelATPCB` to the
  source TID so the requester's transaction does not hang.
- (i3) **The completion vector is patched into the call block at runtime** — the GetInfo completion vector is read
  once and stored into RegCompl / ATPDone (the `nop`-overlay self-patch); the completion routine runs in
  AppleTalk's async/interrupt context (phb/phk/plb to set its own bank).
- (i4) **Match on the ATP user-bytes command field**, not on packet length — the discriminator is the
  `FromUBytes+3 == 1` test.
- (i5) **Version fields are formatted for the probe's display convention** — the P16 version → a packed byte
  (`102B → $12`), the FST version → "2.01" ASCII, because Inter•Poll wants byte/short version strings.

**LAYER-2 impl `{manager, spec-only}`** — `io/atp_responder_listener.spec.md`. CROSS-REF: the
`atp_windowed_transaction` / `tb.appletalk` ATP entries — the RESPONDER role
(server side, re-queue, foreign-release) is distinct from the windowed *transaction* (client side); these are
kept as distinct primitives.

**PROVENANCE:** Tim Harrington (TGH, 1988) + Mark S. Day (MSD, 1989-91), Apple 1988-1991.

---

## PROVENANCE
SetupFiles - Branche/Turner/Harrington/Day/Seitz (Apple 1986-92). Owned-redrawn. occ. 1.
