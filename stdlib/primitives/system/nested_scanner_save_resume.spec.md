# prim.system.nested_scanner_save_resume — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.system.nested_scanner_save_resume`
**TAGS:** `{level: kernel, form: spec-only}`  **DOMAIN:** `system/`

> MODE-S owned-redrawn distillation (GS/OS 6.0.1 System Call Manager). No Apple code copied.
> ROLE: The one-level input-substitution mechanism inside the GS/OS System Call Manager's pathname scanner. When a partial pathname opens with a prefix designator (e.g. `8/`, `*/`, `@/`), the scanner must first emit the EXPANDED prefix string and then resume scanning the original remainder. Rather than a re-entrant call or a heap-backed recursion context, it pushes the entire scanner cursor as one fixed 8-byte bundle onto the hardware stack, retargets the cursor at a SUBSTITUTED source (the prefix string), consumes it into the output, then pops the bundle to resume the outer scan exactly where it left off — a bounded, single-level manual recursion with a known, tiny stack cost.

## ALGORITHM
At `contin` the four direct-page cursor cells are pushed as a unit — `pei <in_ptr+2` / `pei <in_ptr` / `pei <in_curr` / `pei <in_end` — capturing the far pointer to the partial-pathname string plus the `[current, end)` offset window. `get_pfx` then returns a far pointer to the SUBSTITUTED source (the prefix string) in Y:X (Y = high word, X = low word; MSB of Y set means the prefix is null). The cursor is retargeted onto it (`sty <in_ptr+2` then, once non-null, `stx <in_ptr`), and the window is reframed to that string: `in_curr` set to `$0002` (past the class-1 length word) and `in_end` computed from the leading length word (`lda [<in_ptr]; inc a; inc a`). `copy_xlate` then consumes the substituted source into the head of the output string and a separator is appended. The cursor is restored by popping the bundle in exact reverse (LIFO) order — four `ply` / `sty` pairs writing back `in_end`, `in_curr`, `in_ptr`, `in_ptr+2` — leaving the cursor pointed at the ORIGINAL partial pathname; the outer scan resumes on the remainder after the prefix as if the inner pass never touched it. Early-out paths (a null prefix on a call that is not a `set_prefix`, or an output-string allocation failure) do NOT fall through the `ply` restore; each instead calls `pop_stack`, which discards the 8 saved bytes while sliding the return address up the stack, so the single 8-byte push is balanced on every exit.

## DATA MODEL
- scanner cursor: four direct-page words `{in_ptr (low), in_ptr+2 (high), in_curr, in_end}` = one far pointer plus a `[current, end)` offset window into a GS/OS class-1 (length-word-prefixed) string.
- saved slot: 8 contiguous bytes on the hardware stack (four `pei` pushes), consumed LIFO.
- substituted source: the prefix string returned by `get_pfx` (far pointer in Y:X); reframed with `in_curr = 2`, `in_end = length + 2`.
- `pop_stack`: a return-address-preserving 8-byte stack discard used on the early-out exits so the saved bundle is dropped without a matching restore.

## INVARIANTS
- ONE BOUNDED RECURSION LEVEL, NO DYNAMIC CONTEXT: the substitution nests exactly one deep, so the entire re-entrancy cost is a fixed 8-byte push on the hardware stack — no heap-allocated context, no depth counter, no re-entrant scanner. [channel: internal (nesting cost)]
- THE CURSOR IS AN ATOMIC 4-WORD BUNDLE, SAVED/RESTORED LIFO: the four direct-page cells `{in_ptr+2, in_ptr, in_curr, in_end}` are pushed as a unit and popped in exact reverse order, so the restore is byte-exact regardless of how the inner pass mutated them. [channel: internal (cursor state)]
- REDIRECT THEN RESUME: between save and restore the cursor is retargeted onto the substituted source and fully consumed; after restore the outer scan continues on the ORIGINAL remainder as though the inner pass never occurred. [channel: input (source substitution) -> output (emit prefix, then remainder)]
- EVERY EXIT BALANCES THE STACK: the fall-through path restores via four `ply`/`sty` pairs; every early-out (null prefix, allocation failure) instead calls `pop_stack`, which discards the 8 saved bytes while preserving the return address — so the 8-byte push is matched on ALL control paths, normal or error. [channel: control-flow (stack discipline)]

## IMPROVEMENT
none

## EVIDENCE
Anchored by ROUTINE LABEL in SCM.src (the `continue_pref` / `contin` prefix-expansion region). NOTE: SCM.src is CR-terminated (classic-Mac line endings), so absolute line numbers drift by thousands depending on how a tool splits lines — grep the labels below rather than trusting any numeric offset.
- Entry / window setup: `continue_pref` saves the prefix number, checks for the trailing separator after the prefix designator, and computes `partial_len`.
- The cursor save: at `contin`, four `pei` pushes as a unit — `pei <in_ptr+2` / `pei <in_ptr` / `pei <in_curr` / `pei <in_end` — capturing the far pointer to the partial-pathname string plus the `[current, end)` offset window.
- The source substitution: `jsr get_pfx` returns the prefix far pointer in Y:X; retarget the high word `sty <in_ptr+2`, then `bpl contin_1` — the branch tests the N flag carried out of `get_pfx` (`sty` does not set N), where N reflects the MSB of Y, so a null prefix falls through instead of branching.
- The retarget + reframe: at `contin_1`, `stx <in_ptr` stores the low word; `in_curr` is set to `$0002` (past the class-1 length word) and `in_end` is computed from the leading length word (`lda [<in_ptr]` / `inc a` / `inc a`).
- The inner consume: at `contin_2`, `jsr copy_xlate` copies the substituted source into the head of the output string; a separator is then appended (`contin_3`).
- The LIFO restore: four `ply` / `sty` pairs writing back `in_end`, `in_curr`, `in_ptr`, `in_ptr+2` in exact reverse of the push order.
- The early-out balancers: `jsr pop_stack` on each non-fall-through exit — the set_prefix null-return path (before `jmp return`), the shared `contin_0` syntax-error path (reached by a null prefix on a non-set_prefix call, by a null prefix with a non-null remainder, or by a `copy_xlate` failure via `bcs contin_0`), and the allocation-failure path (before `jmp memory_err`) — three call sites in all.
- The balancer proc: `pop_stack` moves the return address up 8 bytes (`lda 1,s` / `sta 9,s`), then adjusts S (`tsc` / `clc` / `adc #$0008` / `tcs`) and `rts`, discarding the 8 saved bytes while preserving the return address.
- The return convention: the `get_pfx` proc returns the pointer in Y:X (Y = high word, X = low word), carry set when the prefix number is out of range, and the MSB of Y set to signal a null prefix string (`dec a` / `tay` when the dereferenced length word is zero).
(Recovered by the PASS-2 kernel DEPTH re-walk; re-anchored to labels because the CR-terminated source defeats numeric line citation.)

## PROVENANCE
GS/OS 6.0.1 System Call Manager (gsos.os / SCM.src, `contin` prefix-expansion path). Apple 1988-90. occ. 1 (NEW; the SCM pathname scanner's bounded one-level input-substitution idiom — save cursor / redirect to a substituted source / restore — recovered by the PASS-2 kernel DEPTH re-walk, 2026-07-06). Cross-refs: `copy_xlate` (the translating copy the inner pass drives), `get_pfx` (the substituted-source provider), `pop_stack` (the early-out stack balancer).
