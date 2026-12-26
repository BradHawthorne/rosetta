# prim.io.bram_param_accessor - CANONICAL SPEC (GS/OS-leg kernel)

TAGS: {level: kernel, form: asm}  DOMAIN: io/
OWNED - NO APPLE CODE COPIED.

## ALGORITHM
The machine's persistent settings live in BATTERY RAM, addressed by a small parameter index; many logical settings are PACKED as bit-fields into one BRAM byte. The accessor:
  READ(index):  push result space + the index; call the firmware ReadBParam; pull the byte.
  WRITE(value,index): push the value + the index; call WriteBParam.
  MODIFY-BIT(index, mask, set/clear): read; OR mask (set) or AND ~mask (clear); write back - a read-modify-write so the OTHER bit-fields in the same byte are preserved.
The named byte's bit-fields are documented by convention (here aug_param: bit0 closed-captioning, bit1 standard-vs-daylight, bit2 auto-DST-disable, bits3-4 menu-blink amount).

## DATA MODEL
- a BRAM parameter = (index, byte). Some indices are scalar (menu-blink count), some are packed bit-fields (aug_param).
- the firmware calls ReadBParam(index)->byte and WriteBParam(value,index).

## INVARIANTS
1. PACKED FIELDS REQUIRE READ-MODIFY-WRITE: to change one bit-field of a shared byte, read the whole byte, mask in the change, write the whole byte back - never write a bare field value (it would zero the neighbors).
2. THE BIT-FIELD LAYOUT IS A FIXED CONVENTION: each bit's meaning in a packed byte is fixed (changing it is a compat break for everything that reads BRAM); the layout is documented at the equate.
3. WRITES PERSIST ACROSS POWER: BRAM survives power-off (the point of it); so a write is durable and must be deliberate.
4. THE FIRMWARE CALL IS THE ONLY PORT: BRAM is reached through the firmware param calls, not by poking hardware (so it stays correct across machine variants).

## EVIDENCE
- cbp.aii rbp: `pha (result); phx (index); _ReadBparam; pla`. wbp: `pha (value); phx (index); _WriteBparam`. The aug_param equate ($5e) + its documented bit assignments. cad does the read-modify-write: `lda cada; ora #$2` / `and #$fd` then `jmp wbp`.

## PROVENANCE
- Source: GS/OS 6.0.1 - A.U.G/CtlPanel/CtlPanelNDA/cbp.aii.
- Authors: Michael V. Stein. (c) Apple 1990.
- Leg / piece: GS/OS leg . aug.ctlpanel.core . occ.1
- Owned-redrawn: re-authored macro form; no Apple bytes copied.

## IMPL NOTE (asm, on fold)
House macros `_ReadBParam &idx` / `_WriteBParam &val,&idx` / `_ModifyBParamBit &idx,&mask,&setflag`; co-located spec. INPUT: index in X (read), value in A + index in X (write). OUTPUT: A=byte (read). CLOBBERS: A (+stack for the call).
