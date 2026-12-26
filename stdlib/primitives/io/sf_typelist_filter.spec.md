# prim.io.sf_typelist_filter — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.io.sf_typelist_filter`
**TAGS:** `{level: structural, form: spec-only}`  **DOMAIN:** `io/`

> MODE-S owned-redrawn distillation (GS/OS 6.0.1). No Apple code copied.

## ALGORITHM
Two-layer filter for SFGetFile2: (1) a TYPELIST data structure restricting visible files to filetypes SYS ($FF) and S16 ($B3), each with the 'any auxtype' display flag. (2) a custom sfFilterProc (pascal callee-pops, returns a per-entry result word: 2=selectable, 0=don't even display) that compares each candidate's name against a NUL-terminated wstr blacklist {PRODOS, START, FINDER} case-insensitively (AND #%11011111 upcase) -- those launch-unsafe system files are hidden so the user cannot pick them as a startup app. Resolution (320 vs 640) is read from GetMasterSCB to position the dialog. The composition (typelist + name-filter + resolution-aware placement) = 'pick only a valid startup application'.

## DATA MODEL
typelist{count=2, {anyAux flag, $FF}, {anyAux flag, $B3}}; sfFilterProc result word (2/0); nameTable wstr {PRODOS,START,FINDER,0}; GetMasterSCB $1704 bit7 = 640-mode; SFGetFile2 $0E17.

## INVARIANTS
- ONLY LAUNCHABLE TYPES VISIBLE: typelist limits to SYS+S16 (the GS/OS executable filetypes). [channel: output (visible set)]
- BLACKLIST HIDES (RESULT 0), NOT JUST DIMS: matched system names are not displayed at all so they can't be chosen. [channel: output (filter result)]
- CASE-INSENSITIVE NAME MATCH: the blacklist compare upcases via AND #%11011111 (-> compare_table_matcher). [channel: output]
- RESOLUTION-AWARE PLACEMENT: the dialog X coordinate is chosen from GetMasterSCB (640 vs 320). [channel: output (position)]

## EVIDENCE
selectItem.aii: typelist dc.w 2, {anyAux,$ff(SYS)},{anyAux,$b3(S16)}; SFGetFile2 with sfFilterProc + typelist + replylist; GetMasterSCB and #$80 -> ldx 120/30. sfFilterProc: nameTable ProDOSName/StartName/FinderName wstr; AND #%11011111 upcase compare; stz result (hide) on match; default result=2.

## PROVENANCE
Greg Branche / Darryl Lovato. occ. 1 (NEW; the launch-app SF chooser contract; the name-table is a compare_table_matcher re-exhibit, occ-bumped).
