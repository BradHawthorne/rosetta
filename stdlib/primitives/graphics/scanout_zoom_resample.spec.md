# prim.graphics.scanout_zoom_resample -- CANONICAL SPEC (table-driven integer-power screen-pixel magnifier)

**CANONICAL PRIMITIVE:** `prim.graphics.scanout_zoom_resample`
**TAGS:** `{level: kernel, form: asm}`  **DOMAIN:** `graphics/`

> MODE-S source-input distillation of the GS/OS 6.0.1 CloseView GS magnifier (Don J. Brady, 1989-91). Owned-redrawn.
> Magnify a Super-Hi-Res source region by an integer power P in {2,3,4,6,8,12} from a source raster to the live
> scanout raster, WITHOUT a per-pixel multiply: each source byte indexes a precomputed expansion LUT whose entry
> already holds the P-wide horizontal pixel replication, and each expanded scan-line is stored into P consecutive
> destination lines for the vertical replication. The inner loop is hand-unrolled per power for speed.

## ALGORITHM (language-neutral, owned-redrawn)

1. CHOOSE the power-specific path. powerIndex = (P-2)*2 indexes three parallel tables: realBytes = 160*P (the
   destination bytes per source line, = bytesPerLine x P), lines = srcLines/P (full destination lines from the
   source height), extra = srcLines - lines*P (the round-off remainder for powers that do not divide the height
   evenly, e.g. 3,6,12). A jump table (ExpandRoutines[powerIndex]) selects the unrolled expander for P.
2. EXPAND-HORIZONTAL: for each source byte b on a line, index the LUT (table base + b*entryStride + a 320/640
   mode switch), and STORE the LUT entry's P horizontal replicas into a line buffer. The LUT entry layout is
   P pixel-bytes wide (entryStride = 16 for the nx tables, 2 for the 2x special-case word table); the unrolled
   macro emits exactly the stores for that P (2 stores for 4x, 3 for 6x, ... ) reading Table+0/+2/+4/... per P.
3. EDGE-CLIP: when the source spans the right screen edge (edgeFlag), zero the trailing pixel-bytes of the line
   buffer so the magnified image does not bleed past the physical width.
4. STORE-VERTICAL: copy the finished line buffer into P consecutive destination scan-lines (the _CopyLine macro
   stores the same word to RealScreen+offset+lineBytes*0..P-1), then advance the destination by realBytes.
5. TAIL: after `lines` full lines, draw `extra` partial lines (UpdateExtraLine: re-run the expander but write only
   the remainder lines) so a non-evenly-dividing power still fills the whole region.
6. The 2x case is special-cased (UpdateScreen2x): the LUT is a flat word table (one source byte -> one expanded
   word), the inner loop writes two lines at a time, costed at 32 cycles per destination word.

## DATA MODEL

- Source raster: a linear SHR-shaped buffer, 160 bytes/line, byte = two 4bpp (320) or four 2bpp (640) pixels.
- Destination raster: the live scanout, 160 bytes/line (RealScreen), addressed in its own bank.
- Expansion LUT (`Table`): 256 entries x 16 bytes (nx) or 256 x 2 bytes (2x); entry[b] = the P-wide replication of
   source byte b for the current mode/power, pre-built by `byte_expand_lut`. A `switch` offset (sizeOfTable) flips
   between a full-color table and a 2-bit-pixel table for 640-mode menu-bar handling.
- Per-power tables: LineBytes[]=160*P, LineCounts[]=srcLines/P, ExtraLines[]=remainder, ExpandRoutines[]=the jump.

## INVARIANTS

- I1: NO per-pixel multiply -- all horizontal scaling is a LUT lookup, all vertical scaling is store-replication.
- I2: realBytes = 160*P EXACTLY; a destination line stride mismatch corrupts the raster. (oracle: side-effect/raster-hash)
- I3: lines*P + extra == srcLines (the tail handler MUST cover the remainder or the bottom rows go unfilled).
- I4: the LUT entryStride matches the table kind (16 for nx, 2 for the 2x word table); reading the wrong stride
   smears color. (oracle: output/raster-hash)
- I5: edge-clip zeroes only the off-screen trailing bytes, never an in-bounds pixel. (oracle: output)
- I6: the destination bank is set (DBR=$E1 for the real screen) for the duration; the loop assumes it. (unchecked: it
   is a caller-established machine-state precondition, asserted by construction at entry, not observable per-call)
- I7 (bug-fix-encoded, BRC#65723): the 12x cursor width is special-cased so an over-wide magnified cursor does not
   make the view oscillate -- a width clamp the general path lacked. (oracle: output, the 12x width-clamp vector)

## EVIDENCE

The per-power unrolled macros (_ExpandLine3x..12x, _expand2x.._expand12x, loop12x) are all the SAME technique with P
as the only parameter -- the replicated-architecture pattern (one resample x 6 powers = ONE primitive). The 2x
special-case + the cycle comment ('32 cycles per real screen word, 2560 cycles/line') confirm this is a hand-tuned
realtime kernel. The ReleaseNotes BRC#65723/BRC#68609 dated fixes give I7 + the centering clamp.

## PROVENANCE

GS/OS 6.0.1 CloseView GS Core.aii (Don J. Brady, 1989-1991). (C) Apple 1989-1992. occ. 1 (FOUNDING). MODE-S; owned-redrawn.
