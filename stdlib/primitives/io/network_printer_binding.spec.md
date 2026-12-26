# prim.io.network_printer_binding — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.io.network_printer_binding`
**TAGS:** `{level: manager, form: spec-only}`  **DOMAIN:** `io/`

> MODE-S owned-redrawn distillation (GS/OS 6.0.1 A.U.G Control Panel). No Apple code copied.
> ROLE: Bind a user-selected AppleTalk network printer (an NBP entity tuple) as the IIgs's CURRENT system printer -- the network-printer SELECT-and-COMMIT contract (the SELECT-half twin of the Namer's RENAME).

## ALGORITHM
THE BINDING, end-to-end, run apply-on-close (ctc -> udf): (1) UNLOAD-BEFORE-REBIND -- query the Print Manager (PMStatus); if a printer driver is active, PMUnloadDriver(0) (0 = unload BOTH the print driver and the port driver) so the live driver releases the old printer before the new one is bound (-> ubd). (2) PERSIST the selection (-> printer_config_persist: write the chosen printer's NBP tuple + the pflags register into ATInit, and the human-facing record into Printer.Setup). (3) LIVE-BIND via PMSetPrinter, a TWO-PHASE call on the $E11014 ATalk vector with command PMSetPrinterCmd ($28): PHASE A issues PMSetPrinter with flags=1 (RETRIEVE current settings) and a dummy entity buffer -- read the printer driver's current configuration; PHASE B re-issues PMSetPrinter with flags=the new ATInit pflags byte and entity=the new printer's NBP tuple (ATInit.tuple) -- SET the new printer. The set call carries the print-session parameters baked into the param block: flush interval (2), timeout interval (30*4 quarter-seconds = 30s), buffer count (20). (4) GATE: the binding runs ONLY for an AppleTalk printer (prec.AppleTlk set AND prec.port == 'AppleTalk' case-insensitive); a local printer is left to the local driver. THE CONTRACT is {PMStatus/PMUnloadDriver(0) unload-both, the two-phase PMSetPrinter $28 get-then-set, the {flush,timeout,buffers} session params}.

## DATA MODEL
psetpr_pblk = PMSetPrinterType{async-flag, command=PMSetPrinterCmd $28, result, iocomp, entity:long (-> NBP tuple), flags:byte, flushInterval:word=2, timeoutInterval:word=30*4, numBuffers:word=20}. PMStatus/PMUnloadDriver = toolbox Print Manager calls (PMUnloadDriver param 0 = both drivers). The entity = a packed NBP tuple {netname-pstring : type-pstring : zone-pstring} living at ATInit.tuple. flags byte = the ATInit pflags register (see printer_config_persist).

## INVARIANTS
- UNLOAD-BEFORE-REBIND: the active print/port drivers are unloaded (PMUnloadDriver 0) before the new printer is set, so the live driver does not hold the old connection while the new binding installs. [channel: side-effect (driver-load state)]
- TWO-PHASE GET-THEN-SET: PMSetPrinter is called twice -- first flags=1 to RETRIEVE current settings (with a dummy entity), then flags=pflags with the real entity to SET -- so the set merges over the driver's current configuration rather than blanking it. [channel: side-effect ordering (two $E11014 calls)]
- APPLETALK-ONLY: the live PMSetPrinter binding runs only when the selection is an AppleTalk printer (prec.AppleTlk AND prec.port=='AppleTalk'); a non-AppleTalk selection persists the files but does NOT issue PMSetPrinter. [channel: input gate]
- SESSION PARAMS ARE PART OF THE BINDING: the flush interval / timeout / buffer-count are baked into the set call (not defaulted later) -- the binding defines the spool session shape. [channel: record-layout (param block)]
- BINDING RIDES THE $E11014 VECTOR: PMSetPrinter is an AppleTalk command-block call (command $28 on the ATalk vector), NOT a toolbox Print Mgr trap; only the unload (PMStatus/PMUnloadDriver) is a toolbox call. [channel: ABI]

## IMPROVEMENT
none

## EVIDENCE
netprinter.aii udf (apply path): after writing files, `lda prec.appletlk/beq udf6`, compare prec.port to 'AppleTalk' (cus), then PHASE A `lda #1/sta psetpr_pblk.flags`, entity=openblock2 (dummy), `ldx #psetpr_pblk/ldy #^psetpr_pblk/jsl $e11014`; PHASE B `lda ATINIT.pflags/sta psetpr_pblk.flags`, entity=ATInit.tuple, jsl $e11014. ubd: `_PMStatus`/bcs|beq skip/`pushw #0`/`_PMUnloadDriver`. netdata.aii psetpr_pblk{PMSetPrinterCmd $28, atinitrec+34 tuple ptr, flush=2, timeout=30*4, buffers=20}. ctc: `jsr knl/jsr udf` (commit on close).

## PROVENANCE
Michael V. Stein (the binding), Monte Benaresh (the ImageWriterLQ dual-name in the persisted name). occ. 1 (NEW; the network-printer SELECT+BIND contract -- the SELECT twin of the Namer's RENAME).
