# prim.graphics.saveunder_cursor — CANONICAL SPEC (software cursor: pre-shifted phases + save-under + draw-shield)

**CANONICAL PRIMITIVE:** `prim.graphics.saveunder_cursor`
**TAGS:** `{level: structural, form: spec-only}`  **DOMAIN:** `graphics/`

> MODE-S distillation of GS/OS 6.0.1 QuickDraw II cursor.asm (InitCursor/ShiftStuff/ShiftOne/ShieldCursor/
> UpdateCursor/RefreshCursor + the Arrow320/Arrow640 data + the scan-line-interrupt vector). Owned-redrawn. The
> software-sprite cursor: a small image composited over the framebuffer with save-under (restore the pixels it
> covered) + shield (un-draw when a QD draw overlaps it). NET-NEW. Consumes word_pixel_shift (pre-shift) +
> shifted_slice_blit (the draw). THE zero-latency software cursor, independent of any hardware cursor.

## ALGORITHM (language-neutral, owned-redrawn)

1. **Pre-shift the cursor + mask** (ShiftStuff/ShiftOne): for a cursor that can land at any sub-word pixel offset,
   pre-render ALL shift phases at init (8 phases for 320, 16 for 640 — one per word_pixel_shift distance), so
   drawing at any X is a straight blit of the already-aligned phase rather than a per-draw shift. Each phase is a
   shifted copy of both the cursor image AND its mask.
2. **Save-under**: before drawing the cursor at (x,y), copy the destination pixels it will cover into a save buffer
   (SaveHandle). When the cursor moves or is hidden, restore those pixels from the save buffer — so the cursor
   leaves no trace.
3. **Draw**: blit the correct pre-shifted phase through its mask (cursor-AND-mask OR background-AND-NOT-mask) at
   the word-aligned position + phase.
4. **Shield** (ShieldCursor): when a QD draw is about to touch a rect that OVERLAPS the cursor, the cursor is first
   un-drawn (restored from save-under), the draw proceeds, then the cursor is re-drawn (save-under re-taken). This
   keeps the cursor "above" all drawing without the draw kernels knowing about it. The orchestrator/line/oval
   paths call ShieldCursor with the min-rect.
5. **Scan-line-interrupt redraw** (UpdateCursor): the cursor follow-the-mouse is driven off the scan-line
   interrupt vector (saved as OldScanInt, restored on shutdown) so the cursor tracks the mouse with low latency
   independent of the app's draw loop. UpdateCursor/RefreshCursor mark the cursor dirty/needs-redraw under
   interrupt control (the Feb-91 change killed an undraw-even-when-not-visible race by marking state correctly).

## DATA MODEL

CursorMode (320/640), CurHeight/CurWidth, the pre-shifted phase tables (CursorPtr1[]/MaskPtr1[]), SaveHandle (the
save-under buffer), CursorStart (the live position), HowFarToShift (the current phase), OldScanInt (the saved
interrupt vector), UseInterrupts flag, Arrow320/Arrow640 (the default arrow bitmap+mask). Shielding uses the min
draw rect.

## INVARIANTS

- The number of pre-shift phases = the word_pixel_shift distance count for the mode (8 for 320, 16 for 640) — a
  full word's worth of sub-positions; drawing snaps to (word, phase).
- Save-under is symmetric: every draw of the cursor saves first; every move/hide restores the saved pixels
  EXACTLY (the cursor must be transparent to the framebuffer state).
- Shield un-draws BEFORE and re-draws AFTER any overlapping QD draw — the cursor is logically above all drawing;
  failing to shield leaves cursor pixels baked into the drawn content (a classic artifact).
- The scan-line interrupt vector is saved on init and RESTORED on shutdown (CursorShutDown) — not restoring it
  leaves a dangling interrupt handler (a crash on the next IRQ).
- LockSaveHandle relies on the lock bit living in the word immediately after the handle's pointer (a MM handle
  layout dependency — the mm_handle_model link).

## EVIDENCE

cursor.asm: ShiftStuff loops 8 (320) or 16 (640) phases calling DoPair->ShiftOne (which uses HowFarToShift + the
shift subroutines) to pre-render cursor+mask; the SaveHandle save/restore; ShieldCursor; UpdateCursor/RefreshCursor
the interrupt-driven redraw; OldScanInt save/SetVector restore on shutdown; LockSaveHandle "Relies on fact that
lock bit is kept in word immediately after pointer." Change-log (top): cursor undraw-when-not-visible fix, shield
for shadowed screen.

## PROVENANCE

GS/OS 6.0.1 QuickDraw II cursor.asm — QuickDraw II team (cursor uses the CORE.GLOBALS1 layout; midi=0 build flag).
(c) Apple 1985-1991. occ. 1. MODE-S; no Apple code copied.

## IMPL (LAYER 2) — spec-only; cciigs/asm hybrid on demand

The pre-shift + save-under are asm-worthy; the shield bracketing is C. spec-only first.
