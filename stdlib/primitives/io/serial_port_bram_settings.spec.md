# prim.io.serial_port_bram_settings — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.io.serial_port_bram_settings`
**TAGS:** `{level: structural, form: spec-only}`  **DOMAIN:** `io/`

> MODE-S owned-redrawn distillation (GS/OS 6.0.1 A.U.G Control Panel). No Apple code copied.
> ROLE: The printer-port (slot 1) PERSISTENT-SETTINGS CONTRACT: the battery-RAM cell map + value encodings that define how the serial printer port is configured, plus the device-type ROUTING cell that selects what is connected to the port (the 'driver/transport select'). Captured as the HW-bus/persistent-settings stratum, not the published 'Printer Port' UI.

## ALGORITHM
The printer port is configured ENTIRELY through a block of single-byte battery-RAM (BRAM) cells; the CDEV is only an EDITOR over them. (A) ROUTING / DRIVER-SELECT -- BRAM $21 holds the slot-1 device type as a small ordinal {0=Printer, 1=Your Card (the slot's own card firmware), 2=AppleTalk, 3=Modem}. Value 2 (AppleTalk) means the port is owned by the network transport, so only a REDUCED subset of serial parameters applies; the same ordinal indexes a parallel name table to display the routed device. (B) SERIAL PARAMETERS -- eleven cells hold the config, each a small ordinal or boolean: $08 Parity {1=Odd,2=Even,3=None}; $06 Baud {1..15 = 50,75,110,134.5,150,300,600,1200,1800,2400,3600,4800,7200,9600,19200}; $01 Line-Length {1=Unlimited,2=40,3=72,4=80,5=132}; $07 Data/Stop bits {1=5-1 .. 8=8-2}; and seven booleans $02 Delete-LF-after-CR, $03 Add-LF-after-CR, $05 Buffering, $04 Echo, $09 DCD-handshake, $0a DSR/DTR-handshake, $0b XON/XOFF-handshake. (C) STORED-VS-DISPLAYED ENCODING -- a popup cell stores the (menu-item - 1) value (0-based on disk, 1-based in the menu); booleans store 0/1 directly; the factory defaults are likewise in on-disk encoding. (D) ACTIVATION -- the CDEV only WRITES cells; the Control Panel host, told by the updateSSfromBRAM capability bit, re-reads the block into the live serial soft-switches/firmware so the change takes effect. The CONTRACT is the triple {the cell addresses, the value encodings, the $21 routing ordinal + its AppleTalk-reduced subset}.

## DATA MODEL
Slot-1 BRAM cell map: $21 routing-ordinal{0..3}; $01 LineLength{1..5}; $02,$03 LF-handling bool; $04 Echo bool; $05 Buffering bool; $06 Baud{1..15}; $07 Data/Stop{1..8}; $08 Parity{1..3}; $09 DCD bool; $0a DSR/DTR bool; $0b XON/XOFF bool. Popup cells store item-1; booleans store 0/1. Name table parallel to $21: {'Printer','Your Card','AppleTalk','Modem'}. Read/written via _ReadBparam/_WriteBparam (-> bram_param_accessor).

## INVARIANTS
- ROUTING ORDINAL GATES THE PARAMETER SUBSET: $21==2 (AppleTalk) exposes only {Line-Length, Delete-LF-after-CR, Add-LF-after-CR, Echo}; any other value exposes the full eleven-cell set. The on-disk cells still exist either way; only the live-editable subset changes. [channel: output (which cells are editable for the current routing)]
- POPUP CELLS ARE 0-BASED ON DISK, 1-BASED IN UI: a popup cell stores menu-item-1; booleans store 0/1. A reader must apply the +1/-1 only to the popup cells (Parity/Baud/LineLength/Data-Stop). [channel: record-layout (value encoding)]
- THE CDEV WRITES, THE HOST ACTIVATES: settings take effect only when the host re-applies BRAM (updateSSfromBRAM); the CDEV never pokes a live serial register itself -- editor and activator are decoupled. [channel: side-effect (BRAM write only, no live-register poke)]
- CELL ADDRESSES ARE FROZEN: the serial firmware (config_to_register_remap) and any print driver address these EXACT cells; the map is a foundation-freeze contract, parallel-but-disjoint from the modem-port block. [channel: the cell-address freeze]

## IMPROVEMENT
none

## EVIDENCE
printer.aii: slot1ID equ $21; bat dc.b table {$08,$06,$01,$07 (batL1=4 popups), $02,$03,$05,$04,$09,$0a,$0b (batL2=11)}; default dc.b {2,13,0,6,0,1,0,0,1,1,0} (stored encoding); ccc reads $21 -> slotptr/slotlen {sname0 'Printer',sname1 'Your Card',sname2 'AppleTalk',sname3 'Modem'}; cmp #2 selects printerlist vs printeralist. PrinterData.aii: Printer1menu Parity{Odd/Even/None}, Printer2menu Baud{50..19200}, Printer3menu Line-Length{Unlimited/40/72/80/132}, Printer4menu Data/Stop{5-1..8-2}, checkboxes Printer5..11 + PrinterA2..A4 (the AppleTalk subset = Line-Length + Delete-LF + Add-LF + Echo). Printer.r rCDEVFlags includes updateSSfromBRAM. (Source title quirk: control id7 displays 'Buffering' via Printer8Title, id8 displays 'Echo' via Printer7Title -- the bind cells $05/$04 follow the IDs, so the mapping is correct.)

## PROVENANCE
Michael V. Stein 04/01/90; Darryl Lovato (v1.1). occ. 1 (NEW; the printer-port serial-settings + routing BRAM contract; HW-bus lens).
