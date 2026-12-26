# prim.hi.list_compare_sort — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.hi.list_compare_sort`
**TAGS:** `{level: hi-behavior, form: spec-only}`  **DOMAIN:** `hi/`

> MODE-S owned-redrawn distillation (GS/OS 6.0.1). No Apple code copied.

## ALGORITHM

The List Manager's _SortList takes a caller comparator and a list; it calls the comparator with pointers to two member records and expects the answer in the CARRY flag (set = first >= second / swap, clear = in-order). The comparator MUST be stateless (no globals, no DP of its own — it carves its frame from the stack like the other reentrant hooks). Procedure: (1) carve a stack frame, deref both member ptrs to the two pstrings. (2) Mode-detect: if the first char is ':' ($3A) or '.' ($2E) we're in volume-list mode and skip one leading byte (the device-type marker). (3) Byte-by-byte case-insensitive compare in short-accumulator mode: for each index, end-of-string-2 => first is greater (carry set), end-of-string-1 => less (carry clear), else compare (byte AND $DF to fold case) — equal continues, unequal leaves the CPU carry as the verdict. (4) Tear down preserving the carry across the stack-adjust (php/clc/adc/plp) and rtl.

## DATA MODEL

Inputs: sptr1, sptr2 (ptrs to member ptrs). Locals: strg1/strg2 (the deref'd pstring ptrs), tempReg. Output: CARRY (set=>swap). No persistent state — the comment 'uses no local storage or variables' is the contract.

## INVARIANTS

- Verdict is returned in CARRY, and the carry MUST survive the frame teardown (php/plp bracket around the stack-pointer adjust) — losing it returns a random sort order.
- Comparator is STATELESS (the List Manager may call it arbitrarily, reentrantly) — no DP/global access, frame is stack-carved.
- Case folding is AND $DF (clears the lowercase bit) so the sort is case-insensitive (the ORR 7/24/89 lower-case-sorts-right fix).
- Volume-list mode skips the leading device-marker byte (':'/'.') so volumes sort by name not by marker (25-Mar-91 DAL: 'wasn't working right before' — the xba/and-$00FF first-byte extract).
- Short-mode compare must be re-widened (longm) before the carry-preserving exit.

## EVIDENCE

sf.asm CompareRoutine (lines ~5760-5839): stack-carve, deref both, the ':'/'.' volume-mode leading-skip, the AND $DF case-fold loop, greater/lessthan setting carry, the php/clc/adc#20/plp carry-preserving teardown. Passed to _SortList at `PushLong #CompareRoutine / _SortList` (custompopup BuildVolumeList + sf.asm BuildList). Header change-log 7/27/89: 'added back as a List Manager proc passed to _SortList … uses no local storage or variables.'

## PROVENANCE

GS/OS 6.0.1 StdFile sf.asm (CompareRoutine) — original ORR (case-correct sort 7/24/89), volume-mode DAL (25-Mar-91). occ. 1 (used by both the file list and the volume list).

---
