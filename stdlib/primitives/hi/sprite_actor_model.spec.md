# prim.hi.sprite_actor_model - CANONICAL SPEC (structural / the animated-actor record)

TAGS: {level: structural, form: spec-only}  DOMAIN: hi/

OWNED - NO APPLE CODE COPIED.

## ALGORITHM (language-neutral)
The data model for an animated on-screen ACTOR (sprite): a fixed-layout record, addressed DIRECT-PAGE-relative while active for speed, holding the actor's kinematic + animation + collision state. Per logical frame the engine advances the actor: position += velocity (dx,dy), animation phase steps and WRAPS within the actor's current [minPhase,maxPhase] range, an iteration counter decrements (controls how long a move lasts), then the current frame is drawn and the resulting collision rectangle written back. Direction selects which phase range + which (dx,dy) the actor uses; a dir x speed table yields the velocity for 8 directions x 7 speeds.

Actors live in a fixed slot array (CharTable, 16 slots: 8 'monsters'/main + 8 'shots'/secondary), each slot a pointer to its record; an ANIMSTATE bitmask (one bit per slot) marks which actors are currently animating, so the frame loop iterates only active actors via a single-bit cascade table.

## DATA MODEL
- the actor record (per slot): xPos, yPos, curPhase, minPhase, maxPhase, dx, dy, iter(ations), [cursor], then height, width, frameTablePtr:long, maskTablePtr:long, the 4 per-direction phase ranges {N,E,S,W} (each {start,end}), the shoot phases, direction, speed, collisionInfo:long.
- the FRAME and MASK tables: parallel arrays of pointers, indexed by curPhase, to the per-frame image words and coverage words.
- SpeedOffTable: [speed][dir] -> (dx,dy) (8 dirs x 7 speeds), so MoveChar by speed+dir resolves a velocity without per-call math.
- AnimState: a 16-bit mask (bit per slot); Cascade[] = the 16 single-bit constants for set/test/clear.
- KillState + KillRects: a parallel 'dying this frame' mask + their rects (so a killed actor's last position is erased even after its record is cleared).

## INVARIANTS
- DP-RELATIVE WHILE ACTIVE: the hot fields are copied into direct page (sprite_actor's SetupZP) for the draw, mutated there, and written back (RestoreZP) -- the record is the durable home, DP is the working copy (see dp_register_cache).
- PHASE WRAPS WITHIN THE ACTIVE RANGE: curPhase increments and wraps to minPhase at maxPhase; switching direction reloads min/max from that direction's phase range -- the animation cycle is per-direction.
- VELOCITY IS TABLE-RESOLVED: MoveChar maps (speed,dir) -> (dx,dy) via SpeedOffTable, or accepts an explicit (dx,dy) and DERIVES the direction from its signs -- two equivalent ways to set motion.
- ANIMSTATE IS THE ITERATION FILTER: only slots whose AnimState bit is set are advanced/drawn; the bit is set by Start/MoveChar and cleared by the iteration counter hitting zero or by Kill -- one mask drives the whole frame loop.
- COLLISION RECT IS A BYPRODUCT OF DRAW: the draw step returns the actor's current bounding box (from the frame's embedded offset/size bytes) which is stored back into the record for the collision pass -- draw and collide share the same per-frame geometry.
- SLOTS ARE TYPED BY INDEX: slots 0..7 = primary actors, 8..15 = their shots; LoadActor/LoadAChar fills both an actor and (for primary slots) its shot from the actor file's char/shot index tables.

## EVIDENCE
anim.equates (the C* offsets CXPosOff..CCoLInfo, SizeOfAnimRec=$40) + anim.globals AnimRecordTemplate. Glib AnimRecord: SpeedOffTable (8x7 dx,dy), CharTable (16 slots), the Sped/Wand records with their per-direction phase ranges. DoAnim1: `adc CDXOff -> CXPosOff`, `adc CDYOff -> CYPosOff`, `inc CCurPOff ; cmp CMaxPOff blt ; lda CMinPOff` (wrap), `dec CIterOff`, then DoDraw1, then store CCoLInfo. StartChar reloads min/max/cur from CNorthPhase+dir*2. MoveChar BySpeed indexes SpeedOffTable by dir*4+speed. AnimState/Cascade/KillState drive DoAnimate/DoKill.

## PROVENANCE
GS/OS 6.0.1 Animation Toolset Tool#037 Glib.aii + anim.equates/anim.globals -- Jim Mensch + Steve Williamson (Two Guys and a Cabbage), Apple 1990. (c) Apple 1988-1993. occ. 1. Behavior understanding; no Apple code copied. (the specific Sped/monster art = ORIGINAL game payload, NOT distilled).
