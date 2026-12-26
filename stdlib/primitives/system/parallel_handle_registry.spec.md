# prim.system.parallel_handle_registry — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.system.parallel_handle_registry`
**TAGS:** `{level: structural, form: spec-only}`  **DOMAIN:** `system/`

> MODE-S owned-redrawn distillation (GS/OS 6.0.1). No Apple code copied.

## ALGORITHM

Hold one logical record set (here: the installed-font database) as several index-synchronized lists, each its own resizable handle. A single parameterized Lock(index)/UnLock(index) routine takes a fixed byte offset X identifying the list: it copies handle[X] into a scratch slot, sets the memory-manager locked bit ($8000 in the attribute word at +4), dereferences it, and stores the live pointer into the X-parallel pointer-cache slot (TempPtr,x). Each named wrapper (LockFamList ldx #12, LockFileList ldx #4, LockNameList, LockIDList, LockMDList, LockItemList) is a one-line `ldx #N / brl Lock`. UnLock clears the bit symmetrically. Records in different lists relate by SHARED INDEX (e.g. fam entry i <-> name offset i), so a query walks one list and indexes the siblings, never chasing pointers between heaps. The lists persist to a FONT.LISTS file (load/save the whole parallel set together: SaveListPtrs/GetListHandles).

## DATA MODEL

TempHandle[] / TempPtr[] parallel arrays indexed by a per-list even offset constant; each list a separately-growable handle. Persistence: a single FONT.LISTS file holding all lists' bytes with a header of sizes.

## INVARIANTS

- lists are INDEX-PARALLEL: list[k] entry i corresponds to list[j] entry i; growth/shrink keeps them in lockstep (ShrinkLists shrinks all together).
- Lock/UnLock are reentrancy-symmetric and parameterized by a COMPILE-TIME offset constant (one Lock body, N thin wrappers) -> the canonical re-impl is one routine + a table/param, not N copies.
- the locked bit is set on the HANDLE attribute word BEFORE deref so a compaction can't move the block while the cached pointer is live (the indirection-stability contract of mm_handle_model).
- the whole parallel set loads/saves as a unit (atomic registry) so the file is internally consistent; a partial write destroys+recreates (11-13-89 Mensch: never leave a partial FONT.LISTS).

## EVIDENCE

Lock/UnLock PROC + the LockFamList/LockFileList/... ldx #N wrappers in fm.asm; the FamList/IDList/NameList/FileList/ItemList/MDList list family; SaveListPtrs/GetListHandles/ShrinkLists. Dated invariant: 11-13-89 Mensch (atomic FONT.LISTS), 3-24-89 Mensch+DAL (ReadFontLists crash on inconsistency).

## PROVENANCE

GS/OS 6.0.1 FontMgr fm.asm — Bennet Marks, Cheryl Ewy, Mensch, Dave Lyons. (c)Apple 1986-1991. occ.1. MODE-S, owned-redrawn.

## IMPL (LAYER 2)

- **form**: spec-only
- **note**: a C/asm impl on demand; the Lock(index) bracket is the small asm kernel, the registry is structural. Pairs with mm_handle_model (indirection stability) + resource_store (the single-store sibling).

---
