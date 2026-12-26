# prim.io.afp_folder_privilege_model — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.io.afp_folder_privilege_model`
**TAGS:** `{level: manager, form: spec-only}`  **DOMAIN:** `io/`

> MODE-S owned-redrawn distillation (GS/OS 6.0.1 A.U.G Control Panel). No Apple code copied.
> ROLE: Model and persist the DEFAULT ACCESS PRIVILEGES assigned to NEW FOLDERS created on an AppleShare file server -- the AFP default-folder-privileges contract (the control-panel-facing policy, sibling to the FST-internal per-file convert_access).

## ALGORITHM
THE AFP DEFAULT-PRIVILEGE CONTRACT, end-to-end: (1) MODEL -- an AccessRec is four bytes {reserved, world, group, owner}; each user-class byte carries three meaningful access bits: seeFolders($01), seeFiles($02), makeChanges($04). A user-class with bit set has that right for newly created folders. (2) NAMED PRESETS -- masterValues[] encodes the four canonical AFP sharing modes as a 32-bit image of the {reserved,world,group,owner} bytes: Private ($07000000 = owner all, nobody else), Public ($07070700 = everyone all), Drop Folder ($07040400 = owner all, group+world makeChanges-only so they can drop but not see), Bulletin Board ($07030300 = owner all, group+world see-only). A fifth state, Custom ($00000000 sentinel at index 0), means 'matches no preset'. (3) FST CALLS -- the AppleShare FST is told the policy via FSTSpecific(appleShareFSID, commandNum): getUserPath($08), getDefPrivileges($0e), setDefPrivileges($0f). The supplied pCount is CONTENT-DEPENDENT: 3 when using server defaults (flags only), 4 when access rights are set without an owner name, 5 when an owner name is also supplied -- so the FST reads exactly the fields that are meaningful. (4) SERVER-VS-USER DEFAULTS -- a flag word selects policy: setAccessRights($01) off => let the SERVER decide (push nothing, dim the UI); on => push these user-specified bits. setOwnerName($02) + an empty owner-name string means 'Owner is <Any User>'. setGroupName($04) is reserved-paired. (5) BOOT REPLAY -- at the CDEV's Boot message (QuickDraw not up; only MiscTool+ResourceMgr) the persisted file is read and, if AppleShare is present, REPLAYED into the live FST as a setDefPrivileges call so the user's defaults take effect at startup; if the AppleShare FST is absent (FSTSpecific returns invalidFSTID) the host is told to draw an X through the boot icon. THE CONTRACT is the triple {the AccessRec bit model, the four named presets + Custom, the getDef/setDef FSTSpecific commands with content-dependent pCount}.

## DATA MODEL
AccessRec = byte[4] {reserved, world, group, owner}; per byte: bit0 seeFolders, bit1 seeFiles, bit2 makeChanges. privParms = {pCount, fileSysID(=appleShareFSID), commandNum, flags(word; high word 'unused'), AccessRec access, ownerName(union ResultBuf255* out / GSString255* in), groupName(union)}. flags bits: setAccessRights $01, setOwnerName $02, setGroupName $04. masterValues[5] = {0, $07000000, $07070700, $07040400, $07030300} compared as (*(long*)&access)&$ffffff00 (the reserved low byte masked off). FSTSpecific commands {getUserPath 8, getDefPrivileges $0e, setDefPrivileges $0f}. The owner/group names are GS/OS class-1 strings (ResultBuf255 on the get path, GSString255* on the set path) via the union -- in/out aliasing of one field.

## INVARIANTS
- PRESET IMAGE IS BYTE-EXACT: the four masterValues are the bit-faithful AFP sharing modes; matching uses (*(long*)&access)&$ffffff00 so only world/group/owner participate and the reserved byte is ignored. Changing any preset constant changes which mode the server applies. [channel: record-layout (the masterValues constants) + output (matched preset)]
- CONTENT-DEPENDENT pCount: 3 (server defaults) / 4 (access rights, no owner) / 5 (access rights + owner name) -- the FST must read exactly the supplied fields; a wrong pCount mis-reads owner/group strings. [channel: record-layout (pCount-by-flags)]
- SERVER-DEFAULTS = DELEGATE: setAccessRights off pushes NO bits (pCount 3) so the server's own policy stands; the CDEV must not silently overwrite it. [channel: side-effect (no bits pushed)]
- GRACEFUL FST-ABSENCE: if the AppleShare FST is not loaded (invalidFSTID) the CDEV draws the icon X at boot / vetoes its own visibility at MachineCDEV / still saves to its data file at Close (so the setting survives until AppleShare returns), but never errors the boot. [channel: errcode-value (invalidFSTID) + output (icon X / visibility)]
- BOOT REPLAY IS QUICKDRAW-FREE: the boot-time read+setDefPrivileges runs with only MiscTool+ResourceMgr up -- no QD/Window/Control calls on that path. [channel: side-effect (no QD toolcall at boot)]
- OWNER='<Any User>' SEMANTICS: setOwnerName set with a zero-length owner name string is the distinguished 'any user is owner' state, surfaced as a checked box. [channel: output (control value) + record-layout (ownerName length 0)]

## IMPROVEMENT
none

## EVIDENCE
FolderPriv.c: privParms struct + AccessRec; masterValues[] {0,$07000000,$07070700,$07040400,$07030300}; #defines getUserPath/getDefPrivileges/setDefPrivileges/setAccessRights/setOwnerName/setGroupName; BootCDEV reads the file then `privParms.commandNum = setDefPrivileges; FSTSpecific(&privParms); if(_toolErr) *(int*)data1 = 1` (icon X); the dynamic `privParms.pCount = !(privParms.flags & setAccessRights) ? 3 : (privParms.flags & setOwnerName ? 5 : 4)` recurs in Boot/Init/Close; MachineCDEV `FSTSpecific(getDefPrivileges); fstActive = _toolErr==0; if(!fstActive){InitCursor(); AlertWindow(...,noFSTtext)}`; HitCDEV masterPopup arm sets access.{world,group,owner} per item then `flags |= setAccessRights`. FolderPriv.r rMenuItem masterItem1..5 = Custom/Private/Public/Drop Folder/Bulletin Board; rAlertString(noFSTtext) 'AppleShare is currently not active'.

## PROVENANCE
Greg Branche (GAB, 01/21/91), styled after the cciigs CDEV examples; CDev.h C interface based on D. Lovato's Pascal interface. occ. 1.
