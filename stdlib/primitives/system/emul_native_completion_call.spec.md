# prim.system.emul_native_completion_call - CANONICAL SPEC (kernel / dual-mode callback dispatch)

TAGS: {level: kernel, form: asm}  DOMAIN: system/

OWNED - NO APPLE CODE COPIED.

## ALGORITHM (language-neutral)
Call a client-supplied completion/callback routine that may live EITHER in a bank-0 (legacy/ProDOS, 6502-emulation-mode) context OR in a full-native (65816) context, choosing the execution mode by the routine's TARGET BANK: if the completion address is in bank 0, switch to 6502 emulation mode and call it via the emulation-entry vector; otherwise call it in full native mode via the native-entry vector. The call is reached through a fixed pair of indirection vectors (here Cnxx = emulation entry, CnxxGo = native entry) so the actual mode-switch ceremony lives in one place (and can be patched to the AppleTalk card's slot space).

The load-bearing subtlety is the EMULATION STACK FIX: 6502 emulation mode requires the stack pointer in page 1 ($0100-$01FF). When about to call a bank-0 completion, if the current stack pointer is above page 1 (it was relocated for deep nesting, see the stack relocator), the routine moves the SP down into page 1 (preserving the low byte, forcing the high byte to 1) so the emulation-mode callee has a legal stack; on return it restores the full native stack pointer. A native completion needs no such fix.

The value passed to the completion (e.g. a result/error in a register) and the bank/stack are saved around the call and restored after, so the completion is transparent to the dispatcher that invoked it. The vectors are also EXPOSED to clients (a GetInfo-style call hands back the entry addresses) so client socket-listeners/completion routines reached the same way return through the matching ceremony.

## DATA MODEL
- the completion address (long: bank + offset); the bank decides the mode.
- the two entry vectors: emulation-entry (sets emulation mode, fixes the stack) and native-entry (stays native).
- the saved native stack pointer (to restore after an emulation call) + the page-1 stack the emulation call uses.
- the value(s) handed to the completion (result/error registers).

## INVARIANTS
- THE TARGET BANK CHOOSES THE MODE: bank 0 -> emulation mode + emulation vector; any other bank -> full native + native vector. Calling a bank-0 routine in native mode (or vice versa) crashes or misbehaves.
- EMULATION REQUIRES A PAGE-1 STACK: before an emulation-mode call, if the SP is outside page 1 (relocated for nesting), move it into page 1 (keep the low byte, force high = 1); restore the native SP after. Omitting this gives the emulation callee an illegal stack.
- THE CALL IS REACHED THROUGH FIXED INDIRECTION VECTORS: the mode-switch ceremony lives behind one emulation vector and one native vector (Cnxx/CnxxGo), patched at init to the right slot/bank, so callers do not each open-code the xce/stack dance. The vectors are exposed so client routines return through the matching exit (CnxxRet).
- THE CALL IS TRANSPARENT: the dispatcher's bank, stack, and registers are saved around the completion and restored after, so invoking the completion does not perturb the in-progress dispatch (and the completion may itself issue subsystem calls).
- THE PASSED VALUE SURVIVES THE MODE SWITCH: the result/error handed to the completion is preserved across the mode/stack change (held in a register the switch does not clobber, or restacked).
- NATIVE IS THE DEFAULT, EMULATION THE EXCEPTION: the common case is a native completion (no stack fix); the bank-0 path exists for legacy ProDOS-era callbacks. The branch is on the bank test.

## EVIDENCE
gocomp (atp_includes.aii): `lda execaddr+2/beq callemul` (bank 0 -> emulation) else `phx/phb/jsl Cnxxgo` (native). callemul: `cpx #$0200/bcc stackok` (SP already in page 1?) else `lda emulstack/and #$00ff/ora #$0100/tcs` (force SP into page 1), `sec/phx/phb/jsl Cnxx` (emulation, carry set). The Cnxx/CnxxGo vectors are patched at hardreset to the slot (`lda atslot/ora #$00C0/sta Cnxx+2` etc.) and the commented c7xx/c7xxgo/c7xxret template shows the xce + jml (execaddr) + clc/xce/rtl ceremony. GetInfo (lap_includes.aii) hands back `Cnxx+1 ... ora #OfstCnxxRet` so client completion/listener routines return through the same vector.

## PROVENANCE
Ed Lai + Greg Seitz (DDP/aptalk), Greg Seitz (ATP/dispatcher/list-mgr), Peter Richert + Greg Seitz (LAP), Tom Hauser (TGH RevD ROM); (c) Apple 1986-1991. AppleTalk Tool Set #16. MODE-S owned-redrawn. occ. 1.
