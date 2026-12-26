# prim.io.nbp_client_session — CANONICAL SPEC (the application-side NBP name-lookup session: discover named network entities by zone with a live wildcard lookup)

**CANONICAL PRIMITIVE:** prim.io.nbp_client_session
**TAGS:** {level: manager, form: spec-only}  DOMAIN: io/

> Source-input distillation of the GS/OS 6.0.1 AppleTalk Namer CDEV's NBP lookup client (namer.aii, Michael V. Stein 1990). Owned-redrawn, no Apple bytes copied. This is the CONSUMER counterpart of prim.io.name_registry_wildcard (the network registry): the application-side LIFECYCLE that drives the registry to discover named entities (here AppleTalk printers) zone-by-zone, with a wildcard object pattern and a continuous background re-lookup.

## ALGORITHM (language-neutral, owned-redrawn)

A name-lookup session manages, against the network name registry (NBP), the discovery of entities matching a (object, type, zone) tuple where object is usually the wildcard '=' (match any) and type/zone narrow the search:

1. ESTABLISH CONTEXT: probe the local zone (GetMyZone -> myzonename); fetch the zone list (GetZoneList into a heap buffer -> a list of zone pstrings); the starting zone = the local zone (so the picker opens showing the user's own zone selected). [gmz/gsz/gzl.]
2. BUILD THE QUERY TUPLE: object = a 1-char '=' wildcard pstring (any name); type = the user-selected entity type pstring (here LaserWriter/ImageWriter/ImageWriter-LQ from the popup, via gdt); zone = the currently-selected zone pstring (or '*' = local). The three pstrings are packed contiguously into the entity buffer by copying each in turn (object, then type via gdt, then zone). [snl/gpn.]
3. START THE LOOKUP (async): issue NBPLookup with {entity=the tuple, response-buffer, max-responses, retry-period, retry-count, completion=an io-completion flag-setter}; clear the don't-stop flag. The lookup runs ASYNCHRONOUSLY — responses accumulate into the response buffer; a completion routine flips a done flag. [snl.]
4. POLL + RE-LOOKUP CONTINUOUSLY: while the picker's window is frontmost and lookups are enabled, on each idle tick check the done flag; when a lookup completes, escalate the retry period/count (so later passes are slower/less aggressive), diff the new response count against the displayed count, and only on a CHANGE rebuild the displayed list; then start ANOTHER lookup (so the displayed set tracks devices appearing/disappearing live). [rtc/cnd — see prim.io.live_rescan_diff_rebuild.]
5. NARROW ON SELECTION: when the user picks a different zone, KILL the current lookup, reset the displayed list to empty, and start a fresh lookup scoped to the new zone. When the user picks a different entity type, regenerate the query tuple's type field and re-lookup. [hzl/hpu.]
6. KILL ON EXIT / SUPPRESS: KillNBP cancels the in-flight lookup and resets the retry period/count to their initial (aggressive) values for the next session; a 'don't start more lookups' flag is raised before teardown so a late completion cannot restart. [knl/ctc.]
7. HANDLE BUSY: a second NBP operation while one is in flight errors (too-many-NBP / TooManyProcesses); the session shows a 'a network search is already in progress' alert rather than stacking lookups. [the NBPBusyF path.]

## DATA MODEL
- the query tuple: {object=pstring (usually '='), type=pstring, zone=pstring} packed contiguously.
- the zone list: a heap handle of zone pstrings (from GetZoneList), surfaced as a List-Manager list.
- the response buffer: a fixed-size buffer of NBP-reply tuples (each {address, type, zone, object} — see prim.io.nbp_tuple_buffer_walk), bounded by max-responses.
- the session flags: lookup-enabled (don't-start-more), completion-done, busy (one-at-a-time), the displayed-count (for the diff), the retry period+count (escalating).
- the local zone (GetMyZone) = the default starting zone.

## INVARIANTS
1. WILDCARD OBJECT, NARROWED TYPE+ZONE: the object field is the '=' wildcard (discover ALL names of the type), and type+zone narrow — this is the discovery-not-confirm shape (confirm would name a specific object). [the netobj '=' build.]
2. ONE LOOKUP AT A TIME, RE-STARTED EACH COMPLETION: a single lookup is in flight; its completion is the trigger to (diff and) start the next — a continuous self-rescheduling poll, not a fixed timer. A second concurrent start is a too-many-NBP error surfaced to the user. [the callcompF/NBPBusyF logic.]
3. KILL-BEFORE-RESCOPE: changing zone or type KILLS the in-flight lookup before starting the new one (so stale responses for the old scope cannot land in the new list). [hzl `jsr knl`.]
4. RETRY ESCALATES THEN SETTLES: the retry period+count grow per completion up to a cap (so early passes find fast-responders quickly, later passes back off); KillNBP resets them to the aggressive initial values for the next session. [cnd cnd2 increment + knl reset.]
5. STARTING ZONE = LOCAL ZONE: the session opens scoped to the user's own zone (GetMyZone), selected in the zone list — the common case needs no navigation. [gsz/fsz.]
6. SUPPRESS-AFTER-TEARDOWN: a 'don't start more lookups' flag raised before close prevents a late async completion from restarting a lookup into freed state. [lookupF=$ffff in ctc.]
7. ZONE LIST IS RE-FETCHED IF EMPTY: if GetZoneList returns zero zones (no bridge yet / network still coming up), the session retries the fetch (a bounded number of times) and, at run time, re-fetches if zones appear later. [gzl w1 retry + rtc the-no-zones-appeared-later path, adapted from the AppleShare CDEV.]

## EVIDENCE
- gmz: gmyz_pblk{GetMyZone, async, bufptr=myzonename} via $e11014; poll `cmp #busy/beq`; on error stz myzonename.
- gzl: GetInfo (ABridge) then GetZoneList(zonelist_pblk{bufptr=deref(zonenamehdl), numberzones}) retried w1=3 times until numberzones != 0; builds zonebuffer (List-Mgr members pointing at the zone pstrings).
- gpn/snl: netobj = `('='<<8)+1` (1-char '=' pstring); copy type (gdt) + zone (l3) after it; gmyp_pblk{NBPLookup, async, completion=acr, entity=netobj, retryper=1, retrycnt=1, rsbadr=openblock2, maxrsp=MaxSrvrs} via $e11014; stz lookupF.
- knl: kill_pblk{KillNBP, ParamPointer=gmyp_pblk} via $e11014; reset gmyp_pblk.retryper/retrycnt = 1.
- rtc/cnd: the continuous-relookup + retry-escalate + diff-rebuild loop (see live_rescan_diff_rebuild).
- the NBPbusy alert: gmyp_pblk too-many ($0408 TooManyProcesses) -> NBPBusyF -> the 'network search already in progress' alert (Monte Benaresh 1991).

## PROVENANCE
GS/OS 6.0.1 AppleTalk Namer CDEV — Michael V. Stein (the NBP-client session), Monte Benaresh (the busy/no-zones-later additions 1991), Mark Day (the re-scan logic, adapted from the AppleShare CDEV v2.0). (c) Apple 1990-1992. No Apple code copied.

## IMPL (LAYER 2) — ON DEMAND
spec-only. A C session object `NBPSession{ setType(), setZone(), startLookup(), poll() -> changed?, kill() }` on demand; the asm form is the $e11014 param-block plumbing + the acr completion flag. A network device-picker consumes this.
