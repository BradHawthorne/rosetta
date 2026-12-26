# prim.graphics.clip_remap_intersect_rebuild — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.graphics.clip_remap_intersect_rebuild`
**TAGS:** `{level: manager, form: spec-only}`  **DOMAIN:** `graphics/`

> Owned-redrawn distillation (GS/OS 6.0.1 QuickDraw Auxiliary, DrawPicture playback). No Apple code copied.
> ROLE: The picture-playback effective-clip rebuild engine. When a recorded QuickDraw opcode stream is replayed into a destination rect, two coordinate frames are live at once: `FromRect` (the picture's own frame = SOURCE space) and `ToRect` (the caller's destination rect). The port's live clipRgn must therefore be RE-DERIVED every time either the recorded clip changes (a clip opcode) or the source-frame origin shifts (an origin opcode). The engine holds two persistent regions — `TheClip` (the current master clip, kept in SOURCE coordinates) and `UserClip` (a one-time snapshot of the caller's port clip) — and treats the port's clipRgn as a purely DERIVED value: `map(TheClip : FromRect→ToRect) ∩ UserClip`, in DEST coordinates. Recompute-on-change, single-sourced through one shared tail, always re-clamped to the caller's original clip.

## ALGORITHM
Picture playback (`DrawPicture`) replays a recorded opcode stream. Setup (`SetThisShitUp`) snapshots the current port's clipRgn into `UserClip`, allocates an empty `TheClip` (NewRgn), copies the caller's destination rect into `ToRect` (with a one-time 320↔640 width fixup), and reads the picture's frame from the stream into `FromRect`. Two opcode handlers then keep the port clip current:

- **rClipRgn** (a recorded SetClip): `GetPicRgn` allocates a temp region from the stream; `_CopyRgn` writes it into `TheClip` (this is the ONLY place the master is overwritten); fall into `JoinClipRgn`.
- **rOrigin** (a recorded origin shift): read two words `(dv,dh)` from the stream — the first word (the VERTICAL delta) is added into `FromRect`'s top/bottom (`FromRect`/`FromRect+4` = y1/y2), the second word (the HORIZONTAL delta) into left/right (`FromRect+2`/`FromRect+6` = x1/x2), so the source frame moves; `_NewRgn` a temp; `_CopyRgn` `TheClip` INTO the temp (the master itself is NOT re-mapped); fall into `JoinClipRgn`.
- **JoinClipRgn** (shared tail): `jsr MapThisRgn` remaps the temp region in place from `FromRect`→`ToRect`; `_SectRgn` the mapped region with `UserClip`, writing the result straight into the port's `o_ClipRgn`; `_DisposeRgn` the temp. Every error rung (`CRError4/8/12`) disposes the temp and returns carry-set.

`MapThisRgn` is the central mapper: it dereferences the region and reads its size word; if the size is 10 (a rectangular region) it calls `_MapRect` on the rgnBBox, otherwise `_MapRgn` — a deliberate workaround for a MapRgn-on-rectangular-regions bug in System Disk 1.1. `PushRectPtrs` supplies `FromRect` as the source rect and `ToRect` as the dest rect to both, so the map is a scale + translate from picture frame into destination frame — the same transform the picture body is drawn under.

## DATA MODEL
- `FromRect` (8 bytes, SOURCE frame): the picture's frame; initialized from the stream at setup; mutated by rOrigin (adds the first stream word — the vertical delta — to top/bottom = y1/y2, and the second word — the horizontal delta — to left/right = x1/x2).
- `ToRect` (8 bytes, DEST frame): the caller's destination rect (from `ToRectPtr`); adjusted once at setup for a 320↔640 screen-mode width change.
- `TheClip` (region handle): the master clip, held in SOURCE coordinates; NewRgn'd empty at setup, overwritten only by rClipRgn.
- `UserClip` (region handle): a one-time snapshot of the port's clipRgn taken at setup; never mutated.
- `o_ClipRgn` (port field): the live/effective clip, a DERIVED region `= map(TheClip : From→To) ∩ UserClip`, in DEST coordinates.
- temp region: a transient handle (GetPicRgn's for rClipRgn, a fresh NewRgn for rOrigin) that carries the mapped copy through the tail; always disposed.

## INVARIANTS
- PORT CLIP IS DERIVED, NEVER AUTHORITATIVE: the two sources of truth are `TheClip` (master, source coords) and `UserClip` (caller snapshot); the port's `o_ClipRgn` is recomputed as `map(TheClip:From→To) ∩ UserClip` and is never read back as the master. [channel: internal]
- ONE TAIL FOR BOTH CLIP-CHANGE AND TRANSFORM-CHANGE: rClipRgn (a new recorded clip) and rOrigin (a source-frame offset) both funnel through the shared `JoinClipRgn` tail (MapThisRgn → SectRgn(UserClip) → o_ClipRgn → DisposeRgn), so the effective clip is single-sourced regardless of which event fired. [channel: internal]
- ORIGIN CHANGE REMAPS, DOES NOT MUTATE THE MASTER: rOrigin offsets `FromRect` and rebuilds from an UNCHANGED `TheClip` (copied into a temp) — the recorded clip stays in source space; only the From→To mapping moves. [channel: internal]
- ALWAYS RE-CLAMPED TO THE CALLER'S ORIGINAL CLIP: every rebuild intersects with `UserClip` (the setup snapshot), so a replayed picture can never draw outside the clip the caller had installed at DrawPicture entry, no matter what clips the picture itself records. [channel: side-effect]
- RECTANGULAR-REGION MAP DODGES THE MapRgn BUG: `MapThisRgn` branches on the region size word (== 10 ⇒ rectangular) to `_MapRect` vs `_MapRgn`, a deliberate correctness workaround for a System Disk 1.1 MapRgn defect on rectangular regions. [channel: side-effect]
- MAP IS SOURCE(FromRect)→DEST(ToRect) SCALE+TRANSLATE: `PushRectPtrs` feeds `FromRect` as srcRect and `ToRect` as dstRect to MapRgn/MapRect, so the clip is scaled and offset to track exactly how the picture body is scaled into the destination. [channel: internal]
- TEMP REGION ALWAYS DISPOSED: the mapped copy is a transient handle disposed on success (after SectRgn) and on every error rung (CRError4/8/12), so opcode-by-opcode playback leaks no regions. [channel: side-effect]

## IMPROVEMENT
none

## EVIDENCE
QDAux `pics.asm` (DrawPicture playback), LABEL-cited and source-verified:
- `SetThisShitUp`: snapshots the port clip into `UserClip` (`ldy #o_ClipRgn` / `sta UserClip`), `_NewRgn`→`TheClip` (empty), copies `DestRect` via `ToRectPtr`→`ToRect` (`ToRectLoop`) with the 320/640 `ToRect+6` width fixup, and reads `FromRect` from the stream (`adc #FromRect` / `CallGetPic #8`).
- `rClipRgn` (Export): `jsr GetPicRgn` temp; `_CopyRgn` into `TheClip`; `JoinClipRgn`→`jsr MapThisRgn`; `_SectRgn` `pei UserClip`… into `o_ClipRgn`; `_DisposeRgn`; error rungs `CRError4/8/12` dispose + `sec`.
- `rOrigin` (Export): two `GetPicWord`s added into `FromRect`/`FromRect+4` (first word = vertical delta, top/bottom) and `FromRect+2`/`FromRect+6` (second word = horizontal delta, left/right); `_NewRgn` temp; `_CopyRgn` `TheClip`→temp; `bra JoinClipRgn`. Header comment: "new effect clipping region by taking the current TheClip remapping with the new FromRect and intersecting with the userclip."
- `MapThisRgn` (PROC EXPORT): deref, `lda [Ptr]` / `cmp #10` / `beq ItsRect` → `_MapRect` else `_MapRgn`; comment cites the SystemDisk 1.1 MapRgn bug on rectangular regions.
- `PushRectPtrs` (PROC EXPORT): pushes `FromRect` (Ptr1 = source) and `ToRect` (Ptr2 = dest) for MapRgn/MapRect.
- `play.equs`: field equates `ToRect`, `FromRect equ ToRect+8`, `TheClip equ CurPortRef+4`, `UserClip equ TheClip+4`.
(Recovered by the PASS-2 Toolbox DEPTH re-walk; source-line-verified against the CR-terminated original.)

## PROVENANCE
GS/OS 6.0.1 QuickDraw Auxiliary (QDAux / pics.asm, DrawPicture playback: rClipRgn / rOrigin / MapThisRgn / PushRectPtrs). Apple 1988-92. occ. 1 (NEW; the picture-playback effective-clip rebuild engine — recover the master-clip + remap-and-intersect protocol that keeps the port clip correct across recorded clip and origin opcodes — recovered by the PASS-2 Toolbox DEPTH re-walk, 2026-07-07; the sparse first pass captured only per-opcode drawing handlers, not this cross-opcode clip state machine). Cross-refs: `MapRgn`/`MapRect` (the QD region mapper this drives), `SectRgn`/`CopyRgn` (the region algebra it composes).
