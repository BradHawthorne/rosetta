# prim.io.midi_device_routing_config — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.io.midi_device_routing_config`
**TAGS:** `{level: structural, form: spec-only}`  **DOMAIN:** `io/`

> MODE-S owned-redrawn distillation (GS/OS 6.0.1 A.U.G Control Panel). No Apple code copied.
> ROLE: Persist and resolve HOW a MIDI device physically attaches to the IIgs -- the (connection-class, index, driver-file) ROUTING record the MIDI driver consumes. The CDEV selects the ROUTE (a built-in serial PORT: Printer or Modem = the two SCC channels, OR an expansion CARD SLOT 1-7) and the DRIVER file; the named driver, not this CDEV, programs the SCC. The HW-binding contract a serial-MIDI CDEV owns.

## ALGORITHM
THE ROUTING CONTRACT, end-to-end: (1) MODEL -- the connection is an (intext, slot) tuple: intext=0 INTERNAL (a built-in port; slot 1=Printer Port, slot 2=Modem Port -- the IIgs' two SCC serial channels), intext=1 EXTERNAL (an expansion card in slot 1..7). A third field is the driver-file name (32-byte pstring, default 'Apple.Midi'), picked from the DRIVERS-folder list (-> driver_folder_class_enumerate). (2) UI BINDING -- a radio group realizes the tuple with a control-id<->(intext,slot) bijection: port radios id 10/11, the 'Card Slot:' label id 12 (inert), slot radios id 13..19. On a Hit the CDEV decodes the id back to (intext,slot) and MANUALLY peer-clears the other group's lit radio (scv #0 at id=slot+12) so exactly one route is live (-> exclusive_latch_group). On Init it lights the radio matching the saved (intext,slot): internal slot 1->id10, 2->id11; external slot n->id (12+n). (3) PERSISTENCE -- {intext, slot, drvr} are written together as the MIDI.SETUP image (-> prefs_file_default_materialize). (4) CONSUMPTION -- the MIDI driver (the file named by drvr, a $BB/$300 driver in DRIVERS) later reads MIDI.SETUP to learn which port/slot to drive. The contract = the {intext,slot} route + {drvr} binding as one atomic setting.

## DATA MODEL
MIDI.SETUP image (the ReadPBuffer overlay) = {intext:word (0=internal/port, 1=external/slot), slot:word (port: 1=Printer/2=Modem; card: 1..7), drvr:32-byte pascal string} = filelen bytes. control-id<->route bijection: {id10->(0,1) Printer, id11->(0,2) Modem, id(12+n)->(1,n) for n in 1..7}; id12='Card Slot:' static text (not selectable). defaults {intext=0(internal), slot=1(Printer), drvr='Apple.Midi'}. driver-class fact: a MIDI driver = filetype $BB + auxtype $300 in */SYSTEM/DRIVERS/. NOTE: the Printer/Modem<->SCC-channel mapping is the IIgs HW fact (the two ports are the SCC's two channels); the source labels them 'Printer Port'/'Modem Port' and does not name the channel registers (this CDEV does not touch them).

## INVARIANTS
- EXACTLY-ONE ROUTE: the device is bound to a SINGLE connection -- one serial port OR one card slot -- encoded in (intext,slot); picking a port clears any slot selection and vice versa (the manual peer-clear). [channel: output (the tuple) + side-effect (peer-clear)]
- PORTS 1/2 ARE THE TWO BUILT-IN SCC SERIAL CHANNELS: internal slot 1=Printer Port, 2=Modem Port; this CDEV ROUTES to them, it does NOT program their baud/registers (no SCC register write exists in this source). [channel: HW-binding (which port/slot)]
- THE DRIVER NAME IS PART OF THE ROUTE: the chosen driver file (default Apple.Midi) is stored WITH the (intext,slot) so the binding {which driver, which connection} is one atomic record. [channel: record-layout]
- ROUTING IS DRIVER-CONSUMED, NOT REGISTER-WRITTEN HERE: the CDEV's only side effect on the route is writing MIDI.SETUP; the named MIDI driver applies it to hardware at load. [channel: side-effect (file only)]
- DEFAULTS ARE A VALID ROUTE: when no file exists the route defaults to (internal, Printer Port, Apple.Midi) -- a usable binding, never an empty/invalid one. [channel: output (default tuple)]

## IMPROVEMENT
none

## EVIDENCE
midi.aii HitCDEV (cmp #10 / cmp #12 id decode; port branch sbc #10-1 -> slot 1/2 + stz intext; hit1 sbc #10+2 -> slot 1..7 + intext=1; peer-clear lda slot/adc #10+2/scv #0); InitCDEV (intext=0: slot1->ldx#10, slot2->inx; intext=1: adc #10+2 -> slot radio; jmp scv #1); the radio templates radio1='Printer Port' radio2='Modem Port' radio3='Card Slot:'(static) radio4..radio10='1'..'7'; the export block intext/slot/drvr + ReadPBuffer overlay; defintext=0/defslot=1/defdrvr str 'Apple.Midi'; PPath '*/SYSTEM/DRIVERS/MIDI.SETUP'; Scan4Drivers filetype $BB + auxtype $300. CATEGORY note: distinct from slot_internal_external_select ($E1C02D SltROMSel, tb.midi).

## PROVENANCE
Michael V. Stein 6/20/90, (C) Apple 1990. occ. 1.
