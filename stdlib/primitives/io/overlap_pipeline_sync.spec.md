# prim.io.overlap_pipeline_sync — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.io.overlap_pipeline_sync`
**TAGS:** `{level: kernel, form: asm}`  **DOMAIN:** `io/`

> MODE-S owned-redrawn distillation (GS/OS 6.0.1). No Apple code copied.

## LAYER-1 CANONICAL SPEC

**ALGORITHM (language-neutral, owned-redrawn).** Two cooperating processors PIPELINE a buffer transfer so the
producer (host filling a 512-byte block into the card window) and the consumer (card nibblizing+checksumming
that block to write to disk) run CONCURRENTLY rather than serially, meeting at a mid-buffer rendezvous governed
by a `syncflag` state cell. The card's write-prep (`WrtPrep512`) does NOT wait for the whole block: it watches
`syncflag` transition $C0 (host started page 1) → $C1 (page-1 done) → $D0 (host all-done), and processes the
first half as soon as it is available, then crosses the page boundary ONLY when `syncflag` says the data is
there. A **tuned headstart margin** (the `ldy #200` ≈ 500µs delay, explicitly commented "DON'T MESS WITH THE
ldy #CONSTANT" / "Slave headstart = 385µs and host margin should be no more than half the slave head start")
keeps the card from overrunning the host. If the host fails to deliver in time, the card RESTARTS the prep from
a saved buffer pointer (`rePrepCnt`/`r2`). The host signals each half-completion by writing `syncflag` from
inside its window-copy loop (`inc h_syncflag` at the page-1 boundary, `$D0` at the end).

**DATA MODEL.** `syncflag` ($C0=started / $C1=page1-done / $D0=all-done / $11=restart-mid); `rePrepCnt` (saved
prep count for restart); `r0`/`r2` (the two interleaved nibble-buffer pointers); the `ldy #200` headstart
constant; the host's `h_syncflag` window alias.

**INVARIANTS.**
- the producer must NOT let the consumer cross a page boundary before the data for that page is present — the
  `syncflag` gate is checked at each page wrap; crossing early reads stale bytes.
- the headstart margin is TUNED (slave headstart 385µs, host margin ≤ half of that) — it is part of the spec,
  not a free parameter; the load-bearing comment forbids changing the constant.
- the carry flag is LOAD-BEARING through the sync checks ("DONT CHANGE THE CARRY BOYS!") — the checksum
  accumulation carry must survive the syncflag poll.
- on host-late, the card restarts prep from a saved pointer rather than corrupting the buffer (graceful
  re-sync, not abort).
- the overlap is an OPTIMIZATION gated on host==IIgs + GCR + 512-byte (not 524/MFM/testwrite) — the device
  falls back to wait-for-whole-block otherwise (`dec syncflag` decision in DoWrite).

**EVIDENCE.** ReadWriteData.aii `WrtPrep512` (`@15..@nosync` the syncflag $C0/$C1/$D0 rendezvous, the `ldy #200`
margin with its load-bearing comment, the `@restart`/`@reDo` re-sync, the "DONT CHANGE THE CARRY" notes);
ReadWriteBoot.aii `DoWrite` (`@nosync`/`dec syncflag` — the IIgs+GCR+512 gate, `@overlapWP` overlap path);
Host.aii `LdWrBlk` (host: `inc h_syncflag` mid-copy, `$D0` at end).

## PROVENANCE
John O. Arkley (JOA, card firmware 1991) + Todd Rudin (checksum.c + self-test 1991); disk-codec layer inherits SmartPort/AD3.5 lineage (M.Askins, R.Montagne, G.A.); (C) Apple 1991. MODE-S owned-redrawn, no Apple code copied. occ. 1.
