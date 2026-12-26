# prim.hi.aux_window_nda_bridge — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.hi.aux_window_nda_bridge`
**TAGS:** `{level: hi-behavior, form: spec-only}`  **DOMAIN:** `hi/`

> Owned-redrawn distillation (GS/OS 6.0.1 Scrap Manager producer + Desk Manager consumer). No Apple code copied.
> ROLE: A cross-manager convention that makes an ordinary application-created window behave, to the Desk Manager, exactly like a New Desk Accessory — WITHOUT loading a separate NDA file. The window is built with NewWindow2 (not the Desk Manager's OpenNDA loader), marked a *system* window, and then a pointer to a statically-declared Desk-Manager NDA record is planted into the window's Auxiliary Window Info record at a fixed offset (24 = `oNDAStructure`). When the Desk Manager cannot find a window in its loaded-NDA table, it falls back (for system windows only) to reading that same AuxWindInfo offset and treats whatever record it finds there as the window's NDA — dispatching the record's close and action procs. The Clipboard viewer window (ShowClipboard) uses this so it receives NDA-style close + periodic service while being pure in-line system code.

## ALGORITHM
Two symmetric halves that agree on one structural contract (SetSysWindow + a pointer at AuxWindInfo+24).

**Producer** (`ShowClipboard`, the window that wants to look like an NDA):
1. `_NewWindow2` from a static window template (`clipWindTemplate`) → window pointer. This is an ordinary Window Manager window, never touched by the NDA loader.
2. `_SetSysWindow(window)` — turns on the window's system-window bit (bit 31 of the window port's pixelMap pointer). This is the gate the consumer keys on.
3. `_GetAuxWindInfo(window)` → pointer to the window's Auxiliary Window Info record. With direct page repointed at the stack, the 4-byte address of the NDA record (`#TheNDAStructure`) is stored into that aux record at offset `oNDAStructure` = 24 (low word at +24 via `sta [dp],y` with y=24, high word at +26 via y=`oNDAStructure+2`).
4. `_AddToRunQ(#clipRunQueue)` — registers a run-queue entry (period 70 ticks, signature `$a55a`) whose code loads A=2 (runAction) and falls into `ClipActionProc`, giving the pseudo-NDA periodic idle/update service.
5. `TheNDAStructure` is a well-formed Desk-Manager NDA record: status word, openProc (0), closeProc = `ClipCloseProc`, actionProc = `ClipActionProc`, initProc (0), reserved period, eventMask `$A146` (smart + update + activate + buttonDown + buttonUp), then reserved serviced/window/handle longs and a memID word the Desk Manager fills in for resource-app tracking.

**Consumer** (Desk Manager `FindThisWindow` → `NotInTable` fallback, `NDACalls.asm`):
1. Given a window pointer, first search the loaded-NDA table.
2. On a miss (`NotInTable`), confirm the window is a system window by reading bit 31 of the port pixelMap pointer directly (`[winptr],4` high bit) — an app window returns "not found" immediately, so a planted pointer on a non-system window is never consulted.
3. `_GetAuxWindInfo(window)` then read offset 24 (`ldy #24 ;offset into aux wind info of NDAStruct`) into AX. A nil pointer → "not found"; otherwise return that record as the NDA to operate on (`PtrToThisOne`).
4. `CloseNDAbyWinPtr(window)` = StartNDACall / DerefNDAList / `FindThisWindow` / `DoCloseStuff` — dispatches the recovered record's close proc; if neither the loaded table nor the bridge yields a record it returns `NotSysWindow`.

**Close path**: `ShowClipboard` bit-14 (or any Desk-Manager close) calls `_CloseNDAByWinPtr(window)`; the Desk Manager recovers `TheNDAStructure` via the bridge and calls `ClipCloseProc`, which `_RemoveFromRunQ`s the run entry, closes the window, and animates the zoom-in.

## DATA MODEL
- **Auxiliary Window Info record**: a Window-Manager-owned per-window record obtained via `_GetAuxWindInfo`. Field `oNDAStructure` = **24** holds a 4-byte pointer to a Desk-Manager NDA record, or nil when the window is not bridged. The field is self-describing (nil = "no NDA here").
- **System-window flag**: bit 31 of the window port's pixelMap (pixel-image) pointer. In the port/LocInfo layout the portSCB word sits at +0 and the pixel-image pointer is a **long at window+2**, so that pointer's high word lands at **window+4** and its bit 31 is the high bit of *that word* (not of a long based at +4). Set by `_SetSysWindow`; the consumer reads the word at window+4 (`ldy #4 / lda [winptr],y`, high bit) and gates its AuxWindInfo lookup on it.
- **NDA record** (`TheNDAStructure`): status word; openProc / closeProc / actionProc / initProc long pointers; period word; eventMask word (`$A146`); reserved serviced / window / handle longs; memID word.
- **Run-queue entry** (`clipRunQueue`): link long, period word (70), signature `$a55a`, reserved long, then executable bytes that set A=2 (runAction) and fall into `ClipActionProc`. Registered separately from the NDA record via `_AddToRunQ`.

## INVARIANTS
- SYSTEM-WINDOW GATE: the bridge is inert unless the window is marked a system window (`_SetSysWindow` → bit 31 of the port pixelMap ptr). The consumer's fallback explicitly rejects app windows *before* it looks at AuxWindInfo, so producer and consumer agree on the same gate. [channel: internal (cross-manager gate)]
- FIXED-OFFSET STRUCTURAL CONTRACT: producer writes and consumer reads the NDA-record pointer at the *same* hardcoded AuxWindInfo offset 24 (`oNDAStructure`) — a shared struct-offset contract, not a toolcall. Both sides carry the literal constant 24 independently. [channel: side-effect (AuxWindInfo+24)]
- LOADED-TABLE-MISS FALLBACK ORDER: the Desk Manager consults the AuxWindInfo bridge ONLY after failing to find the window in its loaded-NDA table (`NotInTable`). A real loaded NDA always takes precedence; the bridge is strictly the second-chance path. [channel: internal (dispatch order)]
- RECORD MUST BE A VALID NDA RECORD: the planted pointer must reference a well-formed Desk-Manager NDA record, because the Desk Manager calls its closeProc (`DoCloseStuff`) and actionProc directly. A malformed record → wild dispatch. A nil field is the only safe "absent" value. [channel: input (record shape) -> behavior (proc dispatch)]
- RUN-QUEUE COUPLING / TEARDOWN DUTY: the pseudo-NDA receives periodic service through a separately-registered run-queue entry (`_AddToRunQ` / `clipRunQueue`), not through the Desk Manager's loaded-NDA idle loop; the closeProc MUST `_RemoveFromRunQ` before closing the window or the run queue keeps firing into a freed window. [channel: side-effect (run queue lifetime)]

## IMPROVEMENT
none

## EVIDENCE
**Producer** — `scrap.asm` (GSToolbox\Scrap): `ShowClipboard proc export` (LABEL `ShowClipboard`, ~L1853); `oNDAStructure equ 24` (~L1862); `_NewWindow2` from `#clipWindTemplate` (~L1911-1913); `_SetSysWindow` on the window (~L1930); the plant block (~L1942-1959): `_GetAuxWindInfo`, `ldy #oNDAStructure+2`, `lda #^TheNDAStructure` / `sta [3],y`, then `lda #TheNDAStructure` / `sta [3],y` at y=24; `_AddToRunQ` `#clipRunQueue` (~L1967); the bit-14 close path `_CloseNDAByWinPtr` (~L1876). `TheNDAStructure` record (LABEL, ~L2043-2053): closeProc=`ClipCloseProc`, actionProc=`ClipActionProc`, mask `$A146`. `clipRunQueue` (LABEL, ~L2635): period 70 / sig `$a55a` → `lda #2` (runAction) falling into `ClipActionProc` (~L2650). `ClipCloseProc` (~L2580) `_RemoveFromRunQ` (~L2586) then `_CloseWindow`.
**Consumer** — `NDACalls.asm` (GSToolbox\desk): the loaded-table-miss fallback at `NotInTable` (~L3080-3143), comment "Call GetAuxWindInfo and grab a pointer to the NDA-like structure from there, if any"; system-window bit-31 check via `[1],y` with y=4 (~L3104-3110); `_GetAuxWindInfo` (~L3113); `ldy #24 ;offset into aux wind info of NDAStruct` then read the pointer into AX (~L3123-3128); non-nil → returned in `PtrToThisOne` (~L3138). `CloseNDAbyWinPtr PROC EXPORT` (LABEL, ~L1426): `StartNDACall` / `DerefNDAList` / `FindThisWindow` / `DoCloseStuff`, error `NotSysWindow` on a total miss (~L1451). Desk Manager dispatch entry `CloseNDAbyWinPtr-1` at slot `$1C` (`desk.asm` ~L224). All labels source-verified against the CR-terminated originals (line numbers approximate — labels are authoritative).

## PROVENANCE
GS/OS 6.0.1 — producer: **Scrap Manager** (`scrap.asm`, `ShowClipboard`, 17-Aug-92 DAL); consumer: **Desk Manager** (`NDACalls.asm`, `FindThisWindow`/`NotInTable` fallback 19-Feb-91 & 16-Apr-91 DAL, `CloseNDAbyWinPtr`). Apple 1988-92. occ. 1 (NEW; PASS-2 Toolbox DEPTH re-walk 2026-07-07 — the sparse first pass saw the Clipboard window and the Desk Manager NDA calls separately and missed that a plain NewWindow2 window is deliberately bridged into the NDA world via AuxWindInfo+24). Cross-refs: `window_template` (the static template the bridged window is built from), `whoosh_zoom_transition` (its open/close animation), the run-queue registration primitive (the coupled idle path), and `da_accessory_model` + `da_event_router` (the Desk-Manager consumer side — both already name this same 19-Feb-91 `FindThisWindow` AuxWindInfo NDAStruct fallback, viewed from the accessory-registry and event-routing angles).
