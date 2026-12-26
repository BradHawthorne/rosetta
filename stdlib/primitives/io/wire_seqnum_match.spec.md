# prim.io.wire_seqnum_match — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.io.wire_seqnum_match`
**TAGS:** `{level: structural, form: spec-only}`  **DOMAIN:** `io/`

> MODE-S owned-redrawn distillation (GS/OS 6.0.1). No Apple code copied.

## LAYER-1 CANONICAL SPEC

**ALGORITHM (language-neutral).** To detect duplicate/stale replies on an unreliable datagram link, each
request carries a monotonically-incrementing sequence number stored byte-swapped into 68000 (big-endian)
order on the wire (`xba`); on completion the reply's sequence field is compared (after `xba` back) to the
session's expected value, and a mismatch discards the packet (re-issues the listener) instead of acting on it.
Sequence wrap skips 0 (0 reserved as "old/unsequenced format"). This is the protocol-level dual of the
65xxx↔Mac byte-order convention: AppleTalk fields on the wire are big-endian; the IIgs is little-endian, so
every multi-byte wire field is `xba`-swapped at the boundary.

**DATA MODEL.** `srec_seqnum` per session; wire field `atprq_user+2` (big-endian via xba). PAP `inseq`/
`nextseq` for read/write streams, skipping 0 on wrap. The xba convention applies to net numbers, seqnums, and
counts.

**INVARIANTS.**
- The sequence increments per request and is stored big-endian (`xba`) on the wire; compared after swapping
  back. A mismatch DISCARDS (never acts on a stale reply).
- 0 is reserved (old format / unsequenced) — wrap from $FF skips to 1 (`bne seqok / inc`).
- The xba boundary swap is mandatory for EVERY multi-byte wire field (net number, seqnum, count) — a missed
  swap reads garbage.
- The expected value is per-session (per-stream for PAP read vs write).

**EVIDENCE.** ASP `setrequestbuf` (`inc seqnum / xba / sta atprq_user+2`), `grqcomp` (`cmp getrq_user+2 /
bne grqexitrel`); PAP `inseq`/`nextseq` with `inc / bne seqok / inc` wrap-skip-0; the `xba ;put in mac format`
comments throughout ZIP/PAP.

## PROVENANCE
Greg Seitz (gws, ATPatch/ASP/PAP/RPM/ZIP/PFI/ATStart 1986-87); Tim G.H. (TGH, GS/OS+ROM03 port); Mark S. Day (MSD, 6.0.x maint); par (LAP); JCM (PFI). PFI/FI filing layer = ParaMIS Corp, Thomas Eager 1986-87 (third-party-licensed, credited). (C) Apple/ParaMIS 1986-91. MODE-S owned-redrawn. occ. 1.
