# prim.io.text_screen_list_ui — CANONICAL SPEC (the direct-screen-RAM scrolling text list selector)

**CANONICAL PRIMITIVE:** `prim.io.text_screen_list_ui`
**TAGS:** `{level: structural, form: spec-only}`  **DOMAIN:** `io/`

> Owned-redrawn study of the GS/OS 6.0.1 Desk Manager CDA menu.
> A modal, keyboard-driven, SCROLLING text-mode list selector that draws straight to 40/80-column text
> screen RAM (no QuickDraw) — the pre-toolbox HI fallback. The text-mode role-equivalent of
> modal_event_pump + list_member_draw. No byte-copy.

## ALGORITHM (language-neutral, owned-redrawn)

A self-contained selector that takes over the text screen, presents a windowed (scrolling) list of items, and runs a modal key loop to a selection:

- **the screen-RAM compositor:** characters go straight to text page 1 via MyCout, which computes the byte address from {Hpos, Vpos} using a 24-entry row-base LUT (ScreenTab[vpos*2]) and, in 80-column mode, splits even/odd columns across main ($400) and aux ($010400) memory (the interleaved-bank pixel-for-text addressing). An inverse-video flag byte ($32) toggles bit 7 / case-fold for hilite. MyWriteCString/Line draw a (C or P) string with optional inverse + a Ctrl-N normal-video escape; box-drawing uses MouseText glyph constants (the border/bar strings).

- **the windowed list model:** firstMenuItem = the index of the first visible row; curCDA = the selected index; NumLines = the viewport height. Items beyond the registry (Control Panel at index 0, Quit at index $FF) are SYNTHESIZED endpoints. UpdateCDAMenu redraws the whole viewport: blank or '*** more ***' up/down-arrow rows when the window is scrolled, the visible item names (PrintDAList), and the synthesized Control-Panel/Quit rows when their indices are in view.

- **the navigation state machine:** a key loop (via the indirected keyinput vector — MonKeyIn polled or EvntKeyIn through GetNextEvent) dispatches: Return=open curCDA; up/down arrow = move selection, SCROLLING the window (dec/inc firstMenuItem + UpdateCDAMenu) when the selection would leave the viewport; Apple+arrow = page up/down (firstMenuItem += NumLines, clamped); a printable char = type-select to the next item whose first letter matches (SearchCDALetter, wrapping, beeping on none, scrolling to reveal). Selection move = un-hilite the old row (writedaname normal) + hilite the new (writedaname inverse). Escape = jump to Quit.

- **the modal envelope:** entered by saving the entire machine state (see the save/restore primitive), forcing a known text/video config, drawing the frame, running the loop, opening the chosen item (a tail call into its open vector), then restoring state — re-enterable for the next selection (ChooseCDAWarm).

## DATA MODEL

- viewport state: firstMenuItem:W (top visible index), curCDA:W (selection; 0=ctrl-panel, $FF=quit), bottomline:W (last drawable row), leftborder/Hpos/Vpos (cursor).
- ScreenTab: 24 row-base addresses (the non-linear text-screen row interleave).
- the inverse/normal flag byte ($32); the MouseText box-drawing glyph strings (top/bottom/select bars, up/down arrows).
- the item source: the CDA handle table (DerefCDAy index->name) + the two synthesized endpoints.

## INVARIANTS

- the selection is ALWAYS visible: any move that would leave [firstMenuItem, firstMenuItem+NumLines) scrolls the window to keep curCDA on screen (the scroll-on-edge invariant).
- the two endpoints (Control Panel=0, Quit=$FF) are SYNTHESIZED, drawn from string constants not the registry, and are special-cased in every nav branch (wrap stops at them; page clamps to them).
- 80-column text is interleaved main/aux by column parity — an even column writes $400+x/2, an odd writes $010400+x/2 (the addressing the compositor must honor or text garbles).
- inverse hilite is a single state byte toggled around the selected row's redraw (no separate hilite buffer) — the cheapest possible selection feedback.
- type-select wraps and is silent-on-miss-beep (the SysBeep2 on no-match) — never moves to a non-existent item.
- the whole selector is MODAL + state-bracketed: it owns the screen+keyboard from entry to selection and restores the caller's environment exactly on exit.

## EVIDENCE

CDAMenu.asm: MyCout/SetScreenLoc/ScreenTab (the row-base LUT + even/odd 80-col bank split); MyWriteCString/Line (inverse flag $32, Ctrl-N escape); the displaydata box-drawing MouseText strings; ChooseCDA draws the frame + runs the `per ret-1 / lda keyinput / dec a / pha / rts` indirected key loop; downaline/upaline/DoPageDown/DoPageUp/scrollit the scroll-on-edge nav; SearchCDALetter the type-select; writedaname the inverse-hilite redraw; GotReturn/openda the selection open; the firstMenuItem/curCDA/NumLines viewport equates.

## PROVENANCE

GS/OS 6.0.1 Desk Manager CDAMenu.asm — John Worthington (original CDA menu), Konstantin Othmer (the scrolling viewport, Sept 88), Dave Lyons (type-select, the event-mask GetNextEvent, ROM-3 panel jumper). (C) Apple 1985-1991. Owned-redrawn; no Apple code copied.

## IMPL (LAYER 2) — ON DEMAND

spec-only: the {screen-RAM compositor with the row-interleave LUT, the scrolling windowed-list model, the scroll-on-edge nav state machine, the synthesized endpoints, the inverse-flag hilite} selector. A modern text/console-mode list UI is a natural instance — the windowed-list + scroll-on-edge + type-select logic is portable above any character compositor; functional-own.
