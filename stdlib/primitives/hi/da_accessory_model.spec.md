# prim.hi.da_accessory_model — CANONICAL SPEC (the self-describing desk-accessory + growable registry)

**CANONICAL PRIMITIVE:** `prim.hi.da_accessory_model`
**TAGS:** `{level: structural, form: spec-only}`  **DOMAIN:** `hi/`

> Owned-redrawn distillation of the GS/OS 6.0.1 Desk Manager (toolset 5) NDA/CDA model.
> THE accessory-host MODEL — a general component-model ancestor: a third-party plug-in
> describes itself with a fixed header, is copied into a growable registry, and is thereafter dispatched by
> the host through a fixed message vocabulary. No byte-copy.

## ALGORITHM (language-neutral, owned-redrawn)

An ACCESSORY is a relocatable code+data blob whose FIRST bytes are a SELF-DESCRIBING HEADER the host parses to learn how to drive it. Two species:

- **NDA (windowed, event-driven):** the header is four entry-point LONGs {Open, Close, Action, Init} followed by a Period (idle cadence in ticks; $FFFF = never) + an EventMask (which event codes this accessory consumes) + a menu-line PString (the Apple-menu item text, `\H`-marked for the auto-assigned item id). InstallNDA takes a HANDLE to the blob and COPIES the 20-byte header into a fresh slot of the registry, zeroes the live status word + window-pointer, and snapshots the blob's UserID (validated by CheckHandle; bad handle -> id 0).

- **CDA (modal, text-screen):** the header is a PString name then two entry LONGs {Open, Shutdown}. InstCDA appends the accessory's HANDLE (4 bytes) to a separate CDA handle-table.

The NDA REGISTRY is a SINGLE relocatable handle laid out as `{ DeskGlobals header (NumEntries, ActiveFlag, NotAgain, TickAddress, TaskQueueHeader) , NDARecord[NumEntries] }`. Install = grow the handle by one record-size (SetHandleSize), bump NumEntries, write the new record at the tail. Remove = linear-search the records for a matching o_Handle, slide every following record UP one record-size (an in-place compaction), decrement NumEntries, shrink the handle. The CDA table grows in $20-byte tiers (RoomLeft counter; GrowTable adds 8 slots) and shrinks when RoomLeft exceeds 20 (a hysteresis to avoid thrash).

An open NDA's live state lives in its registry record, not the blob: o_NDAStatus (open bit), o_WindowPtr (the accessory's window, the IDENTITY key the host uses to find it from a click), o_LastServiced (the tick stamp for periodic service), o_UserID (for Resource-Mgr context switching around every call). The blob is addressed only through its handle (compaction-stable).

The accessory's RefNum returned by OpenNDA is the BYTE OFFSET of its record within the handle (SizeOfDeskGlobals + (id-1)*NDARecSize) — a self-validating index (a stale RefNum points at a real record or off the end, never into the host header).

## DATA MODEL

- NDA header (in the blob, 20 bytes): `{Open:L, Close:L, Action:L, Init:L, Period:W, EventMask:W}` then the menu PString.
- NDA record (in the registry, NDARecSize): `{o_NDAStatus:W, o_Open:L, o_Close:L, o_Action:L, o_Init:L, o_Period:W, o_EventMask:W, o_LastServiced:L, o_WindowPtr:L, o_Handle:L, o_UserID:W}` — the header copied in (offset +2) plus host-owned live fields.
- DeskGlobals header (the registry prefix): `{o_NumEntries:W, o_ActiveFlag:W, o_NotAgain:W, o_TickAddress:L, o_TaskQueueHeader:L}` = SizeOfDeskGlobals.
- the 9..12 action MESSAGE vocabulary: Event(1) Run(2) Cursor(3) Menu(4) Undo(5) Cut(6) Copy(7) Paste(8) Clear(9) sysClick(10) optionalClose(11) reOpen(12).
- CDA header (in the blob): `{name:PString, Open:L, Shutdown:L}`; CDA table = packed array of HANDLEs.

## INVARIANTS

- the accessory is SELF-DESCRIBING: the host learns every entry point + cadence + event interest by parsing the fixed header — no registration call enumerates them (additive: a richer header is a superset).
- the registry is a SINGLE handle; a record's live fields (status/window/lastServiced) are host-owned and live in the record, never the blob — so the blob may be purgeable/relocatable and the host state survives a compaction.
- o_WindowPtr is the accessory's IDENTITY for host routing: FindThisWindow maps a window pointer back to a record (a click/close/update on that window dispatches to its accessory).
- Remove slides successors UP and resizes the handle — RefNums computed before a remove are invalidated (the host treats RefNum as ephemeral, recomputed per call).
- a NIL window returned by Open marks the accessory NOT-open (the modal-dialog DA case): the host does not track a window it was not given (the 16-Jun-88 fix).
- the CDA table grows/shrinks in tiers with hysteresis (grow at <4 free, shrink at >20 free) — bounded amortized resize.
- the o_UserID snapshot makes every host->accessory call run in the accessory's Resource-Mgr context (SetCurResourceApp around the dispatch) — accessory resources resolve correctly.

## EVIDENCE

Desk.Equates.asm DSect 0 defines the NDA record + DeskGlobals header + the DA*Code message equates verbatim. InstallNDA copies 20 bytes header->record (`Loop ... cpy #20`), zeroes status+window, snapshots UserID via CheckHandle. OpenNDA computes RefNum = SizeOfDeskGlobals + (id-1)*NDARecSize via _Multiply and uses o_WindowPtr to detect already-open. RemoveNDA linear-searches o_Handle then MoveIt slides records up. InstCDA/GrowTable/RemoveCDA manage the $20-tier CDA handle table with RoomLeft hysteresis. FindThisWindow walks records matching o_WindowPtr (and the 19-Feb-91 AuxWindInfo NDAStruct fallback). The menu PString `\H` scan is in FixAppleMenu2.

## PROVENANCE

GS/OS 6.0.1 Desk Manager — John Worthington (CDA model), Steven Glass (NDA model + registry), Konstantin Othmer (removal/compaction), Harry Yee (RemoveNDA fix), Dave Lyons (UserID, AuxWindInfo). (C) Apple 1985-1991. occ. 1. Owned-redrawn; no Apple code copied.

## IMPL (LAYER 2) — ON DEMAND

spec-only: the {self-describing-header, growable-single-handle-registry, host-owned-live-record, window-ptr-identity, action-message-vocabulary} model. A modern accessory/agent host is a natural instance of this model — a plug-in describes itself, the host registers + drives it. functional-own; the model is kept verbatim (compat: existing NDAs/CDAs must still install + run).
