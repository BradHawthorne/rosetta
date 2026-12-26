# prim.io.stack_fw_thunk -- CANONICAL SPEC (kernel / bank-0 stack-built runtime-patched firmware-call trampoline)

TAGS: {level: kernel, form: asm}  DOMAIN: io/

OWNED - NO APPLE CODE COPIED.

## ALGORITHM (language-neutral)
Reach an 8-bit emulation-mode card firmware entry (a SmartPort dispatch or a ProDOS-style block call) from 16-bit full-native GS/OS code by SYNTHESIZING the call's code + parameter block ON THE BANK-0 STACK at runtime, patching its absolute targets, then invoking it through the native->emulation firmware bridge (prim.io.firmware_native_bridge / _FWEntry). Steps:

1. RESOLVE THE FIRMWARE ENTRY: read the card's $CnFF dispatch-offset byte, combine with $Cn00 to form the absolute firmware entry, store it into the trampoline template's JMP/JSR operand (self-modify the template's target before it is copied or after, here patched in the static template then copied).
2. BUILD A STACK FRAME FOR THE PARAM/STATUS BUFFER: lower the stack pointer by the buffer length so the reply lands in a known on-stack region; remember the original SP for clean teardown.
3. COPY THE TEMPLATE ONTO THE STACK, BYTE-REVERSED: push the template bytes high-to-low (the source is walked from the last byte to the first with pha) so that, because the stack grows downward, the bytes end up in forward order in memory at (SP+1). The trampoline now lives executably on the stack.
4. PATCH THE RUNTIME OPERANDS: stuff the call-specific values into the on-template fields -- the ProDOS unit number (slot<<4 | drive), the SCM global buffer address (from get_sys_gbuf), the parameter-list pointer, the status code. These are address-computed at runtime and written into the template's operand bytes.
5. INVOKE VIA THE FIRMWARE BRIDGE: tsc/inc to get the executable start address on the stack, push the firmware-bridge result space + 8-bit A/X/Y + the call address, _FWEntry (the bridge drops to emulation, runs the stack code, returns).
6. HARVEST OFF THE STACK: read the firmware's reply fields out of the on-stack buffer by fixed (constant,s) offsets (device type/subtype gate, block count, name), then restore the original SP (tcs) to discard the whole frame.

## DATA MODEL
- a static TEMPLATE (the firmware-call code + a SmartPort/ProDOS param skeleton) with labelled patch points (the JMP/JSR operand, unit byte, buffer ptr, param-list ptr).
- the bank-0 stack region the template is copied into (the SP is lowered by the buffer length first).
- the firmware-bridge invocation frame (result longs + A/X/Y + call address) pushed for _FWEntry.
- the reply harvested by (offset,s) from the on-stack buffer.

## INVARIANTS
- THE TRAMPOLINE LIVES IN BANK 0 ON THE STACK: emulation-mode firmware needs a page-1 stack and bank-0 code; building the thunk on the GS/OS stack (bank 0) satisfies both -- the firmware bridge then runs it in emulation mode.
- BYTE-REVERSED COPY YIELDS FORWARD CODE: pushing the template last-byte-first (pha in a `ldx #len-1 / lda tmpl,x / pha / dex / bpl` loop) lays the bytes forward in memory because the stack descends. Copying forward would reverse the code.
- SP IS SAVED AND RESTORED EXACTLY: the original stack pointer is stashed (here in a DP scratch) before the buffer carve and the template push; EVERY exit path (success and error) restores it via tcs so the frame is fully discarded -- balanced on all paths.
- PATCH BEFORE INVOKE: all absolute operands (firmware entry, unit, buffer, param ptr) are written into the template BEFORE _FWEntry; the firmware call reads them as immediates. A missed patch calls a stale/zero address.
- RESULTS ARE READ BY FIXED STACK OFFSET, +1-BIASED: the reply is at known (constant,s) offsets into the on-stack buffer; the +1 bias accounts for (s)+1 being the first accessible byte. (slinky reads type at 35,s, block-count at 14+1,s.)
- THE DEVICE-TYPE GATE PRECEDES TRUSTING THE REPLY: the harvested device type/subtype (0/0 = an Apple RAM card) is checked before the block count is believed -- a non-matching reply aborts (restore SP, error) rather than installing a bogus size.

## EVIDENCE
startup: `lda #$ff / tax / lda >0,x` reads $CnFF, `txa / sta pdVector+1 / clc / adc #3 / sta spcall+1` forms the SP entry (+3 past the ProDOS entry). The SP buffer carve: `tsc / sta scr / sec / sbc #spslistlen / tcs / sta spptr2 / sbc #4 / sta spptr1`. The byte-reversed copy: `ldx #spcall_len-1 / startup4 lda spcall,x / pha / dex / bpl startup4`. The invoke: `tsc / inc A / ldx #0 / phx x7 (result+regs) / pha (addr) / _FWEntry`. The harvest: `lda 35,s (type) / bne not-ramcard / lda 14+1+2,s (hi block) / ... / lda 14+1,s (lo block) / sta [dib],blk_cnt`. The second (ProDOS-style) thunk patches unitNum+1 (slot<<4|drive) and gbuf_addr+1 (from get_sys_gbuf) the same way. SP restore on every path: `lda scr / tcs`.

## PROVENANCE
GS/OS 6.0.1 Slinky (RAM card) Driver slinky.aii v1.01 (startup) -- MVS (the SmartPort status thunk), GAB (the ProDOS-style status thunk, 08/01/91, so AE cards self-format as ProDOS devices). (c) Apple 1990-1993. occ. 2 (the SmartPort + the ProDOS thunks). Behavior understanding; no Apple code copied. The PRODUCER side of prim.io.firmware_native_bridge's _FWEntry consumer -- resolves that cross-piece edge.

## IMPL (LAYER 2) -- ON DEMAND

spec-only: the bank-0 stack-built, runtime-patched firmware trampoline is highly call-shaped (the template + patch points + harvest offsets differ per firmware call). The reusable SPEC is the 6-step recipe (resolve entry / carve SP buffer / byte-reversed copy / patch operands / _FWEntry / harvest+restore) + the invariants. It is the IIgs-side mechanism a driver uses to reach a peripheral card's 8-bit firmware -- the card's ROM entry is the firmware target on the far side of this thunk.
