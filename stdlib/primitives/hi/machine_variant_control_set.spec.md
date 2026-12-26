# prim.hi.machine_variant_control_set — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.hi.machine_variant_control_set`
**TAGS:** `{level: manager, form: spec-only}`  **DOMAIN:** `hi/`

> MODE-S owned-redrawn distillation (GS/OS 6.0.1 A.U.G Control Panel). No Apple code copied.
> ROLE: Select, by MACHINE/ROM identity, which of several pre-authored CONTROL-TEMPLATE LISTS a CDEV instantiates -- so the panel presents only the slot options that apply to THIS machine (different pop-up items, dimmed or relabeled controls). The control-SET sibling of the panel-SIZE cdev_dynamic_rect (the capability-driven-panel convention).

## ALGORITHM
(1) PROBE the machine: FWEntry($FE1F) -> ROM version in Y; OrigGS := (Y < 2) (ROM 0/1 = the original IIgs; ROM 3 = TenSpeed; -> prim.system.machine_capability_gate / firmware_id_probe). (2) SELECT a whole control-template LIST resource by that identity and instantiate it in one call: NewControl2(window, refDepth=3, listPtr) where listPtr is a 0-terminated array of dc.l pointers to per-control templates -- OrigGS -> @GSSlotsList, else -> @TenSpeedSlotsList (a next-gen ROM -> @NextGenSlotsList branch is present but #ifdef'd out). (3) The variants differ in CONTENT: GSSlotsList's slot-1/2 pop-ups omit the AppleTalk item (3 items vs TenSpeed's 4) and use the GS startup menu (no AppleTalk boot); TenSpeedSlotsList adds AppleTalk to slots 1/2 and item 11 (AppleTalk) to the startup menu; the next-gen ROM variant DIMS slot 5 (a control template whose flags word is $FF40 instead of $0040 = initially-disabled) and relabels slot 7 'SCSI Port'. Each per-control template is a pop-up CONTROL TEMPLATE (the SlotsData.aii record: pCount=9, control ID long, bounds rect, $87000000 ctlFlags, a moreFlags word $0040/$FF40, the pop-up control-proc id $1004, a title-width, a menu pointer) carrying an EMBEDDED menu string ('>>' title prefix + '==' item prefix + a backslash flag group where H = the menu/item ID follows as a literal binary word and I marks an item attribute, '.' terminator; the trailing dc.W is the binary ID).

## DATA MODEL
the ROM-version word from FWEntry $FE1F; the OrigGS discriminator (Y<2). Control-template LISTS: GSSlotsList / TenSpeedSlotsList / NextGenSlotsList = arrays of dc.l template-pointers terminated by dc.l 0, consumed by NewControl2(window,3,list). Per-control pop-up template fields {pCount 9, ctlID:long, rect:4 words, ctlFlags $87000000, moreFlags $0040 (or $FF40 = dimmed), procID $1004 (pop-up), titleWidth, menuPtr, 1}. Menu string: title '>> Slot #N:\H' + items '== <name>\IH'/'== <name>\H' + '.'; IDs as binary dc.W words (the \H literal-byte flag). About panel = a separate text control template list (@SlotsAbout).

## INVARIANTS
- MACHINE PROBE DRIVES THE SELECTION: the control set is chosen from FWEntry($FE1F) ROM version (OrigGS = Y<2), never assumed -- so an option that does not apply (AppleTalk on a port the ROM cannot host) is simply absent. [channel: output (which list)]
- WHOLE-LIST INSTANTIATION: NewControl2 takes a 0-terminated array of control-template pointers and builds them all in one call; the array IS the variant payload. [channel: record-layout (template list)]
- DIM-VIA-TEMPLATE-FLAG: a control is presented disabled by authoring its moreFlags word as $FF40 (vs $0040) in the template -- a static (resource-time) variant of the dynamic Disable used by the interlock. [channel: record-layout (template flags)]
- EMBEDDED-MENU BINARY IDs: the pop-up template carries its menu inline as a text string with literal-binary IDs (the \H flag + dc.W word), '>>' title / '==' item / '.' terminator -- the static counterpart to the menus that popup_embedded_menu_edit edits at runtime. [channel: record-layout (menu encoding)]
- wantCreate MAKES THIS THE CDEV's JOB: because rCDEVFlags sets wantCreate, the host hands control-building to CreateCDEV, which is where the machine-variant selection runs (not the host's default rControlList build). [channel: control-flow (host contract)]

## IMPROVEMENT
none

## EVIDENCE
Slots.pii CreateCDEV: `FWEntry(Atemp,XTemp,YTemp,PTemp,$FE1F); OrigGS := YTemp < 2; if OrigGS then tempCtl := NewControl2(wind,3,ord4(@GSSlotsList)) else tempCtl := NewControl2(wind,3,ord4(@TenSpeedSlotsList))` (the @NextGenSlotsList branch commented out). SlotsData.aii: GSSlotsList/TenSpeedSlotsList/NextGenSlotsList = `dc.l Slot1GS/Slot1TenSpeed ... Startup/StartupTenSpeed, dc.l 0`; Slot1GS (3 items) vs Slot1TenSpeed (4 items incl AppleTalk); the per-template `dc.w 9 / dc.l ID / rect / $87000000 / $0040 / $1004 / 0 / 70 / menuPtr / 1`; Slot5Dimmed uses `$FF40`; the menu strings `'>> Slot #1:\H' dc.W 1 ... '== Printer\IH' dc.W 1 ... '.'`. Slots.r rCDEVFlags includes wantCreate.

## PROVENANCE
Steven Glass 24-Mar-89 (the GS-vs-TenSpeed control-set split + the machine check), Dave Lyons 3-Jun-91 (the next-gen ROM variant), Darryl Lovato (base + the templates). occ. 1. MERGE-candidate with prim.hi.cdev_dynamic_rect -> the capability-driven-panel family (control-SET selection vs rect-SIZE).
