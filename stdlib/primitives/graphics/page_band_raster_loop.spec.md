# prim.graphics.page_band_raster_loop — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.graphics.page_band_raster_loop`
**TAGS:** `{level: manager, form: spec-only}`  **DOMAIN:** `graphics/`

> MODE-S owned-redrawn distillation (GS/OS 6.0.1). No Apple code copied.

## ALGORITHM
(1) NEGOTIATE the band buffer: start at the full imaging size; while the band buffer won't fit free memory, HALVE the band dimension (Y for portrait, X for landscape) and ALIGN it to a multiple of 24 (the print-head pin count) so each band maps to whole head passes; retry NewHandle(locked/fixed) until it fits. (2) GROW QD's clip buffers (SaveBufDims/SetBufDims) to handle the oversize off-screen bitmap (the screen-default buffers are too small). (3) Build the band grafport: SetPortLoc(bandLocInfo), SetPortRect/ClipRect/SetRectRgn to the band bounds, install GetPic/PicComment bottleprocs (SetStdProcs+SetGrafProcs) so the spooled picture replays. (4) Compute #band-passes = ceil(imagingSize / bandSize) (UDivide, +1 on remainder, the remainder is the short last band). (5) NEST page x copy x band: for each band, EraseRect-to-white, copy the screen CLUT + capture the port SCB list (both PicComment-modifiable), translate destRect UP by (band-1)*bandSize, DrawPicture (the bottleprocs/PicComments fire HERE, clipped to the band), then call the imager on the band pixmap. (6) Adjust the LAST band to its short height before imaging, restore after.

## DATA MODEL
the band LocInfo {pixPtr, rowBytes, boundsRect}, the band grafport, the spooled picture (the spool stream), the print STATUS record {iTotPages,iTotCopies,iTotBands,iCurPage/Copy/Band,fPgDirty}, PiFiLastBandHeight (the short last band), the SCB list (one byte per scanline), the screen CLUT (512 bytes = 16 palettes).

## INVARIANTS
- The band dimension is ALWAYS aligned to a multiple of 24 (the head pin count) - so a band is a whole number of head passes (the align-to-24 after each halve).
- Band sizing is memory-ADAPTIVE: the largest band that fits is used (halve-and-retry), trading band count for memory - a graceful-degradation, never a hard fail until the smallest band won't fit (then memFull $0201).
- QD's clip buffers MUST be grown (SetBufDims) before DrawPicture into the oversize off-screen bitmap, and restored after (RestoreBufDims) - else QD clips wrong.
- Each band re-replays the SAME spooled picture from the spool MARK (SpoolReturnToMarkGet) with a different destRect translation - the picture is recorded once, replayed N times, one slice visible per pass.
- The band buffer is erased to white before each DrawPicture (ink is additive; a band starts blank).
- PicComments during DrawPicture may modify the SCB list and CLUT (the per-scanline mode + palette) - the imager honors them, so a picture can change color depth mid-page.
- The last band is adjusted to its true (short) height just before imaging and restored after - the buffer stays full-size, only the imaged rect shrinks.

## EVIDENCE
LQ/printloop.aii PicFile: PiFiTrySmallerBand (lsr + align-mult-24 + NewHandle retry), SaveBufDims/SetBufDims grow, SetPortLoc/SetPortRect/ClipRect/SetRectRgn, SetStdProcs/SetGrafProcs GetPic/PicComment install, PiFiCalcBandPasses (UDivide ceil + remainder->PiFiLastBandHeight), the page/copy/band nest (PiFiPrintOneMorePage/Copy/Band), PiFiClearBandBuff EraseRect, the $E19E00 screen-CLUT BlockMove + the portSCB fill, PiFiCalcOffset (destRect -= band*bandsize), _DrawPicture 'BOTTLEPROCS/PICCOMMENTS RUN NOW', PiFiAdjBand last-band shrink, the PiFiImagerCall.

## PROVENANCE
GS/OS 6.0.1 PrinterDrivers LQ/printloop.aii (Ben Koning, (c)1989 Apple). The memory-bounded page-band raster root; the IW/hld.asm rBand model is the older sibling. occ.6 (all raster drivers band the page).
