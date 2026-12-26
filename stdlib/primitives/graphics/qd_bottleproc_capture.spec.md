# prim.graphics.qd_bottleproc_capture — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.graphics.qd_bottleproc_capture`
**TAGS:** `{level: structural, form: spec-only}`  **DOMAIN:** `graphics/`

> MODE-S owned-redrawn distillation (GS/OS 6.0.1). No Apple code copied.

## ALGORITHM
QuickDraw routes every drawing operation through a BOTTLENECK procedure pointer held in the grafport's grafProcs table (StdText, StdLine, StdRect, StdRRect, StdOval, StdArc, StdPoly, StdRgn, StdPixels=Pixel/CopyBits, StdComment=PicComment, StdTxMeas, StdGetPic, StdPutPic). To capture/redirect: SetStdProcs(table) to fill it with the defaults, then OVERWRITE the specific entries you want (e.g. PutPic to capture the picture definition into the spooler; PutText to handle draft text directly; GetPic to replay the spooled picture; PicComment to honor SCB/CLUT modulation; Pixel to route per-pixel to the printer), then SetGrafProcs(table) to install it on the current port. Now every matching QD call the app makes calls YOUR proc instead of the default - the app draws normally, the driver captures/redirects transparently. The LaserWriter uses the same model to capture QD and EMIT PostScript (Pixel proc + PPToPort).

## DATA MODEL
the grafProcs table ($38 bytes of proc pointers in the modern drivers; ostdGetPic/ostdComment/ostdText/etc offsets); the grafport's grafProcs field pointing at it. Each entry is a long proc pointer; the convention is to push proc-1 (the RTS-address bias).

## INVARIANTS
- SetStdProcs FIRST (fill with defaults), THEN overwrite the specific entries, THEN SetGrafProcs (install) - so unoverwritten ops still draw normally.
- The proc pointer is stored as proc-1 (the standard QD bottleproc bias for the rts/rtl dispatch).
- A capture bottleproc may CONSUME the operation (record it, draw nothing) or TEE it (record AND draw) - the spool PutPic records, the draft PutText draws.
- PicComment is the modulation channel: an app's PicComment during DrawPicture can change the SCB list / CLUT mid-page (the imager honors it) - the bottleproc is how the driver sees it.
- The interception is per-PORT (the grafProcs live in the grafport) - swapping the port swaps the interception; restoring the app's port restores normal drawing.
- This is LOOK-ONLY-by-construction for the capture case: the app's semantic draw state is unchanged; only the OUTPUT target is redirected (the GS/OS-native precedent for the ADR-0007 draw-only skin bridge).

## EVIDENCE
LQ/printloop.aii OpenPage (OpPaSetPutPicProc/OpPaSetDraftProc + SetStdProcs/SetGrafProcs into OpPaQDProcs), PicFile (the GetPic/PicComment install for replay, ostdGetPic/ostdComment offsets), the 'app will do drawing commands now which will call bottleprocs' comment; LW/lw.asm (SetStdProcs/SetGrafProcs + the Pixel proc at ProcsTable+$20 + _PPToPort to emit PostScript).

## PROVENANCE
GS/OS 6.0.1 PrinterDrivers LQ/printloop.aii + LW/lw.asm (Ben Koning; Luc Barthelet/Suki Lee, (c)1986-92 Apple). The QD-draw-interception root; the GS/OS-native precedent for the ADR-0007 draw-proc skin bridge. occ.5 (every spool driver + LW).
