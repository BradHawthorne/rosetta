# prim.io.gcr_track_format_writer -- CANONICAL SPEC (whole-track GCR format with self-sync-gap auto-tuning)

**CANONICAL PRIMITIVE:** `prim.io.gcr_track_format_writer`
**TAGS:** `{level: kernel, form: spec-only}`  **DOMAIN:** `io/`

> MODE-S source-input distillation of the GS/OS 6.0.1 AppleDisk5.25 driver (format_media + write_fmt_16 +
> format16 + wr_adr_16 + verify16). Owned-redrawn. Lays down a complete 16-sector GCR track of address+data
> fields and TUNES the inter-sector gap so the sectors fit one revolution with sector 0 at the track start.
> No byte-copy. Cycle-locked / page-aligned (depends on timing_critical_codegen).

## ALGORITHM (language-neutral, owned-redrawn)

Formatting writes a track that did not exist. The hard part is making 16 sectors + their gaps fit EXACTLY one
revolution despite drive-speed variation -- too-large gaps overflow the revolution (sector 0 drifts off the
start), too-small gaps leave no slack and risk a damaged spot landing on data.

1. **recalibrate + spin-up:** seek to track 0 (pretend track 80 then seek 0 forces a full recal), wait ~1s for
   the motor to reach speed (montimeh countdown). Default the volume to 254 if wildcard (DOS-3.3 convention).
2. **per-track write (write_fmt_16):** for the current track, write all 16 sectors in order, each = an ADDRESS
   field (wr_adr_16: self-sync nibbles, $D5 $AA $96 prologue, 4-and-4-encoded volume/track/sector + checksum,
   $DE $AA $EB epilogue) followed by a DATA field (format16: self-sync, $D5 $AA $AD prologue, 342 $96 'zero'
   nibbles = 256 zero bytes, checksum, $DE $AA $EB epilogue). The FIRST pass deliberately uses an OVERSIZE seam
   (128 sync nibbles before sector 0) to erase the entire track of any prior data.
3. **gap auto-tune (the distinctive loop):** after writing the track, read the first address field that comes
   around. If it is NOT sector 0, the gaps are too large (the track overran the revolution): DECREMENT the
   self-sync gap count `nsync` by 1, then locate sector 15 and rewrite the whole track so sector 0 realigns to
   roughly the same physical start. Repeat until sector 0 lands first OR nsync hits its floor ($0E) -> I/O error.
4. **bounds gate:** nsync must stay in [$0E,$1B]; outside that the drive speed is out of tolerance -> I/O error.
5. **precess-prevention:** a per-track retry counter (trkretry, default 3) caps rewrites, because extensive
   retries make the track PRECESS on successive writes -- which could slit a damaged media spot into an
   inter-sector gap (safe) or, without the cap, into data (unsafe). After rewriting, a controlled delay lets
   most of sector 15 pass so the rewrite re-aligns sector 0.
6. **verify:** read every sector's address+data field within ~2 revolutions, marking a found[] table; any
   unreadable/duplicate within the retry budget triggers another rewrite. All 16 found => track ok, advance.
7. **all 35 tracks:** repeat 0..34; restore the head to track 0 and motor off at the end.

## DATA MODEL

`nsync` (current self-sync gap nibble count, tuned in [$0E,$1B]), `trkretry` (per-track rewrite cap, 3),
`retrycnt` (per-sector / find retries), `found[16]` (verify table), `ibvol`/`ibtrk`/`ibsect` (the field
identity bytes), the address/data sync+mark+epilogue nibble constants, montimeh (spin-up countdown).

## INVARIANTS

- a track must fit EXACTLY one revolution; the gap (nsync self-sync nibbles) is the only adjustable slack.
- gap auto-tune = shrink nsync until sector 0 reads back FIRST (proof the track did not overrun the revolution).
- the FIRST pass uses an oversize seam (128 sync) specifically to ERASE the whole track before the tuned write.
- nsync is bounded [$0E,$1B]; outside => drive speed out of tolerance => I/O error (not a hang, not silent).
- rewrites are capped (trkretry) because uncapped retries PRECESS the track and can slit a bad spot into data;
  the cap + the 'find sector 15 then delay' realignment keep sector 0 at a stable physical start.
- the data field is 342 $96 nibbles (256 zero bytes 6-and-2 encoded); 4-and-4 encoding is used for the address
  field identity bytes (interleaved odd/even bits with clock bits set).
- all field writes are cycle-locked and must not cross page boundaries (timing_critical_codegen).

## EVIDENCE

format_media ~5072 (recal+spin-up+per-track loop+nsync bounds $0E/$1B check); write_fmt_16 ~5554 (the 128-sync
first-pass erase seam, the `dec nsync` shrink, the 'not sector zero -> rewrite' tune, the trkretry precess cap,
the found[] verify, the 'find sector 15 + delay' realignment); format16 ~5312 ($D5 $AA $AD + 342 $96);
wr_adr_16 ~5422 (4-and-4 vol/trk/sec via wbyte, $D5 $AA $96 + $DE $AA $EB); verify16 ~5206. The source comment
block explicitly explains the precess hazard. The 7/27/88 JOA patch (`lda q6h,x` write-sense setup) fixed
formatting on disk2 cards.

## PROVENANCE

GS/OS 6.0.1 AppleDisk5.25 driver formatter -- Ray Montagne (RBM, the format routines + the gap-tune, added
1/30/88), J.O. Andersen (JOA, the disk2-card write-sense fix 7/88). (C) Apple 1987-1988. occ. 1 in this piece.
MODE-S; no Apple code copied.

## IMPL (LAYER 2) -- ON DEMAND

asm: a `_format_track` skeleton (write all sectors + gap-auto-tune + verify) parameterized by the field
constants + the codec + the nsync bounds; cycle-locked, hand-authored against the spec. Reusable model = the
self-sync-gap closed-loop tune + erase-seam + precess cap; the 16-sector/342-nibble constants are the DISK][
instance. This is DELEGATED to firmware unless the implementation emulates the raw GCR write stream.
