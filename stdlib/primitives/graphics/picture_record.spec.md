## CANDIDATE 6 — `prim.graphics.picture_record` (the QuickDraw Picture record/playback engine)

- **{level, form}**: `manager` / `spec-only` first (large; impl on demand). Artifact
  `graphics/picture_record.spec.md`. Folds in the slabs.asm + text.asm + pixel.asm playback halves.
- **5-way**: UNIQUE (founding). The picture format is a FROZEN interchange contract (Pict/$C1 / clipboard).

### LAYER-1 — CANONICAL SPEC

**ALGORITHM.** A **Picture** is a recorded list of QuickDraw drawing OPCODES that can be replayed (scaled)
into any port. Recording works by VECTOR INTERCEPTION: `QDAuxStartup` saves QD's bottleneck vectors
(StdComment, PutPictStuff, OpenPicture, ClosePicture, DrawPicture, KillPicture, StdGetPic, StdPutPic,
PicComment, StdPixels) at bank $E0 and installs Fake* forwarders (`OrigVectors` holds the originals;
`QDAuxShutdown` restores them) — so once a picture is OPEN, every QD primitive routes through a "wDraw*"
RECORDER that appends an opcode to the picture handle. **Opcode model (noun/verb)**: each shape opcode packs
a NOUN (high nibble: Line/Rect/RRect/Oval/Arc/Poly/Rgn/Text/Bits/Pixel) and a VERB (low 3 bits: frame/paint/
erase/invert/fill) + a "same-rect" bit (high bit of low nibble: if the rect equals the picture state's
TheRect, add 8 and OMIT the rect — a delta compression). Lines use a 2-bit sub-opcode (Long/LongFrom/Short/
ShortFrom) with signed 8-bit displacement compression. Text uses Long/dH/dV/dHdV position-delta compression
+ a real-long (word length) form. A **picture state record** (o_PicSave) tracks PnLoc/TheRect/OvSize/TxLoc/
font so deltas can be computed. **Playback** (`rDraw*` + `DrawPicture`) reads opcodes, `MapThisRect`/
`MapThisPt`/`ScaleThisPt` maps coords from the PicFrame to the destination PlayFrame (a `_FixRatio` scale),
and calls the real `o_Std*` bottleneck (`CallStdPlay`) to draw.

**Sub-techniques:** `PutPicWord/Byte/Long/Rect/Rgn` (the writer cursor, with same-as-last delta elision);
`GetPicWord/Byte/Long/Rect/Rgn` (the reader cursor); `MyEqualRgn` (region equality incl. the WideOpen/
OtherWideOpen ROM-version dual check); `CallPutPic/CallGetPic` (the handle-relative chunk copy).

**DATA MODEL.** Picture handle = `{picSize, picFrame:rect, opcode-stream}`. Picture state record on the
play/record direct page. Pixelmap opcode (wDrawPixel) saves only the USED sub-rect of the source pixelmap
(skips unused slices above/below + trims left/right bytes) — a record-time crop (the crop-serialize kernel
itself is distilled standalone as `prim.graphics.bitmap_crop_serialize`; see the EXCEPTION on the ORIGINAL
note below).

**INVARIANTS.**
1. The startup MUST save AND a matching shutdown MUST restore the 10 bottleneck vectors at bank $E0
   (additive, reversible — the picture recorder is a transparent overlay on QD).
2. Opcode same-rect / position-delta compression is loss-free (the reader reconstructs absolute coords from
   the state record).
3. DrawPicture must DISABLE FastPort features during playback (4-Jan-91 Lyons) and tolerate INVALID opcodes
   (`badOpcodeError $121F`, 10-Dec-90) rather than bombing.
4. Picture errors: picEmpty $1210, picAlreadyOpen $1211, pictureError $1212.
5. Fonts used in a picture must be left PURGEABLE after draw (18-Dec-87) and InstallFont guarded when the
   Font Manager is not loaded (5-May-88 Yee).
6. Text scale-justify (CompareRects/AdjustText): when PicFrame≠PlayFrame, recompute chExtra/spExtra via
   `FixRatio(wantWidth−txtWidth, txtLength)` and restore them after (the justification flag in fontFlags
   bit 3).

**EVIDENCE.** qdaux.asm (the vector save/install/restore + call table), slabs.asm (the noun/verb opcode
record/playback for line/rect/rrect/oval/arc/poly/rgn), text.asm (text record/playback + scale-justify),
pixel.asm (pixelmap record with crop). Dated fixes harvest INV 1-6.

## PROVENANCE

**PROVENANCE.** QDAux Pictures (Steven Glass, Bennet Marks, Art Cabral; text-justify Sue Dumont; fixes Dave
Lyons, Harry Yee, Gary Phipps, Ben Koning, Mensch), Apple 1986-1993. occ. 1; CROSS-SUBSYSTEM partner of the
ResourceMgr `typed_converter_registry` (both are "replay a recorded stream by op") and the QD bottleneck
model in `tb.qd`.
