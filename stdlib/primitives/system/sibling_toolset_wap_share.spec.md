# prim.system.sibling_toolset_wap_share — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.system.sibling_toolset_wap_share`
**TAGS:** `{level: structural, form: spec-only}`  **DOMAIN:** `system/`

> MODE-S owned-redrawn distillation (GS/OS 6.0.1 QuickDraw Auxiliary, QDAux). No Apple code copied.
> ROLE: An auxiliary toolset that operates on a host tool's state shares that host's Work Area Pointer instead of keeping its own private state. At startup QDAux (tool #18) copies QuickDraw II's (tool #4) live WAP into its OWN WAP slot — one pointer aliased into two toolset entries — and sets its direct register to it, so QDAux's zero page IS QuickDraw's work area. Thereafter QDAux reaches QuickDraw's private globals in place, by PUBLISHED OFFSETS off the shared base (e.g. QuickDraw's User ID at +$0A), rather than making tool calls or duplicating the fields. Shutdown reverts the alias to nil. Before the alias is bound, a not-started guard (a cross-instance of `prim.system.inactive_service_mimic_error`, not this primitive's own mechanism) makes entries reachable-before-startup fail cleanly when the WAP is still 0.

## ALGORITHM
Startup (QDAuxStartup) binds the alias: `_GetWAP(system, QDToolNum)` returns QuickDraw's live work-area pointer; that value is both loaded into the direct register (`tcd`) and published back as QDAux's own WAP via `_SetWAP(system, QDAuxToolNum, thatValue)` — the in-source comment names this exactly ("Get QuickDraw's WAP and set our WAP to that value"). From this point QDAux and QuickDraw share ONE work area and one zero page. (In the same routine QDAux also patches QuickDraw's picture-drawing vectors — a SEPARATE primitive; the WAP-alias is the piece distilled here.)

At runtime each QDAux tool function is entered with its WAP in the accumulator (the Tool Locator dispatch convention). Because that WAP was aliased to QuickDraw's, functions that need a QuickDraw global stash the incoming A into X (`tax ;keep WAP handy`) and index absolutely off it: `lda >$0000000A,x` fetches QuickDraw's User ID, which is then passed as the Memory Manager owner ID when QDAux allocates its color-table / off-screen-port handles (so those handles are correctly attributed to QuickDraw's ID, not a stray one). The alternative entry bracket, QDStart, instead runs on the shared direct page (`jsl IncBusyFlg / phd / tcd`).

Shutdown (QDAuxShutdown) is the mirror: `_SetWAP(system, QDAuxToolNum, 0)` clears the borrowed pointer back to nil so nothing leaks past a startup/shutdown pair.

Guard (delegated — NOT this primitive's contribution; the canonical instance is `prim.system.inactive_service_mimic_error`): because the alias exists only between startup and shutdown, QDAux can be LOADED but never STARTED with its WAP still 0. SpecialRect — called unconditionally by the Control, Window and Menu managers — tests WAP==0 at its very top and mimics the dispatcher's "tool not found" return (A=1, carry set) rather than dereferencing the nil alias. That guard technique is distilled in full under the canonical primitive; here it appears only as the consumer of the not-yet-bound alias.

## DATA MODEL
- WAP (Work Area Pointer): the per-toolset base pointer held in the Tool Locator's WAP table, read/written by `_GetWAP` / `_SetWAP` keyed on tool number. QDAux's slot is deliberately set EQUAL to QuickDraw's slot value (an alias, not an independent allocation).
- Shared work-area layout = QuickDraw's; reached from the alias by fixed published offsets. Offset **+$0A = QuickDraw User ID** (the Memory Manager owner ID QDAux stamps onto handles it allocates on QuickDraw's behalf).
- Tool numbers (from QDAux equates): `QDAuxToolNum = 18 ($12)`, `QDToolNum = 4`.
- Nil sentinel: WAP == 0 means "loaded, not started" (the guard condition). The saved original picture vectors are a distinct data set belonging to the vector-patch primitive, not this one.

## INVARIANTS
- ALIASED POINTER, NOT COPIED STATE: startup makes QDAux's WAP EQUAL QuickDraw's live WAP (one pointer, two toolset slots); QDAux holds no duplicate of QuickDraw's globals and reads them in place — the two toolsets stay coherent for free. [channel: internal]
- SHARED BASE + PUBLISHED OFFSET IS A FROZEN CONTRACT: QuickDraw's private globals are addressed as (shared WAP) + a fixed offset (e.g. +$0A = QuickDraw User ID); that offset is a compile-time constant agreed between the sibling toolsets, so any layout change in QuickDraw's work area would silently break QDAux. [channel: internal]
- BORROWED ID FLOWS TO ALLOCATION: the User ID fetched via the shared base is passed straight to `_NewHandle` as the owner, so QDAux's color-table and off-screen-port handles are attributed to QuickDraw's ID rather than QDAux's own. [channel: side-effect]
- SYMMETRIC LIFECYCLE: shutdown sets QDAux's WAP back to 0 — the exact inverse of the startup alias; the alias never outlives a startup/shutdown pair. [channel: internal]
- NOT-STARTED CASE IS DELEGATED, NOT OWNED: before the alias is bound (loaded-but-not-started, WAP==0), SpecialRect mimics the dispatcher's tool-not-found error instead of dereferencing the nil base — but that fail-safe is a cross-instance of `prim.system.inactive_service_mimic_error` (the identical `lda #1 / sec / rtl` tool-not-found return), so it is REFERENCED here as the alias's not-yet-bound boundary, not claimed as this primitive's own mechanism. [channel: side-effect]
- WAP-IN-A ENTRY CONVENTION: each function receives its WAP in A on entry (Tool Locator convention) and stashes it to X or D, so the SAME shared base drives both direct-page access (QDStart's `tcd`) and absolute-indexed reads (`lda >$0000000A,x`). [channel: internal]

## IMPROVEMENT
none

## EVIDENCE
QDAux qdaux.asm, source-verified by label:
- `QDAuxStartup` (label `CanInitialize`): the `_GetWAP #QDToolNum` block whose result is `tcd`'d into the direct register AND written back via `_SetWAP #QDAuxToolNum`, under the literal comment "Get QuickDraw's WAP and set our WAP to that value."
- `QDAuxShutdown`: `PushLong #0 / _SetWAP #QDAuxToolNum` — clears QDAux's WAP to nil (mirror of startup).
- `UseColorTable` proc: opens with `tax` (keep WAP handy), then `lda >$0000000A,x` under the comment "offset to QD user ID" → `sta <myUserID`, which is then pushed to `_NewHandle` as the owner ID for the color-table handle.
- `NewPort` proc: `tax ;keep WAP handy (DAL)`, then the same `lda >$0000000A,x ;offset to QD user ID` → `sta <npUserID`, used as the owner ID for the port/bitmap `_NewHandle`.
- `QDStart` proc: `jsl IncBusyFlg / phd / tcd` — the alternate bracket that runs on the shared direct page.
- SpecialRect WAP==0 guard (`special.slabs.asm`, `SpecialRect Proc Export`): `tax / bne ok / tyx / bne ok / lda #1 / sec / rtl` — the loaded-but-not-started fail-safe, documented in the 18-Apr-88 qdaux.asm header (Dan Oliver / Harry Yee): "if the WAP is 0 then set a-reg to 1 (tool not found) set carry and exit." This is the SIBLING instance of `prim.system.inactive_service_mimic_error` (same tool-not-found mimic), cited only to locate the alias's not-started boundary — not as a contribution of this primitive.
- Equates: `QDAuxToolNum equ 18`, `QDToolNum equ 4`.
(Recovered by the PASS-2 Toolbox DEPTH re-walk; label-verified against source — line numbers not cited because the file is CR-terminated.)

## PROVENANCE
GS/OS 6.0.1 QuickDraw Auxiliary (QDAux, qdaux.asm). Apple 1988-92 — original Steven Glass, Bennet Marks, Art Cabral (1987); UseColorTable/NewPort/6.0-6.0.1 work Dave Lyons; the WAP==0 SpecialRect guard Dan Oliver & Harry Yee (1988); 6.0.1 final Steve Stephenson (1993). occ. 1 (NEW; PASS-2 Toolbox DEPTH re-walk 2026-07-07). Cross-refs: `tool_context_bracket` / `reentrant_dp_save` (the busy-flag + DP bracket QDStart composes), `temporary_toolset_override` (the sibling toolset that overrides — rather than shares — another toolset's dispatch), `patch_vector_intercept` (the QuickDraw picture-vector patch QDAuxStartup ALSO performs, a distinct primitive), `mm_handle_model` (the User ID → `_NewHandle` owner the shared base feeds), `prim.system.inactive_service_mimic_error` (CANONICAL home of the WAP==0 loaded-but-not-started tool-not-found guard SpecialRect uses — see INVARIANTS/EVIDENCE), `prim.system.toolset_wap_peek` (nearest-neighbor cross-toolset read: its TRANSIENT `_GetWAP` + hard-coded work-area offset peek vs this primitive's PERMANENT `_SetWAP` alias into its own WAP slot).
