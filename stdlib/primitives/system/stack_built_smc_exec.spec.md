# prim.system.stack_built_smc_exec — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.system.stack_built_smc_exec`
**TAGS:** `{level: kernel, form: spec-only}`  **DOMAIN:** `system/`

> MODE-S owned-redrawn distillation (GS/OS 6.0.1 System Call Manager). No Apple code copied.
> ROLE: Run self-modifying code that is BOTH ROMable AND reentrant, by building the mutable instruction on the per-call STACK instead of patching an instruction in place. Each concurrent/recursive caller gets its own copy, and the routine's own bytes stay immutable (so it can live in ROM).

## ALGORITHM
Patching an opcode operand in place is neither ROMable (you cannot write to ROM) nor reentrant (a second caller corrupts the first's patch). Instead this routine PUSHES a small mutable instruction sequence onto the stack — a block-move opcode (`mvn`, or `mvp` for decrementing moves) plus a trailing `rtl` — then points Direct Page at the stack (`tsc; tcd`) so the pushed instruction's opcode + operand bytes are addressable as DP variables. It sets the block-move opcode for the move direction (`sta <domove`, `mvn`↔`mvp`) and patches the source/dest bank bytes for this chunk (`sta <domove+1` etc.), then transfers into the stack-resident code (the "equivalent of a self-modifying jmp absolute long", executed on the stack "in case we're in ROM"). Because the mutable code lives on the per-call stack frame, concurrent and recursive callers never collide. Teardown relocates the saved return address over the consumed frame bytes and fixes the stack pointer by `clc; adc #stackused; tcs`.

## DATA MODEL
- a stack-resident code frame: the pushed block-move instruction `mvn/mvp <srcbank>,<dstbank>` (the opcode byte itself is patched to `mvp` for decrementing moves; the bank operand bytes are re-patched per chunk) + a trailing `rtl`.
- DP re-pointed at the stack (`tsc; tcd`) so `domove+1`/`domove+2` name the operand bytes.
- a saved return address relocated over the frame on teardown; `stackused` = the fixed frame size added back to SP.

## INVARIANTS
- MUTABLE CODE ON THE STACK, NOT IN PLACE: the modified instruction lives on the per-call stack, so the routine's own bytes are never written — it is ROMable, and each concurrent/recursive caller has an independent copy (reentrant). This is the OPPOSITE tradeoff to in-place SMC (fast but non-ROMable + non-reentrant). [channel: HW-bus/ABI (execution locus)]
- DP RE-POINTED AT THE STACK TO PATCH THE OPERAND: `tsc; tcd` makes the pushed instruction's operand bytes DP-addressable so the bank bytes can be written per chunk before execution. [channel: internal]
- TEARDOWN RELOCATES THE RETURN + RESTORES SP: the caller's return address is moved over the consumed frame bytes and SP is corrected by `adc #stackused; tcs`, so control returns cleanly to the true caller. [channel: side-effect (stack)]

## IMPROVEMENT
none

## EVIDENCE
SCM.src gs_move_info / setupformvx / domvxonstack (~L2108-2312): header note L2108 "executes self modifying code on the stack and therefore is romable and reentrant"; `pea $6b00` (rtl placeholder), `pea $0054` (mvn opcode + low operand), `phd; tsc; tcd`, operand patched `sta <domove+1`, and for decrementing moves the opcode byte itself is patched to `mvp` (m_sdec_ddec L2682-2683: load the `mvp` opcode → `sta <domove`); setupformvx comment "set up for mvn/mvp"; the stack-map comment block L2145-2205 (domove/returnmove/tempcount at fixed DP offsets); `jsr domvxonstack`; comment L2764 "equivalent of a self modifying jmp absolute long", L2782 "execute on stack in case we're in rom"; exit m_abortmove copies `<returnmove` into `<source+1/+2` then `tsc; clc; adc #stackused; tcs`. (Recovered by the PASS-2 kernel DEPTH re-walk; source-line-verified.)

## PROVENANCE
GS/OS 6.0.1 System Call Manager (gsos.os / SCM.src, gs_move_info block-mover). Apple 1988-90. occ. 1 (NEW; the ROMable + reentrant stack-built self-modifying-code technique — recovered by the PASS-2 kernel DEPTH re-walk, 2026-07-06). Distinct from in-place SMC (self_mod_bank_fill / smc_jml_vector_table: fast but non-ROMable + non-reentrant) and from the code-IMMUTABLE stack thunks (rtl_trampoline_call / stack_fw_thunk). Used by directional_blockmove_matrix's hot modes (the MVN-on-stack path).
