# prim.io.fs_format_signature_match — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.io.fs_format_signature_match`
**TAGS:** `{level: structural, form: spec-only}`  **DOMAIN:** `io/`

> MODE-S owned-redrawn distillation (GS/OS 6.0.1). No Apple code copied.

## ALGORITHM
An FST recognizes its own media format by reading a fixed identifying sector and checking a small set of constant byte fields against required values — a data-driven signature match, NOT hardcoded compares. DOS 3.3: read the VTOC (always track 17, sector 0). Then two parallel byte tables drive the check: id_offset[i] = an offset into the VTOC, id_values[i] = the byte that must be there. The fields checked are the DOS release number (3), T/S-pairs-per-list ($7A), bytes-per-sector ($00,$01 = 256 little-endian), track-allocation direction ($01 or $FF — an ALTERNATE), tracks-per-disk (35 or 50), sectors-per-track (16 or 32). The match loop walks from the LAST table entry toward the first; for each, load the VTOC byte at id_offset[x] and compare to id_values[x]; on equal, step to the previous entry (skipping any further entries that share the same offset). On a MISMATCH, check whether the previous entry names the SAME offset (an alternate value for that field) — if so, retry against the alternate; otherwise FAIL. A full pass with no unrecovered miss = confirmed DOS 3.3. The 'two acceptable values at one offset' construction handles format variants (16- vs 32-sector media, both allocation directions) without a combinatorial table.

## DATA MODEL
id_offset: byte[] of VTOC offsets; id_values: byte[] of required values, index-synchronized with id_offset; an ALTERNATE is encoded as two consecutive entries with the SAME id_offset and different id_values. The identifying sector is the VTOC (track 17 sector 0), read into drvr_buf_ptr. Result: confirmed (carry clear, proceed) or unknown_vol ($-bouncing-error).

## INVARIANTS
- the recognition error is a BOUNCING error (unknown_vol) by contract — a disk that is not ours must let GS/OS try the NEXT FST, NEVER claim-and-fail; this is the FST-cohabitation rule.
- an alternate value is detected by two table entries sharing one offset; the matcher must try BOTH before failing that field (16/32-sector + both allocation directions).
- the identifying sector is format-fixed (VTOC @ T17 S0) — the probe location is itself part of the signature.
- before signature-match succeeds the FST has NOT taken ownership; error_priority stays 0 ('not my disk') and is only raised to $8000 AFTER confirmation + name generation (so a later error during setup correctly out-prioritizes a bounce).

## EVIDENCE
the volume PROC: new_rwts of track 17 sector 0, the @loop1/@loop2/@loop3/@false alternate-aware match over id_offset/id_values (last-to-first, same-offset skip + same-offset retry), confirmed vs unknown_vol; the id_offset/id_values DC.B tables with the paired alternates (35,50 tracks; 16,32 sectors; $01,$FF direction). error_priority set to $8000 only at the end of generate_name.

## PROVENANCE
GS/OS 6.0.1 DOS 3.3 FST `volume` routine — Monte Benaresh / Jack Valois. (c)Apple 1988-1992. occ.1. MODE-S, owned-redrawn.

## SIGNATURE
decide a raw volume is THIS filesystem by a parallel {offset, value} table: id_offset[] = byte offsets into a known sector (the VTOC at track 17 sector 0), id_values[] = the required byte at each offset; a position may list TWO acceptable values (an alternate) — match if EITHER. Walk the tables from the last entry down: each offset must hold its value (or an alternate listed for that same offset); ALL must match -> confirmed; any miss with no alternate -> unknown_vol (a BOUNCING error so a non-DOS disk falls through to the next FST).
