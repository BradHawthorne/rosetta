# prim.system.dispatch_table_install — CANONICAL SPEC (copy-on-write dispatch-table patch/grow)

**CANONICAL PRIMITIVE:** `prim.system.dispatch_table_install`
**TAGS:** `{level: structural, form: spec-only}`  **DOMAIN:** `system/`

> MODE-S source-input distillation of the GS/OS 6.0.1 Tool Locator SetTSPtr/GrowTables. Owned-redrawn.
> This IS the GS/OS-guts surface an owned tool-set re-implementation installs against (the proven IntMath install).

## ALGORITHM (language-neutral)

Install or replace a tool set's Function Pointer Table in the dispatch table, lazily promoting it from ROM to RAM and growing it as needed:
1. GUARD — refuse to patch protected tool sets (TS 1 = Tool Locator, TS 5 = Desk Mgr) until the system's FPatchLoaded bit is set (forces ROM versions during early boot).
2. COPY-ON-WRITE — if the active TPT still lives in ROM (high byte $FE) or points at the dummy table, allocate a RAM handle of count*4, BlockMove the ROM TPT into it, and repoint the master pointer.
3. GROW — if the new TSNum exceeds the current count, resize the TPT handle (and the parallel WAP table) to (TSNum+1)*4, fill new slots with the DummyTable / zero WAP, bump the count.
4. MERGE-INSTALL — write the new FPT pointer into the TPT slot; then for every function entry in the new FPT that is ZERO, copy the OLD tool's pointer into it — so a PATCH table need only list the functions it changes (zero = inherit).
5. BOOTINIT — call the newly-installed tool's BootInit, except never run a Memory-Manager BootInit still in ROM (AppleWorks-GS workaround).

## DATA MODEL

in = {UserOrSystem flag, TSNum word, FTablePtr long}. Operates on TPTPtr/WAPTPtr (or U_ variants). Handles TL-attributed (attrNoSpec+attrLocked, TLUserID $9001), allocated top-down.

## INVARIANTS

- zero FPT entry => INHERIT old pointer (the patch-overlay semantic — additive, never drops an unlisted call).
- TS 1/5 system-patch is IGNORED pre-FPatchLoaded.
- ROM TPT is promoted to RAM before any write (copy-on-write; ROM never mutated).
- growing the TPT grows the WAP table in lock-step (parallel arrays).
- a freshly-grown slot defaults to DummyTable + zero WAP.
- install ends by BootIniting the new tool, except an in-ROM MemMgr init is skipped.

## EVIDENCE

tl.asm SetTSPtr/GrowTables/ResetTPTPtr read as source; the zero-inherits-old merge + the copy-on-write ROM->RAM promotion. An owned re-implementation installs its surfaces by SetTSPtr-merging an FPT listing ONLY the owned calls (zero elsewhere) — this entry is the contract that makes that additive.

## PROVENANCE

GS/OS 6.0.1 Tool Locator — Steven Glass (original; 5-Jun-86 OldTSPtr fix, 1.1 grow-table fix, 24-Oct-88 TS1/5 guard, 07-Dec-88 MemMgr-ROM-init skip); Mensch (3/2/89 default-table detection). occ. 1. MODE-S; no Apple code copied.

## IMPL (LAYER 2) — ON DEMAND

spec-only: the documented patch-install vector for owned re-impls.
