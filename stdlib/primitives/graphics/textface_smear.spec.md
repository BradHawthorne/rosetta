## CANDIDATE 7 — `prim.graphics.textface_smear` (the text style-mod smear/burn engine)

- **{level, form}**: `kernel` / `spec-only` first (`graphics/textface_smear.spec.md`; asm on demand).
- **5-way**: UNIQUE (founding). Niche but a genuine reusable raster technique.

### LAYER-1 — CANONICAL SPEC

**ALGORITHM.** Apply BOLD / ITALIC / UNDERLINE / OUTLINE / SHADOW to a rendered text run held in a text
buffer (TB1), producing the styled version in secondary buffers (TB2/TB3). Each face is a raster SMEAR:
- **Bold**: smear the image right by 1 (OR shifted copy).
- **Italic**: DELEGATED to `prim.graphics.raster_shear_italic` (the canonical owner of the DoItalic shear) —
  a per-row horizontal 8.8 shear (`italicShift` seeded at ascent/4, decremented by `italicDelta`=1/4 per row;
  positive shifts move right, negative add 16 and run backward; 0-15px/row cap; ascent/descent capped at 64,
  driving the same vShiftStay/vShiftOut pair as the blit). This face just invokes that engine; see it for the
  full shear algorithm rather than re-owning the description here.
- **Outline**: left-right smear into TB2, then up-down smear, then BURN (`smeared eor original` = the
  hollow outline). Special "only one word" / "only one row" cases isolated (OOWOutline).
- **Shadow**: smear left-1/right-2 into TB3, then up1-down1 smear, then smear-down-and-burn (a 3-buffer
  pipeline). Extents synched to pens so every touched word is overwritten (no buffer-clear needed).
- **Underline**: extend to word boundaries then mask the troublesome extra extents in the first/last words
  via leftBitMask/rightBitMask; PreUlinePatch decides if underlining applies at all (descent<2 ⇒ skip;
  utter-null char ⇒ skip).
The bounds (`nStyleExtents`/StyleExtents) are adjusted to reflect the style growth BEFORE the pixels are
touched (ascent/descent/extent deltas per face), and chHeight is grown after.

**DATA MODEL.** Operates on text-buffer rows (`bufPtr`, `bufRowBytes`, `tbRowPtr`), `leftExtent`/
`rightExtent` (pixel span), ascent/descent/chHeight, `txFace` bit flags (bold/ital/uline/oline/shadow).
TB2Handle/TB3Handle = the secondary buffers (allocated in PGetTB2Handle, sized in PSetTB2 with shadow/
outline slop, disposed in DisposeTB2).

**INVARIANTS.**
1. The style-mod order (bold→italic→underline→outline→shadow, so underline sits inside outline/shadow
   correctly — the 4/6/87 rewrite reason) is SEQUENCED by the orchestrator
   `prim.graphics.face_transform_pipeline`; this kernel supplies the per-face smear/burn transforms that
   pipeline drives and no longer owns the ordering/gating itself (dedup cede — see that primitive).
2. Extents are adjusted before pixel smear; chHeight grown after (so the buffer sizing is right).
3. Shift amount limited to 0-15 pixels (the `#last4Bits` not `#lowByte` fix, 7/7/87) and rounded toward 0
   for both signs (the negative-shift round-off fix).
4. Outline/shadow need TB2/TB3 sized with slop (+2 rows outline, ×3 shadow) — PSetTB2 invariant.
5. The text vectors (StdText/StdTxMeas/StdTxBnds/SetUpFontInfo/SetTB/ResetTB/StyleText/GetTextHandle/
   CleanUpBuffer/StyleExtents/DoUnderline/GetFntInf) are REDIRECTED by SetupTextVectors and RESTORED by
   RestoreTextVectors (the same reversible-overlay mechanism as the picture recorder) + a GetFontInfo
   tool-pointer-table kludge for ROM version $01xx.

**EVIDENCE.** faces.asm (Bennet Marks + Steven Glass), the italic/outline/shadow algorithm prose IS in the
file headers; the smear-and-burn is read directly. Dated fixes 7/7/87 (shift limits/rounding), 4/6/87
(style order rewrite), 3/4/87 (PreUlinePatch null-char + outline-clip).

## PROVENANCE

**PROVENANCE.** QDAux Faces (Bennet Marks, Steven Glass), Apple 1986-1989. occ. 1.
