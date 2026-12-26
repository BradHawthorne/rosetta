# prim.io.printer_config_persist — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.io.printer_config_persist`
**TAGS:** `{level: structural, form: spec-only}`  **DOMAIN:** `io/`

> MODE-S owned-redrawn distillation (GS/OS 6.0.1 A.U.G Control Panel). No Apple code copied.
> ROLE: Persist the chosen network printer across two cooperating GS/OS config files so the BOOT-TIME printer driver opens the right printer -- the printer-selection config-writer contract (sibling of setstart's boot_launch_config).

## ALGORITHM
TWO files written apply-on-close (udf): (1) ATInit (filetype $E2, path */SYSTEM/SYSTEM.SETUP/ATINIT or, on a network boot, <userfolder>:Setup:ATINIT) -- the AppleTalk-init record atinitrec{name[33], pflags[1], tuple[99]}. The record lives at the TAIL of the file: it is read/written via SetMark with an eofMINUS displacement of atinitrec.sizeof (seek from END), so the CDEV touches only the trailing record and leaves a prefixed header intact. udf builds tuple = the packed NBP entity {netname-pstring : type-name-pstring : zone-pstring} (concatenated by length-prefixed copy) and sets pflags. (2) Printer.Setup (filetype Binary, path *:SYSTEM:DRIVERS:PRINTER.SETUP or, net-boot, <userfolder>:Setup:PRINTER.SETUP) -- the printersetup{printer[33], printer2[33], port[33], name[16], netname[33], zone[33], Appletlk[2]} human-facing record; udf fills printer=the type name, port='AppleTalk', name=the user name (clamped to 15), zone=the selected zone, Appletlk=1. THE pflags REGISTER (a printer-config flag byte) encodes {networkPrinter=$80, emulatorBit=$20, localMask=$BF}: udf masks pflags &= $9F (clear local bit6 + emulator bit5), |= networkPrinter, and |= emulatorBit IFF the type is LaserWriter (devices==0, i.e. it can run the PostScript emulator). THE DUAL-NAME QUIRK: LaserWriter/ImageWriter use one name for BOTH the NBP lookup type AND the Printer.Setup field; ImageWriterLQ uses 'LQ' for the NBP lookup but is stored as 'ImageWriter.LQ' (here shortcut to a 2-byte 'LQ' length-hacked string) in Printer.Setup -- a typeptr table {laser, im, imlq(lookup), imlqfile(storage)} resolves which name each consumer needs. THE DIRTY GATE: Printer.Setup is written only if a selection was made (sel2F); a missing selection short-circuits with no write.

## DATA MODEL
atinitrec{name:33, pflags:1, tuple:99} (tuple = packed NBP {netname:type:zone} pstrings; written at file-EOF-minus-sizeof). printersetup{printer:33, printer2:33, port:33, name:16, netname:33, zone:33, Appletlk:2}. pflags bits: $80=networkPrinter, $20=emulator-present, mask $BF clears local-bit6, $9F clears bits 5+6. typeptr={laser,im,imlq='LQ',imlqfile='ImageWriter.LQ'}. sel2F=dirty flag. ASCIIText/$E2 AppleTalkFile / $06 Binary filetypes.

## INVARIANTS
- ATInit RECORD AT THE TAIL: the atinitrec is the LAST atinitrec.sizeof bytes of the ATInit file (SetMark eof-minus), so the prefixed file header is preserved; only the trailing record is rewritten. [channel: record-layout (SetMark eofMinus)]
- pflags IS A FLAG REGISTER, RMW'D: pflags is read-modify-written ($9F mask clears local+emulator, then OR networkPrinter, OR emulator iff LaserWriter) so the other bits survive; networkPrinter and emulator are not independent of the type. [channel: side-effect (only target bits change)]
- DUAL-NAME PER TYPE: the NBP-lookup name and the Printer.Setup-stored name DIFFER for ImageWriterLQ ('LQ' vs 'ImageWriter.LQ'); a type table maps the two so the right string reaches each consumer. [channel: record-layout (typeptr)]
- DIRTY-GATED WRITE: Printer.Setup is written only if a selection was made (sel2F); no selection => no write, no error. [channel: side-effect (write iff dirty)]
- EMULATOR BIT TRACKS TYPE: the emulator pflag is set IFF the chosen type is LaserWriter (the only type that can run the downloaded ImageWriter emulator). [channel: record-layout (bit5 gated on devices==0)]

## IMPROVEMENT
none

## EVIDENCE
netprinter.aii udf: build atinit.tuple by copying prec.netname + the type name (gdt) + lzwpns(zone) length-prefixed; `lda ATINIT.pflags/and #$9f/ora #networkprinter`, `ldx devices/bne udf1d/ora #emulatorBit`; copy username->prec.name (cpsE #15) + prec.zone + prec.port='AppleTalk' + prec.printer=type; asf write (Binary), aaf write ($E2). sm_pblk{SetMark, eofMinus, atinitrec.sizeof}. hpl: the 9/16/91 ImageWriterLQ `lda #$0002/sta prec.printer/lda #'QL'/sta prec.printer+1` dual-name hack. netdata.aii printersetup/atinitrec records, typeptr table, NetworkPrinter $80/EmulatorBit $20/LocalMask $bf equates, asf sel2F dirty gate.

## PROVENANCE
Michael V. Stein (the dual-file persistence), Monte Benaresh (network-boot paths 2/3/91; ImageWriterLQ dual-name 9/16/91). occ. 1 (NEW; the persisted network-printer-selection / boot-time printer-driver contract).
