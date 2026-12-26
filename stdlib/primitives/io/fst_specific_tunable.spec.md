# prim.io.fst_specific_tunable — CANONICAL SPEC (the FSTSpecific private call-space + tunable-table swap with coherence broadcast)

**CANONICAL PRIMITIVE:** `prim.io.fst_specific_tunable`
**TAGS:** `{level: manager, form: spec-only}`  **DOMAIN:** `io/`

> Source-input distillation of the GS/OS 6.0.1 MS-DOS FST `fst_specific` (Bryan Atsatt; DAL
> set_map_table broadcast 25-Aug-92). Owned-redrawn. GS/OS gives each FST ONE call number (FSTSpecific,
> $33) as a PRIVATE, self-described sub-dispatched extension space. The MS-DOS FST uses it to expose its
> filetype-map as a TUNABLE: get-size/get/set the live map table — and a SET re-skins every mounted volume
> coherently by walking the VCR list and posting a volume-changed event per affected volume. No byte-copy.

## ALGORITHM (language-neutral, owned-redrawn)

**(1) THE PRIVATE DOOR.** The single GS/OS FSTSpecific call carries a command number as its first real
parameter; the FST validates pcount (==3) then range-checks the command (< 4) and sub-dispatches through its
own small jump table (`specific_cmds`: map_enable, get_map_size, get_map_table, set_map_table). This is an
FST-OWNED, additive extension space invisible to the generic call dispatcher — new capability is a new
command number, never a new GS/OS call.

**(2) THE TUNABLE TABLE.** map_enable toggles the suffix-map on/off; get_map_size returns the live map's byte
size; get_map_table copies the live map out (the caller first sizes, then fetches); set_map_table REPLACES
the live map with a caller-supplied table (re-allocating the heap buffer to the new size and copying it in).
The filetype classifier (`prim.io.suffix_type_map`) reads through the same buffer, so a SET takes effect
immediately and globally.

**(3) THE COHERENCE BROADCAST.** Because changing the map changes how EVERY already-mounted MS-DOS file is
typed, set_map_table (and map_enable) WALK THE VCR LIST and, for every VCR owned by this FST, post a
volume-changed system event — so the Finder/clients re-read the now-differently-typed directory. The table
swap is not silent: it actively invalidates the derived view across all mounted volumes (the cache-coherence
step that makes a global reclassification safe).

## DATA MODEL

- the FSTSpecific param block: {pcount=3, ..., command_num@+4, command-specific params}.
- `specific_cmds` = a 4-entry word jump table (map_enable/get_map_size/get_map_table/set_map_table).
- the live map: map_buffer_vp (heap), map_enable_flag.
- the broadcast: a VCR-list walk + post_volume_changed (the volume-change event) per FST-owned VCR.

## INVARIANTS

- the FSTSpecific space is FST-PRIVATE + additive: a new command is a new number, range-checked, never a GS/OS
  call-number change (the extension-without-API-break contract).
- get is a TWO-STEP (size then fetch) so the caller can right-size its buffer (an option-list-style protocol).
- a SET that changes classification MUST broadcast volume-changed to every FST-owned VCR — otherwise stale
  directory views show the OLD types (the coherence invariant; DAL added the walk 25-Aug-92).
- pcount is validated (==3) before dispatch (the 25-Aug-92 guard) — a malformed call cannot wild-dispatch.
- the table swap re-allocates to the new size (additive/replace, never an in-place overflow).

## EVIDENCE

MSDos.Calls.aii `fst_specific`: the `cmp #3 bne invalid_pcount` guard, `ldy #4 / lda command / cmp #4 / bcs
bad_opnum / asl / jsr (specific_cmds,x)` self-dispatch, the `specific_cmds` 4-entry table. set_map_table
re-allocs map_buffer_vp and copies the new table; map_enable/set_map_table then walk the VCR list posting
`post_volume_changed` per MS-DOS VCR (the 25-Aug-92 DAL change-log: "map_enable and set_map_table now walk
the VCR list and post a volume changed event for every swapped-in MS-DOS VCR").

## PROVENANCE

GS/OS 6.0.1 MS-DOS FST (`fst_specific`/`set_map_table`/`map_enable`) — Bryan Atsatt (dispatcher, 1987),
David A. Lyons (DAL, 25-Aug-92 VCR-walk broadcast + pcount guard). (C) Apple 1987-1992. No Apple code copied.

## IMPL (LAYER 2) — ON DEMAND

spec-only: a private command-dispatched tunable-table manager + a per-affected-instance coherence broadcast,
parameterized by {command set, tunable, broadcast event}. A per-FST customization (a user-editable type map,
mount options) reuses it; the coherence broadcast is the model for any live-reconfig that invalidates a
derived cache.
