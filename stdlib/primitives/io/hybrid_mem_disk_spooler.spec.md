# prim.io.hybrid_mem_disk_spooler — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.io.hybrid_mem_disk_spooler`
**TAGS:** `{level: structural, form: spec-only}`  **DOMAIN:** `io/`

> MODE-S owned-redrawn distillation (GS/OS 6.0.1). No Apple code copied.

## ALGORITHM
Record-stream store: SpoolPut(data,len) appends to a GROWING handle (grow by SpoolMemInc via SetHandleSize) AS LONG AS _RealFreeMem stays above SpoolMemLeftLimit; when free memory would drop below the limit, SET SpoolToDisk, write the entire grown handle out to a disk file (open a temp file the first time), and REUSE the now-free handle memory as a write buffer for subsequent data (flush-when-full). If a single record is bigger than the buffer, write it straight to disk. SpoolMarkGet records the current read position; SpoolReturnToMarkGet rewinds to it (so the same picture/page replays for each copy+band); SpoolGet(buf,len) reads from memory (deref+offset+blockmove, no lock needed since no OS call) OR from disk (file read), transparently to the caller.

## DATA MODEL
SpoolHandle (the growing memory buffer), SpoolHandleFree (bytes left in it), SpoolToDisk (the spilled flag), SpoolMemLeftLimit (the free-mem watermark, e.g. 32K), SpoolMemInc (the grow chunk, e.g. 8K), the temp filename (user's or the default), SpoolHandlePos / the mark (the rewindable read cursor).

## INVARIANTS
- Memory is used until _RealFreeMem < SpoolMemLeftLimit - then and only then does data go to disk (memory-first, disk-on-pressure).
- The grow chunk (SpoolMemInc) is fixed, and a grow that fails falls through to the disk path - never a hard OOM.
- Once spilled, the in-memory handle becomes a flush buffer (reused), so memory is never wasted holding already-flushed data.
- Mark/ReturnToMark make the stream REWINDABLE - the page picture is recorded once and replayed once per copy x band.
- An in-memory SpoolGet does NOT lock the handle (no OS call between deref and blockmove) - the deref-then-copy is atomic-by-construction; a disk SpoolGet uses a file read.
- The watermark (not a fixed buffer cap) is what triggers spill - so the spooler co-exists politely with the rest of the system's memory needs.

## EVIDENCE
LQ/spool.aii: the strategy comment block (memory-until-threshold-then-disk, grow-by-increment, the 8K/32K example), SpoolPut (_RealFreeMem cmp SpoolMemLeftLimit, PutDoGrowHandle SetHandleSize, PutNoMoreMemory->PutDoFlush), the SpoolToDisk flag, SpoolMarkGet/SpoolReturnToMarkGet, the in-memory-vs-disk SpoolGet branch (deref+blockmove vs file read).

## PROVENANCE
GS/OS 6.0.1 PrinterDrivers LQ/spool.aii (Ben Koning, (c)1989 Apple). The spill-to-disk record-stream root. occ.4 (LQ/NEW.IW/HP.DESKJET/TABASCO each have a spool unit).
