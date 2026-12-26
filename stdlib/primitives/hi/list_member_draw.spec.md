# prim.hi.list_member_draw — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.hi.list_member_draw`
**TAGS:** `{level: hi-behavior, form: spec-only}`  **DOMAIN:** `hi/`

> MODE-S owned-redrawn distillation (GS/OS 6.0.1). No Apple code copied.

## ALGORITHM

The List Manager calls a member-draw proc per visible list member, passing the member's rect + member-record ptr (and runs in the LIST MANAGER's context, so the proc re-acquires its DP via GetWAP, same idiom as modal_filter_hook). Per member: (1) EraseRect the cell. (2) Deref the member record; if the app supplied a custom IconHook (and we're not in volume-list mode) hand off to it via a hand-built JSL-and-return trampoline (push a return-address sentinel ItemReturnHook-1, push the hook addr-1, rtl) so the hook draws and returns into our post-draw state logic. (3) Default draw: fetch the member's icon — GetSysIcon keyed by deviceID (volume mode) or by fileType+real auxType (file mode) — and DrawIcon at a metric computed left = rect.left + (mDrawHalfIf320 of the 640 offset) forced even, with a +1 dithering-parity correction derived from the GrafPort boundsRect.left being odd (so 640-mode dithered icons align). (4) Draw the member's pstring with DrawStringWidth (QDAux $1512) truncated to the available cell width (rect.right - pen). (5) POST-DRAW STATE PAINT (the ItemReturnHook rejoin point, shared with the hook path): if the member is MEM_DISABLE, also clear its MEM_SEL bit (a disabled item can NEVER be selected) and grey it by EraseRect through a 50% GreyMask pen ($AA55 checkerboard) bracketed by Get/SetPenMask; else if MEM_SEL, InvertRect the cell. (6) Tear down: collapse the scratch, shuffle the RTL down over freed locals, rtl.

## DATA MODEL

Stack frame: manager-supplied {CHandle, MemberPtr, RectPtr, RTL} on top; app scratch below {FgetPutCpy, TempDpPtr=GetWAP DP, oldmask:8, atempptr}. Member record (List-Mgr 5-byte members here): [len+string][deviceID-or-fileType word][auxType long][flags byte @ +4 with MEM_SEL $80 / MEM_DISABLE $40 / NOT_POSSIBLE $20]. GreyMask = dc.w $AA55 x4 (the 50% checkerboard pen).

## INVARIANTS

- Runs in the List Manager's context -> DP re-acquired via GetWAP($0017) (the modal_filter_hook reentrancy invariant, shared).
- A MEM_DISABLE member MUST have MEM_SEL force-cleared during draw (write-back to the member flags) — disabled-implies-never-selected is enforced AT DRAW, not just at click.
- The icon X must be forced EVEN and then +1-corrected when the window's boundsRect.left is odd in 640 mode, or dithering mis-aligns (26-Aug-91 / 15-Sep-91 DAL) — a hard pixel-parity invariant.
- All horizontal metrics are halved in 320 mode via mDrawHalfIf320 (which also returns carry-clear so an ADC can follow) — the proc is resolution-parametric, never two copies.
- The IconHook escape and the default path REJOIN at ItemReturnHook so the grey/select state paint happens regardless of who drew the glyph — the state semantics are owned by the seam, the glyph is delegable.
- Text is truncated to the cell width (DrawStringWidth $6000 'truncate on right') so long filenames never overflow the column.

## EVIDENCE

sf.asm MyDraw PROC (lines ~7833-8176): EraseRect; the IconHook trampoline (ItemReturnHook-1 / rtl); GetSysIcon (device vs file branch, real auxType passed 5-Oct-92 DAL); the even-force + odd-boundsRect dithering correction (26-Aug/15-Sep-91 DAL); DrawStringWidth via `ldx #$1512 / jsl $e10000` truncate; the ItemReturnHook state paint with MEM_DISABLE grey (GreyMask $AA55 + Get/SetPenMask) and MEM_SEL InvertRect; mDrawHalfIf320. The Dialogs.aii ListManagerRec points listDraw at MyDraw.

## PROVENANCE

GS/OS 6.0.1 StdFile sf.asm (MyDraw, mDrawHalfIf320) + Dialogs.aii (ListManagerRec.listDraw=MyDraw) — DAL (icons/auxType/dithering/grey), original 8/16/88 custom-draw. occ. 1 (cross-leg: feeds the defproc_dispatch DRAW family + popup_cdef_bridge).

---
