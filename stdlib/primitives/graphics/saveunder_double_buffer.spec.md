# prim.graphics.saveunder_double_buffer - CANONICAL SPEC (structural / SHR compositing)

TAGS: {level: structural, form: spec-only}  DOMAIN: graphics/

OWNED - NO APPLE CODE COPIED.

## ALGORITHM (language-neutral)
Flicker-free sprite compositing over a static background on the IIgs SHR screen using the SHADOW hardware as a free second buffer. At scene start, capture the current SHR framebuffer ($E1/2000, $7D00 bytes) into an off-screen SAVE-UNDER area, and seed a WORK copy in the shadowed bank-1 screen ($01/2000). Each frame: (1) ShadowOff (decouple bank 1 from the live $E1 screen so the in-progress frame is invisible); (2) ERASE each moving actor by copying its dirty rectangle back from the SAVE-UNDER into the work screen (restoring the background under it); (3) DRAW each actor into the work screen; (4) ShadowOn (the shadow hardware copies the now-complete bank-1 frame to the live $E1 SHR screen in one step). The viewer never sees a partially-drawn frame -- the shadow toggle is the page-flip.

A whole-screen REFRESH restores the entire background (e.g. after a non-animated overlay); a FADE-IN reveals the background by a strided (coprime-step) scan so the copy order dissolves rather than wipes.

## DATA MODEL
- SAVE-UNDER: a fixed off-screen buffer (MyBackSaveArea, $8000 bytes) holding the pristine background.
- WORK SCREEN: the shadowed bank-1 SHR image ($01/2000); the LIVE screen = $E1/2000; the shadow register ($E0C035 bit 3) couples them.
- per-actor dirty rect (x,y,width,height) drives the erase-from-save-under and the redraw region.
- the ShadowOff/ShadowOn bracket = the frame's begin/commit.

## INVARIANTS
- THE SHADOW TOGGLE IS THE PAGE FLIP: all drawing happens with shadowing OFF (bank 1 only); enabling shadowing publishes the whole frame atomically -> no tearing, no flicker, no explicit double-buffer copy of the full screen.
- ERASE IS SAVE-UNDER RESTORE, NOT CLEAR: a moving actor's old position is repaired by copying the BACKGROUND rect back, so static scenery survives untouched and only the dirty rects are re-drawn each frame.
- THE SAVE-UNDER IS PRISTINE: the background buffer is captured once at scene start (or refreshed deliberately) and never written by actor draws, so it is always a clean source.
- DIRTY-RECT BOUNDED COST: per frame the work = sum of the active actors' rects (erase + draw), not the whole screen -- the same dirty-region discipline a modern compositor uses.
- BANK DISCIPLINE: draws target bank 1 ($01) with DBR set; the live screen is $E1; the two are only ever joined by the shadow hardware, never by a direct cross-bank blit during a frame.

## EVIDENCE
StartAnim/StartScene (Glib): _GetAddress for the scan-line table, _BlockMove $E12000->MyBackSaveArea ($7D00) then _ShadowOff / _BlockMove MyBackSaveArea->$012000 / _ShadowOn (seed the work screen). DoAnimate: _ShadowOff ; DoEraseKilled/DoEraseAll (copy each rect from MyBackSaveArea-$2000 indexed) ; DoAnim1 (draw) ; DoBlitGroovy ; _ShadowOn. RefreshBack _BlockMove MyBackSaveArea->$012000 ($7D00). FadeInBack steps by FadeFactor=73 (coprime to $7D00) modular-wrapping for a dissolve. The DoEraseRazor sources `MyBackSaveArea-$2000,x`.

## PROVENANCE
GS/OS 6.0.1 Animation Toolset Tool#037 Glib.aii (StartAnim/StartScene/DoAnimate/RefreshBack/FadeInBack) -- Jim Mensch + Steve Williamson, Apple 1990. (c) Apple 1988-1993. occ. 1 (cross-ref saveunder_cursor). Behavior understanding; no Apple code copied.
