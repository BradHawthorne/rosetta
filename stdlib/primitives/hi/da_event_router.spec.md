# prim.hi.da_event_router — CANONICAL SPEC (the desk-accessory event/click/edit/idle consumer)

**CANONICAL PRIMITIVE:** `prim.hi.da_event_router`
**TAGS:** `{level: hi-behavior, form: spec-only}`  **DOMAIN:** `hi/`

> Owned-redrawn distillation of the GS/OS 6.0.1 Desk Manager host-integration calls.
> The COOPERATIVE event-routing model: the host keeps the event stream and forwards SELECTED events to the
> active/front accessory by a mask gate + a what-code / part-code jump table. The non-blocking dual of the
> modal_event_pump (which OWNS the stream). It CONSUMES prim.io.event_queue. No byte-copy.

## ALGORITHM (language-neutral, owned-redrawn)

The accessory host hangs FIVE forwarding hooks off the application's main loop, each a different slice of the input stream:

- **SystemEvent (route a fetched event):** given an event the app pulled with GetNextEvent, the host (a) special-cases a DeskAccessory($0A) event -> raise the CDA menu (the interrupt-summoned modal, guarded by the NotAgain re-entry flag); (b) intercepts system-level keys it must own (Apple-W with a system window in front -> close it, after offering the NDA a CallDeskAcc($000B) chance first — the 12-Dec-91 fix); (c) otherwise, if a system window is ACTIVE, indexes a WHAT-CODE jump table (EventTable, 16 slots) routing key/update/activate/mouse to the front accessory and EVERYTHING ELSE to Ignore — and gates each by the accessory's o_EventMask bit (MaskTable[what]) AND a 'are-we-top' test. Returns a boolean: did the system handle it (so the app skips it).

- **SystemClick (route a mouse-down in a system window):** the part-code from FindWindow indexes a PART-CODE jump table (ClickTable: content/drag/grow/goaway/zoom/info/scroll/frame -> 19..27). Drag=DragWindow, grow=GrowWindow+SizeWindow (min from AuxWindInfo or 78x34), goaway=TrackGoAway+close, zoom=TrackZoom+Zoom, content-on-top=forward to the accessory's Action, content-not-top=SelectWindow. The 6.0 path FIRST offers the NDA a CallDeskAcc($000A) total-handle chance, and re-runs FindWindow + tail-recurses SystemClick when a backgrounded fQContent window comes forward (4-Dec-91).

- **SystemEdit (route an Edit-menu command):** map the edit code (undo/cut/copy/paste/clear = 1..5) to the action code (DAUndoCode+edit-1) and SendAction to the FRONT accessory; the accessory's boolean reply says whether it consumed the command.

- **SystemTask (idle):** send a Cursor action to the front accessory, then walk every open accessory and the run-queue, firing periodic service (see periodic_tick_service). Takes NO action if GS/OS is busy (21-Apr-91).

- **FixAppleMenu (menu weave):** insert each installed NDA's menu PString into the Apple menu, optionally alphabetically (the surrogate-index in-place bubble sort), auto-assigning the item id at the `\H` marker; tries DeskStartUp if not yet started (16-Sep-91).

Every forward is wrapped in SetResID/RepResID (switch the Resource-Mgr current-app to the accessory's UserID and back) and a re-entrancy bracket. The front/active accessory is found by FrontToAX -> FindThisWindow (window-ptr -> record) or AreWeTop.

## DATA MODEL

- EventTable: what-code(0..15) -> handler (jsr-(tbl,x)); most slots = Ignore.
- ClickTable: (partcode-19)*2 -> handler.
- MaskTable: what*2 -> the event-mask bit, AND'd with o_EventMask to gate forwarding.
- the edit-code -> action-code map (additive offset DAUndoCode-1).
- the routing identity = the front window pointer -> FindThisWindow -> the accessory record.

## INVARIANTS

- the host is COOPERATIVE not modal: it forwards SELECTED events and returns a 'handled' boolean; the app keeps driving the loop (contrast modal_event_pump, which blocks until an item is hit).
- an event is forwarded ONLY if the active accessory's o_EventMask bit for that what-code is set AND the accessory is the top system window — the accessory never sees events it did not subscribe to.
- the host must NOT over-claim: events for non-system windows pass straight back to the app (the 3-Jan-91 / 11-Oct-91 do-not-suck-app-events discipline) — the same do-not-over-claim invariant as modal_event_pump's WindowIsDialog precondition.
- system keys the host owns (Apple-W) still offer the accessory a handle-it-yourself chance first (CallDeskAcc action $0B) before the host forcibly acts (12-Dec-91).
- every forward runs in the accessory's Resource-Mgr context (SetResID/RepResID bracket) AND only if the Resource Mgr is active (the 1-Mar-89 'can't call the RM if it isn't there' guard).
- SystemTask is a no-op while GS/OS is busy (re-entrancy safety on the idle path).
- the menu weave is idempotent + ordered (surrogate sort) and self-bootstrapping (tries DeskStartUp).

## EVIDENCE

NDACalls.asm: SystemEvent's NotAgain-guarded CDA-menu raise + the Apple-W block; CheckNDAStuff's EventTable (16 dc.w) + MaskTable + the AreWeTop/o_EventMask gate; SystemClick's ClickTable + the CallDeskAcc($0A) first-offer + the 4-Dec-91 tail-recursive re-FindWindow; SystemEdit's DAUndoCode-1 edit->action map + the 19-Apr-89 result-preservation; SystemTask's Cursor send + busy-skip; FixAppleMenu2's `\H` scan + InsertMItem + NDASurrogateSort; the universal SetResID/RepResID resource-context bracket; FindThisWindow/AreWeTop/FrontToAX the front-accessory lookup.

## PROVENANCE

GS/OS 6.0.1 Desk Manager NDACalls.asm — Steven Glass (the routing model), Mensch (menu-key passthrough, StillDown), Harry Yee (re-entrancy), Dave Lyons (the 6.0 CallDeskAcc first-offer, AuxWindInfo lookup, do-not-over-claim fixes). (C) Apple 1985-1991. occ. 1. Owned-redrawn; no Apple code copied.

## IMPL (LAYER 2) — ON DEMAND

spec-only: the {mask-gated what-code router, part-code click router, edit-code map, idle service, menu weave} parameterized by the registry + the accessory message vocabulary. A modern agent/accessory host can re-implement this router over a modern event source (the same mask-gate + offer-first-then-act discipline); functional-own (the routing contract is kept so legacy NDAs behave identically).
