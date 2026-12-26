# prim.system.reg68k_pseudostack — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.system.reg68k_pseudostack`
**TAGS:** `{level: kernel, form: asm}`  **DOMAIN:** `system/`

> MODE-S owned-redrawn distillation (GS/OS 6.0.1). No Apple code copied.

## ALGORITHM
Emulate the MC68000 MOVEM <reglist>,-(SP) / MOVEM (SP)+,<reglist> instruction on the 65816 for a porting layer that keeps fourteen 32-bit 'registers' (D0-D7, A0-A5) in direct-page/static memory. A single A-register bitmask selects which subset to save (push) or restore (pop). The trick: rather than maintain a software stack pointer and index every push, the routine TEMPORARILY hijacks the real hardware stack — `tsx; txy` saves the caller's SP into Y, `ldx stack_index; sei; txs` repoints S at a private 1KB bank-0 pseudo-stack, then each selected register's two 16-bit halves are pushed with the fast native `phx`/`pei` (so the hardware push hardware does the addressing), then `tsc -> stack_index` snapshots the new pseudo-SP and `tyx; txs` restores the caller's real stack. Interrupts are disabled (sei) for the entire window because S is pointing at non-stack memory. push walks D0->A5 with `lsr a` peeling the low bit each step (low bit first); pop walks A5->D0 with `rol a` (reverse). The pseudo-SP is bounds-checked against stack_ptr (overflow) / stack_size (underflow) and a violation is FATAL (jml sys_death). The 1992 Benaresh rework moved the pseudo-stack from an Info-Mgr segment into bank $00 specifically so phx/pei/stack-relative ops are legal, yielding a 7.7% Finder file-copy speedup.

## DATA MODEL
Inputs: A = register-select flag word (push layout: bit i = Di for i<8, bit 8+j = Aj; pop layout is the same set shifted <<2 so the SAME constant works for both by the caller pre-shifting). Emulated registers: d0..d7 (4B each, EXPORTed from main), a0..a5 (4B each, on FST direct page). Pseudo-stack: 1024B bank-0 Memory-Manager handle (locked, fixed bank, can't-cross-bank/page) allocated at init_fst; stack_ptr = base-1 (lowest valid -1), stack_index = current pseudo-SP (a real bank-0 address since the 1992 rework), stack_end = base+size.

## INVARIANTS
- Interrupts MUST be disabled (sei) for the whole window S is repointed — an IRQ taken while S points at the pseudo-stack would push the IRQ frame into FST data and corrupt it; plp at the end restores the caller's I state.
- The caller's real SP MUST be preserved across the window (here in Y, '*** PRESERVE Y UNTIL END! ***') and restored before rts — losing it loses the return address.
- The pop flag word MUST be the push flag word shifted <<2 (the caller passes `#(flags) << 2` to pop) so push-low-bit-first and pop-reverse address the SAME registers in mirror order; a mismatch restores the wrong registers.
- Overflow (pseudo-SP < stack_ptr) and underflow (pseudo-SP > stack_end) are UNRECOVERABLE — a deeper recursion than max_btree_depth would blow the 1KB stack; the engine bounds tree depth to 8 precisely so this can't happen in correct operation, and treats a breach as sys_death.
- The pseudo-stack lives in bank $00 (post-1992) so phx/pei/tsc/tcs are valid; a non-bank-0 pseudo-stack breaks the stack-relative fast path.
- Register halves are pushed lo-word-then-hi-word (phx |dN; phx |dN+2) and popped in mirror so the 32-bit value round-trips.

## EVIDENCE
push_regs/pop_regs verbatim (hfs.fst.btree ~321/~536): the php;tsx;txy;ldx stack_index;sei;txs window, the per-bit `lsr a / bcc do_dN+1 / ldx |dN; phx; ldx |dN+2; phx` ladder, `pei a0/pei a0+2` for a-regs, `tsc; sta stack_index; tyx; txs; plp; cmp stack_ptr; bcc overflow` epilogue, and `overflow: lda #bt_stack_overflow; jml sys_death`. The flag-word bit layout + the <<2 pop convention is documented in the header ASCII diagram and every caller passes `lda #f_dX+f_aY` to push and `lda #(...)<<2` to pop. Revision history documents the bank-0/speed rework (Benaresh 3/23/92, 7.7%).

## PROVENANCE
GS/OS 6.0.1 HFS FST push_regs/pop_regs (Cary Farrier orig.; Monte Benaresh 1992 bank-0 perf rework) (occ. 1)

## SIGNATURE
push_regs(A=flagword): php;tsx;txy(save real SP);ldx stack_index;sei;txs(switch S to pseudo-stack);then per flag bit lsr-into-carry, bcc skip, else phx the emulated d0..d7/a0..a5 halves (pei for a-regs); tsc->stack_index; restore real SP; cmp stack_ptr (overflow guard)->sys_death. pop_regs mirrors (rol order reversed, underflow guard). flag word = bit0..7 D0-D7, bit8..13 A0-A5
