# prim.hi.selective_modified_key_claim — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.hi.selective_modified_key_claim`
**TAGS:** `{level: hi-behavior, form: spec-only}`  **DOMAIN:** `hi/`

> MODE-S owned-redrawn distillation (GS/OS 6.0.1 TextEdit control defproc). No Apple code copied.
> ROLE: A focused/target edit control's event handler that, for a keystroke carrying the Command modifier, CLAIMS only the small set of keys it can actually act on (the four arrow keys + delete) and DECLINES every other command-modified key — returning "not handled" so the un-consumed keystroke bubbles back up to the Menu Manager's command-key-equivalent resolution instead of being silently swallowed by the edit field. This is the courtesy that lets Command-Q / Command-W / Command-S keep firing menu items even while a text field owns the keyboard focus.

## ALGORITHM
`do_event` is the control defproc's `ctlHandleEvent` handler (MessageTable slot 13); the Control Manager dispatches it to route ONE event to the target control.

1. If the control is invisible (`AreWeInvisible`), decline immediately (`notHandled` → return 0).
2. Copy the parameter pointer to `TheEventPtr` and branch on `EventRecord.what`: `nullEvt` → idle (declined afterward), `keyDownEvt` / `autoKeyEvt` → `doKey`, `wInSpecial` → `doMenu` (the selected Edit-menu item from `TaskRecord.taskData` is offset by `UndoItemID` and dispatched through a **5-entry** `MenuTable` whose slot 0 = `notHandled` — the Undo item TextEdit does not implement, skipped by `doMenu`'s `sbc #UndoItemID / beq notHandled` guard — followed by Cut/Copy/Paste/Clear in slots 1–4; an item at or beyond offset 5 also declines); any other event type → `notHandled`.
3. `doKey`: read `EventRecord.message`, mask the low byte (`and #$00FF`) to get the key's ASCII code. If it is `TAB`, take the inter-field tab-switch path. Otherwise fall into the selective-claim filter `@checkCommandKey`:
   - Keep the key code in **X**, then reload the FULL `message` word and test bit `$0100` (the Command-modifier flag). If clear (a plain keystroke) → `@goAhead` — insert normally.
   - If set (command-modified), compare **X** against the whitelist, in order: `$0008` left arrow, `$0015` right arrow, `$000A` down arrow, `$000B` up arrow, then `$007F` delete. Any arrow match branches straight to `@goAhead`. The delete admit uses a fall-through: `cpx #$007F / bnel notHandled` — if X == delete the branch is NOT taken so control falls into `@goAhead`; if X is neither an arrow nor delete, the (long) branch fires to `notHandled` → return 0 (declined).
   - `@goAhead` restores the char (`txa`) and falls into `insertKey` → `DoKeystroke` → `gotTheEvent`.

Return convention (Control Manager `ctlHandleEvent`): handled = A/X `$FFFF` (`gotTheEvent`); not-handled = A/X `0` (`notHandled`). The declined path performs NO edit-record mutation — the event object is left intact for the manager to re-resolve as a menu key equivalent.

## DATA MODEL
- `EventRecord`: `.what` (event type discriminator), `.message` (32-bit; low byte `$00FF` = ASCII key code, bit `$0100` = Command-modifier flag the manager sets on command-key events before delivering them to `ctlHandleEvent`; a plain keystroke has this bit clear).
- Command-claimable key whitelist (IIgs ASCII): `$08` left, `$15` right, `$0A` down, `$0B` up, `$7F` delete — the cursor-navigation and erase keys, none of which own a menu equivalent, so the field is the only party that can act on them.
- `ctlHandleEvent` result: nonzero (`$FFFF`) = event consumed by this control; zero = not handled → propagate.
- `MenuTable`: 5 entries — slot 0 = `notHandled` (the Undo item TextEdit does not implement, skipped by `doMenu`'s `sbc #UndoItemID / beq notHandled`), then Cut/Copy/Paste/Clear in slots 1–4 — for the `wInSpecial` menu-dispatch path — the door through which the command-LETTER edit keys re-enter AFTER the Menu Manager has resolved them to Edit-menu items.

## INVARIANTS
- DECLINE-TO-PROPAGATE: a command-modified key outside the whitelist returns not-handled (0) and is NOT consumed, so the un-swallowed keystroke bubbles back to the Menu Manager's command-key-equivalent resolution (MenuKey) rather than dying in the field. This is the whole point of the primitive — silent consumption here would break every menu accelerator while a text field has focus. [channel: side-effect (event propagation / dispatch routing)]
- WHITELIST IS EXACTLY {4 arrows + delete}: under the Command modifier, only `$0008`/`$0015`/`$000A`/`$000B` (arrows) and `$007F` (delete) are claimed; these are precisely the navigation/erase keys with no menu equivalent. Any other command-modified code is declined. [channel: input (message) → output (claim decision)]
- PLAIN KEYS UNFILTERED: the bit-`$0100` test short-circuits to `@goAhead` when clear, so non-command keystrokes always insert; the filter ONLY narrows command-modified events and never changes ordinary typing. [channel: internal]
- FALL-THROUGH DELETE ADMIT: delete (`$007F`) is admitted by NOT branching (`cpx #$007F / bnel notHandled`), making it the terminal whitelist entry that shares the `@goAhead` fall-in — a code-shape invariant (reordering the delete test away from last would silently drop it). [channel: internal]
- INVISIBLE / UNKNOWN DECLINE: an invisible control, an idle/null event, and any unrecognized `EventRecord.what` all funnel to `notHandled` (return 0) — the handler claims nothing it did not explicitly recognize. [channel: side-effect]

## IMPROVEMENT
none

## EVIDENCE
`TEDefProc` (GSToolbox\TextEdit\defproc.aii). `MessageTable` slot `13` = `do_event` (the `ctlHandleEvent` message). `do_event PROC`: `jsr AreWeInvisible / bne notHandled` gate; the `EventRecord.what` dispatch (`nullEvt`→`doIdle`, `keyDownEvt`/`autoKeyEvt`→`doKey`, `wInSpecial`→`doMenu`); `notHandled` returns A/X = `#0`; `gotTheEvent` returns A/X = `#$FFFF`. `doKey`: `EventRecord.message` `and #$00FF`, `cmp #TAB`. `@checkCommandKey` (comment "added 20-Sep-91 DAL -- don't claim Command-key events that we won't use"): `and #$0100 / beq @goAhead`; `cpx #$0008 ;left arrow / beq @goAhead`; `cpx #$0015 ;right arrow / beq @goAhead`; `cpx #$000A ;down arrow / beq @goAhead`; `cpx #$000B ;up arrow / beq @goAhead`; `cpx #$007F ;delete key / bnel notHandled`; `@goAhead txa` → `insertKey jsr DoKeystroke`. `MenuTable` (`notHandled`/`CutGuts`/`CopyGuts`/`PasteGuts`/`ClearGuts`) for the `wInSpecial` `doMenu` path. Algorithm and every invariant source-verified against defproc.aii (labels, not line numbers — the source is CR-terminated).

## PROVENANCE
GS/OS 6.0.1 TextEdit — the TextEdit control definition procedure (`TEDefProc` CDEF, `defproc.aii`). Apple Computer, Inc. 1988-92 (file header "Copyright Apple Computer, Inc. 1988-89"; the selective-claim filter added 20-Sep-91 by Dave Lyons, carried into 6.0.1d12, 15-Oct-92). occ. 1 (NEW; PASS-2 Toolbox DEPTH re-walk 2026-07-07). Cross-refs: `prim.hi.control_key_equivalent_match` (the peer control-defproc key filter, care-bit compare), `prim.hi.menukey_accelerator_scan` (the Menu Manager side this primitive defers TO), `prim.hi.menu_reserved_range_router` (the `wInSpecial` re-entry path for the resolved Edit-menu keys).
