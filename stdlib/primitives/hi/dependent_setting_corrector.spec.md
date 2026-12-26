# prim.hi.dependent_setting_corrector — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.hi.dependent_setting_corrector`
**TAGS:** `{level: manager, form: spec-only}`  **DOMAIN:** `hi/`

> MODE-S owned-redrawn distillation (GS/OS 6.0.1 A.U.G Control Panel). No Apple code copied.
> ROLE: Keep a SET of coupled hardware settings legal after every change by recomputing which pop-up items are enabled AND force-correcting (and persisting) any setting that is now illegal -- a multiway interlock for a hardware EXCLUSIVITY (one shared resource that only one setting may claim). The corrective + multiway sibling of the dim-only mutual_exclusion_menu_gate.

## ALGORITHM
Run after EVERY hit (and at build, via CheckPopupItems). The hardware fact: AppleTalk needs a free SCC serial port, so it can be hosted in at most one place; and the boot device can only be AppleTalk if a port is set to AppleTalk. Maintenance is a recompute pass over multiple dependent pop-ups: (1) start optimistic -- ENABLE the AppleTalk item in slot 7. (2) DETECT illegality: if slot 1 == internal-Printer AND slot 2 == internal-Modem (both SCC ports consumed), AppleTalk has no port -> DISABLE the AppleTalk item in slot 7 AND FORCE-CORRECT slot 7 to 'Your Card' (SetCtlValue) AND PERSIST it (WriteBParam Slot7YourCard,$27). This is the key difference from a dim-only gate: when the state is ALREADY illegal it does not merely prevent, it CORRECTS and writes back. (3) On TenSpeed the mutual exclusion is between slot1/slot2 item 3 (if $21==Your Card disable slot2 item3, elif $22==Your Card disable slot1 item3, else force slot7=Your Card + disable). (4) BOOT GATING: if neither slot 1 nor slot 2 is set to AppleTalk, DISABLE the AppleTalk startup item (item 11) and, if the boot was currently AppleTalk (ctl value 11), FORCE boot to 'Scan' (SetCtlValue 1) + WriteBParam(0,BootID); else ENABLE item 11. (5) SHADOW FLAG: write an 'AppleTalk active' byte directly into the memory-mapped BRAM SHADOW image at $E102C0 + offset (bypassing WriteBParam) when slot7==AppleTalk AND slot1==AppleTalk. The enable/disable item edits go through prim.hi.popup_embedded_menu_edit.

## DATA MODEL
the coupled controls: slot1, slot2, slot7 (AppleTalk owner) + the boot popup (item 11 = AppleTalk). The exclusivity rule: AppleTalk-in-slot7 legal IFF NOT(slot1=internal-printer AND slot2=internal-modem); boot=AppleTalk legal IFF (slot1=AppleTalk OR slot2=AppleTalk). The memory-mapped BRAM shadow base $E102C0 (the comment 'BRAM buffer starts at $E102C0'); the AppleTalk-active flag byte written at +$21. Forced-correction = SetCtlValue + WriteBParam in the same pass.

## INVARIANTS
- CORRECT-AND-PERSIST WHEN ALREADY ILLEGAL: unlike a pure prevent-by-dim gate, an already-violated setting is force-changed to a legal value AND written to BRAM (slot7->Your Card, boot->Scan) -- the panel both prevents NEW illegal choices and repairs an EXISTING one. [channel: side-effect (forced SetCtlValue + WriteBParam)]
- RECOMPUTE THE WHOLE SET EACH CHANGE: CheckPopupItems re-runs after every hit and re-establishes the full enable/disable + correction state from current cells (idempotent), not an incremental per-pair edit. [channel: control-flow (full recompute)]
- THE CONSTRAINT IS A HARDWARE EXCLUSIVITY: the rule is not arbitrary -- one SCC port is shared among printer/modem/AppleTalk, and AppleTalk-boot requires a port hosting AppleTalk; the interlock encodes that scarcity. [channel: semantic (HW resource)]
- DIRECT BRAM-SHADOW POKE FOR THE LIVE FLAG: the 'AppleTalk active' byte is written straight into the $E102C0 memory-mapped BRAM image (not via WriteBParam) so the flag is live immediately. [channel: HW-bus (memory-mapped BRAM shadow)]
- ENABLE-OPTIMISTIC-THEN-DISABLE: each pass first enables the contended item, then disables it only if the constraint is violated -- so a previously-forced disable is cleared when the constraint clears. [channel: output (item enable-state)]

## IMPROVEMENT
none

## EVIDENCE
Slots.pii CheckPopupItems OrigGS: `EnablePopupItem(7,Slot7AppleTalk+1); if (ReadBParam(Slot1ID)=Slot1Printer) and (ReadBParam(Slot2ID)=Slot2Modem) then begin DisablePopupItem(7,1); SetCtlValue(Slot7YourCard+1, GetCtlHandleFromID(wind,7)); WriteBParam(Slot7YourCard,slot7Id) end`. TenSpeed branch: `if ReadBParam($21)=2 then DisablePopupItem(2,3) else if ReadBParam($22)=2 then DisablePopupItem(1,3) else begin WriteBParam(1,$27); SetCtlValue(2,...7); DisablePopupItem(7,1) end`. The boot gate: `IF (ReadBParam(slot1ID)<>Slot1ATalk) AND (ReadBParam(slot2ID)<>Slot2ATalk) THEN ... IF GetCtlValue(tempHndl)=11 THEN SetCtlValue(1,tempHndl); WriteBParam(0,BootID); DisablePopupItem(8,11) ELSE EnablePopupItem(8,11)`. The shadow poke: `bytePtr := StringPtr($E102E1) {BRAM buffer starts at $E102C0}; if (ReadBParam(slot7ID)=Slot7Appletalk) and (ReadBParam(slot1ID)=slot1Atalk) then bytePtr^[0]:=char(1) else char(0)`.

## PROVENANCE
Steven Glass (the machine-branch CheckPopUpItems 24-Mar-89), Darryl Lovato (base). occ. 1. MERGE-candidate with prim.hi.mutual_exclusion_menu_gate (Monitor) -> the forced-correction + multiway + HW-exclusivity variant of the settings-interlock family.
