# prim.io.slot_config_settings_map — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.io.slot_config_settings_map`
**TAGS:** `{level: structural, form: spec-only}`  **DOMAIN:** `io/`

> MODE-S owned-redrawn distillation (GS/OS 6.0.1 A.U.G Control Panel). No Apple code copied.
> ROLE: The PERSISTED slot-routing configuration map: the battery-RAM schema by which the user (via this CDEV) chooses how each slot 1-7 and the boot device are routed -- internal firmware vs 'Your Card' (the physical card) vs a protocol -- and which the IIgs firmware applies to the slot-ROM-select hardware at the next boot. The WRITER/config twin of the runtime slot-select register readers.

## ALGORITHM
THE SLOT-CONFIG CONTRACT: (1) SCHEMA -- eight contiguous BRAM cells encode the routing: $21..$27 = slots 1..7, $28 = the boot device; cell value = the routing enum for that slot (0 = the slot's INTERNAL/built-in device, 1 = 'Your Card' (external), and on multi-option slots higher values pick a specific protocol -- e.g. slot 7 {0=AppleTalk, 1=Your Card}, boot {0=Scan, 1..7=that slot, 8=RAM disk, 9=ROM disk, 10/$A=AppleTalk-boot}). The cell ADDRESS is an affine function of the control ID: cell = $20 + slotNumber (slot N's pop-up control ID is N), so one rule addresses every slot. (2) LOAD (InitCDEV): for each slot control id in 1..8, set its pop-up value = ReadBParam($20+id) + 1 (the 0-based stored enum -> 1-based menu item; -> prim.io.indexed_popup_setting_bind). (3) STORE (HitCDEV): on a hit to slot control id, WriteBParam(GetCtlValue - 1, $20 + loword(id)) -- persist exactly the one slot that changed. (4) The stored map is the TRUTH: controls are stateless across opens; their value is always re-derived from the cells. The boot cell $28 is part of the same schema but carries a wider enum (the startup popup) and participates in the AppleTalk interlock. THE CONTRACT is the cell schema {$21-$28} + the value enum per slot + the value=item-1 binding -- frozen because the firmware and other CDEVs depend on these exact cells.

## DATA MODEL
BRAM cells: Slot1ID=$21 .. Slot7ID=$27, BootID=$28 (the Slots.pii equates); cell = $20 + slotNumber. Per-slot value enum (from the SlotsData.aii menu item IDs): common slots {0=internal device, 1=Your Card}; slot 7 {0=AppleTalk, 1=Your Card}; boot {0=Scan, 1-7=slot, 8=RAM disk, 9=ROM disk, 10=AppleTalk(TenSpeed only)}. The control value domain is 1-based (menu items), the stored domain 0-based (value=item-1). The firmware consumes these cells at boot to set SltROMSel ($E1C02D, bit per slot, 0=internal/1=external) -- the runtime readers prim.io.slot_internal_external_select / internal_external_slot_decode.

## INVARIANTS
- AFFINE CELL ADDRESS: slot N's BRAM cell = $20 + N and its pop-up control ID = N, so load/store derive the cell from the control alone (no per-slot table). The eight cells $21-$28 are a contiguous, FROZEN block. [channel: record-layout (cell schema)]
- VALUE = MENU-ITEM - 1: stored is 0-based, the control is 1-based; load adds 1, store subtracts 1, and they MUST be exact inverses or the routing drifts by one each round-trip (-> indexed_popup_setting_bind). [channel: output (round-trip stability)]
- STORE-ON-HIT, LOAD-AT-BUILD: every slot is populated once at InitCDEV; only the hit slot is persisted -- never a blanket write-back. [channel: side-effect (one cell per hit)]
- THE CELLS ARE THE BOOT CONTRACT: the firmware reads $21-$28 at boot and applies them to SltROMSel; this CDEV is the WRITER, the firmware/driver readers ($E1C02D) are the CONSUMERS -- the two layers must agree on the schema. [channel: cross-layer record-layout]
- BOOT CELL $28 IS THE SAME SCHEMA, WIDER ENUM: the startup selection lives in the same contiguous block but carries the larger startup menu enum and is subject to the AppleTalk-boot interlock. [channel: record-layout]

## IMPROVEMENT
none

## EVIDENCE
Slots.pii equates Slot1ID=$21..Slot7ID=$27,BootID=$28; InitCDEV `SetCtlValue(ReadBParam(SlotNID)+1, GetCtlHandleFromID(WindowPtr(data1),N))` for N=3..8 (slots 1/2 take the coupled path); HitCDEV else-branch `WriteBParam(GetCtlValue(ControlHandle(data1))-1, $20 + loword(data2))`. SlotsData.aii menus enumerate the per-slot value sets (Slot3 {Text Display, Your Card}, Slot7 {AppleTalk, Your Card}, Startup {Scan, Slot #1..#7, RAM Disk, ROM Disk, (+AppleTalk on TenSpeed)}). Cross-ref the runtime register: prim.io.slot_internal_external_select (SltROMSel $E1C02D bit-per-slot).

## PROVENANCE
Darryl Lovato (base), Steven Glass / Dave Lyons / Monte Benaresh (the slot/boot routing). occ. 1 (NEW; the persisted slot-routing config schema -- sibling of video_config_settings_map, WRITER twin of the SltROMSel readers).
