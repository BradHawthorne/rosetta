# prim.io.gsos_device_call_thunk — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.io.gsos_device_call_thunk`
**TAGS:** `{level: kernel, form: asm}`  **DOMAIN:** `io/`

> MODE-S owned-redrawn distillation (GS/OS 6.0.1). No Apple code copied.

# prim.io.gsos_device_call_thunk -- CANONICAL SPEC (the Pascal-callable GS/OS class-1 device-call inline-param thunk)

**CANONICAL PRIMITIVE:** `prim.io.gsos_device_call_thunk`
**TAGS:** `{level: kernel, form: asm}`  **DOMAIN:** `io/`

> MODE-S source-input distillation of the GS/OS 6.0.1 Advanced Disk Utility OS.aii glue. Owned-redrawn.
> A high-level (Pascal) program reaches a GS/OS class-1 device call (FORMAT/ERASE/STATUS/CONTROL/READ/WRITE)
> through a tiny asm thunk: carve a fixed direct-page frame, JSL the GS/OS device entry, supply the call
> number + the param-block pointer as INLINE DC operands placed immediately AFTER the jsl (the GS/OS
> inline-param convention -- the OS reads them via its return address and skips them), then turn carry into a
> Pascal integer error result. No byte-copy.

## ALGORITHM (language-neutral, owned-redrawn)

Every class-1 device-call wrapper has the SAME shape:
1. ENTRY frame: push the direct register, transfer the stack pointer to A, subtract a fixed amount to carve a private direct-page window over the stack, set DP there, then bias the stack pointer down by a fixed amount (reserve the frame).
2. `jsl $E100A8` (the GS/OS class-1 device dispatcher).
3. immediately after the jsl, INLINE: `DC.W <callNumber>` (e.g. $2024 FORMAT, $2025 ERASE, $202C INFO, $202D STATUS, $202E CONTROL, $2030 WRITE) and `DC.L <paramBlockPtr>` -- the OS consumes these two operands from the call site (the jsl's return address points at them) and resumes execution past them.
4. on return: `bcs error`; on no-carry load 0; store the error (carry-flagged code, or 0) into the Pascal function-result slot (`$FE` on the carved DP).
5. EXIT frame: restore the stack pointer (add back the fixed bias), pull the direct register, RTL.

The class-1 RESULT variants (D_Info, Volume) additionally marshal a returned result buffer: after a successful call they copy a length-prefixed name from the OS result buffer down into the caller's Pascal string variable (set the length byte, then a reverse-indexed byte copy), and fix up the stack to drop the input params before the RTL (the callee-pops pascal exit).

## DATA MODEL

- the carved DP frame (a fixed-size window over the stack; `$FE` = the Pascal function-result slot).
- the inline operands: `{callNumber:W, paramBlockPtr:L}` placed in the code stream after the jsl.
- the param block (caller-owned): pcount-led, then the call-specific fields (dev#, statCode/ctlCode, statList/ctlList ptr, requestCount, ...).
- for the result variants: the OS result buffer `{bufSize:W, rtnSize:W, gstring:{size:W, chars}}` -> a Pascal string `{len:B, chars}`.

## INVARIANTS

- the call number + param-block pointer are INLINE operands after the jsl (the GS/OS class-1 inline-param convention) -- NOT register- or stack-passed; the OS skips them via its return address.
- carry-set on return = error; the wrapper converts it to a Pascal integer (0 = success) in the result slot -- the high-level caller sees a function result, never the carry.
- the DP frame is carved over the stack (no separate DP page allocation) and restored exactly on exit -- the frame size in/out must match (the fixed sbc/adc constants are paired).
- the result-buffer variants copy the returned name length-first then byte-by-byte into the caller's string, and pop the input params (pascal callee-pops) before the RTL -- the stack is balanced for the Pascal caller.
- the param block is caller-owned and pcount-led; the wrapper does not build it (the high-level code fills the pcount + fields).

## EVIDENCE

OS.aii GSOSFormat (and the identical Erase/Status/Info/Write/Control): `phd / tsc / sec / sbc #$00F8 / tcd / clc / adc #$00E4 / tcs` (the carved frame), `jsl $E100A8 / DC.W $2024 / DC.L formatblk` (the inline call# + pblk), `bcs returnFormat / lda #$0 / returnFormat sta $FE` (carry->result), `tdc / clc / adc #$00F8 / tcs / pld / rtl` (the exit frame). D_Info: `jsl ProDOS / DC.W D_Info_Call / DC.L D_Info_List`, then `sep #$30 / ldy device_name / sta [$06] / loop ... sta [$06],y` (the result-name copy-down) + the `lda $01,s / sta $07,s ... clc / adc #6 / tcs` param-pop pascal exit. ProDOS = $E100A8.

## PROVENANCE

GS/OS 6.0.1 Advanced Disk Utility OS.aii (Darryl Lovato 1988; the class-1 D_INFO/VOLUME conversion Monte Benaresh 5/14/91). (C) Apple 1987-92. occ. many (6 device-call wrappers + 2 result variants). MODE-S; no Apple code copied.

## IMPL (LAYER 2)

asm: a macro `_GSDeviceCall &callNum,&pblk -> &errSlot` that carves the DP frame, jsls $E100A8 with the inline `DC.W &callNum / DC.L &pblk`, and converts carry to the result slot; plus a `_GSDeviceCallResult` variant with the name copy-down + param-pop. Tests: a double-expansion + a behavioral case (a STATUS call returns the right error in the result slot; a result call copies the name into the Pascal string).

---
