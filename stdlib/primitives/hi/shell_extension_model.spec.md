# prim.hi.shell_extension_model - CANONICAL SPEC (HI-leg, the desktop-shell plug-in lifecycle)

TAGS: {level: manager, form: spec-only}  DOMAIN: hi/
OWNED - NO APPLE CODE COPIED. Contract + lifecycle re-stated in our own words.

## ROLE
Let third parties extend a running desktop shell with self-contained, discovered plug-ins (Finder Extensions) that add menu commands and react to shell events - WITHOUT modifying the shell - by defining a discovery + registration + callback + menu-contribution + self-unload lifecycle, with the plug-in driving the shell through the public automation contract.

## ALGORITHM (the lifecycle)
  1. DISCOVER+LOAD: the shell finds extension files (a reserved filetype) in a well-known place and loads/runs each at startup.
  2. REGISTER: the extension calls AcceptRequests with a unique name string ('Apple~EasyMount~') so the shell can route requests to it, and announces itself.
  3. HANDSHAKE CALLBACKS: the shell drives the extension by sending well-known requests: finderSaysHello (w/ a flags word, e.g. 'KeyboardNav init disabled'), finderSaysIdle (w/ the current idle-tick count, so the extension can do idle work / time out), finderSaysGoodbye (teardown).
  4. MENU CONTRIBUTION: the extension adds items to the shell's EXTRAS menu (AddToExtras), each item carrying a flag bit that, for the FIRST item, draws a divider above it; items are enabled/disabled by the extension on selection-change (it learns of the change via a callback / by polling the selection through the API).
  5. DRIVE-VIA-API: the extension manipulates the desktop ENTIRELY through the automation contract (GetWindowIcons/Get+SetSelectedIcons/LaunchThis/...), never by touching shell internals - proving the API is complete (KeyboardNav implements full spatial navigation this way).
  6. SELF-UNLOAD: if a prerequisite is absent (e.g. EasyMount needs the AppleShare FST), the extension sets an 'unload me' flag on the stack so the shell discards it cleanly.

## INVARIANTS
1. An extension touches the shell ONLY through the public automation contract + the documented callbacks - never shell internals (the contract is the whole API surface). [channel: unchecked - architectural; enforced by the extension having no shell symbols]
2. The registration NAME is unique + namespaced ('Vendor~Name~') so request routing is unambiguous. [channel: output]
3. AddToExtras's first-item divider flag is positional metadata, not behavior - re-adding must not duplicate the divider. [channel: side-effect (menu structure)]
4. Self-unload on missing prerequisite is CLEAN (the shell reclaims it, no dangling menu item / request route). [channel: side-effect (revert-residue: no orphaned route/item)]
5. finderSaysIdle's idle-ticks let the extension be a good cooperative citizen (do bounded idle work, not block the shell). [channel: unchecked - cooperative]

## EVIDENCE
EasyMount.aii: AcceptRequests 'Apple~EasyMount~'; srqMountServer $8000; AddToExtras w/ the divider flag (1.0d7 'turned on flag bit so Finder knows it's our first item'); 'informs the Finder the directory changed when you create a new alias' (InformOfChange); '5-Aug-91 check for AppleShare FST presence; if it ain't there, set the unload-me flag on the stack'. KeyboardNav.aii: 'an Init or Finder Extension implementing Keyboard Navigation similar to Mac Finder 7.0'; finderSaysHello flags word (disable KeyboardNav init); drives selection via tellFinderGetWindowIcons + Get/SetSelectedIcons; finderSaysGoodbye. request.aii: tFinderAddToExtras $800F + tFinderRemoveFromExtras + AdjustHelpTopics; finderSaysIdle passes idle-ticks (revision history).

## PROVENANCE
GS Finder (C) Apple 1988-93: Don J. Brady & Dan Oliver (orig), David A. Lyons (TellFinder/EasyMount/KeyboardNav), Andy Nicholas (match engine), John C. Murphy, J.A. Mensch, Tim Harrington. MODE-S owned-redrawn. occ. 1.
