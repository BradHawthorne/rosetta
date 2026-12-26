# prim.hi.current_app_identify — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.hi.current_app_identify`
**TAGS:** `{level: structural, form: spec-only}`  **DOMAIN:** `hi/`

> MODE-S owned-redrawn distillation (GS/OS 6.0.1). No Apple code copied.

## ALGORITHM
GetName (GetNameGS $2027) -> the app's userID + name. Then LGetPathname2 (the System Loader call $2211, with appID + file #1) -> a pointer to the app's directory pathname. The full path = (loader dir path) + (the app name). Validate with GetFileInfoGS that the resulting pathname exists; if it fails, alert ('can't find the current application') and leave the setting unchanged; if it succeeds, treat it exactly as if the user had picked that file (merge into the select-app path). The loader is the authority on where the running program lives.

## DATA MODEL
GetNameGS{->nameBuf(app name), appID}; LGetPathname2 = raw $E10000 X=$2211 (appID, file#1) -> dir-path ptr; GetFileInfoGS{->name}. The two strings are concatenated into a handle.

## INVARIANTS
- THE LOADER IS THE PATH AUTHORITY: the running app's directory comes from LGetPathname2(file 1), not from a guessed prefix. [channel: output (path)]
- VALIDATE-BEFORE-COMMIT: GetFileInfo must succeed before the identity is adopted; a failure leaves the prior setting intact (no partial write). [channel: errcode-value]
- IDENTITY MERGES INTO SELECTION: a successfully identified current-app is handled by the SAME code path as a user file-pick (one commit path). [channel: side-effect]

## EVIDENCE
current_app.aii: _GetNameGS nameParms; ldx #$2211 (LGetPathname2) jsl $E10000 (appID, file 1) -> tmpPtr/infoName; _GetFileInfoGS infoParms; bcc found_app (PtrToHand the path, merge to _common_); no_can_do AlertWindow 2.

## PROVENANCE
Greg Branche / Darryl Lovato. occ. 1 (NEW; the loader-backed running-app identity probe).
