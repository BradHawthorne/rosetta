# prim.hi.personality_conditional_cdev — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.hi.personality_conditional_cdev`
**TAGS:** `{level: manager, form: spec-only}`  **DOMAIN:** `hi/`

> MODE-S owned-redrawn distillation (GS/OS 6.0.1 A.U.G Control Panel). No Apple code copied.
> ROLE: Present a DIFFERENT CDEV control set + window size + device-name display depending on a persisted port-personality cell -- the panel shows only the settings that apply to whatever device currently owns the port.

## ALGORITHM
On Create/Rect, read the slot-2 personality cell (BRAM $22). Choose between two PARALLEL control-template LISTS: the full modem/printer set (modemList: parity, baud, line-length, data/stop popups + 7 handshake/LF/echo checkboxes + the device-name static text + the button) when a serial device owns the port, OR a reduced set (modemaList: only line-length + DeleteLF/AddLF/Echo) when AppleTalk owns it ($22==2). NewControl2 builds the chosen list in one call. The window HEIGHT is chosen to match (wind_modem_h vs the shorter wind_atalk_h) and the bottom 'Standard Settings' button is repositioned to the new bottom edge (-> cdev_dynamic_rect idiom). The current device NAME ('Modem'/'Your Card'/'AppleTalk'/'Printer') is looked up from a name+length table indexed by the personality value and shown in a 'Device Type:' static-text field. So the panel is a pure function of the persisted personality: control-set + height + displayed name all follow $22.

## DATA MODEL
personality cell $22 {0=Modem,1=Your Card,2=AppleTalk,3=Printer}; two control-template lists (modemList full / modemaList reduced, each a NewControl2 pointer-list terminated by 0); height constants {wind_modem_h, wind_atalk_h}; the device-name table (slotptr[4] string ptrs + slotlen[4] lengths) -> devptr/devlen feeding the 'Device Type:' static text (devc/devslt). NewControl2; the button template nbut (id 30).

## INVARIANTS
- LAYOUT IS A FUNCTION OF THE PERSONALITY CELL: control-set, window height, and device name are all derived from $22; there is no independent layout state. [channel: output (which list/height/name)]
- THE REDUCED SET IS A SUBSET, NOT DISABLED CONTROLS: the AppleTalk layout (modemaList) exposes only the settings still meaningful when AppleTalk owns the SCC (line length + LF/echo); the inapplicable serial settings are ABSENT, not merely dimmed -- the HI mirror of the firmware deferring the SCC (-> port_personality_swap). [channel: output (control set)]
- NAME LOOKUP IS TABLE-INDEXED: the displayed device name is slotptr[$22]/slotlen[$22], not a hardcoded string. [channel: record-layout (name table)]
- RECT + BUTTON FOLLOW THE SET: the window height and the bottom button position are recomputed to match the chosen set so the layout never clips or floats. [channel: record-layout (rect/button)]

## IMPROVEMENT
none

## EVIDENCE
modem.aii ccc: `ldx #slot2ID jsr rbp; ... cmp #2 beq ccc1; pushl #modemlist ... ccc1 pushl #modemalist; _NewControl2`; sets devptr/devlen from slotptr,x / slotlen,x. hrm: `cmp #2 beq hrm1` -> ldx #wind_atalk_h else #wind_modem_h; then sets nbut+6 button y from the bottom edge. ModemData.aii modemList/modemaList template lists; slotptr/slotlen tables {Modem,Your Card,AppleTalk,Printer}; devc 'Device Type:' static text + devslt name slot.

## PROVENANCE
Michael V. Stein 04/04/90. occ. 1 (NEW; CDEV layout-as-a-function-of-persisted-port-personality; the HI mirror of fw.serial port_personality_swap). Sibling of cdev_dynamic_rect (rect-by-HW).
