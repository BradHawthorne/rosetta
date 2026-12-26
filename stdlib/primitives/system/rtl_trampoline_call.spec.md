# prim.system.rtl_trampoline_call - CANONICAL SPEC (GS/OS-leg kernel)

TAGS: {level: kernel, form: asm}  DOMAIN: system/
OWNED - NO APPLE CODE COPIED.

## ALGORITHM
Call a code address that arrives as a stack PARAMETER (e.g. a Pascal `Disp(message,data1,data2,theCode:ptr)`), WITHOUT self-modifying code and WITHOUT a register the ISA can indirect-JSR through cheaply. The trick uses the 65816 RTL: rearrange the stack so the destination pointer BECOMES the return address an RTL pops, then RTL 'returns' into the destination - leaving the real arguments below it for the callee:
  ; on entry the stack (from sp) holds: ... , destPtr(4 bytes at 4,s/6,s) , RTL-return(3 bytes at 1,s/3,s)
  lda 6,s      ; high 16 bits of the 32-bit dest pointer
  tay          ; stash
  lda 4,s      ; low 16 bits of dest
  dec a        ; bias by -1 (RTL adds 1)
  tax          ; stash low
  pla          ; pull low 16 of the REAL return addr
  sta 3,s      ; write it down over part of the dest slot
  sep #$20
  pla          ; pull high 8 of the real return addr
  sta 4,s
  tya          ; high 8 of dest
  sta 1,s
  rep #$20
  phx          ; push the (dec'd) low 16 of dest
  rtl          ; RTL pops dest -> 'returns' into the destination code
The callee runs with the original parameters still on the stack and, when IT does its RTL, returns to the real caller. Net: an indirect long call to a parameter pointer, using only RTL + stack shuffling, no SMC, fully re-entrant.

## DATA MODEL
- input: a 4-byte destination pointer at a known stack offset + the 3-byte RTL return below it.
- the -1 bias compensates for RTL's address+1 semantics.
- output: control transfers to dest with the lower params intact; dest's own RTL returns to the true caller.

## INVARIANTS
1. THE -1 BIAS IS MANDATORY: RTL loads the 3 bytes and jumps to address+1; the dest low word is pre-decremented so it lands exactly on dest.
2. THE SPLICE PRESERVES THE REAL RETURN: the caller's return address is moved (not lost) into the freed-up bytes so the callee's RTL still reaches the original caller (one extra byte of the dest's bank goes to 1,s).
3. ACCUMULATOR WIDTH IS TOGGLED PRECISELY: the high-8-bit moves run under sep #$20, restored to rep #$20 - a width slip corrupts the spliced bytes.
4. RE-ENTRANT + ROM-SAFE: no self-modification, no global scratch - the routine works from pure stack, so concurrent/recursive use is safe (unlike the SMC jml vector).

## EVIDENCE
- CDEVMgrData.aii `disp` (the rewritten-by-Greg-Branche version): the exact `lda 6,s; tay; lda 4,s; dec a; tax; pla; sta 3,s; sep #$20; pla; sta 4,s; tya; sta 1,s; rep #$20; phx; rtl` sequence, commented 'and return to destination'.
- the Pascal interface `function Disp(message:Integer; data1,data2:Longint; thecode:ptr):Longint; external;` shows the param shape it consumes.

## PROVENANCE
- Source: GS/OS 6.0.1 Control Panel (A.U.G) source (`CDEVMgrData.aii`).
- Authors: Michael V. Stein (original), Greg Branche (GAB, the rewrite). (c) Apple 1990.
- Owned-redrawn: re-authored macro form; no Apple bytes copied.

## IMPL NOTE (asm, on fold)
House macro `_CallPtrParam &destOff` or a leaf routine `_RtlTrampoline` - destination ptr + RTL return on the stack per the spec; co-located spec block. INPUT: destPtr at 4,s, RTL-return at 1,s, params below. OUTPUT: tail-transfers to destPtr (its RTL returns to the true caller). CLOBBERS: A, X, Y; toggles M.
