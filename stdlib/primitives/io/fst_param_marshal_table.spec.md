# prim.io.fst_param_marshal_table — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.io.fst_param_marshal_table`
**TAGS:** `{level: manager, form: spec-only}`  **DOMAIN:** `io/`

> MODE-S owned-redrawn distillation (GS/OS 6.0.1). No Apple code copied.

## ALGORITHM
Every GS/OS class-1 FST call presents a variable-length parameter block (a pcount word + that many longs/words at fixed offsets) that must be (a) validated and (b) copied into the FST's flat local variable storage before the call body runs, then results copied back. This FST does it DECLARATIVELY with three parallel tables indexed by the (translated, sequential) call number: (1) call_flags_tbl — a one-word descriptor per call packing {max pcount, min pcount, path_used, vcr_used, fcr_used}; setup_call rejects pcount outside [min,max] (invalid_pcount) and, from the path/vcr/fcr bits, pre-resolves the pathname / locates the Volume Control Record / locates the File Control Record the call needs. (2) param_list_tbl_0 / param_list_tbl_1 (one per call CLASS) -> a per-call list of parameter descriptors, each a word packing {parameter number, I/O direction bit, pblock byte-offset, end-of-list terminator}. (3) handlers_tbl — indexed by parameterNumber*2 -> a small ih_xxx (input handler: read pblock[offset], stash into the named local, often with a class-0<->class-1 or HFS<->ProDOS reconcile) or oh_xxx (output handler: write local back to pblock[offset]). get_input walks a call's descriptor list executing the input handlers up to pcount; send_output walks it executing the output handlers up to pcount. A NEW call or a NEW parameter is purely additive: a new row in each table + a new ih/oh handler — the dispatcher and the call bodies never change. This is the FST-side realization of the GS/OS class-1 ABI contract, shared verbatim in shape across the ProDOS, AppleShare, and HFS FSTs.

## DATA MODEL
call_flags_tbl entry (W): bits 0-4 = max pcount (max_mask $1F), bits 5-7 = min pcount index (min_mask $E0), bit8 path_used, bit9 vcr_used, bit10 fcr_used. param descriptor (W): bits 0-6 param# (param_mask $7F), bit7 I/O (io_mask, 0=in/1=out), bits 8-14 offset (offset_mask $7F00, *2 = byte offset), bit15 terminator. handlers_tbl: 32 input (ih_*) + ~30 output (oh_*) vectors indexed by param#. Local storage: the flat start_params..end_params block (pcount, ref_num, access, storage_type, ... finder_info ... name_flags) the call bodies read/write by name.

## INVARIANTS
- pcount MUST be validated against [min,max] BEFORE any descriptor is processed — an out-of-range pcount means the pblock is shorter/longer than the descriptor list expects and a blind copy reads/writes past it.
- An input handler MUST only read pblock fields whose index < pcount (the caller supplied them); reading a field beyond pcount reads the caller's stack garbage — the descriptor walk is bounded by pcount.
- Output handlers MUST be similarly pcount-bounded so the FST never writes a result into a field the caller didn't provide space for.
- The path_used/vcr_used/fcr_used bits MUST match what the call body actually dereferences — a body that touches my_fcr_ptr for a call whose flag clears fcr_used dereferences an unresolved pointer.
- param# / offset / I/O / terminator are FROZEN-ADDITIVE: an existing call's descriptor list is append-only (new params at the end, before the terminator moves) so an old caller's pblock decodes identically forever (the additive-compatibility invariant).

## EVIDENCE
hfs.fst.main: call_flags_tbl (~1027) with the documented {max|min|path|vcr|fcr} bit diagram + the max_pcntN/min_pcntN/path_used/vcr_used/fcr_used equates (equ); param_list_tbl_0/param_list_tbl_1 (~1130) + the per-call call_NN_classM descriptor lists (each entry = i_xxx/o_xxx + offsetN, terminated); handlers_tbl (~1426) listing ih_ref_num..ih_cp_flags + oh_ref_num..oh_name_flags; setup_call (~2192) validating pcount and pre-resolving path/VCR/FCR from the flags; app_entry calling setup_call then `jsr (app_tbl-2,x)` then send_output. The i_/o_ param-number equates + input_flag/output_flag/terminate_flag/param_mask/offset_mask/io_mask are all in equ. This is the class-1 FST contract — the AppleShare pilot used the same shape (its param accessors were folded as pblock_field), so HFS HARDENS that the marshalling is table-driven, not hand-coded per call.

## PROVENANCE
GS/OS 6.0.1 HFS FST setup_call/get_input/send_output + call_flags_tbl/param_list_tbl/handlers_tbl (Cheryl Ewy; Mark S. Day) (occ. 1; the class-1 FST marshalling contract — sibling of fst_module)

## SIGNATURE
per call: call_flags_tbl[call] = {max_pcount, min_pcount, path_used, vcr_used, fcr_used}; setup_call validates pcount in [min,max] then runs param_list_tbl_{class}[call] = a list of {paramNum, I/O-flag, pblock-offset, terminator} entries; each entry dispatches handlers_tbl[paramNum*2] (ih_xxx copies pblock[offset]->local on input; oh_xxx copies local->pblock[offset] on output, guarded by pcount); send_output runs the output entries after the handler
