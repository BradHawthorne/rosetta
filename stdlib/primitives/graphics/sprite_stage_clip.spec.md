# prim.graphics.sprite_stage_clip - CANONICAL SPEC (kernel / sprite clip + edge events)

TAGS: {level: kernel, form: spec-only}  DOMAIN: graphics/

OWNED - NO APPLE CODE COPIED.

## ALGORITHM (language-neutral)
Clip a sprite's draw rectangle to a 'stage' rectangle while REPORTING which edges it hit, so the same pass that prevents an out-of-bounds blit also drives game logic (bounce/wrap/despawn). For the sprite's top/left/bottom/right: if it is beyond the stage on an axis, either fully reject (set the 'fully offstage' sentinel and skip the draw) or clamp the coordinate/extent to the stage edge and OR a per-edge HIT bit into a flags word (bit0 top, bit1 left, bit2 bottom, bit3 right, bit15 fully offstage). When the RIGHT edge is trimmed to an odd pixel, the width is snapped back to an even WORD count (and the left nudged) so the word-granular blitter stays aligned. The flags word is returned to the caller (and stored as the actor's collision/exception input).

## DATA MODEL
- INPUT: the sprite rect (from the actor record: x,y,width,height) + the stage rect (StageRect top/left/bottom/right).
- a flags word on the stack accumulating the per-edge hits.
- OUTPUT: a clamped rect (possibly width/x-adjusted to word alignment) + the flags word; or the offstage sentinel ($F000-class) and no draw.
- width is in bytes/words; the snap keeps it even (the razor copies words).

## INVARIANTS
- CLAMP, DON'T CRASH: a partly-offstage sprite is clamped to the stage and still drawn (the visible part); only a fully-offstage sprite is skipped -- the blitter is never handed an out-of-bounds rect.
- EVERY EDGE IS A FLAG: each clamped edge sets its bit; the flags word is the event the actor's script/collision uses (a wall-hit is data, not a special case).
- RIGHT-TRIM PRESERVES WORD ALIGNMENT: trimming the right edge to an odd pixel forces an extra byte on the left + an even word width, so the word-store blitter never writes a partial word past the stage.
- THE OFFSTAGE SENTINEL SHORT-CIRCUITS: a sprite wholly outside the stage returns the offstage flag immediately with no geometry work and no draw.
- COLLISION RECT SHARES THE GEOMETRY: GetCharRects builds the actor's collision box from the same per-phase offset/size bytes, so the clip rect and the collide rect are consistent.

## EVIDENCE
DoBlitCharSq (Glib): `lda CYPosOff cmp StageRectBottom bge @Offstage`; `cmp StageRectTop bge @cYPosOffOK` else `ora #$0001` (top hit) + clamp to StageRectTop; the height-vs-bottom `ora #$0004`; the X side `ora #$0002` (left) / `ora #$0008` (right) with the StageRightLeft clamp; the odd-pixel right-trim doing `lsr/adc #0/dec cXPosOff/dec cXPosOff/inc CWidthOff` to re-even the width; `@Offstage lda #$F000 rts`. GetCharRects builds CurRects.{h1,v1,h2,v2} from the phase's CCoLInfo offset/size bytes.

## PROVENANCE
GS/OS 6.0.1 Animation Toolset Tool#037 Glib.aii DoBlitCharSq (clip added 11/30/90, stage-collision 12/3/90) + GetCharRects -- Jim Mensch (Two Guys and a Cabbage), Apple 1990. (c) Apple 1988-1993. occ. 1. Behavior understanding; no Apple code copied.
