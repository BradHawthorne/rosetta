# prim.hi.cdev_host_contract - CANONICAL SPEC (GS/OS-leg, the chrome/component HOST contract)

TAGS: {level: manager, form: spec-only}  DOMAIN: hi/
OWNED - NO APPLE CODE COPIED. Behavior + contract SPEC re-stated in our own words.

## ALGORITHM (language-neutral)
A HOST owns a population of external, independently-built PLUG-INS (CDEVs = 'control devices'). Each plug-in is a self-contained FILE (filetype $C7) whose resource fork declares, by reserved resource types:
  - rCDEVCode  : an executable code resource (its body), loaded + made callable on demand;
  - rCDEVFlags : a FlagsRec = { capabilityMask:word, enabled:bool, version:byte, machine:byte, dataRect, name:str15, author:str32, versStr:str8 };
  - rIcon      : the plug-in's icon.
The host implements a fixed 6-stage lifecycle over this population:
  (1) DISCOVER  - enumerate the well-known plug-in folder (*/SYSTEM/CDEVS).
  (2) HARVEST   - for each, open its fork and read rCDEVFlags+rIcon into a packed metadata RECORD; build a sorted cache (CDEV.DATA), validated by the folder's mtime so the scan is skipped when nothing changed (-> prim.io.plugin_registry_cache).
  (3) ADMIT     - a plug-in is shown only if (machine/ROM version >= its required machine) AND (if it set the wantMachine bit) its MachineCDEV(0) self-veto callback returns non-zero (-> prim.system.machine_capability_gate).
  (4) ACTIVATE  - on open: load its rCDEVCode, bind it to the host's single call vector (-> prim.io.code_resource_bind), build its window+controls (host-built from rControlList unless it set wantCreate, in which case the plug-in builds them via a CreateCDEV message).
  (5) DISPATCH  - drive the plug-in by a MESSAGE PROTOCOL, but send each message ONLY if the plug-in opted into it via its capability bit (-> prim.hi.capability_gated_dispatch). The message set (the contract):
        1 MachineCDEV  (admit self-veto; result 0 = don't show)
        2 BootCDEV     (boot-time install; data1 = a buffer, bit0 set => X-out the icon)
        3 ShutDownCDEV (reserved)
        4 InitCDEV     (controls created; data1 = window)
        5 CloseCDEV    (being removed; data1 = window)
        6 EventsCDEV   (an event before TaskMaster; data1 = event record, data2 = window)
        7 CreateCDEV   (build your own controls inline; data1 = window)
        8 AboutCDEV    (build about text; data1 = help window)
        9 RectCDEV     (compute your rectangle; data1 = rect to modify)
       10 HitCDEV      (a control was hit; data1 = control handle, data2 = control ID or $FFFFFFFF)
       11 RunCDEV      (periodic run)
       12 EditCDEV     (an Undo/Cut/Copy/Paste/Clear edit code; 6.0+ wantEdit)
      13-16 reserved/NeverUsed.
     Each call passes (LONG result-space, WORD message, LONG data1, LONG data2) on the stack and transfers via the host's bound vector.
  (6) DEACTIVATE - on close: CloseCDEV, dispose its window, decrement the open count, stop the shared resource service when it reaches 0 (-> prim.system.shared_service_refcount).
Because many plug-ins can be open at once over ONE shared call vector + one flags buffer, the host VIRTUALIZES that shared state per active plug-in: it saves+restores the {vector, flags, window, resFile} bundle around any dispatch that can re-enter (a plug-in calling GetNextEvent re-enters the host for ANOTHER plug-in) and rebinds it from the active window's refcon (-> prim.system.reentrant_host_state).
The host ALSO presents two outward faces: an inter-app request face (open a plug-in document on the Finder's behalf; a hotkey) via the request-proc dispatcher, and a settings face (battery-RAM / daylight-savings update on close).

## DATA MODEL
- plug-in FILE: filetype $C7 (CDEV_FileType), aux 0; resource fork carries rCDEVCode/rCDEVFlags/rIcon.
- FlagsRec (the rCDEVFlags body): capabilityMask:word (the wantXXX bits) + enabled:byte + version:byte + machine:byte + reserved:byte + dataRect:Rect(8) + name:str15 + author:str32 + versStr:str8.
- capability bits (the contract's opt-in mask): wantMachine $0001, wantBoot $0002, wantShutDown $0004, wantInit $0008, wantClose $0010, wantEvents $0020, wantCreate $0040, wantAbout $0080, wantRect $0100, wantHit $0200, wantRun $0400, wantEdit $0800, updateSSFromBRAM $4000, CanMakeInactive $8000.
- the host's per-plug-in WINDOW BLOCK (refcon-attached): { the harvested CDevItem prefix, resFileNum:word, rawCDevNumber:word, codePtr:long, itemPtr:long, windTitle[20], cdevPath:class-1-string(LAST, variable-size) }.
- the cache file CDEV.DATA: a header {signature 'DV'/'DL', version, count, reserved} + an array of fixed-size CDevItem records (+ parallel paths/icons handles in the NDA host's split-handle form).
- the dispatch DP frame (dp.h): data2/data1/message at fixed offsets above the saved DBR+RTL.

## INVARIANTS
1. CAPABILITY OPT-IN IS MANDATORY-DEFAULT-OFF: the host sends message M to a plug-in iff (FlagsRec.capabilityMask & wantM) != 0. A plug-in that does not set a bit MUST NOT receive that message (so adding a new message is additive - old plug-ins, bit clear, never see it). [DAL 11-Jul-91: 'Edit actions passed along only if wantEdit set'; DAL 20-Aug-91: 'always use the CORRECT flags word when deciding to call MachineCDEV' - the gate must read the live flags.]
2. ALWAYS LOAD THE CURRENT FLAGS BEFORE GATING: the capability mask is re-read (UpdateFlagsBuffer) for the active plug-in before any gate; never gate on a stale buffer (the 20-Aug-91 AppleShare-wantMachine bug).
3. MACHINE ADMISSION IS TWO-PART: ROM version >= FlagsRec.machine AND (wantMachine => MachineCDEV(0) returns non-zero). A 0 return means 'don't show' and MUST cleanly close the plug-in's fork + conditionally stop the resource service - WITHOUT surfacing an error. [DAL 3-Sep-91.]
4. SINGLE-VECTOR RE-ENTRANCY SAFETY: any dispatch that can re-enter the host (EventsCDEV/HitCDEV/Open/Close, because the plug-in may GetNextEvent) MUST be bracketed by save/restore of the shared {vector, flags, window, resFile} state; the run-queue task in particular must Push/PopGlobalStuff. [DAL 16-Apr-91, 8-Jul-91, 29-Sep-91.]
5. RESOURCE-FILE ISOLATION PER PLUG-IN: each plug-in's fork is used at DEPTH 1 (only that file searched) around its loads, and the prior current-file+depth is restored after - so one plug-in never accidentally loads another's resources. [DAL 15-Sep-91; 1-Apr-91 'Twilight screws up the current resource file' fix.]
6. THE PLUG-IN OWNS ITS WINDOW DRAW, THE HOST OWNS THE FRAME: if wantCreate, the plug-in builds controls (CreateCDEV); else the host builds them from the plug-in's rControlList(1). Either way controls live in the host-made window; the host hides them during build and shows them after Init (no flicker).
7. THE CACHE IS MTIME-AUTHORITATIVE: CDEV.DATA is rebuilt iff the folder mtime != the cached stamp OR the signature/version is wrong; a trashed cache (bad 'DL'/version) is rebuilt, never trusted. [the 17-Apr-91 'invalid signature propagated' fix.]
8. THE CONTRACT IS FROZEN-ADDITIVE: message codes 1-11 are the 6.0 base; 12 (EditCDEV) was ADDED for 2.0; 13-16 stay reserved/NeverUsed; capability bits are appended. New messages take a new reserved code + a new want bit; existing plug-ins are unaffected (the additive-never-subtractive posture at the protocol level).

## EVIDENCE
- cdev.h / CDEVMgr.pii: the 16 message equates + the wantXXX bitmask + CDEV_FileType $C7 + the FlagsRec/CDEV/CDEVHeader records (two independent declarations, asm + Pascal, that agree = the contract).
- CtlPanel.aii: the want-bit gate at every dispatch (`lda theFlags; and #wantEvents/#wantHit/#wantInit; beq skip`), CheckMachine (ROM gate + MachineCDEV veto), LoadTheCDev (bind), Push/PopGlobalStuff (re-entrancy), UseOnlyThisFile (depth isolation), MakeCDevControls (wantCreate fork), the NDA header (it is a desk accessory hosting accessories).
- CDEVMgr.pii GetAndUpdateCDEVS: the folder scan + mtime-validated CDEV.DATA + the per-CDEV MachineCDEV admission (`Disp(machineCDEV,0,0,code)`; `if scr=0 then dec count`).
- the 2.5-year dated revision history is the invariant-harvest source (invariants 1-8 each cite a dated fix).

## PROVENANCE
- Source: GS/OS 6.0.1 - A.U.G/CtlPanel/{cdev.h, dp.h, CtlPanelIntfs/CDEVMgr.pii, CtlPanelNDA/CtlPanel.aii}.
- Authors: David A. Lyons (the NDA host); Michael V. Stein (the cdev.h/dp.h/CDEVMgr contract); (SS) final. (c) Apple 1990-1993.
- Leg / piece: GS/OS leg . aug.ctlpanel.core . occ.1
- Owned-redrawn: re-authored spec form; no Apple code copied.
