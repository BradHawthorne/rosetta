# prim.system.sysprefs_suppress_bracket — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.system.sysprefs_suppress_bracket`
**TAGS:** `{level: kernel, form: spec-only}`  **DOMAIN:** `system/`

> MODE-S owned-redrawn distillation (GS/OS 6.0.1 A.U.G Control Panel). No Apple code copied.
> ROLE: Temporarily change the GS/OS System Preferences word to SUPPRESS interactive error/insert-volume dialogs around a probe call, then restore the prior preferences exactly -- so a routine open that may legitimately fail (missing data file / offline volume) returns an error code silently instead of popping system UI.

## ALGORITHM
SAVE: GetSysPrefsGS into a saved SysPrefRec (the current preferences word). SCOPE: SetSysPrefsGS with the suppression bits ($C000 = the dialog-suppression bits, which inhibit GS/OS's own 'please insert volume' / block-device error prompts). DO the fragile call (here OpenGS of the FolderPriv.data file, which may not exist) and capture its _toolErr immediately. RESTORE: SetSysPrefsGS back to the saved word. The bracket is symmetric and tight: the suppression is in effect ONLY across the one call, so the CDEV never inherits or leaks a changed system-preferences state, and the rest of the system keeps its normal interactive behavior.

## DATA MODEL
SysPrefRecGS {pCount=1, preferences:word}; saved = the prior preferences; scoped = $C000 (bits 15+14, the GS/OS dialog-suppression bits). GetSysPrefsGS $200F / SetSysPrefsGS $200C. The error is read from _toolErr between the OpenGS and the restore.

## INVARIANTS
- SYMMETRY: the system-preferences word after the bracket == before; suppression is scoped to exactly the bracketed call. [channel: side-effect (prefs revert==0)]
- CAPTURE-ERROR-INSIDE: the call's _toolErr is saved BEFORE the restore so the restore's own success does not clobber the meaningful error. [channel: ordering]
- SUPPRESS, DON'T SWALLOW: the dialog is suppressed but the error is still returned to the caller (a missing file => an error code, not a popup and not silent success). [channel: errcode-value (preserved)]

## IMPROVEMENT
none

## EVIDENCE
FolderPriv.c OpenFile(): `static SysPrefsRecGS oldPrefs={1,0}, myPrefs={1,0xc000}; ... GetSysPrefsGS(&oldPrefs); SetSysPrefsGS(&myPrefs); OpenGS(&openParms); saveErr=_toolErr; SetSysPrefsGS(&oldPrefs); ... return saveErr ? -saveErr : openParms.refNum`. GSOS.h: GetSysPrefsGS=$200F, SysPrefRecGS={pCount,preferences}.

## PROVENANCE
Greg Branche (GAB). occ. 1. MERGE-candidate with prim.system.prefix_save_restore + db_save_restore_bracket + the SysPrefs scoping noted in desktop_app_shell -> the gsos_global_scope_bracket family.
