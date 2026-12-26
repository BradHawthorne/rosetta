# prim.graphics.palette_cycle_task - CANONICAL SPEC (structural / color-cycling animation)

TAGS: {level: structural, form: spec-only}  DOMAIN: graphics/

OWNED - NO APPLE CODE COPIED.

## ALGORITHM (language-neutral)
PALETTE (color-table) cycling: animate an image WITHOUT redrawing any pixels by rewriting a few palette entries on a timer. A small set of palette slots is rotated through a sequence of PHASES; each phase is a fixed assignment of {slot -> color}. A heartbeat task advances a phase counter (wrapping at the phase count) and writes that phase's color set to the palette via the color-entry call, then re-arms its countdown. Pixels drawn in the cycled slots appear to move/shimmer (flame, water, marquee, spinner) at zero per-frame draw cost.

## DATA MODEL
- a phase counter (wraps 0..nPhases-1).
- a phase table: phase# -> a routine that writes {slot,color} pairs (here 6 phases x 4 slots).
- the color-write = the SetColorEntry toolbox call per slot.
- the driver = a heartbeat task (re-arms its own countdown each fire).

## INVARIANTS
- NO PIXELS MOVE: only palette entries change; the framebuffer is untouched, so the cost is O(slots) writes per tick regardless of image size -- the cheapest possible animation.
- PHASES ARE A FIXED CYCLE: the phase counter wraps; each phase fully defines its slots' colors (idempotent re-apply), so a missed tick self-corrects on the next.
- SLOTS ARE RESERVED: the cycled slots are dedicated to the effect; pixels using them shimmer, others are unaffected -- the effect is scoped to a color sub-range.
- TIMER-DRIVEN, SELF-REARMING: a heartbeat task drives the cadence and reloads its countdown each fire (the heartbeat_task_chain idiom); the rate = the reload value.
- ATOMIC-ENOUGH: writing a phase's few entries is fast relative to the scan, so tearing of the palette is not visible at the cycle rates used.

## EVIDENCE
InitTask (InitSeg.aii): `lda TaskFlag / inc / cmp #6 blt / lda #0 ; sta TaskFlag ; asl ; jsr (Colors,x)`, Colors = Phase0..Phase5, each `SetColor Color1,Red1 ...` (4 _SetColorEntry per phase), then `lda #5 sta InitTaskCnt` (re-arm). InitTask is installed via _SetHeartBeat at boot. The 6 phases rotate red/yellow/orange across 4 slots (a fire/glow cycle on the 'Loading' screen).

## PROVENANCE
GS/OS 6.0.1 Animation Toolset Tool#037 InitSeg.aii InitTask -- Jim Mensch (Two Guys and a Cabbage), Apple 1990. (c) Apple 1988-1993. occ. 1. Behavior understanding; no Apple code copied.
