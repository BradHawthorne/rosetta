# prim.system.directional_blockmove_matrix — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.system.directional_blockmove_matrix`
**TAGS:** `{level: kernel, form: spec-only}`  **DOMAIN:** `system/`

> MODE-S owned-redrawn distillation (GS/OS 6.0.1 System Call Manager). No Apple code copied.
> ROLE: The GS/OS kernel's FULL block-mover engine — one routine that is memcpy + memmove + memset at once, selecting one of a 3x3 matrix of copy loops keyed on {source stride} x {dest stride}, each of {constant(+0), increment(+1), decrement(-1)}. inc/inc = forward memcpy; the decrement modes traverse addresses high-to-low (MVP hardware move); a constant source stride = fill from one address (memset). NOTE: the source contract (SCM.src L2106-2107) explicitly requires the source and dest blocks NOT to overlap, so the decrement modes are a reverse-ADDRESS-order copy, not a general memmove. A strict superset of the simple forward page-loop `blockmove`.

## ALGORITHM
A command word selects the mover variant. gs_move_info validates the command against a validity mask, then dispatches: the two hottest modes (source-increment + dest-increment = forward memcpy; source-decrement + dest-decrement = reverse overlap-safe) are special-cased INLINE before the table; otherwise `and #$000f / asl a / tax / jmp (movetable,x)` jumps into one of the 9 variant loops (m_scon_dcon / m_sinc_dcon / m_sdec_dcon / m_scon_dinc / m_sinc_dinc / m_sdec_dinc / m_scon_ddec / m_sinc_ddec / m_sdec_ddec). A constant SOURCE stride fills the dest from one address (memset); the decrement modes copy high-to-low (MVP) — NOTE the routine's source contract (L2106-2107) forbids source/dest overlap, so this is reverse-address-order copy, NOT a general memmove. For the 7 table-dispatched movers the 32-bit count is negated to two's-complement ONCE (`eor #$ffff / iny / bne / inc a`) and INCREMENTED toward $00000000, so the per-word loop-end test is a free `bne` with no 32-bit compare. The two hot modes further execute the 65816 hardware block-move (MVN/MVP) from a stack-resident, bank-crossing sequence (~2.78 usec/byte per the in-source perf table) — see stack_built_smc_exec.

## DATA MODEL
- command word: {source-stride, dest-stride}, each in {const $0, inc +1, dec -1}, packed; a validity mask gates the legal combinations.
- src (32-bit), dst (32-bit) pointers; count (32-bit, held as its two's-complement and incremented toward $00000000).
- movetable: a 16-entry (low-nibble-indexed) jump table (L2798-2813): only 7 slots reach byte-loop movers; the reserved nibbles plus the two hot-mode slots (5 and $a, marked 'should never get here') route to m_abortmove, so any low nibble indexes safely. The two hot modes are fast-pathed before the table.

## INVARIANTS
- NINE MODES FROM TWO 3-VALUED STRIDES: the mover is a {src stride} x {dst stride} matrix (const/inc/dec each) — one engine covers memcpy (inc/inc), reverse-address-order copy (the dec variants — NOT overlap-safe; the routine forbids src/dst overlap), and memset (const source). [channel: input (command) -> output (copy semantics)]
- COUNT NEGATED-AND-INCREMENTED FOR A FREE LOOP TEST (the 7 table-dispatched movers): the count is two's-complemented once and incremented toward $00000000 so loop-end is a `bne`, never a 32-bit compare. The two hot modes branch to their fast-path BEFORE the negate (L2226/L2233) and instead use setupformvx's dec-count + tempcount. [channel: internal]
- HOT MODES USE MVN/MVP FROM THE STACK: the two dominant modes run the 65816 hardware block-move on a stack-resident, bank-crossing sequence (ties stack_built_smc_exec + the blockmove ceiling form). [channel: output (throughput)]

## IMPROVEMENT
none

## EVIDENCE
SCM.src `gs_move_info` proc (~L2119): movevaliditymask / moveblkcmd validity `bit` gates; the inline fast-paths `cmp #move_sinc_dinc` / `cmp #move_sdec_ddec` (L2224-2233); the dispatch `and #$000f; asl a; tax; jmp (movetable,x)`; the 9 variant procs m_scon_dcon..m_sdec_ddec; movetable at L2797-2813; the count-negate at move_info8 (`eor #$ffff; iny; bne; inc a`, L2255-2271); the per-mode usec/byte perf table (L2005-2019); setupformvx / domvxonstack (MVN/MVP-on-stack). The existing `blockmove` (the Memory-Manager forward page-loop) is what m_sinc_dinc is "based on" (comment L1986-1992) — this engine is the superset. (Recovered by the PASS-2 kernel DEPTH re-walk; source-line-verified.)

## PROVENANCE
GS/OS 6.0.1 System Call Manager (gsos.os / SCM.src, gs_move_info). Apple 1988-90. occ. 1 (NEW; the kernel's full direction-matrix block mover — memcpy + memmove + memset — recovered by the PASS-2 kernel DEPTH re-walk, 2026-07-06; the sparse first pass captured only the forward-loop `blockmove` ancestor). Cross-refs: `blockmove` (forward-only page-loop ancestor), `stack_built_smc_exec` (the MVN-on-stack mechanism the hot modes use).
