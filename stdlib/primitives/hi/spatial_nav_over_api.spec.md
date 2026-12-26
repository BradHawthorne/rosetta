# prim.hi.spatial_nav_over_api - CANONICAL SPEC (HI-leg, geometric keyboard navigation via the automation API)

TAGS: {level: hi-behavior, form: spec-only}  DOMAIN: hi/
OWNED - NO APPLE CODE COPIED. Behavior re-stated in our own words.

## ROLE
Navigate a 2-D field of free-positioned objects by keyboard (arrow keys move selection to the geometrically-nearest object in that direction; Tab cycles; a letter jumps to the next object whose name starts with it) - and do it ENTIRELY through a desktop shell's public automation contract, so the navigator is an external component requiring no shell internals (the accessibility/keyboard-control model + the proof the automation API is complete).

## ALGORITHM (language-neutral)
  On a navigation key (arrow/Tab/letter), in the active window or desktop:
    1. READ GEOMETRY via the API: get the window's icons + their rects (GetWindowIcons) and the current selection (GetSelectedIcons).
    2. ARROW: among icons in the pressed direction from the current selection, pick the nearest by a directional distance metric (primary axis = direction, secondary = perpendicular offset); wrap/clamp at edges per policy.
    3. TAB: cycle to the next icon in a stable order (e.g. reading order).
    4. LETTER: pick the next icon (cyclically from the current) whose name begins with the typed letter (type-select).
    5. APPLY via the API: SetSelectedIcons to the chosen icon (replace, unless a modifier extends); the shell redraws.
  It must coexist with the shell's own input: it intercepts only navigation keys at idle/safe points and defers to the shell otherwise; it works in ALL views (icon/small-icon/list).

## INVARIANTS
1. NO shell internals: every read/write goes through the automation contract - the navigator has zero shell symbols (this is what makes it a clean external extension AND proves the API complete). [channel: unchecked - architectural]
2. The directional metric is deterministic + total (every key from any selection picks exactly one target or a defined no-op at the edge). [channel: output]
3. It must not fight a rename field or a modal state (defer when the shell is editing). [channel: side-effect (defer condition)]
4. SetSelectedIcons must not flicker when re-selecting the current icon (the 5-Mar-93 fix: don't deselect-then-reselect a single unchanged target). [channel: side-effect (harvested invariant)]
5. Works across views because it reasons over RECTS from the API, not view-specific internals. [channel: output]

## EVIDENCE
KeyboardNav.aii header: 'implements Keyboard Navigation for Finder 6.0 (similar to Macintosh Finder 7.0)'; 'Arrow keys work in all views, in windows and on desktop'; drives via tellFinderGetWindowIcons + Get/SetSelectedIcons; 'discovered and hacked around two bugs: SetSelectedIcons bit31 broken, icon height/width fields broken -> patch 6.0 to avoid crashing'; finderSaysHello flags (disable init), finderSaysGoodbye. request.aii 5-Mar-93 JCM: 'Made tellFinderSetSelectedIcons not deselect the current icon if there is only one and we're reselecting it - stops KeyboardNav flickering'; 22-Mar-93 'GetSelectedIcons extended properly returns icon height/widths'.

## PROVENANCE
GS Finder (C) Apple 1988-93: Don J. Brady & Dan Oliver (orig), David A. Lyons (TellFinder/EasyMount/KeyboardNav), Andy Nicholas (match engine), John C. Murphy, J.A. Mensch, Tim Harrington. MODE-S owned-redrawn. occ. 1.
