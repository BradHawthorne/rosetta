# prim.io.rom_resource_fallback — CANONICAL SPEC (resource-or-ROM graceful-fallback returning a fake handle)

**CANONICAL PRIMITIVE:** `prim.io.rom_resource_fallback`
**TAGS:** `{level: structural, form: spec-only}`  **DOMAIN:** `io/`

> Owned-redrawn study of the GS/OS 6.0.1 Misc Toolset ROM Data Manager (GetROMResource/
> ReleaseROMResource, Mensch 16-Jan-89). The pattern that lets ROM/early-boot code use
> RESOURCES when the Resource Manager is up, and TRANSPARENTLY fall back to a static ROM copy (returned
> as a fake handle the caller treats identically) when it is not. No byte-copy.

## ALGORITHM (language-neutral, owned-redrawn)

GetROMResource(type, id) -> handle: (1) probe whether the Resource Manager is running (ResourceStatus).
(2) IF running: LoadResource(type, id); on success return its REAL handle. (3) IF not running OR the
load failed: walk a STATIC ROM table of {type:WORD, id:LONG, ptr:LONG} entries (fixed 10-byte stride),
NIL-terminated; on a (type,id) match, return a FAKE handle = the ADDRESS OF the table's ptr slot (i.e. a
pointer-to-pointer into ROM — a synthetic handle whose deref yields the ROM data pointer, prim.system.
fake_handle_struct). On no match return dataNotFound ($0310). The caller dereferences the result the
same way regardless — a real movable handle or a fixed ROM fake handle — and treats it READ-ONLY.

ReleaseROMResource(type, id): symmetric — if the Resource Manager is running, ReleaseResource(type, id)
at the highest purge level; otherwise (it was a ROM fake handle) do nothing. So the caller pairs every
Get with a Release unconditionally and the manager-up/down state is hidden.

The shared ROM table is the system's bootstrap resource cache: it carries the ChooseFont window
templates and the DEFAULT keyboard-translation (ktrans/dead-key) table (id $0FFF06FF, type $8021) — the
resources the toolbox needs BEFORE a disk resource fork is available.

## DATA MODEL

- ROM table entry: `{ type:WORD, id:LONG, ptr:LONG }`, 10-byte stride, NIL-terminated ({0,0,0}).
- the id convention: `$0FFFttii` (tt = toolset number, ii = unique id) so ROM resources don't collide.
- the fake handle returned = `&(table[i].ptr)` (address of the ptr field) — deref it once to get the ROM
  data pointer (the synthetic-handle shape: a handle is a ptr-to-ptr, and the table's ptr slot IS the
  master pointer).

## INVARIANTS

- the Resource Manager running-state is probed FIRST; the ROM fallback is reached when it is down OR the
  load fails — graceful degradation, never an error if a ROM copy exists.
- the returned thing is ALWAYS handle-shaped (real or fake) so the caller's deref/treat-read-only code is
  identical either way — the fallback is transparent to the consumer.
- a ROM fake handle must NEVER be given to the Memory Manager (no Dispose/Lock) — it points into ROM; the
  caller treats it read-only and Release-via-this-call (which no-ops for ROM).
- the ROM table is APPEND-ONLY ('feel free to add ... try not to remove any data without making sure no
  one else is using it') and the id convention ($0FFFttii) namespaces it per toolset.
- dataNotFound ($0310) is returned ONLY when no ROM copy exists AND the manager couldn't load it.

## EVIDENCE

ROMDataMgr.ASM GetROMResource: `_ResourceStatus / beq UseROMData`, then `_LoadResource / bcs UseROMData`
(real path), then the `FindLoop: lda TypeList,x / cmp resType ... lda IDList,x / cmp ResID` static walk
with `SizeofEntry` (10) stride and the `{0,0,0}` terminator -> `FoundROMData: adc #HandleTbl` returning
the address of the ptr slot. ReleaseROMResource: `_ResourceStatus / beq UseROMData` then `_ReleaseResource`
at purge level 3, else no-op. The ROMDataArea TypeList/IDList/HandleTbl table + the DefkTransTbl
($0FFF06FF/$8021) + ChooseFont templates are the static payload. Mensch 16-Jan-89; the id-convention
comment is the author's spec.

## PROVENANCE

GS/OS 6.0.1 Misc Toolset ROMDataMgr.ASM — Mensch (16-Jan-89), Harry Yee (ChooseFont template 17-Feb-89),
Dave Lyons (template tweaks 22-Apr-91). (C) Apple 1989-1991. Owned-redrawn; no Apple code copied.

## IMPL (LAYER 2) — ON DEMAND

spec-only: the {probe-manager, load-or-fallback-to-static, return-handle-shaped} graceful-degradation
dispatch. It is reusable for any asset that has a baked-in default + an optional disk override; the
fake-handle return unifies the two. (Composes prim.system.fake_handle_struct.)
