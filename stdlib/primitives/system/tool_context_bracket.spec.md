# prim.system.tool_context_bracket - CANONICAL SPEC (structural, ambient-toolbox-context save/restore)

TAGS: {level: structural, form: asm}  DOMAIN: system/
OWNED - NO APPLE CODE COPIED. Idiom re-authored as a parameterized macro.

## ROLE
Run a piece of code (typically an externally-invoked or re-entrant handler) under a CONTROLLED ambient toolbox context, by saving the caller's global tool state, switching to the host's own, running the body, and restoring the caller's state exactly - so the call cannot leave the host's (or caller's) tool context corrupted.

## ALGORITHM (language-neutral)
  SAVE:    capture the ambient global tool selectors the body might change: the current Resource App (which resource file LoadResource searches) and the current Menu Bar handle.
  SWITCH:  set them to the HOST's own (the host's resource app; an empty/neutral menu bar) so the body's resource + menu calls resolve against the host, not the caller.
  RUN:     execute the body.
  RESTORE: put the saved Resource App + Menu Bar back, EXACTLY.
(The save is pushed UNDER the return address on the stack so it survives the body's own stack use - the load-bearing trick that lets this be a pair of plain subroutines wrapping any body.)

## IMPL (asm macro pair, parameterized over {selectors-to-save})
_SaveToolCtx:  ; saves CurResourceApp + MenuBar under the RTS addr
  _GetCurResourceApp -> save  ;  _GetMenuBar -> save
  _SetCurResourceApp host  ;  _SetMenuBar #empty
  rts (with saved state tucked under the return frame)
_RestoreToolCtx:  ; symmetric
  _SetMenuBar saved  ;  _SetCurResourceApp saved  ;  rts
(parameterize the selector set; preserve A/X/P across both - the source explicitly does.)

## INVARIANTS
1. SYMMETRY: the restored selectors are byte-identical to the saved ones (revert-residue == 0). [channel: revert-residue]
2. A/X/P preserved across both halves (the body's registers + flags are untouched by the bracket). [channel: side-effect]
3. The save survives the body's stack use (tucked under the return frame, or in static slots as the source does). [channel: ordering]
4. SWITCH is to a NEUTRAL host context (empty menu bar) so the body cannot accidentally act on the caller's menus. [channel: side-effect]

## EVIDENCE
request.aii PreserveImportantStuff: GetCurResourceApp+GetMenuBar pushed, MMStartUp, SetCurResourceApp + SetMenuBar #0 (empty), then re-pushes the saved RTS/P/A/X - explicit 'doesn't mess up A/X/P'. RestoreImportantStuff: SetMenuBar + SetCurResourceApp from saved, symmetric. Called around 'jsr (reqHandlers,x)' so every external verb is bracketed.

## PROVENANCE
GS Finder (C) Apple 1988-93: Don J. Brady & Dan Oliver (orig), David A. Lyons (TellFinder/EasyMount/KeyboardNav), Andy Nicholas (match engine), John C. Murphy, J.A. Mensch, Tim Harrington. MODE-S owned-redrawn. occ. 1.
