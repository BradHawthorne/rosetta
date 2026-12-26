# prim.io.shadow_ram_reachability — CANONICAL SPEC (fast/slow + bank-span buffer test before direct memory write)

**CANONICAL PRIMITIVE:** `prim.io.shadow_ram_reachability`
**TAGS:** `{level: kernel, form: spec-only}`  **DOMAIN:** `io/`

> MODE-S source-input distillation of the GS/OS 6.0.1 AppleDisk-3.5 driver (FastBufr / the ChkPgSlow detail).
> Owned-redrawn. Before a cycle-critical direct read writes a user buffer, it tests whether that buffer is in
> FAST RAM and does not span a bank boundary — because the real-time GCR loop cannot tolerate shadow-RAM stalls
> or a bank carry. No byte-copy.

## ALGORITHM (language-neutral, owned-redrawn)

The direct-read inner loop (gcr_decode_6and2) must store each decoded byte within one bit-cell. Two memory
conditions break that: (a) SHADOWED bank-0/1 RAM (slow when the IIgs shadows text/hires for the video side), and
(b) a buffer that STRADDLES a bank boundary (the indexed store `[ptr],Y` can't carry across banks). FastBufr
classifies the destination:

- banks $02..$DF and $E2..$FF: always FAST.
- banks $E0/$E1: always SLOW (the video/IO banks).
- banks $00/$01: read the SHADOW register ($E0C035) masked to its shadow bits; the pattern says whether
  text/hires/aux are shadowed. A buffer above the shadowed region (e.g. above txtpg2, page >= $0C) is fast; below
  it may be shadowed (slow). The full ChkPgSlow detail decodes page-by-page (txtpg, hires1/2, $6000-9FFF aux,
  etc.) against the shadow bits.

Result: DRswtch = $FF (fast, safe for direct read) or $00 (slow/spanned -> use the slow path that tolerates it).

## DATA MODEL

drvr_buf_ptr (the candidate buffer), the SHADOW register ($E0C035) shadow bits, drswtch (the verdict). The
page/bank decode tables are the shadow-region map.

## INVARIANTS

- the real-time path requires FAST, non-bank-spanning memory; the test GATES the optimization (slow buffers take
  the tolerant path, never break the fast loop).
- bank $E0/$E1 is always slow; $02..$DF/$E2..$FF always fast; $00/$01 depends on live shadow bits.
- a bank-spanning buffer is treated as slow (the indexed store can't carry across banks).
- the shadow state is READ LIVE (the user may have shadowing on) — the test is dynamic, not a compile-time
  assumption.

## EVIDENCE

FASTBUFR in AD3.5.read; the (conditionally-assembled) ChkPgSlow page decoder beside it; drswtch in AD3.5.data;
the gate at multi_blkrd (@05) before the direct-read path. The shadow register decode is explicit.

## PROVENANCE

GS/OS 6.0.1 AppleDisk-3.5 driver FastBufr — JOA (with the direct-read multi-block path 2/89). (C) Apple 1989.
occ. 1 in this piece. MODE-S; no Apple code copied.

## IMPL (LAYER 2) — ON DEMAND

asm: a `_buffer_is_fast ptr -> carry` test parameterized by the shadow-bit map; the gate-the-real-time-path-on-
memory-class technique is the reusable idiom. Reusable beyond the disk loop: any DMA-style or cycle-critical
target must pass an equivalent reachability/shadow test before writing a user buffer directly.
