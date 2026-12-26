# prim.graphics.locinfo_pixelmap — CANONICAL SPEC (the LocInfo pixel-map descriptor: MasterSCB / ptr / Width / BoundsRect)

**CANONICAL PRIMITIVE:** `prim.graphics.locinfo_pixelmap`
**TAGS:** `{level: structural, form: spec-only}`  **DOMAIN:** `graphics/`

> MODE-S distillation of GS/OS 6.0.1 QuickDraw II pixelmaps.asm (the PPToPort LocInfo doc) + core.globals1
> (LocInfo/PortSCB/ImageRef/Width/BoundsRect layout). Owned-redrawn. THE pixel-map / bitmap descriptor every QD
> draw and blit reads — the standard image-buffer record. NET-NEW. The data peer that
> blit_orchestrator / shr_video_control / the GrafPort all reference.

## DATA MODEL (the LocInfo record — owned-redrawn layout)

```
offset  field        meaning
  0     MasterSCB    byte: the master Scan-line Control Byte for this image (bit7 = 320/640 mode/chunkiness)
  1     (reserved)   byte
  2     ImageRef     long: pointer (or handle-deref) to the pixel image bytes
  6     Width        word: bytes per scan line (the rowBytes / stride)
  8     BoundsRect   rect (8 bytes: top,left,bottom,right): the coordinate system of the image
```

(On the QD direct page this maps as PortSCB@0 / ImageRef@2 / Width@6 / BoundsRect@8 / PortRect@16, with LocInfo ==
PortSCB; a STANDALONE LocInfo passed to CopyPixels has MasterSCB at +0 instead of PortSCB — the toolbox LocInfo
record is {MasterSCB:byte, reserved:byte, ptrToPixelMap:long, width:word, boundsRect:rect}.)

A GrafPort EMBEDS a LocInfo (its PortSCB/ImageRef/Width/BoundsRect) plus PortRect + pen/clip/font state; an
off-screen pixel map is just a bare LocInfo. This uniformity is why QD draws to the screen OR to RAM identically —
DestRef ultimately comes from a LocInfo's ImageRef + Width.

## ALGORITHM (how it is used)

- A scan line's base address = `ImageRef + (y - BoundsRect.top) * Width`; a word offset within = the pixel-byte
  offset from edge_mask_setup. The slab/slice kernels get DestRef from this computation.
- MasterSCB.bit7 selects the pixel packing (320 = 4px/byte, 640 = 8px/byte) — the chunkiness blit_orchestrator
  checks src vs dest.
- BoundsRect defines the image's coordinate origin; local draw coords are converted to memory coords by subtracting
  BoundsRect.left/top (seen in XSetUp and the blit rect clips).

## INVARIANTS

- MasterSCB.bit7 == chunkiness; a blit requires src.bit7 == dest.bit7 (blit_orchestrator's NotEqualChunkiness).
- Width (rowBytes) is the stride; scan-line addressing is `base + (y-top)*Width` — NOT screen-width-assumed (the
  image can be any width, off-screen).
- ImageRef may cross a bank (a large image) — the kernels handle bank-crossing (IncrementDataBank); the descriptor
  itself is bank-agnostic (a full 24-bit pointer).
- A GrafPort's first fields ARE a LocInfo (the embed) — so the same offsets serve port-relative and standalone
  pixel maps; this aliasing is exploited by ScrollRect/CopyPixels (DestLocInfo == PortLocInfo).

## EVIDENCE

pixelmaps.asm PPToPort header documents the LocInfo record (MasterSCB byte / Reserved byte / PtrToPixelMap long /
Width word / BoundsRect rect) and the PPRec param order. core.globals1: PortSCB@0, ImageRef@PortSCB+2 (4 bytes),
Width@ImageRef+4, BoundsRect@Width+2 (8), PortRect@BoundsRect+8; LocInfo equ PortSCB. The blit/scroll code reads
SrcSCB/DestSCB/SrcWidth/SrcBounds at these offsets and computes scan-line addresses by Width.

## PROVENANCE

GS/OS 6.0.1 QuickDraw II pixelmaps.asm/core.globals1 — QuickDraw II team. (c) Apple 1985-1987. occ. 1. MODE-S; no
Apple code copied.

## IMPL (LAYER 2) — spec-only; `graphics/qd_locinfo.h` struct on demand
