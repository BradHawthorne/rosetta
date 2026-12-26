# prim.system.pluggable_compare_sort - CANONICAL SPEC (structural: in-place sort with a pluggable comparator)

TAGS: {level: structural, form: asm}  DOMAIN: system/

OWNED - NO APPLE CODE COPIED.

## ALGORITHM (language-neutral)
Sort a flat strided array IN PLACE by a CALLER-SUPPLIED comparator, with a built-in default. The comparator is the policy seam; the sort is an insertion 'float to place' (each element rises past larger predecessors until it finds its slot) over fixed-stride records, shuffled by raw byte blits.

Flow (SortList2, given a comparePtr + the control handle):
1. Setup: lock+deref the member list, count = DataSize-1 (>=1 or nothing to do), stride = CtlMemSize.
2. Outer: for each 'current' from the 2nd element on, compare against 'gopher' (the predecessor); if current >= gopher, it is already in place.
3. Float: else save current (byte-blit its stride bytes to a stack hold), slide the run between gopher and current DOWN by one stride (memmove), and re-insert current at gopher's old slot - rising while compare says current < gopher.
4. Repeat to the top; unlock the list.

The COMPARATOR seam (compare):
- comparePtr == $00000000: (n/a here) ; comparePtr == $00000001: use the BUILT-IN case-insensitive international compare (upcase each char via intl_upcase_xlate, then lexicographic).
- a real comparePtr: call it via the dynamic long-call (long_call) passing the two member pointers; it returns the order. TWO result ABIs: default = result IN CARRY (carry set = current >= gopher); bit31 of comparePtr set = the comparator pushed its result ON THE STACK (pull it, shift bit0 into carry). This lets a comparator be written in either the carry convention or the (easier for HLLs) stack-return convention.
- bit15 of comparePtr (CompareStrings) = compare GS/OS strings (length-word-prefixed) rather than pascal strings.

## DATA MODEL
- the array: a flat run of stride-byte records (the member-pointer array), locked+deref'd to a base pointer.
- comparePtr: a procptr whose HIGH bits are FLAGS - bit31=result-on-stack, bit15=gs/os-string-mode; values $0001=built-in intl compare.
- the comparator sees two member pointers (current, gopher), returns ordering.
- a stack hold of one stride-sized record (the element being floated).

## INVARIANTS
- The sort is STABLE-ish insertion (float-to-place): equal keys keep relative order because current only rises while strictly < gopher (carry-clear), stopping at the first <=.
- The comparator's result-ABI is selected by a FLAG BIT on the pointer (bit31), not a separate parameter - one comparePtr carries both the address and the calling convention.
- The built-in compare ($0001) is case-insensitive + international (shares the upcase table with ListKey/CompareStrings) - so sort order matches type-select order.
- The float uses raw byte blits at the member stride (sep #$20 8-bit moves) - it sorts the RECORDS, agnostic to their internal layout (the key is whatever the comparator reads).
- The list must be LOCKED for the duration (the records don't move under the in-place shuffle); unlocked on exit.
- At least two members are required, else it is a no-op (the DataSize-1 guard).

## EVIDENCE
SortList2 (listmgr.asm): the float loop (current rises past gopher while compare clears carry, then byte-blit insert); compare reads UseCompare, calls the built-in (skip10, upcase8 lexicographic) for $0001 else long_call's the custom proc; the bit31 (UseCompare+2 bpl/lsr) result-on-stack ABI; bit15 GS/OS-string mode (CompareStrings). The 8-Apr-91-era 'bit 31 = result on stack' + 'comparePtr $00000001 = built-in' change-log entries are the source-grounded invariants.

## PROVENANCE
GS/OS 6.0.1 List Manager Tool#28 listmgr.asm (SortList/SortList2/compare/CompareStrings) - Dan Oliver (the sort), Dave Lyons (the comparator ABI flags + intl built-in); (c) Apple 1986-93. occ. 1. Behavior understanding; no Apple code copied.
