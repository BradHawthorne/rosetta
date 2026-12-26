# prim.io.printer_driver_dispatch — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.io.printer_driver_dispatch`
**TAGS:** `{level: manager, form: spec-only}`  **DOMAIN:** `io/`

> MODE-S owned-redrawn distillation (GS/OS 6.0.1). No Apple code copied.

## ALGORITHM
A GS/OS printer driver is a loadable code module exporting ONE re-entrant entry preceded by {dc.w 0 ; dc.w (DispatchEnd-DispatchBegin)/4} (a self-describing call count). On entry X = call#*4. The body: phb/phd (save bank+DP), range-check (cpx #(N-1)*4+1; bcc ok; brk#$BB), carve a small per-call direct page off the stack (tsc/sec/sbc#DPSize/tcs ; ina/tcd) so each re-entrant call has private DP scratch, set DBR=program-bank (phk/plb), clear errNo, then jmp (DispatchBegin,x) into a long dispatch table. The 17 canonical calls in order: PrDefault, PrValidate, PrStlDialog, PrJobDialog, PrDriverVer, PrOpenDoc, PrCloseDoc, PrOpenPage, PrClosePage, PrPicFile, Reserved, PrError, PrSetError, PrChanged(internal), PrPixelMap, PrGetPrinterSpecs, PrGetPgOrientation. The shared EXIT collapses the DP scratch (tsc/clc/adc#DPSize/tcs), then shifts the 9 bottom stack bytes (2 RTLs + result) UP by X bytes (the param-frame byte count) so the caller's stack is cleaned, restores D/B, and RTLs with A=errNo + carry=(errNo!=0).

## DATA MODEL
the param frame per call is pushed by the Print Manager pass-through; X = byte-offset-into-frame on entry, and is reused at exit as the count of param bytes to discard. The driver header: {entry:dc.w 0, ncalls:dc.w}; DispatchBegin = N dc.l routine addresses. errNo (DP word) is the single error channel.

## INVARIANTS
- The call# is range-checked against the self-describing count; an out-of-range call is brk#$BB (a should-never-happen, the PrintMgr is trusted to stay in range).
- Each call runs on its OWN carved direct page (DPSize off the stack) -> the driver is re-entrant across nested Pr* calls (the new-driver requirement vs the pre-5.0 non-re-entrant entry).
- The exit ASSUMES two RTLs on the stack (the PrintMgr does a JSL through the driver's JSL) and collapses exactly the param frame X named on entry.
- Carry on exit == (errNo != 0); A = errNo. This is the uniform driver error ABI.
- PrChanged is INTERNAL (not an app call) - it is call#13, dispatched the same way but only the PrintMgr issues it.
- Reserved (call#10) is a placeholder kept so the indices of later calls are FROZEN (additive-only: a new call appends, never renumbers).

## EVIDENCE
LQ/entry.aii EntryProc: the {dc.w 0, dc.w (DispatchEnd-DispatchBegin)/4} header, the cpx #((17-1)*4)+1 / brk#$BB range guard, the tsc/sbc#DPSize/tcs/ina/tcd DP carve, the jmp(DispatchBegin,x) into the 17-long table, and the Exit routine's 9-byte upward shift (ldy#8 / lda $FFFF,y / sta $FFFF,y with stuffed operands). Identical structure in NEW.IW/HP.DESKJET/TABASCO entry files.

## PROVENANCE
GS/OS 6.0.1 PrinterDrivers LQ/entry.aii (Ben Koning, (c)1989 Apple). The driver-author reciprocal of tb.printmgr driver_dispatch_seam. occ.4 (LQ/NEW.IW/HP.DESKJET/TABASCO share it).
