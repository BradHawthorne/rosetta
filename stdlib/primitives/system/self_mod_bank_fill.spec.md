# prim.system.self_mod_bank_fill — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.system.self_mod_bank_fill`
**TAGS:** `{level: kernel, form: asm}`  **DOMAIN:** `system/`

> MODE-S owned-redrawn distillation (GS/OS 6.0.1). No Apple code copied.

# prim.system.self_mod_bank_fill -- CANONICAL SPEC (the self-modifying cross-bank memory fill)

**CANONICAL PRIMITIVE:** `prim.system.self_mod_bank_fill`
**TAGS:** `{level: kernel, form: asm}`  **DOMAIN:** `system/`

> MODE-S source-input distillation of the GS/OS 6.0.1 Advanced Disk Utility ClearBuf. Owned-redrawn.
> Fill a region of arbitrary size (possibly spanning multiple 64K banks) with a 16-bit constant. The 65816
> has no >64K indirect addressing, so the inner store is an ABSOLUTE indexed STA whose operand bytes are
> SELF-MODIFIED: fill a whole bank via the indexed store, then bump the store operand's bank byte by $100
> and decrement the bank counter, until the byte count is exhausted. No byte-copy.

## ALGORITHM (language-neutral, owned-redrawn)

1. seed the self-modified store operand from the caller's buffer address (low + high bytes patched into the `STA >abs,x` instruction in place).
2. OUTER bank loop: if at least a whole bank remains (high word of the byte count != 0), set the index for a full bank ($0000 -> wraps to fill 64K via the dex/dex loop); else set the index to the low word of the remaining size.
3. INNER fill loop: store the 16-bit fill constant via the self-modified `STA >operand,x`, dex/dex (2 bytes per store), until the index reaches 0.
4. BANK advance: add $100 to the store operand's high byte (advance the absolute address by one bank), decrement the high word of the byte counter, and loop while banks remain.

The fill constant is supplied by the caller (the original hard-coded 'BH'/'DL' debug fills were parameterized to a value argument).

## DATA MODEL

- the self-modified store instruction (`STA >$000000,x`) whose 3 operand bytes are patched in place.
- the byte count (32-bit: high word = whole banks, low word = tail).
- the 16-bit fill value + the buffer base address.

## INVARIANTS

- the store is ABSOLUTE indexed and SELF-MODIFIED because the 65816 has no >64K indirect-Y -- crossing a bank boundary requires patching the operand, not re-indexing.
- a whole-bank pass uses an index of 0 that wraps through the full 64K (the dex/dex underflow walks the bank); the final partial pass uses the remaining low-word size.
- the fill is 16-bit-at-a-time (dex twice per store) -- the byte count is even by construction (block-aligned callers).
- the operand bank byte is advanced by $100 (one bank) per outer iteration; the high-word counter gates the bank count.
- the fill value is a parameter (the routine fills with a caller-supplied constant, not a fixed pattern).

## EVIDENCE

OS.aii ClearBuf: `lda <buf_addr / sta operand_mod+1 / lda <buf_addr+1 / sta operand_mod+2` (seed the self-mod operand), the `bank_loop ... ldy <buf_size+2 / beq @less / ldx #$0000 / bra clear_loop` (whole-bank vs tail), `@less ldx <buf_size`, `clear_loop dex / dex / operand_mod sta >$000000,x / bne clear_loop` (the self-modified indexed store), `bank_done lda operand_mod+2 / clc / adc #$100 / sta operand_mod+2 / dec <buf_size+2 / bpl bank_loop` (the bank advance). The `lda <value` parameterized fill constant.

## PROVENANCE

GS/OS 6.0.1 Advanced Disk Utility OS.aii ClearBuf (Monte Benaresh, 1-2/91). (C) Apple 1987-92. occ. 1. MODE-S; no Apple code copied.

## IMPL (LAYER 2)

asm: a macro `_FillBank &dst,&byteCount,&value` that seeds a self-modified absolute store, fills whole banks (index-0 wrap) then the tail, bumping the operand bank byte per pass. Sibling of the _FillMem convenience (single-bank) -- this is the cross-bank form. Tests: a double-expansion + a behavioral case (a >64K fill spans banks correctly; the tail length is exact).

---
