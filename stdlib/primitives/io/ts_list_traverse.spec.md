# prim.io.ts_list_traverse — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.io.ts_list_traverse`
**TAGS:** `{level: manager, form: spec-only}`  **DOMAIN:** `io/`

> MODE-S owned-redrawn distillation (GS/OS 6.0.1). No Apple code copied.

## ALGORITHM
DOS 3.3 (like the original Apple DOS) addresses a file's data with a singly-linked chain of TRACK/SECTOR LIST sectors, NOT a flat extent map. The first T/S list sector's track/sector is recorded in the file's directory entry (fde_ts_link). Each T/S list sector is a 256-byte sector laid out as: a 1-byte pad, the ts_link word (the track/sector of the NEXT T/S list sector, $0000 when this is the last), a pad, the ts_sec_offset word (the index of this list's first data sector within the whole file, so a list's data sectors are logically [ts_sec_offset .. ts_sec_offset+count)), two more pad bytes, then ts_list_start: an array of T/S pairs (a track byte + a sector byte each) — a $0000 pair is a HOLE (a sparse/unallocated data sector). To WALK the file: deref the first list sector via new_rwts; iterate the pairs from ts_list_start, counting non-zero pairs as allocated data sectors and zero pairs as holes; when the index reaches $0100 (sector full), read the link sector ts_link and continue; stop when ts_link==$0000. The walk is the substrate for both find_eof (count sectors -> derive byte EOF) and any future read-by-mark (map a file offset to a (track,sector)).

## DATA MODEL
T/S LIST SECTOR (dsect, from DOS.FST.Identifiers): byte pad; ts_link:word (next list T/S, 0=last); byte pad; ts_sec_offset:word; 2 byte pad; ts_list_start: T/S pair array (each pair = track:byte, sector:byte). FDE.fde_ts_link:word = T/S of the file's first list sector. Walk state: data_secs_cnt (allocated data sectors), ts_secs_cnt (list sectors themselves), last_data_sec (the final non-zero pair, for find_eof). vcr_open_cnt is inc'd before each driver read and dec'd after (the eject guard).

## INVARIANTS
- ts_link==$0000 terminates the chain — it is the END sentinel, NOT a valid 'track 0 sector 0' link (DOS never stores a file there).
- a $0000 T/S pair in a list = a HOLE (sparse data sector); text files may be sparse, so holes must be tolerated (counted into the logical offset, not skipped) — non-text 'easy' types are NOT sparse.
- ts_sec_offset gives this list's data sectors their absolute logical position, so a file's total sector count is offset-anchored, not just the running pair count (find_eof folds ts_sec_offset*256 into the byte EOF).
- every driver read inside the walk is BRACKETED by vcr_open_cnt inc/dec (php-saved across the call) so the volume cannot be torn down underneath an in-flight multi-sector traversal — the loop is re-entrancy/eject-safe.
- a pair index of $0100 (256) means the 256-byte list sector is full -> follow ts_link; the count of list sectors (ts_secs_cnt) is itself part of blks_used (data sectors + list sectors).

## EVIDENCE
the T/S list dsect in DOS.FST.Identifiers (ts_link/ts_sec_offset/ts_list_start); find_eof's @count loops (not_easy + text paths) walking ts_list_start, following ts_link, the inc/dec vcr_open_cnt brackets around every new_rwts; the @empty hole handling in the text path (keeps the last non-zero index in X). 2/20/92 Monte Benaresh fix: init the last-nonzero index to ts_list_start so an all-zero list still computes a sane EOF.

## PROVENANCE
GS/OS 6.0.1 DOS 3.3 FST find_eof + the T/S list data model — Monte Benaresh. (c)Apple 1988-1992. occ.1. MODE-S, owned-redrawn, no code copied.

## SIGNATURE
a file's data sectors are addressed by a CHAIN of track/sector-list sectors: each T/S list sector holds {ts_link word = T/S of the NEXT T/S list sector (0 = last), ts_sec_offset = the sector-offset of this list's first data sector, then up to 122 (decimal) T/S pairs}; traverse = read first T/S list sector (from the fde), for each pair {if 0 -> hole/end, else count as a data sector}, when the 256-byte sector's pairs are exhausted follow ts_link to the next list sector until ts_link==0; the open-count is bumped around each driver read (vcr_open_cnt inc/jsr new_rwts/dec, php-bracketed) so a concurrent SCM eject can't free the VCR mid-walk.
