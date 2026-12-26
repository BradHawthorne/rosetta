# prim.loader.handle_registry_list — CANONICAL SPEC (compaction-safe doubly-linked HANDLE list)

**CANONICAL PRIMITIVE:** `prim.loader.handle_registry_list`
**TAGS:** `{level: structural, form: spec-only}`  **DOMAIN:** `loader/`

> MODE-S source-input distillation of the GS/OS 6.0.1 System Loader Struct.a + Loader.Equates. Owned-redrawn.
> MERGE-candidate with `prim.system.mm_handle_model` (doubly-linked-handle list) — both authored this pass;
> kept distinct (this is the loader's three-table registry; mm is the heap master list). Cross-referenced.

## ALGORITHM (language-neutral)

A relocatable doubly-linked registry: each node is itself a Memory-Manager handle, and the node's first 8 bytes are {handle-to-next, handle-to-previous}. Add_Link inserts a node (if the list is empty the head handle becomes the new node; otherwise the new node is linked at the front and the old head's prev is fixed). Find_* performs a keyed linear walk: dereference head -> compare the node's key fields -> follow next until match or null. Because nodes are HANDLES (not pointers), the list survives Memory-Manager compaction — every traversal re-dereferences. The loader instantiates this ONE structure three ways via a per-table key + entry layout: the Memory-Segment Table (key = UserID+FileNum+SegNum), the Pathname Table (key = UserID+FileNum), and the Jump-Table List (key = UserID).

## DATA MODEL

Node prefix (all three): Next(handle,L)@0, Prev(handle,L)@4, then UserID(W)@8 + table-specific key/payload. Head = a handle stored in Globals per table. Find input: the composite key. Output: pointer/handle to the matching node, or not-found.

## INVARIANTS

- nodes are HANDLES, never raw pointers — every walk re-dereferences so the list is compaction-safe.
- the first 8 bytes of EVERY node are reserved for {next,prev} handles regardless of table.
- the same link/insert/find machinery backs three semantically distinct registries — the differences are purely the key comparator and the payload offsets (parameterize, do not triplicate).
- an empty list is a null head handle; insertion into an empty list seeds the head from the new node's handle.

## EVIDENCE

Struct.a Add_Link/Find_MemSeg/Find_Pathname (the link+walk core) + Loader.Equates MS_*/PT_*/JT_* entry-offset equates (the three uniform {Next,Prev,UserID,...} layouts).

## PROVENANCE

GS/OS 6.0.1 System Loader, Struct.a + Loader.Equates — Lou Infeld / Greg Branche. (c) Apple 1986-1992. occ. 3. MODE-S; no Apple code copied.

## IMPL (LAYER 2) — ON DEMAND

c (cciigs) parameterized list on demand.

---
