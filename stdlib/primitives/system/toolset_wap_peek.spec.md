# prim.system.toolset_wap_peek — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.system.toolset_wap_peek`
**TAGS:** `{level: structural, form: spec-only}`  **DOMAIN:** `system/`

> Owned-redrawn distillation (GS/OS 6.0.1 Menu Manager pop-up control defproc, introspecting the Control Manager). No Apple code copied.
> ROLE: Read another live toolset's PRIVATE internal state with no hook, no new message field, and no documented accessor — by fetching that toolset's work-area pointer through the Tool Locator's public `GetWAP`, aliasing the returned long as a direct page, and reading a HARD-CODED offset into the foreign work area. Here the pop-up defproc, redrawing its chosen item on a NewValue message, cannot learn from the Control Manager's message whether the control is dimmed, so it peeks the Control Manager's own "Active" flag ($4E into the CM work area) and re-dims the freshly drawn result to match. A cross-toolset state read that trades a public API for a private-layout coupling.

## ALGORITHM
The pop-up menu control defproc's NewValue handler (`do_newValue`, CDEF message 9) redraws the pop-up's currently-selected item, but the Control Manager's NewValue dispatch does NOT pass the control's dim/inactive state to the defproc. Rather than extend the message or add a hook, the defproc peeks the Control Manager's private direct page:
1. Early-out: if the control's `ctlFlag` invisible bit ($0080) is set, do nothing.
2. Draw the new selection: `SetNewMenuBar` -> `SetupColorTable` -> `DrawResult` (X=$FFFF).
3. Save the caller's direct page (`phd`). Reserve a 4-byte (long) result slot on the stack (two `pha`), push the query key {system tool = 0, toolset number = $10 = Control Manager}, and call `_GetWAP` (Tool Locator Get-Work-Area-Pointer). GetWAP consumes the two input words and writes the Control Manager's work-area pointer (a long) into the reserved slot.
4. Point DP at the stack (`tsc; tcd`) so the DP-indirect-long `[1]` addresses the returned work-area pointer IN PLACE — the on-stack long becomes a live 24-bit base pointer with zero copy.
5. Read the Control Manager's internal Active flag at a fixed offset: `ldy #$004E; lda [1],y`.
6. Unwind: pull the 4-byte result (`plx; plx`) and restore the caller DP (`pld`) — stack balanced.
7. Classify by the fetched word's SIGN (`tax; bpl @noDim`): high bit clear = active, leave the result as drawn; high bit set = dimmed, `jsr DimMyRectangle` overlays the dim on the just-drawn result.
8. `_SetMenuBar` restores the caller's menu bar; `rts`.

## DATA MODEL
- GetWAP query: {toolset number word = $10 (Control Manager), system/user word = 0}; result = a work-area pointer (long) left on the stack.
- Transient DP=SP alias: after `tsc; tcd`, DP offset 1 (`[1]`) overlays the on-stack 4-byte result, letting `lda [1],y` deref the foreign work area without moving it.
- Control Manager work-area private field: offset $004E = the "Active" flag word; its HIGH BIT encodes dimmed/inactive.
- Stack discipline: `phd` + 2×`pha` push 6 bytes (saved DP + 4-byte result slot); `_GetWAP` consumes only the two input words; `plx; plx; pld` pull 6 bytes — net balanced.

## INVARIANTS
- CROSS-TOOLSET PRIVATE PEEK, NO HOOK: the defproc obtains the Control Manager's internal state via the Tool Locator's public `GetWAP` plus a HARD-CODED work-area offset ($4E), never a documented accessor or added message field. Correctness is COUPLED to the Control Manager's private DP layout for that GS/OS version. [channel: internal (cross-toolset state read)]
- WAP-ON-STACK ALIASED AS DP: GetWAP's returned long is not stored — DP is retargeted to SP (`tsc; tcd`) so `[1],y` dereferences the foreign work area in place; DP is restored (`pld`) and the slot popped (`plx; plx`), leaving the stack balanced. [channel: internal]
- SIGN-BIT STATE TEST: the fetched Active word is classified purely by its high bit (`tax; bpl`) — active leaves the drawn result untouched, inactive triggers `DimMyRectangle` to overlay the dim. [channel: side-effect (conditional dim redraw)]
- VISIBILITY-GUARDED: the entire draw-and-peek path is skipped when the control's `ctlFlag` invisible bit ($0080) is set (falls to `doNothing`), so an off-screen pop-up neither redraws nor peeks. [channel: internal]

## IMPROVEMENT
none

## EVIDENCE
`popupproc.asm` (GS/OS Menu Manager) `do_newValue` PROC: invisible-flag early-out `ldy #ctlFlag; lda [<ctlPtr],y; bit #$0080; bne doNothing`; the draw path `jsr SetNewMenuBar` / `jsr SetupColorTable` / `ldx #$FFFF; jsr DrawResult`; the "Skankified 7-Dec-91 DAL" peek block `phd / pha / pha / pea 0 / pea $10 / _GetWAP / tsc / tcd / ldy #$004E / lda [1],y / plx / plx / pld / tax / bpl @noDim / jsr DimMyRectangle`; the in-source comments "get Control Manager direct page", "offset to Active flag", and "grab value from Control Manager workspace"; the `import DimMyRectangle` (7-Dec-91 DAL). The CDEF dispatch table proves this is the Control-Manager-invoked NewValue handler: `DC.W do_newvalue  9 New value.`. Source-verified against the GS/OS 6.0.1 source (CR-terminated; label-anchored, not line-anchored).

## PROVENANCE
GS/OS 6.0.1 Menu Manager (pop-up control defproc, `popupproc.asm`) introspecting the Control Manager ($10) via the Tool Locator `GetWAP` service. Apple 1988-92 (the dim-state peek was added 7-Dec-91, DAL). Cross-refs: the Control Manager work-area layout (private offset $4E = Active flag), the Tool Locator `GetWAP` work-area-pointer service.
