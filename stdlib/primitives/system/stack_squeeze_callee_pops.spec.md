# prim.system.stack_squeeze_callee_pops — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.system.stack_squeeze_callee_pops`
**TAGS:** `{level: kernel, form: asm}`  **DOMAIN:** `system/`

> MODE-S owned-redrawn distillation (GS/OS 6.0.1). No Apple code copied.

## ALGORITHM
A routine is entered with the stack holding (top-to-bottom): [Result space (long, pre-zeroed by/for the callee)] [Input params (e.g. message:word, data1:long, data2:long)] [3-byte RTL return address]. The routine: phb/phk/plb (set DBR=program bank), phd (save caller D), then tsc/sec/sbc #localSize/tcs/tcd to carve a locals frame and point D at it. It does its work addressing locals + inputs through the D-relative `dp` record (where dp.result is ABOVE the inputs). To RETURN result-only with the inputs+locals removed: copy the 6 link bytes (saved-D word, saved-B byte, 3-byte RTL = stored as the 3 words savedD/savedD+2/savedD+4 in the frame) UP to result-6/result-4/result-2 (i.e. immediately below the result long); then tsc/clc/adc #(localSize + inputByteCount)/tcs to drop the stack to just below the relocated link bytes; pld/plb/rtl. The result long is now on top of the (relocated) RTL, exactly where the caller expects a callee-pops return value. The squeeze count = localSize + size-of-all-input-params; the link copy is always 6 bytes (D word + B byte + 3-byte RTL packed as 3 words).

## DATA MODEL
frame record `dp`: locals[localSize], savedD:word, savedB:byte, retAddr:3, then the host-pushed inputs (data2:long, data1:long, message:word per CDEV; or listHandle/memRecPtr/rectPtr per a list draw proc), then result:long ABOVE them. The squeeze constant = localSize + inputByteCount. CheckListDraw's leaner variant omits savedB and uses inputSize=12 (3 long inputs), exits with rtl after copying 2-word retaddr up.

## INVARIANTS
- The RESULT lives on the stack ABOVE the inputs (the host pre-allocates it) - so the callee cannot simply pop inputs; it must relocate the link bytes UP under the result and then collapse the stack.
- Exactly 6 link bytes are copied (saved D word + saved B byte + 3-byte RTL), addressed as 3 words at savedD/+2/+4 -> result-6/-4/-2; a leaner caller (no saved B) copies fewer but the principle holds.
- DBR is set to the program bank (phb/phk/plb) at entry and restored (plb) at exit so absolute addressing within the CDEV works regardless of the host's DBR.
- The squeeze adjustment is ALWAYS (localSize + total input byte count); getting it wrong corrupts the return - the assembler computes it from the frame record so it tracks the locals/input layout automatically.
- Pre-set result: the host (or the entry) zeroes the result long before dispatch (stz dp.result/+2) so a handler that returns nothing returns 0.
- This is the 65816 realization of a callee-pops ABI where the return VALUE outranks the parameters on the stack - the Control-Panel CDEV + NDA result-above-input convention.

## EVIDENCE
AppleShare.aii EnterCDEV (the `bye` block: lda dp.savedD/sta dp.result-6 x3, then tsc/clc/adc #localSize+10/tcs/pld/plb/rtl) + the `dp` frame record with result ABOVE message/data1/data2; CheckListDraw (the inputSize=12 squeeze: copy retaddr up by inputSize, tsc/clc/adc #inputSize/tcs/rtl, with the result-above-listHandle/memRecPtr/rectPtr frame). Two instances in one piece; the comment 'I squeeze the locals and the input parameters out of the stack by copying the saved direct and bank registers and the return address up just under the result'.

## PROVENANCE
GS/OS 6.0.1 A.U.G AppleShareCDEV AppleShare.aii (Mark Day/MSD 1991). The Control-Panel-CDEV / NDA result-above-input callee-pops return trampoline. Sibling (cross-ref, not merge) of prim.system.tool_callframe + prim.system.toolbox_endcall_strip. occ.2 (within one piece).
