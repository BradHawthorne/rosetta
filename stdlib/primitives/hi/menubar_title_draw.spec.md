# prim.hi.menubar_title_draw - CANONICAL SPEC (Mac-leg HI behavior)

TAGS: {level: hi-behavior, form: spec-only}  DOMAIN: hi/
OWNED - NO APPLE CODE COPIED.

## ALGORITHM
To overlay a string (an app/owner name) centered in the menu bar (the Finder's 'current app name on the right/center of the menu bar' idiom):
  1. save the current port; GetMenuMgrPort + SetPort so drawing goes to the menu-bar port.
  2. GetMenuBar -> deref the menu-bar handle/record to read its enclosing rect (offsets 8..14 = the bar rect).
  3. InsetRect the bar rect by (2,1) and EraseRect it to clear any prior name.
  4. StringWidth(name); center horizontally = barLeft + (barWidth - strWidth)/2; MoveTo(centerX, baselineY); DrawString(name).
  5. SetPort back; RefreshDesktop (only if the desktop persists) so the menu bar composites correctly.
Names arriving as GS/OS handle-to-{lengthWord,chars} are converted in place to a pascal string by byte-swapping the length word and pointing past it (a transient mutation undone after the draw).

## DATA MODEL
- the menu-bar record: a control-record-prefixed structure whose rect is at offsets 8..14.
- the name: either a pstring pointer or (here) a GS/OS string handle temporarily massaged to a pstring.

## INVARIANTS
1. Draw to the MENU-BAR PORT, not the current port - GetMenuMgrPort/SetPort is mandatory; the caller's port is saved+restored around the whole op (state-inert to the caller).
2. EraseRect the (inset) bar rect BEFORE drawing - the name is replaced, not overdrawn (no ghosting of a previous longer name).
3. The inset (2,1) keeps the erase/redraw inside the bar frame.
4. Center using the bar's OWN left+right (not screen width) - the menu bar may not span the screen.
5. The GS/OS->pstring length massage is TRANSIENT: undo it (swap the length word back) after drawing so the caller's handle is unmodified.
6. RefreshDesktop only when the desktop is up (a guarded call).

## EVIDENCE
- Launcher.aii DisplayName: `_GetMenuMgrPort; _SetPort; _GetMenuBar; deref; ldy #8 rLoop (copy rect); InsetRect 2,1; EraseRect; _StringWidth; lsr (center); MoveTo; _DrawString; _SetPort; _RefreshDesktop` with the explicit '// borrowed from the Finder' comment; the length-word `xba` massage + undo.

## PROVENANCE
- Source: GS/OS 6.0.1 - `GSToolbox/Sys.Resources/Launcher.aii` (DisplayName).
- Authors: Steven Glass, Greg Branche (and 'borrowed from the Finder' per source).
- Leg / piece: GS/OS leg . tb.sysresources . occ.1
- Owned-redrawn: re-authored; no Apple code copied.
