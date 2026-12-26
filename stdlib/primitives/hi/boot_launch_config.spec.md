# prim.hi.boot_launch_config — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.hi.boot_launch_config`
**TAGS:** `{level: manager, form: spec-only}`  **DOMAIN:** `hi/`

> MODE-S owned-redrawn distillation (GS/OS 6.0.1). No Apple code copied.
> HEADLINE: True

## ALGORITHM
THE STARTUP-APP CONTRACT, end-to-end across the boot/launch boundary: (1) STORE -- a private resource DATA FILE (SetStart.data, type $5A invisible) holds exactly one startup-app PATHNAME as a single variable-length record. The selector CDEV edits it (write the path, or SetEOF-to-0 to clear back to Finder). (2) BOOT-TIME EMIT -- on the host's BootCDEV message (QuickDraw NOT up, only MiscTool+ResourceMgr live), the CDEV opens the data file relative to the boot source (-> boot_device_pathname_resolve), reads the pathname (-> config_file_rw_resize), and -- UNLESS the boot-override key is held (-> boot_override_modifier_key) -- posts the pathname (prefixed with a 6-byte header) into the MessageCenter under a private messageID (-> message_center_handoff, action=put). It then nulls prefix-8 and returns. (3) LAUNCH -- a separate boot LAUNCHER program (the START file) retrieves that MessageCenter message in its own launch context, derives the path's DIRECTORY (backscan to the last separator), sets prefix-0 to it, validates the target exists (GetFileInfo), deletes the message, and GQuits to the path (-> quit_stack). If the message is absent OR the target is missing it falls back to *:System:Finder; if even Finder is missing it GQuits with a null path so the Program Launcher takes over. THE CONTRACT is the triple {SetStart.data single-pathname record, messageID $0007 header+path handoff, the prefix-0 + GQuit launch}.

## DATA MODEL
SetStart.data: resource file, filetype $5A, access invisible(%0000000011100111), aux 4; payload = ONE length-prefixed pathname (GS/OS class-1 string), grown/shrunk to exact size. MessageCenter record: 6-byte header (length/refcon area skipped by the consumer) + the class-1 pathname. private messageID = $0007 (registered, never repurposed).

## INVARIANTS
- BOOT-OVERRIDE IS HONORED: if the open-apple key is held at boot, NO startup app is launched (the user reaches the default Finder); the host is told to X-out the boot icon. [channel: side-effect (no message posted) + output (icon flag)]
- ADDITIVE/REVERSIBLE CONFIG: clearing the selection = SetEOF the data file to 0 (back to Finder); selecting = overwrite the single record. The contract is the FILE + the messageID, both frozen; no third state. [channel: record-layout (file EOF) + the messageID freeze]
- GRACEFUL FALLBACK CHAIN: configured-app -> *:System:Finder -> null-path(Program Launcher). A missing/absent config NEVER wedges boot. [channel: output (which path GQuit'd)]
- QUICKDRAW-FREE BOOT PATH: the BootCDEV stage runs with ONLY MiscTool+ResourceMgr up -- no QD/Window/Menu calls on that path (all menu work is deferred to Init/Hit). [channel: side-effect (no QD toolcall on boot)]
- PREFIX-8 IS LEFT NULL after boot emit (so a later component does not inherit the CDEV's transient prefix). [channel: side-effect]

## EVIDENCE
SetStart.aii doBoot: read $E0C025 open-apple test -> skip_it; OpenFile+loadResource; SetHandleSize +8 (2 len + 6 header); HandToPtr to move path up past the header; _MessageCenter (pea 1=put, messageID, handle); SetPrefixGS prefix-8 = nullPfx. Startup.Aii: _MessageCenter (pea 2=getMessage); skip header (+6); backscan for separator to split prefix; SetPrefixGS prefix-0; GetFileInfoGS validate; _MessageCenter (pea 3=delete); _quitGS; do_finder fallback wstr '*:System:Finder'; stz quitPath => Program Launcher. createParms filetype $5A invisible aux 4.

## PROVENANCE
Greg Branche (orig), Darryl Lovato (base). occ. 1.
