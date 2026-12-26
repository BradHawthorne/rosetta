# prim.io.afp_settings_file_lifecycle — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.io.afp_settings_file_lifecycle`
**TAGS:** `{level: structural, form: spec-only}`  **DOMAIN:** `io/`

> MODE-S owned-redrawn distillation (GS/OS 6.0.1 A.U.G Control Panel). No Apple code copied.
> ROLE: Persist a CDEV's setting as a fixed-size record file whose mere existence-and-content IS the setting: created fresh on each save, destroyed to revert to defaults, and whose record is a verbatim serialized tool-call parameter block.

## ALGORITHM
READ (Boot/Init): OpenFile (locate via getPath + the SysPrefs-suppress bracket), then ReadGS with the parameter block pointing dataBuffer at the in-memory privParms struct and transferCount = sizeof(privParms); Close. If the read errors, fall through to in-memory defaults (a missing file is the 'use defaults' state, not an error). WRITE (Close): decide by the flags whether anything needs saving -- if (flags & (setAccessRights|setOwnerName)) there IS a non-default setting, so CreateGS a FRESH file (filetype $5A invisible, access $E7) at the resolved path, OpenFile it, WriteGS the privParms image, Close; ELSE there is nothing to persist, so DestroyGS (delete) the file entirely so the next boot reads 'no file' => server defaults. The record written/read is the LIVE FSTSpecific parameter block (from fileSysID/commandNum/flags/access onward), so the on-disk format == the in-memory tool-call block and a read-back record is directly replayable into the FST.

## DATA MODEL
the data file: filetype $5A (invisible), access $E7, at <resolved-prefix>:FolderPriv.data; record = the privParms struct image (transferCount = sizeof(privParms)) via IORecGS {pCount, refNum, dataBuffer=&privParms, requestCount/transferCount}; createParms {pCount 3, pathname, access $E7, fileType $5A}; destroyParms = NameRecGS {pCount 1, pathname}. CreateGS $2001 / OpenGS $2010 / ReadGS $2012 / WriteGS $2013 / CloseGS $2014 / DestroyGS $2002.

## INVARIANTS
- EXISTENCE == SETTING: a present file means 'use these saved defaults'; an absent file means 'use server/program defaults'. Reverting = DestroyGS the file, not writing a sentinel. [channel: side-effect (file present/absent) + output (defaults path)]
- CREATE-FRESH EACH SAVE: every save CreateGS's a new file then writes; there is no in-place update path, so a stale longer record never lingers. [channel: side-effect (fresh create)]
- RECORD == SERIALIZED PARM BLOCK: the file holds the privParms tool-call image, so a read-back is directly usable as a setDefPrivileges FSTSpecific call (the Boot replay relies on this). [channel: record-layout (file image == parm block)]
- MISSING/UNREADABLE FILE IS NOT AN ERROR: a failed read falls through to in-memory defaults; the CDEV never blocks on the file's absence. [channel: errcode-value (tolerated)]
- INVISIBLE PRIVATE TYPE: the file is filetype $5A invisible (same invisible-config convention as the SetStart.data sibling) so it does not clutter the user's view. [channel: record-layout (filetype/access)]

## IMPROVEMENT
none

## EVIDENCE
FolderPriv.c: createParms {3, NULL, 0xE7, 0x5A}; destroyParms NameRecGS {1, NULL}; ioParms IORecGS {4, 0, &privParms, sizeof(privParms)}; CloseCDEV `if(flags & (setAccessRights|setOwnerName)){ createParms.pathname=pathname; CreateGS(&createParms); if((refNum=OpenFile())>=0){ ioParms.pCount=4; WriteGS(&ioParms); ioParms.pCount=1; CloseGS(&ioParms);} } else { destroyParms.pathname=pathname; DestroyGS(&destroyParms);}`; Boot/Init `ReadGS(&ioParms)` into privParms then replay. getPath builds '<prefix>:FolderPriv.data'.

## PROVENANCE
Greg Branche (GAB). occ. 1. MERGE-candidate with config_file_rw_resize (SetStart, the EOF-resize variant) + variable_record_prefs_editor (logon) -> the cdev_settings_file family (the create-or-destroy fixed-record variant).
