# prim.hi.edit_code_dispatch — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.hi.edit_code_dispatch`
**TAGS:** `{level: hi-behavior, form: spec-only}`  **DOMAIN:** `hi/`

> MODE-S owned-redrawn distillation (GS/OS 6.0.1). No Apple code copied.

## ALGORITHM
When a CDEV/NDA declares the wantEdit capability, the host delivers an EditCDEV (msg 12) with data1=edit-code (5..9) and data2=window-pointer whenever the user picks an Edit-menu item while the plug-in's window is frontmost. The plug-in: gets the handle to its currently-focused editable control (here GetCtlHandleFromID(window, UserLE) -> GetCtlTitle leaves the LineEdit record handle on the stack), then dispatches the (code-5) 0-based index through a 5-entry jump table {Undo,Cut,Copy,Paste,Clear}: Undo = remove the edit-record handle + no-op; Cut = LECut + LEToScrap; Copy = LECopy + LEToScrap; Paste = LEFromScrap + LEPaste; Clear = LEDelete. A fatal-error guard (wereHosed) makes the plug-in ignore edit calls when it failed to initialize. The host owns enabling/disabling the menu items; the plug-in only executes the chosen action against its focus.

## DATA MODEL
in: data1 = edit code {5=Undo,6=Cut,7=Copy,8=Paste,9=Clear}; data2 = the plug-in window pointer. The focused control = a LineEdit reached by its dialog-item ID; the edit-record handle is the LE handle. The Scrap is the shared system Scrap (LEToScrap/LEFromScrap). The code numbering 5..9 = the SystemEdit/NDA edit-action convention.

## INVARIANTS
- Edit codes are the fixed SystemEdit set 5..9 (Undo/Cut/Copy/Paste/Clear); the dispatch subtracts 5 to index a 5-entry jump table.
- The action targets the plug-in's CURRENTLY FOCUSED editable control (resolved by item-ID), never a global - the plug-in tracks its own focus.
- Cut/Copy bridge to the shared Scrap (LEToScrap) and Paste reads it (LEFromScrap) - so the plug-in participates in the system-wide cut/copy/paste contract.
- Undo is a permitted no-op (LineEdit has no undo) but MUST still balance the stack (remove the edit-record handle) - a stub that honors the ABI without implementing the behavior.
- A failed-init guard (wereHosed) makes the plug-in silently ignore edit calls rather than crash - re-entrancy/robustness like the rest of the CDEV contract.
- The host gates which edit items are live; the plug-in assumes only delivered codes.

## EVIDENCE
AppleShare.aii EditCDEV (the `editcalls` 5-entry jump table after `sbc #5`, the GetCtlHandleFromID(UserLE)/GetCtlTitle focus resolve, the LECut/LEToScrap, LECopy/LEToScrap, LEFromScrap/LEPaste, LEDelete bindings, Undo=balance-and-return, the wereHosed guard) + AppleShare.r rCDEVFlags opting into wantEdit + the message jump-table slot 12=EditCDEV with the comment 'This message passes edit codes the same as SystemEdit passes to NDAs'.

## PROVENANCE
GS/OS 6.0.1 A.U.G AppleShareCDEV AppleShare.aii (Mark Day/MSD 1991). The Apple-HI Edit-menu (SystemEdit/NDA) edit-code dispatch contract a focusable CDEV/NDA plug-in honors. occ.1. Apple-HI convention (5..9 shared Mac+IIgs); date 1991, author MSD (Apple).
