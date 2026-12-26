# prim.hi.cdev_client_contract - CANONICAL SPEC (GS/OS-leg, the CDEV plug-in AUTHOR contract)

TAGS: {level: manager, form: spec-only}  DOMAIN: hi/
OWNED - NO APPLE CODE COPIED. Behavior + contract SPEC re-stated in our own words.

## ALGORITHM (language-neutral)
The AUTHOR side of the Control-Panel plug-in protocol (the mirror of prim.hi.cdev_host_contract). A CDEV ('control device') is a code resource (rCDEVCode) in a filetype-$C7 file whose author writes:
  (A) ONE entry point - the code resource's first byte. The host transfers control here with a fixed Pascal-style stack frame:
        [ result-space : LONG ] [ message : WORD ] [ data1 : LONG ] [ data2 : LONG ] [ return : 3 bytes ]
      The entry must: save+restore the data bank (phb/phk/plb), copy data1/data2/message into local storage, REMOVE the 3 long/word params from the stack while preserving the RTL return, BOUNDS-CHECK the message (>= the highest handled+1 => return 0 and exit), and DISPATCH to the handler for that message. The DirectConnect form: `pea ret-1 / asl / tax / lda calltbl,x / pha / rts` where calltbl holds (handler-1) addresses and unhandled slots point at a no-op.
      On exit the entry stores the LONG result (DirectConnect always returns 0) into the result-space and RTLs.
  (B) An rCDEVFlags resource declaring the CAPABILITY MASK - exactly the set of messages this plug-in opts into. The host sends message M iff bit wantM is set, so the plug-in handles ONLY its declared subset (DirectConnect: wantInit+wantClose+wantCreate+wantAbout = it ignores Machine/Boot/Events/Hit/Rect/Run/Edit).
  (C) The handler bodies, by message:
      - CreateCDEV (if wantCreate): build the panel's controls inline (NewControl2 from the plug-in's own rControlList, or programmatically). Allocate any working storage under a private memory ID (GetNewID type $5000 = a DA-class ID; NewHandle against it; DisposeAll+DeleteID on close). Read persisted settings; populate the controls.
      - InitCDEV (if wantInit): controls now exist (the host built them if NOT wantCreate); do post-build setup (DirectConnect scrolls each List so the pre-selected member is visible).
      - CloseCDEV (if wantClose): read the final control state, persist it, release resources, dispose the memory ID.
      - AboutCDEV (if wantAbout): build the about/help text control.
      - (others as opted-in: Machine self-veto, Boot install, Events pre-TaskMaster peek, Hit control-was-touched, Rect rectangle compute, Run periodic, Edit Undo/Cut/Copy/Paste).
  The plug-in's controls live in a host-provided window (data1); the plug-in NEVER creates/owns the window frame, only its contents.

## DATA MODEL
- the entry frame: result:LONG @ host-pushed, message:WORD, data1:LONG (usually the window grafport), data2:LONG (message-specific), then the 3-byte RTL.
- the message codes handled (the subset of the 1..12 host protocol the plug-in opts into).
- rCDEVFlags (rFLAG) body: capabilityMask:word + enabled + version + machine + system + dataRect + name:str + author:str + versStr:str (the same FlagsRec the host reads).
- the plug-in's private state: a GetNewID($5000) memory ID + handles allocated under it; DisposeAll(ID)+DeleteID(ID) on close.
- a call-handler table (dc.w handler-1 per message code; reserved -> a bogus no-op handler-1).

## INVARIANTS
1. ENTRY HYGIENE: save+restore DBR (phb/phk/plb ... plb), copy params to locals BEFORE collapsing them off the stack, and leave the stack with ONLY the result-space + the RTL on exit (the host owns the frame shape). [DirectConnect main: the `lda 1,s/sta 11,s` stack-bump that preserves the RTL while pulling the 3 params.]
2. DECLARE-WHAT-YOU-HANDLE: the rCDEVFlags want-mask MUST match the handled message set; the host will not send un-opted messages, and an unexpected message that DOES arrive must hit the bogus no-op (never fall through to garbage). [the bogusCDEV-1 default fills every unhandled slot.]
3. RESULT ALWAYS WRITTEN: the LONG result-space is written before RTL even when the message did nothing (DirectConnect zeroes it). The host reads it (e.g. MachineCDEV result 0 = don't-show).
4. PRIVATE-ID OWNERSHIP: all the plug-in's heap is allocated under its own GetNewID and released by DisposeAll+DeleteID on CloseCDEV - so a plug-in's memory never leaks into the host or another plug-in. [CreateCDEV GetNewID $5000 -> CloseCDEV DisposeAll/DeleteID.]
5. CONTROLS IN THE HOST'S WINDOW: the plug-in draws into data1 (the host window); it builds controls there (CreateCDEV) or lets the host build from rControlList - it does NOT create the window. The wantCreate bit selects which.
6. PERSIST ON CLOSE, RESTORE ON CREATE: settings round-trip through a persisted store (CreateCDEV reads + pre-selects, CloseCDEV writes the final selection) - the panel is stateless across opens except via that store.

## EVIDENCE
- dc.aii main: the documented ON-ENTRY/ON-EXIT frame comment + the phb/phk/plb + the param-copy + the stack-collapse + the cdev_calls trampoline + the cmp #12 bound + the always-zero result.
- DIRECTCONNECT.R rCDEVFlags: wantInit+wantClose+wantCreate+wantAbout (the declared mask) matching exactly the four non-bogus handlers (Init=4/Close=5/Create=7/About=8).
- CreateCDEV/CloseCDEV: the GetNewID($5000)/NewHandle ... DisposeAll/DeleteID private-ID lifecycle.
- the dispatch is the CLIENT mirror of the host's capability_gated_dispatch (the host gates by the mask THIS resource declares).

## PROVENANCE
Tim Harrington (TGH) + Scott Kuechle (orig 1.0); Monte V. Stein (MVS); Brian Kowalski (BAK); Michael V. Stein; (C) Apple 1988-1992. MODE-S owned-redrawn. occ. 1.
