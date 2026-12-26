# prim.hi.modal_filter_hook — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.hi.modal_filter_hook`
**TAGS:** `{level: hi-behavior, form: spec-only}`  **DOMAIN:** `hi/`

> MODE-S owned-redrawn distillation (GS/OS 6.0.1). No Apple code copied.

## ALGORITHM

ModalDialog drives the dialog's event loop and, per event, calls a registered filterProc to give the app first crack. The hook runs in the DIALOG MANAGER's context — its direct page and data bank are NOT the app's — so the proc cannot touch its own globals directly. Idiom: (1) save context (phd/phb/phk/plb), carve scratch on the stack and point DP at the stack frame (tsc/sbc/tcs/tcd) so locals are stack-relative; (2) RE-ACQUIRE the app's own direct page by calling GetWAP for its OWN toolset# ($0017) — the returned Work-Area-Pointer IS the app's DP, captured into a stack local (MyDPPtr); thereafter the proc reaches its real globals via `[MyDPPtr],y` indexed by the equate offset; (3) do the per-event work (here: throttled disk-poll via tick delta, ServiceDiskSwitch, AppleShare CheckVolume, list-active toggling, key/item interpretation); (4) return a 'handled' flag through the frame (ReturnFlag) so ModalDialog knows whether to consume the event; (5) tear down the frame, restore DP/bank, and shuffle the RTL address down over the scratch before rtl. The hook is the app's RE-ENTRANT window into a manager-owned loop.

## DATA MODEL

Stack frame (DefineStack): the manager-supplied args (theDialogPtr, EventPtr, ItemHitPtr, RTL) at the top; below them app-carved scratch (editText:36, key/mod words, FoundControl, FGetPutCopy, and crucially MyDPPtr:long). MyDPPtr = GetWAP($0017) = the app's real DP. All real-global access is `[MyDPPtr],y` with y = the global's DP equate.

## INVARIANTS

- The proc MUST NOT assume DP/B are its own — it re-acquires DP via GetWAP every invocation (the manager owns DP during the callback).
- All real-global reads/writes go through [MyDPPtr],y — a direct `lda global` would read the manager's DP and corrupt.
- The stack-carve must be exactly mirrored on exit (sbc #N at entry, the RTL-shuffle + restore on exit) or the manager's stack is corrupted — and the RTL address is physically copied down over the freed scratch before rtl.
- ReturnFlag is the contract back-channel: nonzero => 'I handled/abort this event' (here used to bail the whole dialog on a no-disks condition). Default 0 = pass through.
- Throttling: expensive polling (PollDevices) is gated by a GetTick delta (>=40 ticks) so the filter doesn't thrash the device bus every event.

## EVIDENCE

sf.asm GetFilter PROC (lines ~4143+): the phd/phb/phk/plb + tsc/sbc#54/tcs/tcd carve; `PushWord #$0017 / _GetWap / PullLong MyDPPtr`; the `lda [MyDpPtr],y` global access pattern; the GetTick delta vs TickCount #40 gate -> PollDevices; ServiceDiskSwitch; CheckVolume (AppleShare); ToggleListTarget; ReturnFlag set then `brl ReallyDone`. Header comment: 'I do not have direct access to my direct page since this is called FROM the Dialog Manager.' MyDraw/PathDraw/CompareRoutine all repeat the GetWAP-for-DP idiom (occ. high within the piece).

## PROVENANCE

GS/OS 6.0.1 StdFile sf.asm (GetFilter; the GetWAP-DP idiom also in MyDraw/PathDraw/CompareRoutine/NotificationPROC) — DAL, SS, Harry Yee. occ. 4+ within-piece.

---
