# prim.hi.popup_cdef_bridge — CANONICAL SPEC (the PopUp CDEF that hosts a menu: control<->menu bridge)

**CANONICAL PRIMITIVE:** `prim.hi.popup_cdef_bridge`
**TAGS:** `{level: hi-behavior, form: spec-only}`  **DOMAIN:** `hi/`

> MODE-S source-input distillation of the GS/OS 6.0.1 PopUp control defproc popupproc.asm. Owned-redrawn.
> The worked example of a defproc that BRIDGES two managers (ControlMgr guts hosting a menu) — the ADR-0007
> COMPONENT model (guts=ControlMgr, hi=defproc-feed). Distinct from `prim.hi.mdef_dispatch` (the menu-side dispatch).

## ALGORITHM (language-neutral)

A pop-up menu is implemented as a CONTROL whose definition procedure (a CDEF) internally drives a menu. The CDEF is the standard Control-Manager defproc shape: stack frame [returnValue:long][ctlCode:word][ctlParam:long][theCtlHandle:long][rtl:3]; it saves DBR/DP, switches to its own DP carved out of the stack, dereferences and LOCKS the control handle (except for the recSize message which needs no record), then indexes an ActionTable by ctlCode (clamped to a max, unknown codes forced to a null-event handler) and jsr's the handler. On exit it stores the result into returnValue, unlocks the handle, slides the RTL address up over the popped params, and returns. The control record (PopUpCtlRecord) is deliberately shaped so its tail looks like a menu record (MenuRef/MenuEnd, a PopUpRect 'hot spot') — the control HOSTS a menu. The Menu Manager exposes this defproc address via GetPopUpDefProc, called indirectly through FakeGetPopUpDefProc (a thunk in a dynamic segment) so the defproc's address never appears in the static tool table.

## DATA MODEL

CDEF messages (ActionTable, 0..19): drawCtl=0, calcRect=1, testCtl=2, initCtl=3, dispose=4, ..., dragCtl=7, newValue=9, moveCtl=11, recSize=12, keyEvent=13, ..., windStateChange=19. PopUpCtlRecord = control header + MenuRef/MenuEnd + PopUpRect + ctlID/moreFlags/version/TitleWidth/Size. Pop-up flags: FType2PopUp, FDontHiliteTitle, FDontDrawTitle, FDontDrawResult, FInWindowOnly, FRightJustifyTitle/Result.

## INVARIANTS

- recSize is the ONE message that must NOT dereference the control handle (the record may not exist yet); every other message locks+derefs first.
- Unknown ctlCodes are forced to the null-event handler, not an error — the CDEF tolerates future Control-Manager messages additively.
- The control handle is LOCKED for the duration of a message and unlocked on exit (a relocation guard symmetric to the MDEF re-deref).
- GetPopUpDefProc is reached only via the FakeGetPopUpDefProc thunk in a dynamic segment (the defproc address is NOT in the tool table).

## EVIDENCE

popupproc.asm PopUpProc PROC: the stack-frame diagram, the recSize-skips-deref branch, the lock/unlock bracket, the ActionTable of 20 CDEF messages with do_nothing for reserved codes, the cmp #MaxMessages+1 clamp. menumgr.asm FakeGetPopUpDefProc (jml GetPopUpDefProc) + the Makefile placing PopUpProc in -lseg:dynamic.

## PROVENANCE

GS/OS 6.0.1 PopUp control defproc — Harry Yee (1988-89 full CDEF); Steven Glass (15-May-89 FakeGetPopUpDefProc dynamic-segment thunk); DAL (1990 self-mod color refs). occ. 1. MODE-S; no Apple code copied.

## IMPL (LAYER 2) — ON DEMAND

spec-only; a cciigs-C CDEF on demand. The skin intercepts drawCtl(0) ONLY and tail-calls the genuine CDEF for testCtl/newValue/etc.

---
