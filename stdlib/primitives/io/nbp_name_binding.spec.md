# prim.io.nbp_name_binding — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.io.nbp_name_binding`
**TAGS:** `{level: manager, form: spec-only}`  **DOMAIN:** `io/`

> MODE-S owned-redrawn distillation (GS/OS 6.0.1). No Apple code copied.

`prim.io.nbp_name_binding` — the NBP name registry + lookup + reply

**TAGS:** `{level: manager, form: spec-only}` · domain `io`
**improvement:** bugfix-encoded (the 26-Jun-91 CmpItem wildcard/diacritical rewrite; the 1-Jul-91 ToUpper-via-JSR + abs-long-table fixes)

**LAYER-1 CANONICAL SPEC.** OWNED — NO APPLE CODE COPIED. The Name-Binding Protocol: maps human entity names
`object:type@zone` to dynamic socket addresses. Three roles:

- **Register** (`nbpregname`/`AddName`): allocate a (socket, enumerator) pair — scan the name list, and for the
  given socket pick the lowest enumerator not already used on that socket (`toomanynames` if all used); prepend the
  new name tuple (entity address + our net/node/socket/enumerator) to the registry linked list.
- **Lookup** (`nbplookup`/`NBPlisten` LKUP path): broadcast a LKUP request, collect LKUP-REPLY tuples into the
  caller's response buffer, **de-duplicating** identical (net,node,socket) entries already in the buffer, stopping
  at the requested max count or buffer-full.
- **Reply** (`NbpReply`): on a received LKUP, walk our registry, match each registered name against the requested
  name with `CmpItem` (wildcards + case-insensitive + diacriticals), and emit a LKUP-REPLY DDP packet with up to 4
  matched tuples per reply (flushing and refilling the reply table; `$FFFF` end-marker).
- **Confirm** (`nbpconfirm`): like lookup but for one known name, verifying the socket still answers.
- **Tuple length** (`calcleng`/`calcnmln`/`calclng1`): a variable-length 3-field (object/type/zone)
  Pascal-string tuple length calculator — each field is `len`+`len bytes`, summed across 3 fields (+address).

**`CmpItem` (the wildcard matcher — a reusable sub-primitive, see entry 5).**

**INVARIANTS (full):**
- (i1) An entity tuple is 3 Pascal-strings (object, type, zone), each `(len, chars)`; `calclng1` walks `len`+1 per
  field. A whole "=" or "≈" ($C5) source field matches the entire dest field.
- (i2) Lookup dedups on the (net,node,socket) 4-byte address prefix; a duplicate registered under net 0 vs net X
  (post-bridge) is an accepted rare error (the dedup-by-net code is commented out, by design).
- (i3) Name compares are case-insensitive AND diacritical-folding per Inside AppleTalk 2nd ed. Appendix D Table D-2.
  [26-Jun-91 / 1-Jul-91 MSD.]
- (i4) ToUpper must use **absolute-long** addressing to reach the diacritical tables (they are in the code bank, not
  $E1). [12-Jul-91 MSD fix — load-bearing.]
- (i5) A LKUP reply carries ≤ 4 tuples; more matches ⇒ multiple replies. The tuple count byte is OR'd with $30
  (LKUP-REPLY function code) in the NBP header.
- (i6) `NbpReply` ignores a request that originated from US (same node + same/zero net) — don't answer our own
  broadcast.
- (i7) Register/Remove/Confirm cannot be async (`AsyncErr` $0104). [7-Oct-91 MSD.]

**EVIDENCE:** `ApTalk.aii` — `nbpregname`/`AddName`, `GetName`, `nbpremove`, `NBPlisten`/`ChkReply`/`NbpReply`,
`calcleng`/`calcnmln`/`calclng1`, `nbpkill`. NBP function codes LKUP=$20 / LKUP-REPLY=$30.

**LAYER-2 (impl form):** `spec-only` (a manager); the registry list + tuple parser are `asm`/`c` on demand.
install: `carve-out-merged-FPT` (ATalk calls $0E-$11).

**Relevance:** name-binding is the AppleTalk service-discovery layer; a service-discovery bridge maps NBP names ↔
modern discovery. The diacritical fold-table is a reusable owned-format text asset.

---

## PROVENANCE
GS/OS 6.0.1 gsos.drv.atrom (owned-redrawn, no Apple code copied). occ. 1.
