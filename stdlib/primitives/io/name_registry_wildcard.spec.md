# prim.io.name_registry_wildcard - CANONICAL SPEC (manager / named-entity binding registry)

TAGS: {level: manager, form: spec-only}  DOMAIN: io/

OWNED - NO APPLE CODE COPIED. (Manager-level: composes net/system leaves; spec-only first.)

## ALGORITHM (language-neutral)
The name-binding layer: map human-readable NAMES to network addresses on a self-organizing network, supporting register / look-up (with wildcards) / confirm / remove. An entity NAME is a three-field tuple {object, type, zone}, each field a length-prefixed string; the registry binds a locally-registered name tuple to {this node's address, the socket it answers on}. There is no central directory -- lookups are BROADCAST queries answered by whoever owns a matching name.

REGISTER (a local name): validate the three-field tuple (each field 1..32 chars, non-empty; zone must be the local marker), check the socket is open, then either (a) verify the name is not already registered locally and add it, or (b) for a network-unique register, first broadcast a LOOKUP for the name and only add it if no one answers (so the name is unique network-wide). A registered name is stored in a local list keyed so that the same socket can hold multiple names distinguished by an ENUMERATOR (a per-socket sequence number), bounded so one socket cannot register unboundedly many.

LOOK-UP (find addresses for a name pattern): broadcast a LOOKUP packet carrying the (possibly wildcarded) name tuple to a bridge (or broadcast if no bridge); start a retransmit timer; collect LOOKUP-REPLY packets, each carrying a matching name + its address/socket, into the caller's response buffer (deduplicating and bounded by the caller's max-response count). A field value of the wildcard marker ('=') matches any value in that field; the zone marker ('*') means the local zone.

CONFIRM (verify a specific name->address still holds): send a lookup targeted at a specific node and check the replied socket matches the expected one.

REPLY (answer others' lookups): when a LOOKUP arrives, walk the local name list; for each registered name, MATCH it against the queried tuple field-by-field with wildcard support (the '=' wildcard matches anything, otherwise a case-insensitive character compare); on a match, append {name, our address, our socket} to a reply table (bounded, batched -- flush when the table fills), and send the reply back to the requester.

The lookup/confirm/network-register all use a retransmit timer (resend the query up to a try count, then complete) and serialize so only one NBP operation runs at a time (a busy flag).

## DATA MODEL
- the entity name: {object:pstring, type:pstring, zone:pstring}; the wildcard ('=') and local-zone ('*') markers.
- the local name list: linked nodes of {next, entity-address, network, node, socket+enumerator}.
- the per-socket enumerator (so one socket holds several names) with a max-per-socket bound.
- the query packet (LOOKUP/BRRQ/CONFIRM), the reply table (bounded, batched), the retransmit timer + try count, the one-at-a-time busy flag.
- error set: too-many-names, duplicate, wrong-name, buffer-full, bad-name, different-socket, too-many-NBP, aborted.

## INVARIANTS
- A NAME IS A THREE-FIELD LENGTH-PREFIXED TUPLE: object, type, zone; each field validated 1..32 chars non-empty; the tuple-length walk sums the prefixes to locate each field. A malformed field is a bad-name error.
- WILDCARD '=' MATCHES ANY, ELSE CASE-INSENSITIVE COMPARE: a field whose query value is the wildcard marker matches any registered value; otherwise the compare is character-by-character case-folded (upper-cased both sides). The zone '*' means local.
- NETWORK-UNIQUE REGISTER LOOKS FIRST: a register that must be unique network-wide broadcasts a lookup and adds the name only if no one answers; a local-only register just checks the local list. Skipping the lookup risks a duplicate on the network.
- ENUMERATOR KEYS MULTIPLE NAMES PER SOCKET, BOUNDED: a socket may register several names distinguished by an enumerator; the count is bounded (too-many-names) so one socket cannot exhaust the registry.
- LOOKUPS ARE BROADCAST AND ANSWERED BY OWNERS: there is no directory; a lookup is broadcast (to a bridge or all), and each node owning a matching name replies. The requester deduplicates and bounds the collected replies.
- ONE NBP OPERATION AT A TIME, RETRANSMITTED WITH A BUDGET: a busy flag serializes NBP operations; the query is retransmitted on a timer up to a try count, then the operation completes (success/failure). A second operation while busy errors (too-many-NBP).
- REPLIES ARE BATCHED AND FLUSHED ON FULL: the responder accumulates matches into a bounded reply table and flushes (sends) when it fills, then continues -- so a node with many matching names replies in batches.
- REMOVE/CONFIRM MATCH BY THE FULL TUPLE + SOCKET: removing or confirming a name matches the exact registered tuple (and socket for confirm); a mismatch is wrong-name/different-socket.

## EVIDENCE
nbpregname (aptalk.aii): checkvalidzentity (zone '*' check + three-field validate), `checkSetIt: GetName/bne RegFail (dup)` or network register via NBPst1; AddName uses regsckt+regenum with `cpx regsckt/.../cmp regsckt/beq AdNam1 (try another enum)` + `toomanynames`. nbplookup/nbpconfirm -> preNBPsetup -> NBPsetup -> NBPquery (`lda #$21 (LKUP)`, bridge-or-broadcast dest, the entity tuple, install the NBPtimeout retransmit timer). NbpReply/CmpItem: `cmp #$3D01 ('=')/beq CmpItm_3 (wildcard)` else `UpChar` both sides and compare; the reply table nbprptable batched (`cpy #4/bne NbpRp_2` flush). calcleng/calcnmln/calclng1 sum the field length prefixes. nbpls_05 dedup loop in the lookup collector. The busy flag is nbpptrsave+1 (`bne ... NBPFail`).

## PROVENANCE
Ed Lai + Greg Seitz (DDP/aptalk), Greg Seitz (ATP/dispatcher/list-mgr), Peter Richert + Greg Seitz (LAP), Tom Hauser (TGH RevD ROM); (c) Apple 1986-1991. AppleTalk Tool Set #16. MODE-S owned-redrawn. occ. 1.
