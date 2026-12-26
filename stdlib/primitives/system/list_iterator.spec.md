# prim.system.list_iterator - CANONICAL SPEC (kernel: higher-order collection iterator)

TAGS: {level: kernel, form: asm}  DOMAIN: system/

OWNED - NO APPLE CODE COPIED. House-format re-authored.

## ALGORITHM (language-neutral)
The higher-order 'walk a collection, apply a caller-supplied routine to each element, stop early on demand' combinator - map/find-first/for-each over the member array, ROM-resident-safe (the routine address is held ON THE STACK, never in self-modifying code).

Mechanism (walkOfLife: A = routine-addr-less-1):
1. Save (routine-addr-1) on the stack (it lives there for the whole walk - the ROM-safe replacement for the original self-modifying JSR target).
2. For member-index = 1..DataSize: compute the member pointer (getmemptr/derefMem -> cworkptr/cworkptr2), pass the index in A, and CALL the routine via a pha/rts trampoline (push the stack-held addr, rts to it).
3. The routine returns CARRY: set = QUIT EARLY (the walk stops, returns this index in A, carry set); clear = CONTINUE.
4. On natural end (index reached DataSize), return carry clear. The bounds check is BEFORE the call (17-Apr-89 HY: stop when index==DataSize, don't getmemptr past the end).

It is the engine behind list_first (routine=matchMember, quit on the first MEM_SEL member) and ck_deselected (routine=selector, flip-and-redraw each in-range member) - the same walk, different per-element proc.

## DATA MODEL
- input: A = (routine address - 1); cptr = collection base; DataSize = element count; CtlMemSize = element stride.
- the routine sees: A = element index, cworkptr = &element, cworkptr2 = element's deref'd payload.
- the routine returns: carry (quit/continue).
- stack frame (DefineStack): Counter, ReturnAdr, RoutineAdr - the routine addr persisted across iterations.

## INVARIANTS
- ROM-resident-safe: the per-element routine address is held on the STACK and reached via a pha/rts trampoline - NO self-modifying code (the 30-Aug-88 SG rework; the original wrote the JSR operand).
- The bounds check precedes the deref: the walk computes the NEXT member pointer only while index < DataSize, so it never dereferences a one-past-the-end member (17-Apr-89 HY off-by-one fix).
- Carry is the universal continue/quit channel - a find-first returns the hit index with carry set, a for-each runs to completion with carry clear.
- The element pointer is recomputed per step (getmemptr handles ptr/handle/resID via derefMem) - the iterator is agnostic to the member's reference kind.
- The per-element routine may have side effects (ck_deselected writes MEM_SEL + redraws) or be pure (matchMember tests) - the combinator imposes only the carry contract.

## EVIDENCE
walkOfLife (listmgr.asm) pushes (addr-1), loops index 1..DataSize calling via CallRoutine (lda RoutineAdr,s/pha/txa/rts), honors carry to exit2, checks cmp DataSize/beq exit BEFORE getmemptr. The DefineStack Counter/ReturnAdr/RoutineAdr makes the routine addr stack-resident. The dated fixes (30-Aug-88 SG no-self-modify, 17-Apr-89 HY off-by-one) are the source-grounded invariants.

## PROVENANCE
GS/OS 6.0.1 List Manager Tool#28 listmgr.asm (walkOfLife/CallRoutine) - Dan Oliver (original), Steven Glass (ROM-safe stack-resident rework), Harry Yee (off-by-one); (c) Apple 1986-93. occ. 2 (list_first, ck_deselected). Behavior understanding; no Apple code copied.
