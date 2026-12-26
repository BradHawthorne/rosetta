# prim.io.prefs_file_default_materialize — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.io.prefs_file_default_materialize`
**TAGS:** `{level: structural, form: spec-only}`  **DOMAIN:** `io/`

> MODE-S owned-redrawn distillation (GS/OS 6.0.1 A.U.G Control Panel). No Apple code copied.
> ROLE: Open a FIXED-layout settings file and NEVER fail to have one: on file-not-found, CREATE it, write a DEFAULTS image, then continue as if it had always existed -- a self-materializing prefs file (first-run becomes durable).

## ALGORITHM
OPEN the settings path (R/W). On success: Read filelen bytes (the whole fixed struct) into the in-place buffer; Close. On open error == $0046 (file-not-found): CreateGS the file (filetype 6, access $C3), populate the in-memory buffer with COMPILED-IN DEFAULTS (copy the default driver name into drvr, set intext/slot to defaults), reopen, Write the whole buffer, Close (so the next open succeeds). Any OTHER open error propagates (carry). The buffer is a FIXED binary struct (no resize, no per-field seek). One refnum threads open->read/write->close (the OPRef is copied into RPRef + CRef). On a network boot the path is first resolved to the per-user folder (-> boot_device_pathname_resolve) before the open.

## DATA MODEL
the settings struct {intext:word, slot:word, drvr:32-byte pstring} = filelen bytes (filelen = *-intext); CreatePBlock {path, access $C3, filetype 6, aux 0}; OpenPBlock (request access 3 = R/W); Read/WritePBlock (count filelen, one shared block); the $0046 = file-not-found sentinel; compiled-in defaults (defdrvr 'Apple.Midi', defintext 0, defslot 1).

## INVARIANTS
- FILE-NOT-FOUND IS NOT FATAL: $0046 triggers create-with-defaults, NOT an error return; every other open error propagates unchanged. [channel: errcode-value ($0046 special-cased)]
- DEFAULTS ARE MATERIALIZED, NOT JUST RETURNED: a missing file is actually CreateGS'd and Written so the next open finds it (the settings become durable on first run). [channel: side-effect (file created)]
- FIXED-LAYOUT WHOLE-IMAGE I/O: the struct is read/written as one fixed-length image (filelen); no resize, no field seek. [channel: record-layout]
- ONE REFNUM THREADS THE TRANSACTION: the open refnum is copied into the read/write block and the close block (OPRef -> RPRef/CRef). [channel: side-effect]

## IMPROVEMENT
none

## EVIDENCE
midi.aii ReadPSetup (inb network-boot check; _OpenGS OpenPBlock; bcs @L2; _ReadGS ReadPBlock; @L00 _CloseGS; @L2 cmp #$0046 bne @L1 (propagate); _CreateGS CreatePBlock; sep copy Defdrvr->drvr loop; lda #defintext sta intext; lda #defslot sta slot; WriteData; _OpenGS; _WriteGS ReadPBlock; _CloseGS); CreatePBlock (filetype 6, access $C3); filelen equ *-intext; defdrvr str 'Apple.Midi'.

## PROVENANCE
Michael V. Stein 6/20/90. occ. 1. MERGE-candidate with config_file_rw_resize (setstart) + variable_record_prefs_editor (logon) -> the prefs-file-image family; the NEW axis = on-missing = materialize-defaults.
