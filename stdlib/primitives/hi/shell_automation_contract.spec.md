# prim.hi.shell_automation_contract - CANONICAL SPEC (HI-leg, the scriptable desktop-shell IPC surface)

TAGS: {level: manager, form: spec-only}  DOMAIN: hi/
OWNED - NO APPLE CODE COPIED. Contract + behavior re-stated in our own words.

## ROLE
Expose a RUNNING desktop shell to external controllers (apps, NDAs, finder-extensions, scripts) through one well-known request entry point, so the desktop can be queried and driven programmatically - the automation/IPC surface that makes the shell scriptable.

## ALGORITHM (the contract)
One dispatch entry (TellFinder) receives a {requestCode, dataIn, dataOut} message and dispatches:
  RANGE SPLIT:
    - GLOBAL range ($0001-7FFF): system->shell NOTIFICATIONS that any cooperating component may also honor (e.g. systemSaysNewDeskMessage = the desktop pattern changed; srqQuit = please quit). Handled inline, result = handled-flag.
    - SHELL-SPECIFIC range ($8000+): the shell's own VERBS, dispatched through a {handler}* table indexed by (code & $7FFF).
  CALLING CONVENTION:
    - a high BIT-31 flag in a data field is extracted up front (a per-verb modifier, e.g. SetSelectedIcons replace-vs-add); the field is then masked clean before the handler sees it.
    - the handler returns SEC=not-handled / CLC=handled with A=errcode; the dispatcher writes the errcode into dataOut.finderError and sets a handled Result.
  RE-ENTRANCY BUSY-GATE:
    - a 1-bit window (allowTellFinderCalls) is OPEN only when the shell is at a safe point (idle, about to pump); a verb arriving while CLOSED returns fErrBusy - EXCEPT the always-safe introspection verbs (AreYouThere, IdleHowLong) which bypass the gate.
  CONTEXT BRACKET:
    - before/after each verb, the dispatcher SAVES+SWITCHES+RESTORES the ambient toolbox context (current Resource App + Menu Bar) so a re-entrant verb can't corrupt the shell's tool state (-> prim.system.tool_context_bracket).

## THE VERB SET (the frozen contract, $8000+)
  introspection: AreYouThere, IdleHowLong, GetDebugInfo, GetWindowIcons, GetWindowInfo, GetSelectedIcons.
  mutation: OpenWindow, CloseWindow, SetSelectedIcons (replace/add via bit31), LaunchThis, ShutDown, SelectMenuItem, ColorSelection, CleanUp, PutInTrash, PutOnDesktop, EmptyTrash, AddDesktopIcon, InformOfChange.
  database: MatchFileToIcon, AddBundle, CheckDatabase.
  extension-menu: AddToExtras (w/ first-item divider flag), RemoveFromExtras, AdjustHelpTopics.
  (additive-only: $8010 AddDesktopIcon, $8011 IdleHowLong etc. were added after 6.0 - the table only GROWS, old codes never repurposed.)

## INVARIANTS
1. The verb table is ADDITIVE-ONLY: a code, once assigned, is frozen; new verbs append (external scripts depend on codes). [channel: errcode-value + the freeze hash]
2. Introspection verbs (AreYouThere/IdleHowLong) MUST bypass the busy-gate (a controller must always be able to ask 'are you there / are you busy'). [channel: errcode (NOT fErrBusy for these)]
3. The busy-gate prevents re-entrant mutation, not introspection - a mutate verb mid-operation returns fErrBusy cleanly, never corruption. [channel: errcode-value]
4. The context bracket is symmetric (save==restore) - the shell's CurResourceApp + MenuBar are identical before and after any verb. [channel: side-effect (revert-residue == 0)]
5. bit31 extraction happens ONCE up front; the handler sees the masked field - a verb can't double-interpret the flag. [channel: output]
6. handled/not-handled (CLC/SEC) is the sole success channel; A is the errcode only when handled. [channel: errcode-value]

## EVIDENCE
request.aii: the dataIn+2 bit31 extract -> bit31 / mask; Request bpl @notFinderSpecific; the AreYouThere/IdleHowLong @noTest bypass; ldx allowTellFinderCalls / bne @noTest / lda #fErrBusy on closed; reqHandlers table $8000..$8014 (tFinderDebug/AreYouThere/Open/CloseWindow/Get+SetSelectedIcons/LaunchThis/ShutDown/SelectMItem/MatchFileToIcon/AddBundle/InformOfChange/CheckDatabase/ColorSelection/Add+RemoveFromExtras/AddDesktopIcon/IdleHowLong/GetWindow{Icons,Info}); the @notFinderSpecific global handlers (systemSaysNewDeskMsg=$8, srqQuit=$0011); PreserveImportantStuff/RestoreImportantStuff (GetCurResourceApp+GetMenuBar save, SetCurResourceApp+empty SetMenuBar, restore); the CLC/SEC + finderError dataOut protocol.

## PROVENANCE
GS Finder (C) Apple 1988-93: Don J. Brady & Dan Oliver (orig), David A. Lyons (TellFinder/EasyMount/KeyboardNav), Andy Nicholas (match engine), John C. Murphy, J.A. Mensch, Tim Harrington. MODE-S owned-redrawn. occ. 1.
