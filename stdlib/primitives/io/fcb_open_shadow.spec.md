# prim.io.fcb_open_shadow -- CANONICAL SPEC (the ProDOS-8 FCB open-conflict / single-writer detection)

**CANONICAL PRIMITIVE:** `prim.io.fcb_open_shadow`
**TAGS:** `{level: structural, form: spec-only}`  **DOMAIN:** `io/`

> MODE-S distillation of GS/OS 6.0.1 ProDOS-8 (MliSrc.aii, tstopen). Owned-redrawn.
> ProDOS 8 holds up to 8 open files in a fixed File Control Block table (8 x 32 bytes). On OPEN it scans
> the table once to BOTH find a free FCB to claim AND detect whether the same file is ALREADY open (by
> matching the directory-owner identity), enforcing the single-writer / multi-reader access policy.

## ALGORITHM (language-neutral, owned-redrawn)

1. Walk the 8 FCB slots. For each: if its refnum field is 0 the slot is FREE -- remember the first free
   slot index (set fcbflg) for the claim.
2. If the slot is in USE, compare its OWNER INFO (device, header-block, dir-block, entry-number -- the
   directory identity of the file) against the file being opened; an exact match means this same file is
   already open (`inc totent`).
3. On a match, check the existing FCB's attributes: if it is open for WRITE, return file-busy (carry set,
   $50) -- you cannot open a file that is already write-open (nor write-open one already open). A
   read-only existing open is tolerated (multiple readers allowed).
4. After the full scan: totent != 0 means 'already open' (the caller decides), fcbflg gives the free slot
   to claim, cntent counts entries scanned (the free-slot refnum). If no free slot, the table is full ($42).

## DATA MODEL

- FCB table: 8 entries x 32 bytes (fcbrefn, fcbdevn, header/dir block, fcbentn, storage type, status,
  attributes, buffer#, mark, eof, blocks-used, level, dirty). The owner-identity tuple = {device,
  header-block, dir-block, entry#}.
- Flags: totent (this-file-already-open), fcbflg (free-slot-found), cntent (free-slot refnum index).

## INVARIANTS

- Open policy = single-writer / multi-reader BY DIRECTORY IDENTITY (not by pathname -- two paths to the
  same dir entry collide). channel: errcode-value ($50 file-busy).
- The scan is ONE pass that serves both the free-slot find and the conflict detect. channel: control-flow.
- A read-open existing FCB does not block another read-open; a write-open blocks any second open.
  channel: side-effect.
- The FCB table is fixed at 8; full => $42 (fcbfull). channel: errcode-value.
- (Dated 2.0d11: errnoref used the wrong label 'fcbptr' instead of 'fcb' when zeroing a refnum -- a fix
  confirming the table-walk is index-fragile.) channel: side-effect.

## EVIDENCE

- tstopen/tstopn1/chkactv/whowns/tsnxfcb source (the free-slot remember, the owner-info compare loop, the
  write-attribute file-busy return, the next-FCB stride); the FCB index equates; the 2.0d11 dated fix.

## PROVENANCE

- **Source**: GS/OS 6.0.1 -- `GS.OS/P8/MliSrc.aii` (tstopen/whowns + the FCB equates)
- **Mode**: MODE-S source-input
- **Authors**: James R. Huston (JRH) -- original FCB model; David A. Lyons (DAL) -- the 2.0d11 fix
- **occ.**: 1
- **Owned-redrawn**: re-authored; no Apple code copied.
