# prim.io.serial_port_type_coupling — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.io.serial_port_type_coupling`
**TAGS:** `{level: structural, form: spec-only}`  **DOMAIN:** `io/`

> MODE-S owned-redrawn distillation (GS/OS 6.0.1 A.U.G Control Panel). No Apple code copied.
> ROLE: A single pop-up control that fronts a COMPOSITE setting spread across two battery-RAM cells in DIFFERENT subsystems -- the slot's internal/external routing AND the serial-PORT device type -- displayed as one menu and decomposed on write, with the firmware left untouched on the external choice (the ROM-01 slots 1 & 2 / serial-port coupling).

## ALGORITHM
On ROM-01 (OrigGS) the built-in slots 1 and 2 ARE the serial ports, so their pop-up represents the JOIN of two cells: the slot int/ext cell ($21 / $22) and the serial-PORT device-type cell ($0 for port 1, $C for port 2; enum {0=printer, 1=modem, 2=appletalk, 3=your card}). (1) DERIVE-FROM-TWO (InitCDEV): if the slot cell == Your Card (1) the item is 'Your Card'; ELSE the displayed item is chosen from the PORT cell -- slot 1: ReadBParam($0)==0 -> item 1 (Printer) else item 3 (Modem); slot 2: ReadBParam($C)==1 -> item 1 (Modem) else item 3 (Printer). (2) DECOMPOSE-ON-WRITE (HitCDEV): from the popup value, set slotSet (1=Your Card if item 2, else 0=internal) AND, for the internal items, write the PORT device-type cell -- slot 1: item1 -> WriteBParam(0,$0)=printer, item3 -> WriteBParam(1,$0)=modem; slot 2: item3 -> WriteBParam(0,$C)=printer, else WriteBParam(1,$C)=modem -- then WriteBParam(slotSet, $20+slot). (3) THE BRC#51944 NUANCE: when switching a slot TO 'Your Card', LEAVE the slot's serial firmware/device-type cell ALONE (do not force it), so software that treats AppleTalk as a printer keeps its firmware in place. On TenSpeed (ROM-3) the coupling collapses: the slot cell carries the full enum directly (slot1Item = ReadBParam($21)+1) and a separate case writes the device-type cell from the slot value (Printer->0, YourCard->3, ATalk->2, Modem->1).

## DATA MODEL
slot cells $21/$22 (int/ext + enum); serial-port device-type cells $0 (port 1) / $C (port 2), enum {0=printer,1=modem,2=appletalk,3=yourcard}. The displayed item is a function of BOTH cells; the menu (Slot1GS/Slot2GS = 3 items, Slot1TenSpeed/Slot2TenSpeed = 4 items incl. AppleTalk) is machine-variant. The port cell is the SAME cell the serial firmware's `Which`/config_to_register_remap reads (DefPort type byte).

## INVARIANTS
- ONE CONTROL, TWO CELLS, DIFFERENT OWNERS: the pop-up's value is the JOIN of the slot-routing cell (this CDEV's domain) and the serial-port device-type cell (the serial firmware's domain); both are read to display and both can be written on a hit. [channel: record-layout (two-cell composite)]
- DERIVE PREFERS THE OWNER FLAG: if the slot cell says 'Your Card', that wins the display regardless of the port cell; only when internal is the port cell consulted to pick printer-vs-modem. [channel: output (displayed item)]
- LEAVE-FIRMWARE-ALONE ON EXTERNAL (BRC#51944): selecting 'Your Card' must NOT rewrite the port device-type cell -- so AppleTalk-as-printer setups survive. The write of the port cell happens only on the internal branches. [channel: side-effect (no port write on external)]
- MACHINE-DEPENDENT COUPLING: the two-cell derive/decompose runs only on ROM-01 (OrigGS); on ROM-3 the slot cell is authoritative and the port-cell write is a flat per-value case. [channel: control-flow (OrigGS gate)]

## IMPROVEMENT
none

## EVIDENCE
Slots.pii InitCDEV OrigGS branch: `IF ReadBParam(Slot1ID)=Slot1YourCard THEN slot1Item:=2 ELSE IF ReadBParam($0)=0 THEN slot1Item:=1 ELSE slot1Item:=3` (and the $C / slot2 mirror). HitCDEV OrigGS+(data2=1|2): `CASE popVal OF 2: slotSet:=1; 1,3: slotSet:=0; IF data2=1 ... WriteBParam(0|1,0) ELSE WriteBParam(0|1,$C)` then `WriteBParam(slotSet,$20+loword(data2))`. The JAM 07/26/89 BRC#51944 comment ('leave slot 1 firmware alone when switching to Your Card'). CheckPopupItems TenSpeed `case ReadBParam(slot1ID) of Printer:wbp(0,0); YourCard:wbp(3,0); ATalk:wbp(2,0); Modem:wbp(1,0)`.

## PROVENANCE
Steven Glass (the GS/TenSpeed split), JAM (BRC#51944), Monte Benaresh (removed the ROM-01 auto-writes 10/91), Darryl Lovato (base). occ. 1 (NEW; the cross-subsystem composite-setting coupling -- the CONFIG/WRITER face of port_personality_swap).
