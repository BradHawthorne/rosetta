# prim.system.video_config_settings_map — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.system.video_config_settings_map`
**TAGS:** `{level: structural, form: spec-only}`  **DOMAIN:** `system/`

> MODE-S owned-redrawn distillation (GS/OS 6.0.1). No Apple code copied.

# prim.system.video_config_settings_map — CANONICAL SPEC (the persistent IIgs display-configuration contract the scanout honors)

**CANONICAL PRIMITIVE:** prim.system.video_config_settings_map
**TAGS:** {level: structural, form: spec-only}  DOMAIN: system/

> MODE-S source-input distillation of the GS/OS 6.0.1 Monitor control panel (Monitor.aii + MonitorData.aii + Monitor.r, DAL 1992). Owned-redrawn. The Monitor CDEV is the user-facing FRONT-END for the machine's persistent display configuration; this primitive captures the CONTRACT — which battery-RAM bytes encode which video behaviors, the value enumerations, and the hardware registers they drive — so the SCANOUT (the video subsystem) can honor them. No byte-copy; this is a data-model + register-map contract, not a routine.

## ALGORITHM / CONTRACT (language-neutral, owned-redrawn)

The persistent display configuration is a set of battery-RAM bytes, each an enumerated or bit-field setting, that the firmware/scanout reads at boot and that this panel edits live. The contract:

  BRAM $18  COLOR/MONOCHROME   : 0=Color, 1=Monochrome. Selects whether the analog/composite path drives color burst (equivalently, whether the display desaturates to monochrome).
  BRAM $19  COLUMNS            : 0=40-column, 1=80-column classic text. Selects the TEXT40 vs TEXT80 character cell width.
  BRAM $1A  TEXT COLOR         : 0..15, an Apple-II 16-color palette index for the classic-text FOREGROUND (drives the $C022 text-color register high nibble). 16 named colors: Black, Deep Red, Dark Blue, Purple, Dark Green, Dark Gray, Medium Blue, Light Blue, Brown, Orange, Light Gray, Pink, Light Green, Yellow, Aquamarine, White.
  BRAM $1B  BACKGROUND COLOR   : 0..15, the classic-text BACKGROUND (drives the $C022 text-color register low nibble). MUST differ from $1A (the coupled-gate constraint).
  BRAM $1C  BORDER COLOR       : 0..15, the screen border (drives the $C034 border-color nibble).
  BRAM $5F  bit 2 SMOOTH MOUSE CURSOR : 1=smooth (no scanline interrupts for the cursor). On real hardware this disables the per-scanline cursor draw — a scanline-interrupt opt-out that any hardware-composited cursor path can honor without scanline ints.

The color/background/border indices ONLY affect the classic-text screen (II/IIe text + the GS classic-text modes), NOT the SHR desktop (the about-text says so explicitly). The panel writes a setting and the host re-syncs SysStartup from BRAM (the updateSSfromBRAM capability bit) so the change takes effect without a reboot.

## DATA MODEL
- a sparse map { BRAM_index -> (semantics, value-domain, target hardware register) } over the bytes above.
- the 16-color enumeration (shared by text/back/border): index -> name, a fixed palette order.
- the smooth-cursor bit is a SINGLE bit packed in a shared byte ($5F) -> requires the read-modify-write accessor.
- the manifest sets updateSSfromBRAM ($4000) so writes propagate to the live SysStartup video state.

## INVARIANTS
1. CLASSIC-TEXT SCOPE: $1A/$1B/$1C affect the classic-text screen + border ONLY, never the SHR desktop. (A scanout that applied them to SHR would be wrong; the about-text is the spec.)
2. TEXT != BACKGROUND: $1A and $1B may never be equal (enforced by prim.hi.mutual_exclusion_menu_gate at the UI; the scanout should treat equal values as an illegal/legacy state).
3. THE 16-COLOR ORDER IS FIXED: the palette index->color map is a fixed convention shared by all three color settings; changing it is a compat break (everything that reads these BRAM bytes assumes this order).
4. COLUMNS IS TEXT-CELL-WIDTH: $19 selects 40 vs 80 classic-text columns (the character cell width), independent of the SHR/graphics mode.
5. SMOOTH-CURSOR IS A SCANLINE-INTERRUPT OPT-OUT: $5F bit2 set = the cursor is drawn without per-scanline interrupts (smoother with a video-overlay card or accelerator, per the about-text). Any hardware-composited-cursor path realizes the same intent with zero latency.
6. WRITES PROPAGATE WITHOUT REBOOT: updateSSfromBRAM causes the host to re-read these bytes into the live video state on panel close — settings are not boot-only.
7. PERSISTENCE: all bytes survive power-off (BRAM); the scanout reads them at boot.

## EVIDENCE
- Monitor.aii doInit comment block: the explicit `ID/BRAM/What` table (1->$18 Color/Mono, 2->$19 80/40, 3->$1A Text, 4->$1B Back, 5->$1C Border) + `Location $5F bit 2 is the smooth mouse cursor bit (no scanline ints)`.
- MonitorData.aii: the 16-color menus (Black..White) for monitor3/4/5; the Color/Monochrome (monitor1) + Columns 40/80 (monitor2) menus; the checkbox6 'Smoother Mouse Cursor'.
- Monitor.r rCDEVFlags: `wantHit+wantInit+wantCreate+wantAbout+updateSSfromBRAM` (the live re-sync) + DataRect + name 'Monitor' + author 'Dave Lyons' + 'v1.2'.
- the about-text (MonitorData.aii TheText): 'text and background colors affect only the text screen, not the desktop' + 'Smoother Mouse Cursor is useful with a Video Overlay Card or an accelerator'.

## PROVENANCE
GS/OS 6.0.1 Monitor control panel — David A. Lyons (the 6.0.1 settings + the smooth-cursor checkbox), Michael V. Stein (the 6.0 original), Monte Benaresh (the arrow-icon revisions). (c) Apple 1990-1992. occ. 1. CROSS-LEG (authored) to the display scanout/mode/cursor model. MODE-S; no Apple code copied.

## IMPL (LAYER 2)
spec-only (a data-model + register-map contract). A Monitor control panel + the display scanout consume it; a cciigs header of the BRAM-index enum + the 16-color table on demand.
