# prim.io.canned_scsi_passthru_block -- CANONICAL SPEC (static SCSI-CDB passthrough via the GS/OS device dispatcher)

**CANONICAL PRIMITIVE:** `prim.io.canned_scsi_passthru_block`
**TAGS:** `{level: structural, form: spec-only}`  **DOMAIN:** `io/`

> MODE-S distillation of the AppleCDSC media-control driver. Owned-redrawn.
> A high-level driver that does NOT own the SCSI bus issues a vendor-specific SCSI command by SHIPPING a literal Command-Descriptor-Block through the GS/OS Device Dispatcher's DStatus/DControl call, using the generic-SCSI control code. The whole call is a STATIC, pre-built param block; the only runtime mutation is stuffing the resolved device number (and a few command fields).

## ALGORITHM (language-neutral, owned-redrawn)
For each device operation, the driver declares one immutable param block:
```
Blk   dc.w  PCount(=5)        ; class-1 DStatus/DControl param count
DNum  dc.w  0                 ; <- runtime: the resolved GS/OS device number
Code  dc.w  $80Cn             ; SCSI_Generic status/control code ($80 | sub)
      dc.l  List              ; -> the SCSI control list
      dc.l  reqCount          ; transfer length
      dc.l  0                 ; <- returned transfer count
List  dc.w  0                 ; reserved zeros
      dc.b  $Cn               ; 0: the SCSI command opcode (the CDB)
      dc.b  $00               ; 1: SCSI flags
      dc.b  ...               ; 2..11: the rest of the CDB (track/type bytes patched per call)
      dc.l  Buffer            ; -> result buffer
```
To run: `lda MyDevID ; sta DNum` then `_DStatusGS Blk` (read commands: ReadTOC $C1, ReadQSubcode $C2, AudioStatus $CC, Inquiry $12) or `_DControlGS Blk` (action commands: Eject $C0, Play $C8, Pause $CA, PreventRemoval $1E). The carry/A return is the GS/OS error; the named result fields (e.g. QTrack/QMin/QSec/QFrame for ReadQSubcode) are read straight out of the static Buffer afterward.

## DATA MODEL
- the class-1 device param block {pCount, devNum, code=$80Cn, listPtr, reqCount, xferCount}.
- the SCSI control list: reserved word + the literal CDB bytes (opcode + flags + operands) + a buffer pointer.
- the result struct overlaid on Buffer (named byte fields harvested by the caller).

## INVARIANTS
- The block is STATIC (assembled-in), re-used across calls; only DNum (+ a couple of CDB operand bytes like TOCTrack/TOCType) are stuffed at runtime -> the driver is single-flight per device.
- The control code is $80 | the device sub-command ($80Cn) -- the high bit selects generic-SCSI passthrough on the GS/OS dispatcher.
- Read uses DStatus, action uses DControl: the direction is encoded by call, not by a flag.
- The CDB opcode byte ($C0..$CC vendor band) is the literal SCSI command the target understands.

## EVIDENCE
DStatus blocks at AppleCDSC.aii ~lines 997-1130 (QSub/TOC/Audio) carry `dc.w $80C2/$80C1/$80CC` codes + `dc.b $C2/$C1/$CC` CDB opcodes; DControl blocks (~1616-2313) carry $C8/$CA/$C0/$1E. Each stuffs `MyDevID` into its DNum word before the call. The result fields (QTrack..QAFrame) are EXPORTed and read by name.

## PROVENANCE
GS/OS 6.0.1 A.U.G/MediaCtl AppleCDSC.aii -- Dan Hitchens (DDH), Feb 1990. (C) Apple 1989,1990. occ. 1 (many call-site instances within the one driver).

---
