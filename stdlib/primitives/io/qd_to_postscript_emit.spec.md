# prim.io.qd_to_postscript_emit — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.io.qd_to_postscript_emit`
**TAGS:** `{level: manager, form: spec-only}`  **DOMAIN:** `io/`

> MODE-S owned-redrawn distillation (GS/OS 6.0.1). No Apple code copied.

## ALGORITHM
Instead of rasterizing, the LaserWriter driver: (1) DOWNLOADS a built-in PostScript dictionary (prepfile.asm, sent once per document, replacing the Mac LaserPrep) defining the QD-op PS procedures + a product-check. (2) Installs a Pixel bottleproc + uses PPToPort so QD routes drawing through it; each QD op is TRANSLATED to PostScript text appended to a write buffer (AddStrToWBuff accumulates PS strings; addacc converts a numeric to PS-ASCII; coordinates via MoveTo/addCoordinate). (3) Bitmap fonts that have no PS equivalent are DOWNLOADED as PS images (MakeBMFont builds a PS bitmap-font from the glyph images; DownLoadFile streams a PS file to the printer). (4) Encapsulated-PostScript PicComments are passed through verbatim. (5) The whole PS stream is written over PAP (WriteLaser/the AppleTalk port driver), optionally redirected to a disk file (Command-F -> PostScript.GS). (6) Spooler QUERIES (printer-specs, font-list) are canned PS sent as query comments.

## DATA MODEL
the PS write buffer (WBuff, accumulated then flushed via WriteLaser), the built-in PS dictionary (prepfile, a set of PS procedure definitions), the bitmap-font PS-image structures (MakeBMFont), the PAP connection (via the AppleTalk port driver). The PS is ASCII text.

## INVARIANTS
- The PS dictionary is downloaded ONCE per document (OpenDocHeader) before any page - the per-op PS procedures depend on it.
- QD ops are translated to PS TEXT (commands), not pixels - the printer's RIP rasterizes; the driver emits a page DESCRIPTION.
- A QD bitmap font with no PS font is downloaded as a PS IMAGE font (MakeBMFont) - the fallback for non-PS glyphs.
- Numeric coordinates are emitted as PS ASCII (addacc) - the stream is human-readable PostScript (hence the Command-F file-redirect is meaningful).
- Encapsulated-PostScript PicComments pass through VERBATIM (the app can inject raw PS) - the driver is a PS pass-through for EPS.
- The PS stream goes over PAP (the AppleTalk port driver) - the LW is AppleTalk-only; the port driver's async-write timeout protects against a hung printer.
- Spooler interop: printer-specs + font-list queries are canned PS sent as comments so a spooler can introspect (the 6.0.1 query-comment additions).

## EVIDENCE
LW/lw.asm: SetStdProcs/SetGrafProcs + Pixel proc + _PPToPort, AddStrToWBuff/addacc/MoveTo/addCoordinate (the PS accumulator), OpenDocHeader (download the dict), MakeBMFont/DownLoadFile (bitmap-font-as-PS-image), the encapsulated-PostScript PicComment handlers, the Command-F PostScript.GS redirect, the printer-specs/font-list query comments; LW/prepfile.asm (the built-in PS dictionary); LW/gs.dict + LW/laserwriter (the PS dictionary data).

## PROVENANCE
GS/OS 6.0.1 PrinterDrivers LW/lw.asm + prepfile.asm (Luc Barthelet/VersionSoft orig 1986; Suki Lee rewrite 1987; ...1993, (c) Apple). The PDL-emit root. occ.1 (LW is the only PDL driver).
