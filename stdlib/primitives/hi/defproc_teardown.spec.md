# prim.hi.defproc_teardown — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.hi.defproc_teardown`
**TAGS:** `{level: hi-behavior, form: spec-only}`  **DOMAIN:** `hi/`

> MODE-S owned-redrawn distillation (GS/OS 6.0.1 Menu Manager, pop-up control defproc). No Apple code copied.
> ROLE: The defproc's dispose-message handler — the destructor that tears down ONLY the sub-objects the defproc itself allocated at init, and leaves every app-supplied reference untouched. Two owned sub-objects: (1) the always-owned menu record the defproc built in its init message, freed unconditionally; (2) the color table, freed CONDITIONALLY only when a per-record ownership flag says the defproc loaded it as a resource. Each is released with the deallocator that matches its allocator (Memory Manager handle vs Resource Manager resource), never a blanket free. The core discipline: free-only-what-you-allocated, gated by a stored ownership bit, so no double-free and no freeing of borrowed memory.

## ALGORITHM
The Control Manager dispatches the dispose message (slot 4 of the defproc's message table) with the control-record pointer in the direct-page `ctlPtr`. The handler frees the record's privately-owned sub-objects in two stages, then returns a zeroed result.

1. **Unconditional free of the always-owned menu record.** Read the `MenuRef` long from the control record and `_DisposeHandle` it. This handle is always present and always defproc-owned: the init message (`do_init`) unconditionally built a fresh menu record with `_NewMenu` (text-stream form) or `_NewMenu2` (template form) and stored its handle at `MenuRef`. Within the control record the `MenuRef`+`MenuEnd` field pair is deliberately arranged to mimic a menu-bar record — a `MenuRef` menu handle immediately followed by a zeroed `MenuEnd` long that terminates the one-entry menu-handle list — so menu-manager calls (e.g. installing the record as the current menu bar) act on it directly. `MenuRef` is NOT the record's first field: the record opens with `ctlNext` and `MenuRef` sits just after `ctlColor`. Because init always creates the menu, `MenuRef` is an invariant, non-null handle, so the dispose needs no null-check.

2. **Flag-gated conditional release of the color table.** Read `ctlMoreFlags` and test bit `$0010` ("is the color table a resource"). This bit is the ownership discriminator, set only when the color table was loaded BY THE DEFPROC via `_CMLoadResource`. If set: push the resource type `rCtlColorTbl` and the color-table resource ID from `ctlColor`, and `_CMReleaseResource` it. If clear: do nothing — the color table is either an app-supplied handle (a different flag bit, `$0008`), a raw pointer, or the shared built-in default table, none of which the defproc owns, so none may be freed here.

3. **Return the defproc result** `a = 0, x = 0`.

Transient resources are pointedly NOT torn down here: the result-field icon (loaded per-draw via `_LoadResource` in the draw path) is released within that same draw call, so the destructor sees only the two objects whose lifetime spans the control's lifetime.

## DATA MODEL
- **Control record (the target).** Relevant fields:
  - `MenuRef` (long) — handle to the defproc-owned menu record; always valid after init.
  - `ctlColor` (long) — the color-table reference, interpreted per `ctlMoreFlags`: a resource ID (defproc-loaded), a handle, a raw pointer to a color table, or 0 for the built-in default table.
  - `ctlMoreFlags` (word) — the ownership discriminator for the color table. Bit `$0008` = table is an app-supplied handle; bit `$0010` = table is a resource the defproc itself loaded (`and #$0018` reads "bits 3 and 4 tell us what the color table is made of"). Bits 3 and 4 both clear = the color table is a raw pointer used directly (or, when `ctlColor` is 0, the shared default table).
- **`rCtlColorTbl`** — the Resource Manager type tag for a control color table; passed to both the load (`_CMLoadResource`) and the matching release (`_CMReleaseResource`).
- **Allocator/deallocator pairing** — the menu record is a Memory Manager handle (`_NewMenu`/`_NewMenu2` → `_DisposeHandle`); the color table, when owned, is a Resource Manager resource (`_CMLoadResource` → `_CMReleaseResource`). The teardown reunites each object with its correct deallocator rather than issuing one uniform free.

## INVARIANTS
- OWNERSHIP-SCOPED FREE: the destructor frees only sub-objects the defproc itself allocated. The menu record (always built in init) is always disposed; the color table is freed only when flagged as defproc-loaded. App-supplied references are never touched. [channel: side-effect]
- FLAG-GATED CONDITIONAL RELEASE: bit `$0010` of `ctlMoreFlags` is the sole gate for the color-table release. Every non-resource case falls through the `beq NotResource` branch untouched — the app-supplied-handle case (bit `$0008`), the raw-pointer case (bits 3 and 4 clear with `ctlColor` non-zero), and the default-table case (`ctlColor` = 0) — so no double-free and no freeing of borrowed memory. [channel: internal]
- MENU RECORD ALWAYS PRESENT: `MenuRef` is an invariant valid handle (init always creates one), so the unconditional `_DisposeHandle` is safe without a null-check. [channel: side-effect]
- MATCHED DEALLOCATORS: each sub-object is released by the deallocator that matches its allocator — `_DisposeHandle` for the Memory Manager menu handle, `_CMReleaseResource(rCtlColorTbl)` for the Resource Manager color table — never a single blanket free across two allocators. [channel: side-effect]
- TRANSIENT RESOURCES EXCLUDED: resources with call-scoped lifetime (the per-draw result icon) are balanced within their own draw call and therefore correctly do NOT appear in the destructor. [channel: side-effect]
- ZEROED RESULT: the handler returns `a = 0, x = 0`, the defproc dispose-message convention. [channel: internal]

## IMPROVEMENT
none

## EVIDENCE
popupproc.asm `do_disposePopUp` PROC (dispatch table entry `DC.W do_disposePopUp` = message 4, "Dispose"): reads `PopUpCtlRecord.MenuRef+2` / `+0`, `pha`/`pha`, `_DisposeHandle`; then reads `PopUpCtlRecord.ctlmoreflags`, `and #$0010 ; is the color table a resource`, `beq NotResource`; else `PushWord #rCtlColorTbl` + `PopUpCtlRecord.ctlColor+2`/`+0` → `_CMReleaseResource`; `NotResource lda #0 / tax / rts`. Corroborating allocator — `do_init` PROC: the `CallNewMenu`/`_NewMenu` and `_NewMenu2` paths build the menu record, and `getmenuHand` stores the returned handle at `PopUpCtlRecord.MenuRef`, followed by writing `MenuEnd` = 0 (record mimics a menu-bar record). Ownership-bit source — `SetupColorTable` PROC: `and #$0018 ; bits 3 and 4 tell us what the color table is made of`, `bit #$0008 ; Is color table a handle?` vs `@ColorTableIsResource` (which `_CMLoadResource`s `rCtlColorTbl`) — establishing that bit `$0010` marks a defproc-loaded resource, the exact condition the destructor releases. File change-log corroboration in the header block: "it now gets released in do_dispose" and "Changed rCtlColorTable to rCtlColorTbl" — the color-table teardown was a deliberate ownership fix. Exclusion evidence — `CheckForIcon`/`doResource` (`_LoadResource` of `rIcon`) loads the result icon transiently in the draw path, so it is absent from `do_disposePopUp`. (Recovered by the PASS-2 Toolbox DEPTH re-walk; label-cited and source-verified — the CR-terminated source is verified by LABEL, not line number.)

## PROVENANCE
GS/OS 6.0.1 Menu Manager (popupproc.asm — the pop-up-menu control defproc / CDEF; `do_disposePopUp`, with `do_init` / `SetupColorTable` as the allocator side). Apple 1988-92. occ. 1 (NEW; PASS-2 Toolbox DEPTH re-walk 2026-07-07 — the sparse first pass captured the pop-up's construction and drawing but not its ownership-scoped destructor). Cross-refs: `prim.io.transient_resource_borrow` (the call-scoped load/use/release the result-icon uses — the counterpart to this lifetime-scoped teardown), `prim.hi.window_from_template` / `prim.system.plugin_declared_record_size` (the defproc-negotiated construction this destructor unwinds).
