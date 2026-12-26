# prim.system.mm_compact_slide — CANONICAL SPEC (handle-preserving slide-up compaction)

**CANONICAL PRIMITIVE:** `prim.system.mm_compact_slide`
**TAGS:** `{level: kernel, form: spec-only}`  **DOMAIN:** `system/`

> MODE-S source-input distillation of the GS/OS / IIgs Memory Manager XCompact. Owned-redrawn.
> USES `prim.system.blockmove` (MoveData) as the byte engine — cross-ref, not merge.

## ALGORITHM (language-neutral)

Compaction reclaims fragmentation WITHOUT invalidating handles by sliding movable blocks toward one end and rewriting only their addr field. Starting from BestTop (the high boundary), the walk steps block-to-block down the prev-linked master list. For each block it loads the handle fields into a temp ZP frame; if the block is LOCKED or FIXED it is left exactly where it is (immovable anchors the movable blocks pack around). For a movable block it asks CheckFit for the lowest legal address; if that differs from the current one, it writes the new address into the handle's addr@0 field FIRST (so the indirection is updated before the bytes move), sets it as the MoveData destination, and slides the bytes up. Because the handle addr is rewritten in place, every caller transparently follows the block. The walk ends when prev is nil. The whole pass runs under a relocated ZP frame so it has scratch without touching the caller's DP.

## DATA MODEL

per-block temp ZP frame: Hndl1/Hndl2 (current+prev handle ptrs), Addr/Addr1/Addr2 (new/candidate/old), Size (=Count, move length), Attr/Owner. BestTop = high watermark; CheckFit returns addr1 = lowest legal placement. MoveData uses {Source=Addr, Dest=Addr1, Count=Size}.

## INVARIANTS

- the handle addr field is rewritten BEFORE the byte move so no window exists where a handle points at stale bytes (made atomic w.r.t. observers under the busy semaphore).
- locked AND fixed blocks are NEVER moved (the fixed points compaction packs around).
- the walk is monotonic down the address-ordered list (prev links), so a block is only ever slid toward already-finalized lower blocks — no block is moved twice.
- ZP is relocated to a temp frame for the pass and EXACTLY restored (a partial restore corrupts the caller).

## EVIDENCE

mm.asm XCompact: BestTop -> StartXTop, the NextBlock loop, the 'bit #attr_locked+attr_fixed / bne NextBlock' immovable skip, CheckFit, 'ItMoved' writing addr1 into [Hndl1] then MoveData ('Hndl1 unchanged!!!!'), the balanced ZP/stack restore. Bank 0/1 optimization (rev 2.00 change log).

## PROVENANCE

GS/OS / IIgs Memory Manager XCompact/NextBlock/CheckFit/MoveData — Rich Williams (1986; bank-0/1 optimization rev 2.00 Sept 1986). occ. 1. MODE-S; no Apple code copied.

## IMPL (LAYER 2) — ON DEMAND

spec-only: the slide loop is asmiigs-native on demand (MoveData = `prim.system.blockmove`); stays delegated until heap-delta + silicon (rule 5).

---
