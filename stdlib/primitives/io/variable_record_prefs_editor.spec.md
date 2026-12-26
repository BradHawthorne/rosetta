# prim.io.variable_record_prefs_editor — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.io.variable_record_prefs_editor`
**TAGS:** `{level: structural, form: spec-only}`  **DOMAIN:** `io/`

> MODE-S owned-redrawn distillation (GS/OS 6.0.1). No Apple code copied.

## ALGORITHM
Treat a preferences file as a single byte image: word count of servers, then for each server a fixed ServerInfo header followed by Volume_Count fixed VolumeInfo records (a nested variable-length layout). EDIT in memory: read the whole file into a NewHandle(MaxFileSize) (GoGetFile: Open, NewHandle, HLock, Read eof bytes); track curr_AUTOLOGON_size. FIND a server: linear walk skipping each server's volume run (pos += ServerRecSize + Volume_Count*VolRecSize). ADD a server: BlockMove the new record to end-of-image, bump the server count, grow the size. ADD a volume: BlockMove all bytes after the insertion point DOWN by one VolRecSize to open a gap, BlockMove the new VolumeInfo in, bump that server's Volume_Count. DELETE: BlockMove the tail UP over the doomed record, shrink the size, decrement the count. WRITE BACK (only if AnyChangesMade): Write curr_AUTOLOGON_size bytes, SetMark 0, SetEOF curr_AUTOLOGON_size (truncate to the new size). Bounds-checked against MaxFileSize before every add.

## DATA MODEL
file image = [Word Number_of_Servers][ServerInfo, VolumeInfo*Volume_Count]*. ServerInfo {Word Flags, str31 Name, str33 Zone, str31 User_Name, char Password[8], Word Volume_Count}. VolumeInfo {Word Flags, str27 Name, char Password[8]}. In memory: Handle DataHndl, longword curr_AUTOLOGON_size, ServerInfoPtr/VolumeInfoPtr walk cursors. Passwords are Scramble'd (XOR-obfuscated) at rest.

## INVARIANTS
- The whole file is read into ONE handle and edited in place; the on-disk file is rewritten only if AnyChangesMade (and only with the same user-name unless the name change is intentional).
- Insert opens a gap by BlockMove-DOWN of the tail; delete closes the gap by BlockMove-UP - the nested volume records of a server move as a unit with their server.
- Every add is bounds-checked vs MaxFileSize (MaxVols*(VolRecSize+ServerRecSize)) - a saturating refusal with an alert, never an overflow.
- Write-back truncates with SetEOF to the new (possibly smaller) size - the file shrinks on delete, never leaves stale tail bytes.
- The count word at offset 0 is the source of truth for the server count; each server's Volume_Count is the source of truth for its volume run - both updated on every add/delete.
- ADDITIVE bias: an unknown/newer record the editor doesn't understand would still be preserved by the read-whole/write-whole approach (the editor only touches matched records).

## EVIDENCE
Dialog2.c AddServer/DeleteServer/AddVolume/DeleteVolume (BlockMove insert/delete + count maintenance + MaxFileSize bounds), IsServerAlreadySaved/IsVolAlreadySaved (the nested-record linear walk), GoGetFile/Do_AUTOLOGON_data (read-all-into-handle / write-back-with-SetEOF), the AnyChangesMade + same-user-name write-gate.

## PROVENANCE
Scott Kuechle (CDEV+AFP/ASP client), Michael V. Stein/MSD, David A. Lyons (DAL), G. Branche (GAB), David Su/tde/Rick Hoiberg/srk (DES kernel, Paramis Corp + Apple 1986-91). MODE-S owned-redrawn. occ. 1.
