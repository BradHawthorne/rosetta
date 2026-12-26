# prim.io.nbp_async_list_fill — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.io.nbp_async_list_fill`
**TAGS:** `{level: structural, form: spec-only}`  **DOMAIN:** `io/`

> MODE-S owned-redrawn distillation (GS/OS 6.0.1). No Apple code copied.

## ALGORITHM
Build a live list of network entities (servers in a zone) without blocking: DoLookup constructs an NBP entity tuple (object:type:zone, here wildcard:'AFPServer':zone) into a packed buffer and issues an ASYNCHRONOUS NBPLookup ($E11014 cmd 0x10) with a retry period (2s) + a completion routine. On each RunCDEV idle tick, CheckForNewServers: if a completion flag (CallCompleted) is set, fire a fresh lookup and reset; else if NBPLParms.rgotten (the running response count) exceeds the current list size, AddNamesToList walks the NEW packed entity records (each = {NetNum, Node, Socket, Enumerator, length-prefixed ObjName, type, zone}; skip via base += 5; base += base[0]+1 thrice) and appends them to the member buffer, then NewList2 + SortList2 redraws - using listStart=0xFFFF so the visible scroll position is PRESERVED as items stream in (the 10-Jun-91 MSD fix). Killing: DoNBPKill (cmd 0x46) stops the lookup when the zone changes or the panel closes.

## DATA MODEL
NBPLType param block {mode, command, result, iocomp(completion), entity ptr, retryper(1/4s), retrycnt, rsbsiz, rsbadr(response buffer), maxrsp, rgotten}. EntityType {int NetNum, char Node/Socket/Enumerator, char ObjName[]}. The response buffer holds packed variable-length entity records; rgotten is the running count the async lookup increments.

## INVARIANTS
- The lookup is async with a completion routine; the UI POLLS rgotten on idle rather than blocking - the list grows as responses arrive.
- Only the DELTA (records from old-size..rgotten) is appended each poll - the walk resumes from the saved offset, never re-adds.
- Redraw uses listStart=0xFFFF ('don't change the first displayed item') so streaming additions don't bounce the scroll to the top (MSD 10-Jun-91).
- Retry period was tuned 15s->2s to make new servers appear promptly (MSD 10-Jun-91) - responsiveness vs network chatter.
- Changing zone or closing the panel MUST DoNBPKill the in-flight lookup before starting another (else overlapping async lookups corrupt the buffer).
- The own-zone is addressed as '*' (currentzone), other zones by name - a wildcard substitution.

## EVIDENCE
Appleshare.c DoLookup (async NBP build + jsl), CheckForNewServers (poll CallCompleted / rgotten), AddNamesToList (packed-entity delta walk + listStart=0xFFFF), ReSetServerList/DoNBPKill (kill on zone change); the 10-Jun-91 MSD dated fixes (2s retry + 0xFFFF listStart).

## PROVENANCE
Scott Kuechle (CDEV+AFP/ASP client), Michael V. Stein/MSD, David A. Lyons (DAL), G. Branche (GAB), David Su/tde/Rick Hoiberg/srk (DES kernel, Paramis Corp + Apple 1986-91). MODE-S owned-redrawn. occ. 1.
