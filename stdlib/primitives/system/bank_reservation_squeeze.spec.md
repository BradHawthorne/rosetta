# prim.system.bank_reservation_squeeze - CANONICAL SPEC (structural / heap-layout shaping)

TAGS: {level: structural, form: spec-only}  DOMAIN: system/

OWNED - NO APPLE CODE COPIED.

## ALGORITHM (language-neutral)
A boot-time idiom that shapes the Memory Manager's free pool to a predictable layout before an app makes its real (fixed-address / bank-aligned) allocations. The app first allocates the ONE special block it needs at a known fixed bank/address (e.g. a shadowed screen at $01/0800), verifies it landed there, then COMPACTS memory and, for each remaining whole bank it wants kept contiguous, allocates a fixed-bank locked handle for that bank and immediately DISPOSES it -- a touch-and-release that forces the compactor to coalesce free space into whole-bank runs. A final compact leaves the pool in the desired shape, so subsequent fixed/bank/page allocations succeed deterministically.

## DATA MODEL
- the critical fixed allocation (verified: deref and check the returned address == expected, else fatal).
- a sequence of {NewHandle(fixed,bank,locked, bank base addr); DisposeHandle} pairs, one per bank to coalesce, around CompactMem calls.
- the attributes: locked + fixed + bank-aligned (+ page-aligned for the tool DP block).

## INVARIANTS
- VERIFY THE FIXED LANDING: a fixed-address allocation is checked (dereference + compare to the wanted address); a mismatch is fatal -- the layout assumption is asserted, not hoped.
- TOUCH-AND-RELEASE COALESCES: allocating then freeing a whole-bank fixed handle forces the compactor to gather free space into that bank's run; the block is not kept -- its only purpose is to drive compaction.
- COMPACT BRACKETS THE SQUEEZE: CompactMem before and after the reserve/release sequence ensures the pool is settled into the intended shape.
- ORDER MATTERS: the critical fixed block is allocated FIRST (so it claims its address before the pool is disturbed); the coalescing passes follow; the tool DP block last.
- IT IS A CLIENT IDIOM, NOT A MM FEATURE: it uses only public NewHandle/DisposeHandle/CompactMem + the fixed/bank attributes -- portable to any heap with fixed-address + compaction semantics.

## EVIDENCE
InitialSeg (InitSeg.aii): NewHandle $B000 fixed at $01/0800 then `cmp #$0800 / cmp #$01 bne ITNoShadow` (verify), `_CompactMem`, then six `NewHandle(AttrLocked+attrFixed+attrBank, $030000..$080000) / _DisposeHandle` pairs, `_CompactMem` again, then NewHandle the $0300 tool DP block fixed/page/bank at bank 0.

## PROVENANCE
GS/OS 6.0.1 Animation Toolset Tool#037 InitSeg.aii InitialSeg -- Jim Mensch (Two Guys and a Cabbage), Apple 1990. (c) Apple 1988-1993. occ. 1. Behavior understanding; no Apple code copied.
