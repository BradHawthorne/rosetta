# prim.io.resfile_depth_isolate - CANONICAL SPEC (GS/OS-leg, scoped resource-search isolation)

TAGS: {level: structural, form: spec-only}  DOMAIN: io/
OWNED - NO APPLE CODE COPIED.

## ALGORITHM (language-neutral)
The Resource Manager resolves LoadResource by searching a CHAIN of open resource files to a configured DEPTH (depth N searches the top N files). To load a resource from EXACTLY ONE specific file - ignoring same-id resources in other open files - a caller brackets the load:
  ENTER(file):
    save the current resource file (GetCurResourceFile) and the current depth;
    set depth = 1 (search only the top file);
    set the current resource file = the target file (so it is the only one searched).
  <LoadResource ...>   ; resolves from `file` alone
  EXIT(savedFile, savedDepth):
    restore depth = savedDepth;
    restore current resource file = savedFile.
This guarantees the load picks the resource from the intended file even when another open file (an application, another plug-in) has a resource of the same type+id. It is a SCOPE GUARD: the search configuration is changed for the duration of one operation and exactly restored.

## DATA MODEL
- saved state = (currentResourceFile:word, currentDepth:word).
- the isolation = depth 1 + currentFile = target.

## INVARIANTS
1. EXACT RESTORE: the saved (file, depth) pair is restored on EVERY exit path - a leaked depth/file changes how every subsequent LoadResource resolves (subtle, far-reaching corruption). [DAL 15-Sep-91 'opening the main window grabs resources from the correct file, never from CDevs by accident'.]
2. DEPTH 1 = THE TOP FILE ONLY: setting depth 1 plus current-file = target makes target the sole searched file; both must be set (depth alone, or file alone, is insufficient).
3. NESTABLE: brackets may nest (a load inside a load); each saves+restores its own pair, so the innermost wins for its scope and the outer is intact after.
4. SAVE BEFORE CHANGE: capture the current file+depth BEFORE altering them (else the restore puts back the altered value).

## EVIDENCE
- CtlPanel.aii UseOnlyThisFile: `GetCurResourceFile` (save) -> `SetResourceFileDepth 1` (save old depth) -> `SetCurResourceFile target`; returns old file in A, old depth in X. RestoreOldFile: `SetResourceFileDepth oldDepth; SetCurResourceFile oldFile`. Used around LoadTheCDev, LoadTheFlags.
- the 15-Sep-91 + 1-Apr-91 ('Twilight screws up the current resource file') dated fixes -> invariant 1.

## PROVENANCE
- Source: GS/OS 6.0.1 - A.U.G/CtlPanel/CtlPanelNDA/CtlPanel.aii (UseOnlyThisFile/RestoreOldFile).
- Authors: David A. Lyons. (c) Apple 1991-1993.
- Leg / piece: GS/OS leg . aug.ctlpanel.core . occ.1 (multiple call sites)
- Owned-redrawn: re-authored; no Apple code copied.
