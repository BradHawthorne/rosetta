# prim.io.pap_bulk_download_keepalive — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.io.pap_bulk_download_keepalive`
**TAGS:** `{level: structural, form: spec-only}`  **DOMAIN:** `io/`

> MODE-S owned-redrawn distillation (GS/OS 6.0.1 A.U.G Control Panel). No Apple code copied.
> ROLE: Download a code/font image to a printer over PAP without stalling -- the conditional bulk transfer with a documented keep-an-outstanding-read anti-stall (the 10-Jan-92 fix) and a preload-whole-file-else-chunk fallback.

## ALGORITHM
dte (download the emulator), run only when postscript_device_query said the device wants it: (1) PRELOAD-ELSE-CHUNK -- GetEOF the source file; try NewHandle of the whole file size; if it succeeds, point the read buffer at the handle, rewind (SetMark to start), and read the ENTIRE file in one pass; if the alloc FAILS, fall back to the old method of reading 512 bytes at a time into a fixed in-code buffer. (2) WRITE-IN-512-CHUNKS -- loop: write min(remaining, 512) bytes to the printer (PWrite), advance the buffer pointer, decrement the transfer count, until the buffer is drained; then read the next file chunk; repeat until a read error (EOF). (3) EOF TERMINATOR -- on read-EOF, write a final ZERO-length PWrite with eofbyte set, telling the printer the stream is complete. (4) THE KEEPALIVE ANTI-STALL (the load-bearing fix): keep an outstanding PAPRead posted DURING the write -- before each PWrite and while spinning on papBusy, re-issue rfp (a read) so the printer is never blocked trying to send its PAP SendData. WITHOUT this, if interrupts were off while the host read the next file block (e.g. from floppy), the host would MISS the printer's SendData and have to wait ~15 seconds for the printer to retry -> an effective 512 bytes / 15 seconds. (5) CLEANUP -- dispose the preload handle, close the file, and on a non-EOF error show a stop alert; always restart a name lookup afterward (the GS was busy for ~12s). The download is conditional (only if the query said so), chunked, EOF-terminated, and read-keepalive-protected.

## DATA MODEL
rw_pblk{Read, refnum, bufptr, count} over the IWEM file; iwemHandle = the optional preload handle (NewHandle of GetEOF size, $C000 locked-fixed); pwrite_pblk{PWrite, refnum, buflen<=512, bufptr, eofbyte}; rewind=SetMark{start, 0}; the transfer-count = rw_pblk+12/+14 (32-bit, since a whole-file read may exceed 64K). papBusy=$08ff. The final write: buflen=0, eofbyte=1.

## INVARIANTS
- KEEPALIVE READ DURING WRITE (the fix): an outstanding PAPRead is kept posted before/around every PWrite and during every papBusy spin, so the printer's unsolicited SendData is never missed; missing it costs a ~15s printer retry. [channel: side-effect (a read is always in flight) + bus-timing]
- PRELOAD-ELSE-CHUNK: try to read the whole file into one handle; on alloc failure fall back to 512-byte chunks -- the fast path is one big read, the safe path always works. [channel: side-effect (handle alloc try)]
- WRITE IN <=512-BYTE CHUNKS: each PWrite sends min(remaining, 512) bytes regardless of how much was read; the transfer count is 32-bit because a whole-file preload can exceed 64K. [channel: record-layout (chunk size)]
- ZERO-LENGTH EOF TERMINATOR: the stream ends with a 0-byte PWrite with eofbyte set so the printer knows the download is complete. [channel: side-effect (final write)]
- CONDITIONAL: the download runs ONLY when the capability query said the device's version is older/absent (postscript_device_query=='0'). [channel: input gate]
- RESTART DISCOVERY AFTER: because the GS was monopolized ~12s, a fresh NBP name lookup is restarted on exit. [channel: side-effect]

## IMPROVEMENT
bugfix-encoded

## EVIDENCE
emulator.aii dte: `_GetEOFGS geteof`; NewHandle (geteof size, $C000); on bcc deref handle -> rw_pblk buffer + copy EOF to count + `_SetMarkGS rewind`; @read `_ReadGS rw_pblk`; @writeloop min(count,512) -> pwrite_pblk.buflen, @pwrite (`jsr rfp` BEFORE the PWrite + `@pwrite1 cmp #PapBusy/jsr rfp/bra @pwrite1`); advance bufPtr/count (32-bit); @readerr -> `stz buflen/inc eofbyte/@pwrite` (0-byte EOF write); @dispose; the 10-Jan-92 MSD header note ('keep ... so we don't miss the SendData ... 512 bytes every 15 seconds'). cfe7: `stz lookupF/stz lszone/brl hzl` (restart lookup).

## PROVENANCE
Michael V. Stein (the download), Mark S. Day (MSD, the 10-Jan-92 read-keepalive anti-stall + the preload-else-chunk). occ. 1 (NEW; the bug-encoded PAP bulk-download-with-keepalive).
