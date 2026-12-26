# prim.io.config_file_store - CANONICAL SPEC (structural)

TAGS: {level: structural, form: spec-only}  DOMAIN: io/

OWNED - NO APPLE CODE COPIED.

## ALGORITHM (language-neutral)
A small fixed-layout settings file that is read on demand and written on change, that SELF-HEALS (recreates with defaults when missing or stale), survives a removed disk (insert-disk retry), and resolves its own path local-vs-networked. It is the 'persist a struct of preferences robustly' primitive.

READ: open the file (path resolved below); read exactly sizeof(record) bytes into the in-memory record. If the read failed OR the file's logical EOF != sizeof(record), the file is missing/old/corrupt -> close, DESTROY it, and loop to re-create-with-defaults. On a clean read, close and use the record.

OPEN (open-or-heal): resolve the path, open. On FileNotFound -> create the file, fill the record with DEFAULTS, write it, re-open. On VolumeNotFound -> prompt insert-disk; retry on insert, fall through to defaults-in-memory-only on cancel. On any other error -> use defaults in memory (degraded but never fatal).

WRITE: open; write the whole record. On FileNotFound -> create then recurse. On VolumeNotFound -> insert-disk retry. On any other write error -> a single user alert ('changes could not be saved') and continue (the settings are lost but the app survives -- the 12-Jul-88 generalization from 'disk locked only' to 'any error alerts').

DEFAULTS: a deterministic default record built AFTER the inventory exists (e.g. the first enumerated driver becomes the default selection); a fixed default user/name/zone.

PATH RESOLUTION: prefer a NETWORK path (if booted over a file-sharing FST, ask the FST for the user's folder and append the fixed suffix, but only if that folder exists); else fall back to a fixed LOCAL path. The resolution is recomputed each open so a user who logs in/out gets the right file.

## DATA MODEL
- the record: a flat fixed-size struct (here: two printer-name variants + port + user + net + zone names + an AppleTalk-on flag), bracketed by Start/End labels so sizeof = End-Start drives both the read length and the validity check.
- param blocks for open/read/write/create/destroy/get-eof, sharing one ref-num field written by open.
- the resolved pathname buffer (pstring); the network suffix constant; the local path constant.

## INVARIANTS
- SIZE IS THE VERSION CHECK: validity = (logical EOF == sizeof(record)); a size mismatch means a different format and triggers destroy+recreate (the 26-Jul-88 fix). No version byte -- the fixed size IS the schema fingerprint.
- SELF-HEALING IS A LOOP, NOT A BRANCH: missing/stale -> create-defaults -> re-open -> re-read; the read path tail-loops to itself so one code path handles fresh, stale, and corrupt.
- NEVER FATAL: every failure mode degrades to in-memory defaults or a single alert; losing the file never crashes the caller.
- PATH RECOMPUTED PER OPEN: local-vs-network is decided each time (boot-FST probe + user-folder existence), not cached, so login state changes are honored.
- WRITE IS WHOLE-RECORD: the file is rewritten in full on any change (no partial/field writes), so the on-disk image always matches sizeof and the size-check stays valid.

## EVIDENCE
ReadSetupFile (printmgr.asm) reads then Get_EOF-compares to EndSetupFileInfo-SetupFileInfo and on mismatch CloseSetup/_DESTROY/bra CreateNewSetup. OpenSetup handles FileNotFound->_Create+DefaultSetup+WriteSetupFile and VolumeNotFound->InsertDisk. WriteSetupFile handles FileNotFound->_Create+recurse, VolumeNotFound->InsertDisk, else DoAlert(message 1). BuildSetupPath calls BuildNetSetupPath (GetBootFileSystem==$000D AppleShare -> _FSTSpecific get-user-path -> GetFileInfo exists? -> append ':Setup:Printer.Setup') else the local '*:System:Drivers:Printer.Setup'. The dated fixes (26-Jul-88 size, 12-Jul-88 any-error-alert, 5/7-Mar-91 network path) are the source-grounded invariants.

## PROVENANCE
GS/OS 6.0.1 Print Manager v3.2 printmgr.asm (ReadSetupFile/WriteSetupFile/OpenSetup/BuildSetupPath) - Harry Yee (the self-heal + insert-disk 1988), Suki Lee, Dave Lyons (the AppleShare network path 1991); (c) Apple 1986-1993. occ. 1. Behavior understanding; no Apple code copied.
