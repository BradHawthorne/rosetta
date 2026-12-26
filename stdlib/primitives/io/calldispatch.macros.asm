;-----------------------------------------------------------
; calldispatch.macros.asm - primitive: range-checked call-number jump dispatch
; Part of the Rosetta Primitive Library (stdlib/primitives/)
;
; OWNED, RE-AUTHORED IP. Re-drawing of the GS/OS FST entry-point dispatch idiom,
; recognized during an owned-redrawn distillation of the AppleShare FST header.
; NOT a byte-copy; the understood technique redrawn into our macro form.
;
; CANONICAL PRIMITIVE: prim.io.call_dispatch
; TAGS: {level: structural, form: asm}   (jump-table dispatch with bounds guard)
;
; ===== CANONICAL SPEC (LAYER 1 - language-neutral, ISA-neutral, durable) =====
;   ALGORITHM:  A subsystem with ONE entry point serving N numbered operations
;     dispatches on a call number passed PRE-DOUBLED in the X index register
;     (call# * 2, because each table slot is a 2-byte address). It first
;     RANGE-CHECKS the index against the table extent; an out-of-range call
;     takes the error path (return a "bad call number" code, carry set), NOT a
;     wild jump. In range, it does an indirect jump through the word table:
;     `jmp (table-2,X)` (the -2 absorbs the 1-based call numbering so call #1
;     indexes the first slot). Unsupported-but-in-range operations point their
;     slot at a common error handler, so the table is dense and total.
;   DATA MODEL:  table = a contiguous array of `dc.w handler` addresses, call #1
;     first. `max_cmd` = (table_end - table_start) = the byte extent used for the
;     bounds check (max_cmd/2 = number of operations). X = call# * 2 on entry.
;   INVARIANTS:  NO call number can cause an out-of-table jump (the bounds check
;     precedes the indirect jump). Every in-range slot is a valid handler or the
;     shared error handler (the table is total over [1..N]). The doubling is the
;     caller's responsibility (X already = call# * 2). Reserved/unsupported
;     numbers route to one error handler, keeping the table a complete map.
;   EVIDENCE:  recognized as the FST app_entry / sys_entry dispatch: `cpx
;     #max_cmd+1 / bge cmd_err / jmp (cmd_tbl-2,x)`, with the command table a run
;     of `dc.w handler` and every unhandled GS/OS call wired to `cmd_err`
;     (bad_call_num). Correctness argued from the bounds-before-jump invariant.
;   PROVENANCE: GS/OS 6.0.1 AppleShare FST header (cmd_tbl/app_entry) - Mark Day
;     (MSD), maint. David A. Lyons (DAL). Source-input distillation.
;
; SIGNATURE (recognition fingerprint):
;   - call number pre-doubled in X (call# * 2); class in Y similarly
;   - `cpx #limit+1` / `bge error` bounds check BEFORE the jump
;   - `jmp (table-2,x)` indirect through a `dc.w handler,...` word table
;   - reserved/unsupported slots all point at a single error handler
;-----------------------------------------------------------

;-----------------------------------------------------------
; _CallDispatch - bounds-check X (=call#*2) and indirect-jump through a word table
;
; The canonical single-entry numbered-operation dispatcher. X holds the call
; number already multiplied by 2. If X is past the table, branch to &errlbl
; (the caller returns bad_call_num); otherwise jump through &table (1-based, so
; the table base is biased by -2).
;
; INPUT:
;   &table  = symbol of the FIRST table word (call #1's handler address)
;   &limit  = the table byte extent (e.g. max_cmd = table_end - table_start);
;             a call is in range iff X < &limit (i.e. X <= &limit-2)
;   &errlbl = label for the out-of-range path (return bad_call_num, carry set)
; INPUT REG: X = call number * 2
; OUTPUT: control transfers to table[call#] or to &errlbl; never out of bounds.
; CLOBBERS: status (the cpx). Does not return (it jumps).
;-----------------------------------------------------------
        MACRO
&lab    _CallDispatch &table,&limit,&errlbl
&lab    cpx #&limit         ; X past the last in-range index?
        bge &errlbl         ; yes -> the bad-call-number path (no wild jump)
        jmp (&table-2,x)    ; 1-based: call #1 -> first slot; indirect word table
        MEND
