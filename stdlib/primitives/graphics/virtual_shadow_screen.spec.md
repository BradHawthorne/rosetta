# prim.graphics.virtual_shadow_screen -- CANONICAL SPEC (off-bank shadow framebuffer + hardware screen-shadow toggle)

**CANONICAL PRIMITIVE:** `prim.graphics.virtual_shadow_screen`
**TAGS:** `{level: structural, form: spec-only}`  **DOMAIN:** `graphics/`

> MODE-S source-input distillation of CloseView GS (Don J. Brady 1989-91; smooth-launch by David A. Lyons 1991-92).
> Owned-redrawn. Interpose a SHADOW copy of the SHR framebuffer in a SEPARATE bank so the application draws into
> the shadow (off the live scanout) while a staging transform writes the live screen, and toggle the hardware
> screen-shadow softswitch so the chipset does/does not auto-mirror -- a software double-buffer keyed to a HW bit.

## ALGORITHM (language-neutral, owned-redrawn)

1. ALLOCATE a fixed-address, fixed-bank framebuffer-sized handle in an off-scanout bank (here bank $01 at $2000,
   matching the live screen's $E1:$2000 layout byte-for-byte). The fixed/fixed-bank handle attributes pin it so
   raw bank-relative addressing works.
2. REDIRECT drawing into it: when an application opens/inits a GrafPort, rewrite the port's LocInfo image pointer
   bank from the live-screen bank to the shadow bank (the OpenPort/InitPort interception), so ALL subsequent QD
   output lands in the shadow with no app change.
3. CONTROL the hardware shadow: clear/set bit 3 of the shadow register ($C035) to enable/disable the chipset's
   automatic screen-shadowing. Enable = the live screen mirrors writes (used in the 1x pass-through state);
   disable = the live screen is owned by the staging transform (the magnify state).
4. STAGE: a transform (1x straight copy via blockmove, or the zoom resampler) reads the shadow and writes the live
   screen. Pass-through is a vertical-slice unrolled bank-$01->bank-$E1 copy (CopyScreen/CopySlice).
5. SMOOTH-LAUNCH cooperation: honor a launch-in-progress signal (a MasterSCB sentinel bit) so during an app
   smooth-launch the staging copies the existing screen forward instead of clearing it (avoids a flash).

## DATA MODEL

- Live scanout: RealScreen at $E1:$2000 (+ SCBData $E1:$9D00 + ColorTableData $E1:$9E00).
- Shadow buffer: VirtualScreen at $01:$2000, same internal layout; allocated as a $8000-byte fixed handle.
- The $C035 shadow register (bit 3 = screen-shadow-off when set).
- A per-port LocInfo whose image-pointer bank is the rewrite target.

## INVARIANTS

- I1: the shadow buffer layout is BYTE-IDENTICAL to the live screen (same offsets) so addressing is bank-agnostic.
- I2: enabling HW shadow and running the staging transform are MUTUALLY EXCLUSIVE per state (1x => HW shadow on +
   no transform; magnify => HW shadow off + transform owns the live screen). (oracle: state)
- I3: the GrafPort LocInfo redirect changes ONLY the bank of the image pointer, never the geometry. (oracle: record-layout)
- I4 (bug-fix-encoded, 3-Dec-91 DAL): when not clearing the live screen on a smooth launch, COPY it forward (a
   BlockMove of the $E1 screen into the shadow) so the user does not see a flash. (oracle: side-effect)
- I5: on shutdown the shadow handle is disposed and the live screen state is restored (HW shadow re-enabled).

## EVIDENCE

The equ pair VirtualScreen=$012000 vs RealScreen=$E12000 (same low 16 bits, different bank) proves the byte-identical
layout. MyOpenPort/Continue rewrites portImage+3 (the bank byte) from $E1 to $01. SetShadowing toggles $C035 bit 3.
The dated DAL smooth-launch fixes (26-Aug-91, 3-Dec-91, 3-Feb-92) give I2/I4.

## PROVENANCE

GS/OS 6.0.1 CloseView GS Core.aii/Patches.aii (Don J. Brady 1989-91; David A. Lyons 1991-92). (C) Apple 1989-1992.
occ. 1. MODE-S; owned-redrawn.
