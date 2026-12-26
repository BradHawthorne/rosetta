# PASS-1 WAVE-6 (WAVE-NEXT-3) critic gaps — feed for PASS-2

**Date**: 2026-06-28 · **Branch**: `cidar-methodology` · **Author**: per-wave completeness critic (SKEPTICAL).
**Scope**: the 10 WAVE-6 pieces — `numustang`, `gsos.netboot`, `gsos.drv.atram`, `fw.diagnostics`,
`aug.cdev.logon`, `aug.cdev.directconnect`, `aug.finder`, `tb.adb`, `tb.appletalk`, `tb.ace` —
re-examined against the 101 entries the Reconcile (`7212fa83`) folded.
**Method**: re-walked the SOURCE (`<gsos-source>/IIGS.601.SRC`, CR→LF) with the
FIRMWARE/DRIVER = HARDWARE-BUS-CONTRACT lens (wave-4 rule) + the prims-per-KLOC census check
(wave-5 process note). Default-to-finding-gaps. READ-ONLY on the shared library; this records what
PASS-2 should re-distill. No INDEX/CURATION/include edit.

**Overall verdict**: the SMALL/MEDIUM pieces were walked WELL — `numustang` (the
`pseudorom_bank_window` $C800-$CFFF card-RAM-via-$C080-false-read-latch is the standout A2Fusion
card-as-device ancestor and was correctly lifted), `gsos.drv.atram` (20 prims, good ratio), `tb.ace`
(the ADPCM/saxel codec family), and `tb.appletalk` (the SDLC/CSMA family root) all show the self-check
ran. The cross-piece DES dedup (netboot+logon → one `prim.math.des_block_cipher`) was the right call.

**BUT the census detector FIRED HARD and was not heeded on the single largest piece in the entire leg:**

- **`aug.finder` — ~90,000 lines of 65816 source across ~25 non-empty `.aii` files (File 8854, Main 7841,
  icons2 7385, util 6820, GetInfo 6548, menu 6169, match 5853, icons 5592, MiscDialog 4832, GSOS 4307,
  drives 4079, EasyMount 3404, request 3241, …) yielded ONLY 11 prims.** That is ~8 KLOC/prim — by far the
  worst prims/KLOC ratio in the campaign (worse than the wave-5 SCSI-manager red flag of 6 prims/470KB).
  The 3 marquee Finder prims (`desktop_shell_loop`/`icon_object_model`/`shell_automation_contract`) are
  the RIGHT roots but the piece was walked at SHELL-OUTLINE depth — the Finder's actual reusable engines
  (the icon-bundle/desktop-DATABASE type→icon matcher, the multi-VIEW renderer, the spatial/alphabetic
  keyboard-NAV engine, the volume/drive model, a THIRD DES instance) are entirely un-lifted. This is the
  WAVE-6 analog of WAVE-5's SCSI-manager and WAVE-4's `fw.monitor` lens/depth gap, at the largest scale yet.

Secondary: a 3rd/4th/5th DES instance NOT occ-bumped, two missed cross-piece WITNESS edges (a 2nd
`console_state_machine` in netboot, a 2nd SmartPort `cmd_shape_table`/marshal in the ATRam ASP layer),
and the ADB toolset's microcontroller-bus + SRQ-poll-list strata under-lifted (3 prims from 1747 lines
of a HARDWARE bus toolset — the ADB keyboard/mouse bus is itself an A2Fusion-relevant contract).

---

## A. MISSED REUSABLE PRIMITIVES (PASS-2 should add)

### A1. `aug.finder` icon-bundle / desktop-DATABASE type→icon matcher — HIGH-VALUE (HI-behavior)
`match.aii` (5853 lines, author Andy Nicholas) is the Finder's **rBundle / icon-database engine**:
`LoadRBundle`/`MatchFileToIcon`/`QueryDatabase`/`AddBundles2Desktop`/`WalkBundle`, the `rBundle` ($802B) +
`rIcon` ($8001) resource walk, the per-file `fileType`/`auxType`/`createDate`/`modDate` match-predicate
table (`setupCompare`, `matchCreateDateTime`, `matchModDateTime`), and the "preload-all-icons-into-one-big-
list-vs-defer" flags logic. This is a reusable **resource-bundle-keyed asset matcher** — a file is mapped to
its display icon by walking a registered bundle database and running a typed match predicate. It is the
GS/OS-guts ancestor of the Orchard Finder layer's icon model AND a general "type-tagged asset → render
resource by database lookup" idiom (the KS-tile-by-ID compositor is the same shape). MISSING entirely
(`icon_object_model` is the on-screen icon RECORD, not the bundle/database MATCHER). PASS-2: add
`resource_bundle_matcher` (or `asset_db_typematch`), cross-edged to `system_resource_set`/`typed_resource_ref`.

### A2. `aug.finder` multi-VIEW window renderer (view-by icon/small-icon/name/date/kind/size) — HI-behavior
`icons2.aii` (7385 lines) implements the Finder window's **view-mode dispatch**: `viewByName`/`viewByKind`/
`viewBySmallIcon`/`windView` with per-view layout (text-list column metrics vs icon-grid placement, the
`irect2` title-hit vs icon-hit test, the default-icon-position assignment on view change, the padded-window-
title build). A **list/grid view-model with a swappable per-view layout+hit-test** is a canonical HI engine
(it is exactly the ListMgr `scrolling_list_viewport` generalized to a desktop window, and the direct
ancestor of any Orchard Finder/browser view). MISSING (no `multi_view_layout` / `view_mode_dispatch`).
Cross-edge to `tb.listmgr` `scrolling_list_viewport` + `list_member_draw`.

### A3. `aug.finder/KeyboardNav` spatial + alphabetic keyboard navigation engine — HI-behavior (Mac 7.0 parity)
`KeyboardNav/KeyboardNav.aii` (2116 lines) is a self-described port of **Mac Finder 7.0 keyboard navigation**:
Tab/Shift-Tab = next/prev icon ALPHABETICALLY, arrow keys = nearest icon in the arrow DIRECTION (spatial
2-D nearest-neighbor), Cmd-Shift-Up = make desktop active, letter-keys = type-select, auto-scroll-to-reveal
the navigated icon. A reusable **2-D spatial-nearest + alphabetic-order + type-select navigation model over a
set of positioned objects** — directly an Orchard accessibility/keyboard-HI primitive and a sibling of the
ListMgr `type_select_prefix` (which is the 1-D analog). MISSING. PASS-2: add `spatial_keyboard_nav`
(spatial-nearest + alpha-order + type-select), cross-edge to `type_select_prefix` (1-D sibling) +
`event_queue`.

### A4. `aug.finder/EasyMount/DES.aii` = a THIRD DES instance — MISSED occ-bump (cross-piece)
The Reconcile merged netboot+logon DES → one `prim.math.des_block_cipher` and called it the "first ACROSS
DOMAINS" dedup. But there are FIVE DES instances in the tree, and THREE were NOT occ-bumped:
`A.U.G/Finder/EasyMount/DES.aii` (993 lines — IN THIS WAVE's `aug.finder` piece, byte-identical
`* des - data encryption standard` header + `encode` module), `A.U.G/CtlPanel/AppleShareCDEV/DES.aii`,
and `GS.OS/FSTs/AppleShare/Src/Destroy.aii`. The canonical `des_block_cipher` should carry occ≥5, not
occ=2. The EasyMount instance is squarely inside an unwalked corner of `aug.finder` (the network-volume
auto-mount path) and proves the Finder piece was not walked to its subdirectories. PASS-2: occ-bump
`des_block_cipher` to ≥5 with the EasyMount + AppleShareCDEV + AppleShare-FST(Destroy) witnesses;
this also strengthens the "DES is THE shared crypto contract across Finder/CDEV/FST/netboot" claim.

### A5. `aug.finder/drives.aii` volume/drive online-device model — under-lifted
`drives.aii` (4079 lines) maintains the Finder's **device/volume model**: `dinfo_list` (per-device
dev_num/dev_char/device_id records), `MountDisk`/`EjectDisk`/`markOnLine`/`allOnline`, the `volume_list`
class-1 GS/OS `VolumeParams` enumeration, the desktop disk-icon set. A reusable **online-device/volume
enumeration + mount/eject state model** (the desktop-side consumer of the `dib_devlist` kernel prim, the
ancestor of any Orchard "what disks are mounted" surface). Under-lifted into the generic `desktop_shell_loop`.
PASS-2: add `volume_mount_model` (or occ-bump `dib_devlist` with the desktop-consumer witness), cross-edge
to `gsos.os` `dib_devlist`.

### A6. `tb.adb` ADB microcontroller command/register protocol — HARDWARE-BUS CONTRACT (A2Fusion-relevant)
`GSToolbox/ADB/adb.asm` (1747 lines) is the **Apple Desktop Bus toolset** — a keyboard/mouse BUS driver,
and the lens here must be hardware-bus, not toolset-software. It carries: the FDB (keyboard
micro) **talk/listen command protocol** (`TALKCMD=$C0`, `CMDREG=$C026`, `KMSTATUS` cmd-reg-full poll,
`FDBTALK` ping/poll), the GLU-call **return-address bracket** (`RTLGLU`/`RTLCALL`, the GLU↔tool RTL
convention), the **SRQ (Service Request) poll-list manager** (`SRQTBL`=$E1154A a completion-vector-per-device
table, `SRQPL`/`SRQRMV`/`CLRSRQTBL` add/remove, `INTSRQ` interrupt vector patch-in, SRQMAX=16 devices), and
the **saved-status condition decode** (ABORT/FLUSH/DESKTOP bits). The 3 distilled prims do not capture
EITHER the microcontroller talk/listen register protocol OR the interrupt-driven per-device completion-vector
poll-list. Both are reusable: the talk/listen register protocol is a generic "poll a memory-mapped
controller's status-full bit, issue a register-indexed command" bus contract; the SRQ poll-list is a
reusable **interrupt-driven device-completion-vector registry** (the same shape as `pluggable_isr_vector`
but device-indexed with a poll list). 3 prims / 1747 lines of a HARDWARE toolset = a census flag. PASS-2:
add `adb_micro_command` (talk/listen register protocol) + `srq_completion_registry` (interrupt-driven
per-device completion-vector poll-list); cross-edge the latter to `pluggable_isr_vector` + `irq_source_demux`.

### A7. `tb.appletalk` LAP link-layer arbitration + DDP short/long header dispatch — under-lifted
`lap_includes.aii` (2930 lines) is the **LAP (Link Access Protocol) layer**: the LocalTalk link-arbitration
handshake (`LAPEnq=$81`/`LAPAck=$82`/`LAPRTS=$84`/`LAPCTS=$85` — the RTS/CTS/ENQ/ACK media-access exchange),
LAP-type verification on write, the **DDP short-header ($01) vs long-header ($02) dispatch** (`DDPShort`/
`DDPLong`, `MaxData=600`, the len+cksum+link+CRC frame), and the broadcast-node ($FF) path. The Reconcile's
`sdlc_scc_frame_engine`/`csma_ca_backoff` captured the PHYSICAL/SDLC framing + the CSMA/CA backoff, but the
**LAP RTS/CTS link-arbitration handshake** and the **DDP short/long header-format dispatch** are a distinct
layer above the SCC frame engine and below the ATP transaction layer. MISSING. PASS-2: add
`lap_rts_cts_handshake` (the dialogue-based media reservation) + `ddp_header_dispatch` (short/long datagram
format select), cross-edge to `sdlc_scc_frame_engine` (below) + `windowed_transaction`/ATP (above).

### A8. `gsos.netboot/Console` text-terminal control-char engine — MISSED cross-piece WITNESS (occ-bump)
`GS.OS/NetBoot/Console/console.aii` implements a **control-char-vectored text terminal**: a control-char
vector table (`C_VTAB`=$11, et al.), `WRAP_BIT`/`SCROL_BIT` mode flags, `C_SCR_U`/`C_SCR_D` scroll up/down,
cursor management (inverse-space cursor), `ContOff` control-chars-on/off. This is a SECOND independent
occurrence of the captured `console_state_machine` (from `gsos.drv.console`, WAVE-NEXT) — the ANSI/VT
escape-engine ancestor. The Reconcile did NOT occ-bump it. PASS-2: occ-bump `console_state_machine` with
the netboot-Console witness (strengthens "the control-char-dispatch terminal is THE shared text-output
contract"); also the netboot Selector (`Selector.aii`: `LaunchApp` + startup-prefix-set + chooser) is a
**workstation-launcher** sibling of the Finder `shell_automation_contract` — occ-bump or witness it.

### A9. `gsos.drv.atram` ASP SmartPort-style param marshal — possible MISSED cross-piece witness
`GS.OS/Drivers/ATRam/ATPatch/ASP/SP_*.aii` (SP_cmd/SP_open/SP_close/SP_status/SP_write/SP_includes) is an
ASP (AppleTalk Session Protocol) layer styled as a SmartPort-like `SP_*` command set. Confirm in PASS-2
whether its per-command parameter marshal re-exhibits the `cmd_shape_table`/`sp_param_list_marshal`
pattern (the wave-5 critic flagged the same shape recurring in fw.ad35driver). If so, occ-bump rather than
re-fork. (20 prims from atram is a good ratio, so this is a witness-confirm, not a depth flag.)

---

## B. MISSED / UNDER-STATED LOAD-BEARING INVARIANTS

- **bundle-database-keyed-icon invariant** (A1): a file's display icon is resolved by walking the REGISTERED
  rBundle database and running the typed match predicate (fileType/auxType) — NOT by a hardcoded type table;
  an unregistered bundle yields the default icon. Load-bearing for any Orchard type→asset display surface.
  Uncaptured.
- **view-mode-owns-layout+hittest invariant** (A2): each Finder view mode (icon/small/name/kind/date/size)
  selects BOTH a layout pass AND a hit-test geometry (title-hit vs icon-hit differ by view); a renderer that
  fixes one layout breaks selection in the others. Uncaptured.
- **spatial-nav-is-2D-nearest invariant** (A3): arrow-key navigation must pick the nearest object in the
  arrow's DIRECTION (a 2-D geometric nearest-neighbor), while Tab is alphabetic and letters are type-select —
  three distinct selection orderings over the same object set. Uncaptured.
- **DES-is-one-contract-across-5-sites invariant** (A4): the identical DES block cipher appears in Finder/
  AppleShareCDEV/AppleShare-FST/LogonCDEV/netboot — it is ONE contract; an owned re-impl must satisfy all
  five callers byte-identically. The occ count (claimed 2) UNDERSTATES the blast radius. Under-stated.
- **ADB-status-full-before-command invariant** (A6): a talk/listen command must poll the CMDREG ($C026)
  status-full bit (KMSTATUS) before issuing — a command written while the micro is busy is lost. The generic
  `hw_register_handshake` covers the shape but the ADB-specific status-full gate was not recorded as a witness.
  Under-stated.
- **SRQ-completion-vector-per-device invariant** (A6): when an SRQ fires, the manager dispatches the
  completion vector registered for THAT device (SRQTBL indexed, max 16) — the trace is per-device-routed, not
  broadcast. The interrupt-driven-registry discipline. Uncaptured.
- **LAP-RTS/CTS-reserves-media invariant** (A7): a LAP directed transmit first exchanges RTS/CTS (ENQ/ACK for
  control) to reserve the LocalTalk media before the data frame — the dialogue-based collision avoidance
  distinct from the CSMA/CA backoff. Uncaptured.
- **DDP-header-length-selects-format invariant** (A7): a datagram is short-header ($01, intra-net) or
  long-header ($02, inter-net) and the receiver MUST dispatch on the header type before reading addresses.
  Uncaptured.

---

## C. DEPTH GAPS (SPECs shallower than the deeper-than-manuals bar)

- **`aug.finder` as a piece — the dominant gap.** ~90 KLOC / 11 prims (~8 KLOC/prim) is the worst ratio in
  the campaign. The piece is walked at SHELL-OUTLINE depth: the event loop + icon record + automation
  contract are lifted, but the THREE largest engines inside the Finder — the icon-bundle/desktop-DATABASE
  matcher (A1, match.aii 5853 lines), the multi-VIEW window renderer (A2, icons2.aii 7385 lines), and the
  File-engine (File.aii 8854 lines, the copy/move/trash/verify file-operation engine, NOT YET WALKED at all
  in this critic pass and a near-certain additional miss) — are not lifted as primitives. A reader could not
  reconstruct how the Finder maps a file to an icon, lays out a view, or performs a file operation from the
  11 specs. The census detector fired (~8 KLOC/prim on the leg's largest piece) and the Reconcile shipped it
  `done`. PASS-2 MUST re-walk `aug.finder` file-by-file with the HI-behavior lens (it is the Mac-leg's most
  valuable behavior corpus), expecting ≥6-8 additional prims (bundle matcher / view model / file-op engine /
  keyboard nav / volume model / GetInfo-dialog model / the EasyMount auto-mount path).
- **`tb.adb`** — a 1747-line HARDWARE-bus toolset gave 3 prims with NO microcontroller-protocol or SRQ-poll-
  list capture (A6); walked with a software lens, not the bus-contract lens (the same wave-4/5 rule). A reader
  could not reconstruct the keyboard/mouse talk-poll or the SRQ completion routing.
- **`tb.appletalk`** — the SDLC/CSMA root family is captured, but the LAP link-arbitration + DDP header
  dispatch (A7) is deferred to prose; a reader could not reconstruct the LocalTalk media-reservation handshake
  or the short/long datagram dispatch.

## D. CROSS-SUBSYSTEM / CROSS-LEG EDGES still open

- **`des_block_cipher` occ-count → ≥5** (A4): occ-bump with EasyMount(Finder) + AppleShareCDEV + AppleShare-
  FST(Destroy) witnesses; the canonical crypto contract spans Finder/CDEV/FST/netboot, not just netboot+logon.
- **`resource_bundle_matcher` (A1) ↔ `system_resource_set`/`typed_resource_ref` (Sys.Resources) ↔ the
  KS-tile-by-ID compositor** — the type→asset database-lookup is the GS/OS ancestor of the Kaleidoscope
  asset-by-ID model; author the edge.
- **`multi_view_layout` (A2) ↔ `scrolling_list_viewport`/`list_member_draw` (tb.listmgr)** — the Finder view
  model is the desktop-window generalization of the ListMgr viewport; converge in PASS-2.
- **`spatial_keyboard_nav` (A3) ↔ `type_select_prefix` (tb.listmgr) ↔ `event_queue`** — the 1-D type-select
  is the sibling of the 2-D spatial nav; cross-edge.
- **`srq_completion_registry` (A6) ↔ `pluggable_isr_vector`/`irq_source_demux` (tb.sound)** — the device-
  indexed completion-vector poll-list is the device-routed face of the ISR-vector family.
- **`console_state_machine` occ-bump** (A8): netboot-Console is a 2nd occurrence; `shell_automation_contract`
  occ-bump: netboot-Selector LaunchApp is a workstation-launcher sibling.
- **`lap_rts_cts_handshake`/`ddp_header_dispatch` (A7) ↔ `sdlc_scc_frame_engine` (below) ↔ ATP
  `windowed_transaction` (above)** — complete the AppleTalk stack layering (LAP < DDP < ATP/ASP); the ASP
  layer in `gsos.drv.atram` (A9) sits at the top of this same stack.
- **ADB ($C026 CMDREG / $E1154A SRQTBL) ↔ A2Fusion abus** (A6): the ADB keyboard/mouse bus registers are a
  hardware-bus contract the card reasons about; record the A2Fusion-relevance edge.

## E. PROCESS NOTE for PASS-2 (the census gate must become HARD, restated with the strongest case yet)
WAVE-4 and WAVE-5 both recommended promoting the prims-per-KLOC ratio to a HARD Reconcile gate. WAVE-6 is
the strongest proof: `aug.finder` (the single largest piece in the entire 838-file leg, ~90 KLOC) shipped
`done` at ~8 KLOC/prim — a worse ratio than the SCSI-manager flag — and the census note did not block it.
The rule is now unambiguous: **a piece above a KLOC threshold (e.g. ≥15 KLOC) whose prims/KLOC falls below
the floor MUST block `done` until a per-file re-walk justifies the count.** Had the gate been hard, the
Finder's bundle-matcher / view-model / file-op-engine / keyboard-nav strata would have been caught at
Reconcile, not in this critic pass. Also re-confirmed: HARDWARE-bus toolsets (`tb.adb`) and the largest
HI-behavior shells (`aug.finder`) must be walked with the RIGHT lens (bus-contract / HI-behavior
respectively) — a generic dispatch-software lens systematically under-counts them. The SMALL/MEDIUM pieces
(numustang/atram/ace/appletalk-root/diagnostics/directconnect) did NOT exhibit the gap — their self-check
ran; the WAVE-6 gap is concentrated in `aug.finder` (dominant) + `tb.adb` (lens) + the missed occ-bumps
(DES×3, console×1, selector×1, smartport-marshal×1).
