# PASS-1 WAVE-8 (WAVE-NEXT4) critic gaps — feed for PASS-2

**Date**: 2026-06-29 · **Branch**: `cidar-methodology` · **Author**: per-wave completeness critic (SKEPTICAL).
**Scope**: the 10 WAVE-NEXT4 pieces — `aug.cdev.setstart`, `aug.cdev.general`, `aug.cdev.appleshare`,
`aug.closeview`, `aug.cdev.network`, `gsos.p8` (ProDOS-8 / P8.Drivers), `aug.mediactl`,
`aug.cdev.namer`, `aug.easyaccess`, `gsos.setupfiles` — re-examined against the 75 entries the
Reconcile folded.
**Method**: re-walked the SOURCE (`<gsos-source>/IIGS.601.SRC`, CR→LF) with the per-piece
lens (FIRMWARE/DRIVER = HARDWARE-BUS-CONTRACT for the drivers; HI-behavior for the CDEVs/NDA;
network-TRANSPORT for the net pieces) AND the prims-per-KLOC HARD census gate (wave-6 escalation; wave-7
lesson that a per-piece exemption must be justified per build-unit). Line counts were re-measured by
CR→LF count, not self-report. READ-ONLY on the shared library — this records what PASS-2 should
re-distill. No INDEX/CURATION/include edit.

**Overall verdict**: **NO census GATE fired this wave** — the worst single ratio is `aug.cdev.appleshare`
at 3.19 KLOC/prim (WATCH, but below the ~5 hard bar and far below wave-7's 8.6 printerdrivers fire),
and the wave average is a healthy **0.83 KLOC/prim** (62.5 KLOC / 75 prims). That clean gate is exactly
the problem: **the wave's dominant gap is invisible to a piece-wide average.** Two concentrations:

- **`gsos.p8` (THE headline) — a single FIRMWARE/BUS lens, applied literally, mis-scoped the largest
  coherent region of the piece.** The ProDOS on-disk **file-system engine** (`MliSrc.aii` ~3992–7100,
  ~3,100 lines = ~38% of the 8,126-line `MliSrc.aii`, the single biggest region in the piece) was reduced
  to **2 thin call-front shells** (`bfm_call_preprocess` dispatch + `fcb_open_shadow` open-conflict),
  neither of which reaches the storage algorithms behind the dispatcher door. The piece-wide 1.03
  KLOC/prim looks fine because dense firmware extraction (10 strong hardware-contract prims) inflates the
  average and MASKS the regional starvation. **4–6 deep, directly-`diskiigs`-relevant primitives** (tree
  file storage, on-disk volume bitmap, directory search + entry record, VCB/mount, mark/EOF, Ram.n
  synthesized-volume) were walked past. The on-disk FORMAT is a foundation-freeze contract every bit as
  load-bearing as the soft-switches the lens DID capture — and `diskiigs` already half-implements it from
  no authoritative source. The self-claim "Walked EVERY file" is REFUTED for `MliSrc.aii` (its own
  enumeration never names `read`/`write`/`create`/`alc1blk`/`findfile`/the VCB).

- **`aug.mediactl` (the repeated wave-7 error) — the Pioneer-2000 driver (`P2000.aii`, 2,847 lines, ~18%
  of the piece) was COLLAPSED into the P4200 occ-bump set as a "same serial transport, different dialect"
  near-duplicate.** The source proves P2000 is a THIRD, categorically distinct hardware-bus transport: it
  bit-bangs pulse-width-modulated remote command codes over the IIgs **annunciator GPIO** (`$C058/$C059`),
  reads device-done off the **game-port pushbutton** inputs (`$C060-$C063` via `CheckDone`), forces the CPU
  to 1 MHz (`$C036 CYAReg`) for cycle-exact timing, masks IRQs during each frame, and pins its delay loops
  off page boundaries. This is the **exact wave-7 "AppleTalk-PAP folded into Cn00-card" category error**
  repeated — and ironically the bit-bang transport is MORE frontier/HW-bus relevant than either captured
  transport, yet got zero primitives.

**Walked WELL (credit due)**: `aug.easyaccess` is the wave's best-walked NEW zone — the four deep math/io
kernels (`pointer_velocity_ramp` 8.8 sub-pixel accumulator, `signed_axis_clamp`'s `bvs`-corrected overflow
compare, `register_full_deadlock_breaker`'s full hang-chain, `fake_pointer_inject` with the 6-Jun-91 Lyons
XBA fix) are distilled below the manuals. `aug.closeview`'s scanout/zoom cluster
(`scanout_zoom_resample` + `virtual_shadow_screen` bank-`$01` double-buffer + `scb_per_scanline_replicate`)
is coherent and card-relevant, and `cursor_tracking_viewport` harvested BOTH dated bug-fixes (BRC #68609,
#65723). `gsos.p8`'s firmware/bus stratum is genuinely strong — the class-0 MLI ABI (first-opcode-`JMP`
Double-Exposure compat, `scnums` perfect-hash, RTI-shaped atomic restore), `smartport_call_thunk` (three
dated fixes), the 4-priority `irq_claim_chain`, `bank_resident_trampoline` (CAUTIONS rules 1-5), and the
**KEEP-BOTH `prodos_mli_dispatch`↔`syscall_dispatch` call-ABI pairing was the correct architectural call.**
`aug.cdev.setstart`'s dual HI×firmware lens surfaced four bus prims a software walk misses
(`boot_override_modifier_key`, `cdev_dynamic_rect`, `bram_anomaly_repair`, `checkbox_bram_bind`) and the
end-to-end boot-launch contract. `aug.cdev.namer`'s four io session/structural prims
(`nbp_client_session`, `async_poll_completion_retry`, `live_rescan_diff_rebuild`, `nbp_tuple_buffer_walk`)
are deep and accurate. `gsos.setupfiles`' `version_gated_runtime_patch` is the in-source P-tier ancestor
of the ADR-0007 conformance gate. `aug.cdev.appleshare` shipped 3 legitimate non-obvious asm-idiom prims
(`stack_squeeze_callee_pops`, `apw_asm_idiom_macros`, `edit_code_dispatch`) and correctly declined to
re-fork the AFP/NBP net stack.

**Where the gap is CONCENTRATED**: (1) `gsos.p8` FS-engine (the headline — a regional under-walk a
piece-average census cannot see); (2) `aug.mediactl` P2000 (a category-error mis-fold); (3) a recurring
**occ-bump ROUTING failure** — `gsos.setupfiles` and `aug.closeview` routed real techniques to
weaker/wrong canonical entries (or wrong DOMAIN) when exact existing entries were available; (4) a
**build-fidelity gap** — `aug.cdev.network` framed `#if Ethernet`-compiled-out code as shipped behavior;
(5) the recurring **"exhaustive / nothing left" self-claim**, refuted on coverage grounds in setstart,
closeview, network, p8, and setupfiles.

---

## Census table

| piece | source KLOC | new prims | KLOC/prim | verdict |
|---|---:|---:|---:|---|
| `aug.cdev.setstart` | 2.91 | 13 | 0.224 | OK — WATCH-on-depth (Pascal shell + START launcher skimmed) |
| `aug.cdev.general` | 1.46 | 3 | 0.49 | OK — WATCH (false apply-live delineation) |
| `aug.cdev.appleshare` | 9.57 | 3 | 3.19 | **WATCH** (worst ratio; HI-helper stratum under-walked) |
| `aug.closeview` | 10.33 | 9 | 1.15 | OK — 2 mis-folds + 3-4 prims left on table |
| `aug.cdev.network` | 1.55 | 1 | 1.55 | OK — WATCH (un-walked 6th file + build-fidelity) |
| `gsos.p8` | 12.40 | 12 | 1.03 | **OK by gate / GAPS-FOUND (regional under-walk)** |
| `aug.mediactl` | 15.30 | 11 | 1.39 | OK by gate / **category mis-fold (P2000)** |
| `aug.cdev.namer` | 3.97 | 7 | 0.57 | OK — WATCH (rename protocol dropped) |
| `aug.easyaccess` | 2.34 | 9 | 0.26 | OK — best-walked NEW zone; fold-zone gaps |
| `gsos.setupfiles` | 2.68 | 7 | 0.383 | OK — WATCH (occ-bump routing errors) |
| **WAVE-8 total** | **62.51** | **75** | **0.83 avg** | **no gate fired; gap is regional + categorical, not density** |

---

## A. MISSED REUSABLE PRIMITIVES (PASS-2 should add)

### `gsos.p8` — the ProDOS on-disk file-system engine family (the dominant gap)

The single FIRMWARE/BUS lens treated the on-disk file system as "software paraphrase" and walked past it.
But the on-disk FORMAT is a foundation-freeze bus-equivalent contract, and `diskiigs` already implements
pieces of it with no authoritative source. PASS-2 should lift the following family from `MliSrc.aii`
~3992–7100 and pair the STORAGE engines the way the wave correctly paired the CALL fronts.

#### A1. `prim.io.prodos_file_storage_tree` — HIGH-VALUE (io)
The core ProDOS tree-structured file storage model (seedling/sapling/tree; key/index/master-index blocks;
sparse files). SOURCE: `MliSrc.aii` `read`@5738, `write`@6080, `rdposn`@5200, the `tindx` index-block walk
with sparse-block detection (`(tindx),y` both address bytes zero = hole, skip device IO @5829-5834),
`gfcbstyp` + tree-vs-directory branch (`tread`/`dread` 5775-5777), the storage-type model
(`seedtyp=1`@178, `tretyp`, `fcbstyp`@258, `fcbidxb`/`fcbdatb`@264-265), the `rdfast` bulk-block fast path
(5799-5847). This is the most reusable and most "deeper-than-the-manuals" algorithm in the piece.
**Cross-edges**: `diskiigs` (on-disk read/write of images); `prim.loader` (SYS/S16 load reads through this
engine); the GS/OS ProDOS FST = the class-1 on-disk-format sibling (KEEP-BOTH pair, like the MLI dispatch).

#### A2. `prim.io.volume_bitmap_alloc` (io)
The ProDOS on-disk FREE-BLOCK bitmap allocator with a one-page-at-a-time in-core cache and VCB free-count
coupling. SOURCE: `alc1blk`/`srchfre`/`getbits1`/`getbits2`/`bitfound`@4982-5048, the deallocator
`deall`/`deall1-4`@4940-4977, the bitmap-PAGE cache `fndbmap`/`gtbmap`/`upbmap`/`nxtbmap`@5051-5130,
`wrtbmap`@5137, VCB free-count tracking (`vcb`+`vcbtfre`@5036-5044), the `h_bmap`/`vbmap` on-disk pointer
(@229,7905). **DISTINCT from the existing `prim.system.page_protect_bitmap`** (the `$BF58` MEMORY bitmap) —
different address space, lifetime, and consumer. At risk of being assumed-covered because the piece ships
exactly one prim named "...bitmap." **Cross-edges**: `diskiigs` (block alloc when minting/writing images);
`prim.system.page_protect_bitmap` (the easily-confused MEMORY-side twin — KEEP-SEPARATE).

#### A3. `prim.io.prodos_directory_search` (io)
ProDOS on-disk directory traversal + file-entry-record model. SOURCE: `findfile`/`lookfile`@4318/4328,
`preproot` (volume→VCB find)@4528, `looknam` (name match in a dir block)@4483, the directory-block
forward-link walk (`gbuf+2/+3`, `lookfil2`@4379-4390), subdirectory descent (`dirtyp` check + `d_frst`),
the phantom-root + slot-3/RAM special cases (4331-4357); the on-disk directory HEADER record
(`hnlen`/`hpass`/`hattr`/`hcent`/`hrblk`@212-228) + the file-ENTRY record `dfil`
(`d_stor..d_dhdr`@7912-7927). `setpath` (folded into the captured pathname prim) only PARSES the textual
path — `findfile` WALKS the on-disk directory, an entirely separate algorithm and data model.
**Cross-edges**: `diskiigs` (directory enumeration / extract); `pathname_parse` (produces the names this
consumes); the GS/OS ProDOS FST directory walk (class-1 sibling).

#### A4. `prim.io.vcb_volume_mount` (io)
The online-volume cache: mount a volume, track total/free blocks + root + bitmap pointer, detect a SWAPPED
disk, gate by open-file count. SOURCE: the VCB constants
(`vcbnml..vcbopnc`@232-249: `vcbtblk`/`vcbtfre`/`vcbroot`/`vcbdmap`/`vcbcmap`/`vcbopnc`), `online`@3882,
the VCB walk `nxtfvol`@3858, `vcbstat` bits (`$80`=files-open, `$40`=disk-switched @238). Distinct from
the captured `smartport_device_enum` (which probes the DEVICE table; this caches VOLUMES).
**Cross-edges**: `prim.io.smartport_device_enum` (devices vs volumes — adjacent, not the same);
`diskiigs` (volume identity / free-space reporting); the GS/OS VCR/online twin.

#### A5. `prim.io.file_mark_eof_model` — medium (io)
The ProDOS file POSITION model: 3-byte mark/EOF, read-clamp-to-EOF, and the newline-character read-
termination mode (an app-visible ABI feature). SOURCE: `setmark`/`getmark`@5181/5164, `seteof`/`geteof`
@6539/6711, `calcmrk`@6023 (position-after-IO with mark>eof test), the newline read mode
(`newline`@6724, `fcbnewl`/`fcbnlmsk`@261/272), the 3-byte `fcbmark`/`fcbeof`@266-267, the read EOF-clamp
@5749-5763. Could fold WITH A1, but the newline-read mode is a distinct read-call contract.
**Cross-edge**: `prim.io.prodos_file_storage_tree` (mark drives the index-block lookup).

#### A6. `prim.io.ram_disk_synthesized_volume` — MIS-FOLD (io)
**Ram.n was folded into `prim.io.block_driver_vector_table` as a bare "driver-side instance" occ-bump.**
That is under-scoped: Ram.n presents AUX + language-card RAM as a ProDOS volume by (a) bank-switched block
transfer (`STORE80`/`WRCARDRAM`/`ALTZP` + the monitor MOVE/XFER `$C311`/`$C314`) and (b) SYNTHESIZING the
volume directory (block 2→card VDIR) and bitmap (block 3) and remapping (block 4→card block 0). "A vector
in `devadr01`" captures only the registration, not the synthesized-volume + aux-memory-store mechanism.
**Corrective**: lift this io prim; keep the `devadr01`-registration occ-bump on `block_driver_vector_table`.
**Cross-edges**: `diskiigs` (synthesize a minimal ProDOS volume); A2 (it fabricates the same on-disk
structures the volume bitmap allocator manages).

### `aug.mediactl` — the Pioneer-2000 bit-bang transport (the repeated category error)

P2000 shares `EntryStuff`/`DynamicExits`/the `media_transport_driver_contract` with the SCSI + serial
drivers, but its transport bottom-half is wholly new and is the most card/frontier-relevant in the piece.
**The fold should be UN-DONE**: promote P2000 to a THIRD distinct transport (aux byte `$0430` = game-port)
and lift its 2-3 own HW-bus primitives.

#### A7. `prim.io.bitbang_pwm_remote_xmit` — HIGH-VALUE (io / HW-bus contract)
A GPIO bit-bang with explicit on-wire framing: a GS-host driving a timed 1-bit output line. SOURCE:
`P2000.aii` `SendCmd`/`SendCmd2`/`SendIt`/`SendByte`@362-505 — toggles `AnnLow`(`$C058`)/`AnnHigh`(`$C059`)
to emit leader (`AnnLow` 8 ms + `AnnHigh` 4 ms) + sync preamble `$A8,$57` + command byte + its 1's-
complement (`eor #$ff`, error detection) + a 19.5 ms trailing gap; `SendByte` sends low-bit-first, encoding
1 vs 0 by the HIGH-pulse width. Command vocabulary is BINARY codes (`$17` play, `$18` pause, `$47/$46`
speed, `$54` still — `MCPlay`/`MCPause`@1428-1560), NOT ASCII. The third realization of
`media_transport_driver_contract` and the direct analog of the A2Fusion card driving a framed command over
a 1-bit timed output. **Cross-edges**: `prim.io.media_transport_driver_contract`;
`prim.io.cycle_exact_busywait_speed_forced` (its timing); `prim.io.gameport_completion_poll` (its
completion side); A2Fusion card timed-GPIO output (PIO-clocked single-line transmit).

#### A8. `prim.io.cycle_exact_busywait_speed_forced` (io / HW-bus timing)
A clock-exact, speed-forced, IRQ-masked, page-boundary-pinned busy-wait timing contract. SOURCE:
`P2000.aii` `Delay`/`Delay5`@311-360 (cycle-counted loops calibrated to the 1.023 µs IIgs cycle, EACH
guarded by the comment "located here so we are certain that it doesn't cross over a page boundary causing
extra cycles"); `SendCmd`@380-401 reads `CYAReg`(`$C036`), forces 1 MHz "so we know speed," then restores;
`SendIt` does `php/sei … plp` around the frame. Exactly the stratum the firmware/driver lens exists to
surface. **Cross-edges**: A7 (consumer); cross-leg `rp2350 clk_sys quantization` / PIO-timed card output
(both "guarantee cycle-exact output on a host whose clock can change").

#### A9. `prim.io.gameport_completion_poll` (io / HW-bus contract)
The GPIO-INPUT dual of the captured `serial_fw_status_poll`: poll a device-done status line off a game-port
input pin under a tick-deadline. SOURCE: `P2000.aii` `CheckDone`@519-542 (reads `BUTN0-3` `$C060-$C063`,
returns carry=done); `MCReadPStr`@1037-1140 is NOT a serial read — its own comment says all it wants is
"return carry clear if command is completed within TimeOut," looping `CheckDone` under the same
`GetTick`/`over_flag` deadline as P4200's char-read. Distinct from `line_read_timeout_terminated` (reads
bytes). **Cross-edges**: `prim.io.line_read_timeout_terminated` (shares the rollover deadline, different
sensed condition); `prim.io.serial_fw_status_poll` (sibling: GPIO-input vs firmware-call); A7.

### `aug.cdev.setstart` — the START launcher + the recognition-skipped Pascal shell

The dual HI×firmware lens was strong on the asm body; the misses are in the Pascal shell (`SetStart.p`,
recognition-skipped wholesale) and the `Startup.Aii` START launcher (treated as just an occ-bump).

#### A10. `prim.system.transient_owner_id_lifecycle` (system)
The transient plug-in memory-ownership identity: alloc tagged with a disposable DA-type ID, mass-freed on
teardown, with the load-bearing DUAL-ID rule that surviving handles use a longer-lived ID. SOURCE:
`SetStart.aii` `doInit` (`pea $5000 ;ID type = DA` / `_GetNewID` → `ownerID`; all transient NewHandle/prefix
buffers tagged); `doClose` `_DeleteID` mass-releases; CRUCIALLY `loadResource` owns its handle via
`ldx #$0202` (MMStartup/app master ID) precisely because that handle is handed to MessageCenter in `doBoot`
and must SURVIVE the CDEV's `DeleteID`. Fundamental to every Orchard CDEV/NDA/delegated surface.
**Cross-edges**: `prim.system.prefix_save_restore`; `prim.io.message_center_handoff` (handoff handle must
NOT be DA-ID owned — this ownership rule is the seam between the two); `prim.hi.cdev_host_contract`.

#### A11. `prim.io.pathname_split_at_separator` + the `string_ellipsize` family — FOLD across pieces (io / graphics)
A separator-agnostic GS/OS-class-1 pathname split into {dir-prefix, leaf} with a zero-copy in-place
length-word trick. SOURCE: `Startup.Aii` `@found` (reads the path's LEADING char as the separator, backscans
for its last occurrence, overwrites the length word in-place to form a class-1 dir-substring, SetPrefix-0,
restores real length); `SetStart.aii` `getMenuName` (backscan `cmp #:` to isolate the leaf);
`current_app` (concatenate loader-dir + name) — the same idiom 3×. **This folds with two cross-piece
findings**: (a) `aug.cdev.network`/`aug.cdev.logon`/`aug.cdev.namer`/`aug.cdev.netprinter` each carry a
VERBATIM copy of `ple.aii` (whitespace-only diffs) holding the pixel-width MIDDLE-truncation routine `ple`
(`_StringWidth` of the whole pstring vs rect width minus two 10 px margins; accumulate `_CharWidth` from
both ends to the midpoint; splice `left + '...' + right` + `_DrawString`) — and the library ALREADY flags
`graphics/menu_path_ellipsize.spec.md` → `prim.graphics.string_ellipsize` as a pending measure-mode merge,
which `string_ellipsize.spec.md` does NOT yet exist to satisfy; (b) `setstart`'s `menu_path_ellipsize`
under-scoped the strip-to-leaf backscan as an ellipsize "pre-pass." **PASS-2**: lift
`pathname_split_at_separator` as its own io prim; STAND UP `prim.graphics.string_ellipsize` with the
measure-mode parameter (right-truncate ‖ pixel-width middle-elision), have `string_ellipsize` REFERENCE
`pathname_split` for the leaf pre-pass; DEDUP `ple.aii` across the 4 CtlPanel CDEVs (do not let 3 of them
silently drop it). **Cross-edges**: `prim.system.prefix_save_restore`; `prim.graphics.menu_path_ellipsize`;
`prim.hi.list_member_draw` (the `ple` cell-draw wrapper — see A11b); `prim.io.message_center_handoff`
(consumer splits the handed-off path).

> A11b. `ple.aii` also carries a list-cell-draw idiom (`_GetPenState`/`_GetTextMode` bracket → `_EraseRect`
> → draw elided name → member-flag `and #$80` → `_InvertRect` if selected → restore). This is an earlier
> hand-rolled sibling of `prim.hi.list_member_draw` (StdFile `MyDraw`) and should OCC-BUMP it, not be dropped.

#### A12. `prim.system.sysprefs_dialog_bracket` (system)
Bracketing a file probe with `SetSysPrefs $8000` to enable (then disable) the GS/OS mount/insert-disk
dialog — a reusable boot/launch behavior and a USER-VISIBLE boot invariant the differential oracle must
reproduce. SOURCE: `Startup.Aii` `lda #$8000 / sta prefFlag / _SetSysPrefsGS` immediately before
`_GetFileInfoGS` (target-exists probe), then `php / stz prefFlag / _SetSysPrefsGS / plp` (comment "display
Mount dialog"). The `boot_launch_config` spec omits it entirely. **Cross-edges**:
`prim.hi.boot_launch_config`; `prim.system.machine_capability_gate`.

#### A13. `prim.hi.cdev_degraded_fallback_panel` — MIS-FOLD (the cdev_host_contract wholesale skip) (hi)
Graceful-degradation HI: a CDEV that cannot initialize instantiates a faithful "out of order" static panel
instead of broken controls. SOURCE: `SetStart.p` `CreateCDEV` (`if goodInit then NewControl2(...,Ref(1))
else NewControl2(...,singleResource,Ref(2))`); `SetStart.r` `rControlTemplate(2)` StatText "Out of order
control" + `rTextForLETextBox2(2)` "We are experiencing technical difficulties…"; pairs with `doRect`'s
init-fail height=32. **The `cdev_host_contract` occ-bump dismissed the whole Pascal shell as "just the
12-message dispatch"** — but the `goodInit` dual-control instantiation is a specific reusable behavior, not
generic dispatch. Only the rect side (height 32) was captured. **Cross-edges**:
`prim.hi.cdev_dynamic_rect` (the height-32 twin); `prim.hi.cdev_host_contract`.

#### A14. `prim.hi.menu_item_template_string` (hi)
The IIgs `InsertMItem` item-template byte format: meta-char + title slot + embedded item-ID word + CR
delimiter + `.`. SOURCE: `SetStart.aii` `bootname` Proc (`dc.b '==' / dcb.b maxNameLen,$20 / dc.b '\H' /
dc.w 2 / dc.b $0d / dc.b '.'`); `getMenuName` splices the leaf at `bootname+1`; the embedded `dc.w 2` IS the
item ID later marked via `pea 18 / pea 2 / _SetMItemMark`. `menu_path_ellipsize` and
`popup_menu_path_binding` model `bootname` as a flat string buffer and miss that it is a pre-formatted item
template carrying the item ID — load-bearing for the `SetMItemMark` checkmark logic. **Cross-edges**:
`prim.hi.popup_menu_path_binding`; `prim.graphics.string_ellipsize`.

### `aug.cdev.namer` — the printer-rename application protocol (the CDEV's reason to exist)

The network-TRANSPORT half was captured deeply; the APPLICATION-LAYER protocol — the CDEV's whole purpose —
was dropped as "ORIGINAL composed / per-device DATA."

#### A15. `prim.io.network_printer_rename_protocol` — HIGH-VALUE (io)
The documented device-administration command grammar the Namer exists to perform. SOURCE: `rename.aii`
`riw`@606-661 (ImageWriter in-band rename = ESC-`b` then new-name pstring + device-type pstring + 0
terminator); `rlw`@680-756 (LaserWriter rename = TWO sequential PWrites — first `serverdict begin 0
exitserver`<CR>, then `statusdict begin(<name>)setprintername end`<CR>); `cls`+`spquery`@424-463 (the
spooler-identify query `%%?BeginQuery: rUaSpooler … %%?EndQuery true`<CR>, reply tested against `af`).
The lens explicitly says the value is the PROTOCOL CONTRACTS, not the menu plumbing — yet exactly that was
dropped. **Cross-edges**: `prim.io.qd_to_postscript_emit` (shared LaserWriter admin/query vocabulary);
`prim.io.printer_driver_dispatch`; `prim.io.pap_print_session`.

#### A16. `prim.hi.modal_dialog_item_morph` (hi)
Morph an open modal IN PLACE (vs close+open a second dialog). SOURCE: `rename.aii` `rtp`@177-231 — after
commit, 5× `_RemoveDItem` (ok, cancel, title…), 2× `_GetNewDItem` (status button + "Looking for the
printer…"), `_DrawDialog` repaint, then `_SetIText(#3, "Renaming the printer…")`. The single dialog is
repurposed from the "enter new name" phase to a "working" phase without close/reopen — distinct from
`modal_event_pump` (loop-only) and `dialog_template_relocate` (static patch). Reusable for Orchard
wizard/progress modals. **Cross-edges**: `prim.hi.modal_event_pump`; `prim.hi.dialog_item_template`;
`prim.hi.dialog_template_relocate`.

### `aug.easyaccess` — the toolbox-patch / reconcile FOLD zone

The NEW-primitive zone is deep; the FOLD zone is not held to the same below-the-manuals bar.

#### A17. `prim.system.toolbox_fpt_replace` — MIS-FOLD (system)
A GENERIC patch-any-toolset-trap-via-private-function-pointer-table mechanism — the load-bearing substrate
for Orchard's defproc/manager interception bridge. SOURCE: `EasyAccess.aii` `NewTSFuncPtr`
(`_GetTSPtr` → `_GetFuncPtr` saves OLD vector → `_NewHandle` a count*4 table → zero-fill → install the one
target funcptr → ALWAYS sets BootInit (func 1, offset 4) to a stub → `_SetTSPtr`; caller does
`_SetDefaultTPT` for permanence). Install calls it for BOTH `GetNextEvent` (`$0A06`, Event Mgr) AND
`DrawMenuBar` (`$2A0F`, Menu Mgr). **The wave folded this into `prim.io.event_stream_filter` as a "2nd
witness" — a CATEGORY ERROR**: `event_stream_filter` is the Event-toolset CLAIM/SUPPRESS pattern (own
GetNextEvent, peek via OSEventAvail, CONSUME via GetOSEvent, MUTATE the caller's event-mask).
EasyAccess's `MyGetNextEvent` does NONE of that — no mask-mutation, no consume, no suppression; it runs a
2 Hz housekeeping poll + glyph redraw and tail-forwards every event unchanged. And the SAME mechanism
patches the Menu Mgr (not event filtering at all). **Corrective**: lift `toolbox_fpt_replace` as its own
system prim (with the permanent-install/`SetDefaultTPT` + mandatory BootInit-stub variant); back out the
`event_stream_filter` occurrence bump from this piece; route the wrappers to `screen_damage_detect` plus a
"rate-limited housekeeping piggybacked on a hot toolbox trap" note. **Cross-edges**:
`prim.io.event_stream_filter` (consumer); `prim.graphics.screen_damage_detect`; `prim.system.tool_callframe`;
`gsos.setupfiles` A20 + `aug.cdev.general` A22 (the Orchard interception-bridge family).

#### A18. `prim.hi.hw_state_indicator_reconcile` (hi)
The ROM-03 accessibility-feedback path: poll a hardware-native feature's packed status, edge-detect EACH
field independently, drive a multi-state UI indicator only on change. SOURCE: `EasyAccess.aii`
`CheckADBMicro` (~70 lines): `ReadMicroByte(mcMicroStatus $12) & mcStickyKeysOn` vs `LastState`;
`ReadMicroByte(mcStickyBits $11) & mcStuckMask` vs `LastStuckState`; `& mcLockMask` vs `LastLockState`;
each edge drives `SetOn/Off/Stick/LockImage`. The hardware-native TWIN of the ROM-01 software StickyKeys
glyph — the exact dual-surface pattern `gsos-modification-posture` wants modeled. The candidate collapsed
the whole machine to a one-line "micro-RAM read" under `hw_modifier_reconcile`. **Cross-edges**:
`prim.graphics.status_glyph_xor_overlay`; `prim.system.machine_capability_gate`;
`prim.hi.sticky_modifier_latch`.

#### A19. `prim.io.rollover_batch_filter_pipeline` — dropped-after-naming (io)
Batch-then-emit ordering: BOTH rollover keys traverse the full transform chain BEFORE either is posted, so
latched-modifier/MouseKeys state is consistent across the 2-key batch. SOURCE: `EasyAccess.aii`
`KBCompletion` (reads 2 raw key bytes; runs `TestForReset`→`StickyKeys`→`MouseKeys` on key1; then the SAME
chain on key2; THEN `PostKey` key1, `PostKey` key2, `FreeModifiers` once). **The §0 recon table EXPLICITLY
marked this NEW as `srq_completion_keyfilter`, then it vanished from the 9 shipped candidates** (silently
merged into `adb_keyboard_interpose`). **Cross-edges**: `prim.io.adb_keyboard_interpose`;
`prim.io.synthetic_key_injection`; `prim.hi.sticky_modifier_latch`.

### `gsos.setupfiles` — the driver-trap + FST-registry stratum

The OS-internals/driver lens specifically dropped the driver-trap-discovery and FST-enumeration — exactly
the hardware/driver-contract material the lens exists to catch — and routed two techniques to weaker
generic targets when EXACT canonical entries existed.

#### A20. `prim.io.driver_entry_discover_via_trap` — MIS-FOLD (io)
Capture ANOTHER module's private fast entry point by installing a trap, triggering it once, and reading the
callback return address — so subsequent hot calls JSL the driver directly and bypass the dispatcher.
SOURCE: `QuickConsole.aii` `trap_handler` (reads `4,s`, `sbc #$0003` to recover the console driver's
internal `jsl` call-site, patches it into `console_address`); `get_console_entry` (the
`Reset_Trap $8007`→`Add_Trap $8006`→`Reset_Trap $8007` triple-DControl that TRIGGERS the just-installed
handler so it captures the entry and uninstalls in one shot). **The candidate folded `trap_handler` into
`prim.io.return_addr_self_locate` — a CATEGORY ERROR (the AppleTalk-PAP analog)**: `return_addr_self_locate`
masks its OWN return address to find its OWN enclosing DIB record; `trap_handler` does the opposite (reads
the return address to capture the CONSOLE DRIVER's call-site as a forward-callable entry). Same `read 4,s`
mechanic, OPPOSITE semantics. **Corrective**: lift this io prim; keep `return_addr_self_locate` only as a
"related-mechanic" cross-edge. **Cross-edges**: `prim.system.user_trap_vector` (the trap INSTALL side — the
existing canonical add_trap/reset_trap console contract the candidate folded into the generic
`gsos_device_call_thunk` instead); `prim.patch.scm_callpath_interpose` (the consumer JSLs the discovered
entry); `prim.patch.version_gated_runtime_patch` (ConsPatch's GetVectors-status discovery is the sibling).

#### A21. `prim.io.fst_registry_enumerate` (io)
A CLIENT-side FST-registry enumeration: find a loaded FST by ID, read its version, fail-soft if absent.
SOURCE: `ATResponder.aii` `realinstall` `@L1` loop (`inc FSTNumber` / `GetFSTInfo $202B` / `cmp FSTID,
#$000D (AppleShare)` / `bne @L1` / `no_fst: stz FSTVersion`). **This routine has NO row in the self-check
table** — `realinstall` jumps from MAIN straight to the reset splice and skips the FST-version body.
Distinct from the existing `fst_module`/`fst_error_priority`/`read_only_fst_gate`. **Cross-edges**:
`prim.io.fst_module`; `prim.io.boot_fst_path_resolve` (both probe the `$000D` AppleShare FST identity);
`prim.io.device_probe` (sibling enumeration shape).

### `aug.cdev.general` — the prefs-commit taxonomy (a false delineation to correct)

#### A22. `prim.hi.setting_apply_via_manager` — MIS-FOLD + false delineation (hi)
Apply a setting LIVE by calling the OWNING TOOLBOX MANAGER's setter (Menu Mgr / Misc-Tool) rather than
poking a hardware register — including the manager-only variant where the manager (not BRAM) holds the
durable copy. SOURCE: `general.aii` `hhm`@394 (menu-blink: `_GetCtlValue`/`dea` then `_SetMItemBlink` to
apply live AND `rbp $5e / and / ora / wbp $5e` to persist = a DUAL commit); `hhm7-hhm9`@457/514 (keyboard
TRANSLATION: `_SetKeyTranslation` with NO `wbp` at all = commit-via-manager ONLY, read back via
`_GetKeyTranslation`). **The wave folded menu-blink into `bram_param_accessor` as a pure RMW (dropping the
live-apply half) and DECLARED — falsely — that all non-speed settings are "persist-only BRAM."** The
correct taxonomy has 4 categories: (a) persist-only-BRAM (cursor `$2f`, mouse `$33`, dclick `$2e`, langs
`$29`/`$2a`); (b) BRAM + hw-register (speed `$20`/`$E1C036`); (c) BRAM + toolbox-call (menu-blink
`$5e`/`_SetMItemBlink`); (d) toolbox-call ONLY, no BRAM (translation/`_SetKeyTranslation`). Directly Orchard-
relevant: a live scheme/skin change must call the owning Window/Control/Menu defproc to take effect.
**Cross-edges**: `prim.io.live_register_setting_writethrough` (the hw-register sibling — its EVIDENCE
section needs the factual correction); `prim.io.bram_param_accessor`; Orchard defproc/scheme apply-live ↔
Mac Appearance Manager live-apply convention.

#### A23. `prim.hi.control_index_value_codec` (hi)
A reusable BIDIRECTIONAL codec between a popUp's 1-based menu index and a toolbox/API's possibly-SPARSE
value space (sentinels like `$ff`, a "none"=0 special case), with symmetric encode-on-hit / decode-on-init
halves that MUST be exact inverses. SOURCE: `general.aii` `hhm7-hhm9` ENCODE (ctl-value-1==0→0 'none';
==1→`$ff` 'standard'; else `ina`→v) and `icc2`/`icc3` DECODE (`cmp #$ff`→2; 0→1; else v+1). The wave
treated this as a trivial "+1/-1 convention"; the non-linear sentinel remap is the reusable, load-bearing
part (an asymmetry shows the wrong popUp item on reopen). **Cross-edges**: `prim.hi.control_template`;
`prim.hi.menu_record`; A22.

### `aug.cdev.appleshare` — the HI-helper stratum + AFP change-password

The self-claim "every routine maps 1:1 to an already-distilled C technique" is FALSE for the asm CDEV's
hand-rolled Control-Mgr helpers, which the C/DialogMgr form got for free and so were never distilled from
EITHER implementation.

#### A24. `prim.hi.control_by_id_dispatch` (hi)
The Control-Manager-native "apply a toolbox op to the control identified by its stable resource item-ID on
the current port" accessor family. SOURCE: `AppleShare.aii`@1516-1688: `CtlHandleByID` (`_GetPort` +
`_GetCtlHandleFromID`), `HiliteByID`, `HideByID`, `ShowByID`, `SelectLEByID`, `SetCtlValByID`, `BlinkByID`;
used pervasively (`SetupHadConn`, `SetPassword`, `DoConnectAs`). The same `_GetCtlHandleFromID`-by-ID idiom
recurs across the directconnect/monitor/sound/appleshare candidates yet was never lifted. Distinct from
`hi/dialog_item_as_control` (DialogMgr refCon model) — this is the plain-window Control-Mgr accessor.
Directly relevant to Orchard's `pv_chrome` Control-Manager model. **Cross-edges**:
`hi/dialog_item_as_control`; `hi/edit_code_dispatch` (its focus-resolution IS an instance of this family —
the shipped spec should cite it rather than inlining); `hi/control_record`.

#### A25. `prim.hi.double_click_detect` (hi)
The canonical MANUAL double-click detector for any event loop NOT using TaskMaster: time-threshold
(`_GetDblTime` BRAM rate) + spatial manhattan-distance threshold + last-event state machine. SOURCE:
`AppleShare.aii` `TestDoubleClick`@5197-5300 (gate on mouseDownEvt, then `event.when - lastWhen <
_GetDblTime()` AND `abs(dV)+abs(dH) < 5 px` (abs via `EOR #$FFFF/INA`), then update `lastWhen`/`lastWhere`).
`tb.events` captured `GetDblTime` only as a tick-VALUE accessor; the detection ALGORITHM was never lifted.
**Cross-edges**: `hi/text_selection_model`; `system/bounded_table_lookup`; `hi/scrolling_list_viewport`
(double-click-in-list drives `BlinkByID` + mount-on-double-click).

#### A26. `prim.io.afp_change_password_xchg` — MIS-FOLD (io)
The AFP `FPChangePassword` cryptographic UAM exchange — a two-way DES construction `C(old; key=new)` ++
`C(new; key=old)`, distinct from the single-DES login challenge-response. SOURCE: `AppleShare.aii`
`ChangeIt`/`TryChange`@6372-6437 (FPChangePass packet = UAM + username, then `DESOldByNew` followed by
`DESNewByOld` written back-to-back into `cmdBuf`; preceded by the confirm-retype compare @6207-6313).
**NEITHER `afp_login_uam_negotiate` NOR `afp_capability_negotiate` covers change-password** (they note only
the ChangePasswordBit capability flag); the wave classified it as composition. **Cross-edges**:
`io/afp_login_uam_negotiate`; `math/des_block_cipher`; `io/credential_message_cache` (a successful change
must invalidate/update the cached server credential else AutoLogon is stale).

#### A27. `prim.io.flow_control_command_retry` — medium (io)
Synchronous retry-on-flow-control-busy wrapper for ASP commands: re-dispatch until any result other than
`SPTooManyCalls` (the server's "too many concurrent ASP commands" back-pressure). SOURCE: `AppleShare.aii`
`RetryCommand`@1703-1728; called by `SetupHadConn` (FPGetUserInfo), `GetStatus`, the login path. Distinct
from `io/async_poll_completion_retry` (busy-SENTINEL poll, escalating budget) and the `nbp_async_list_fill`
retry-on-NBPBusy (a different error code + scope). **Cross-edges**: `io/async_poll_completion_retry` (the
async sibling); `io/session_call_client`; `system/apw_asm_idiom_macros`.

### `aug.closeview` — Core.aii's frame-box / overlay / BRAM / palette sections

The scanout/zoom cluster and the HI accessibility behaviors are well captured; the misses are concentrated
in four un-dispositioned Core.aii regions (~1,800 lines), plus two mis-folds.

#### A28. `prim.graphics.frame_outline_saveunder` (graphics)
A thin animated rectangle-OUTLINE marquee drawn straight to the SHR raster (RealScreen stores, not via QD),
with adjustable `BoxLineWidth`, a 5 px margin, edge-clamping, and a save/restore-UNDER of the pixels beneath
each of the 4 edges. SOURCE: `Core.aii` `DrawFrameBox`@3847, `BlackOutLineH`/`BlackOutLineV`@3992/4061,
`EraseFrameBox`/`EraseFrameBox2`@4116/4148, `RestoreLineH`/`RestoreLineV`@4273/4352 — ~560 lines with ZERO
disposition (not a prim, not a recorded skip). Reusable for Orchard focus rings, selection marquees, the
magnify-region indicator. **Cross-edges**: `prim.graphics.saveunder_cursor` (same save-under technique,
different object: outline vs masked sprite — the curator should cross-link the family);
`prim.graphics.cursor_tracking_viewport` (the `BigRect` it outlines).

#### A29. `prim.graphics.magnified_overlay_composite` (graphics)
A magnified MOVING OVERLAY (the cursor) resampler with per-object geometry-from-record + right-edge clip,
composited over the already-magnified static background. SOURCE: `Core.aii` `UpdateCursor`@1133-1858 (its
OWN unrolled expanders `ExpandByte`/`_expand2x`..`_expand12x`/`Extra2Lines`/`loop12x` — a DIFFERENT macro
set than `UpdateScreen`'s `_ExpandLineNx`/`_CopyLine`). **The wave silently absorbed ~700 lines into
`scanout_zoom_resample`'s "one technique × 6 powers" exemption** — but the full-screen resampler has fixed
geometry and no per-object clip; the moving-clipped-overlay is a distinct realtime kernel and the core
accessibility behavior under the magnification lens. **Cross-edges**: `prim.graphics.scanout_zoom_resample`
(sibling full-screen variant — its invariants I2/I3 assume fixed full-screen geometry and don't cover this);
`prim.graphics.cursor_tracking_viewport`.

#### A30. `prim.io.settings_bram_codec` — should-be-recorded occ-bump (io)
A VALIDATED settings-record ↔ packed-BRAM-byte persistence codec with an uninitialized-sentinel default +
field range/parity validation-on-read. SOURCE: `Core.aii` `GetCVDefaults`@4676 / `SetCVDefaults`@4748
(`ReadBParam`/`WriteBParam` on `cvBRAM=$5B`; packs `CVStatusRec` ↔ one byte; `$FF`-uninitialized sentinel →
`cvBRAMDefaults`; power validated to 2..12 AND even-or-3). The existing `prim.io.bram_param_accessor` is
only the raw RMW accessor — it does NOT model the sentinel-default + validation layer. **Directly Orchard-
relevant: SET_SCHEME/theme persistence wants exactly this validated-with-default BRAM pattern.** The wave
only hand-waved a speculative "occ-bump if exists" in prose and recorded NO disposition (the target DOES
exist). **Cross-edge**: `prim.io.bram_param_accessor` (the raw accessor this layers validation+default over).

#### A31. `prim.graphics.palette_polarity_invert` — lower confidence (graphics)
The 1× / pass-through high-contrast (white-on-black) accessibility invert applied to the LIVE SHR color
tables. SOURCE: `Core.aii` `FlipColorTables`@4608-4633 (walks `ColorTableData $E19E00`, 16 tables × 32 B,
flips ONLY pure black `$000` and pure white `$FFF` via `eor #$0FFF`). Distinct from `byte_expand_lut`'s
`InvertTable` which edits the pixel-EXPANSION LUT (the magnify-path invert). Under the accessibility lens
the non-magnified high-contrast mode is first-class; the candidates modeled only the magnify-path invert.
**Cross-edges**: `prim.graphics.byte_expand_lut` (the parallel magnify-path LUT invert — `byte_expand_lut`
captures only the LUT half, so the high-contrast behavior is half-specified); `prim.graphics.shr_video_control`.

> **closeview mis-fold (no new prim, but a routing fix):** `FastMultiply`@2802-2858 was classified as
> `prim.system.syscall_dispatch`/`call_dispatch` because the wave saw a jump table and classified by
> MECHANISM — but the table's LEAVES are shift-add multiplies (x×P for P∈{0..10,12,16} via ASL/ROL+ADC;
> the 65816 has no fast multiply). It is arithmetic, not a GS/OS class-1 trap. **Corrective**: occ-bump
> `prim.math.mul_shiftadd` (the "multiply-by-small-RUNTIME-SELECTED constant via a jump-table of per-constant
> shift-add routines" witness). Belongs in `math/`, not `system/io`. Separately, candidate-7 folded the
> cursor-vector splice into a wrong-DOMAIN `prim.io.qd_bottleproc_capture` at occ 1→2, when the canonical
> entry is `prim.GRAPHICS.qd_bottleproc_capture` already at occ.5 — the literal fold mints a split-brain
> duplicate; it should be `graphics/` occ 5→6.

---

## B. MISSED / UNDER-STATED LOAD-BEARING INVARIANTS

**`gsos.p8` (on-disk format correctness):**
- **sparse-block-is-zero-pointer** — a data-block pointer of {0,0} in the index block denotes a SPARSE
  (hole) block; the kernel must NOT issue device IO, returns zeros, and suppresses repeat-IO right after
  (`MliSrc.aii` 5829-5834). *Channel: side-effect / output.*
- **bitmap-page-cache-writeback** — only ONE volume-bitmap page is resident in `bmbuf` at a time (tracked
  by `vcb+vcbcmap`); before reading a different page the current page MUST be written back if dirty
  (`upbmap`) else free-block accounting corrupts (`deall1` 4950-4960 + `bmastat` dirty bit). *Channel:
  side-effect.*
- **directory-integrity-reconcile** — if dir entries are exhausted but a forward-link is zero (or vice
  versa) the search reports `direrr` ("directory messed up"), NOT file-not-found — a structural-integrity
  vs lookup-miss distinction (`lookfil2`/`errdir` 4374-4385). *Channel: errcode-value.*
- **disk-switched-detection** — `vcbstat` bit `$40` (disk-switched) + bit `$80` (files-open) gate whether
  cached VCB/bitmap state is still valid; operating on a swapped disk without honoring it corrupts data
  (`vcbstat` @238). *Channel: side-effect.*

**`aug.cdev.setstart` (boot/CDEV contract):**
- **cdev_default_result_zero_forward_compat** — a CDEV MUST default its function result to 0 for unhandled
  messages so it keeps working when the Control Panel adds new messages (`SetStart.p`: "SetStartCDEV := 0;
  { … so that we will work in future versions … }"). *Channel: output.*
- **code_resource_entry_point_first** — the dispatch function MUST be physically first in the CDEV code
  resource; other routines follow it (`SetStart.p` comment). *Channel: record-layout.*
- **cdev_declarative_capability_gate** — `rCDEVFlags` carries Machine + System version fields the Control
  Panel checks BEFORE loading/calling the CDEV (`CDevIntf.p`); a DECLARATIVE manifest gate DISTINCT from the
  runtime `FWEntry` probe the `machine_capability_gate` occ-bump covers. *Channel: manifest/resource freeze.*
- **boot_launch_differential_quitflags** — launching the configured app uses `quitFlags $C000`
  (restartable / stacked) whereas the Finder fallback does `stz quitFlags` (clean, NOT stacked)
  (`Startup.Aii`). *Channel: side-effect (quit-stack membership).*
- **boot_mount_dialog_prompt** — an unmounted startup-app volume PROMPTS the user (the `SetSysPrefs $8000`
  bracket) rather than silently falling back (`Startup.Aii`). *Channel: side-effect.*
- **cdev_per_message_port_contract** — port state varies by message: BootCDEV runs with QuickDraw NOT
  started, AboutCDEV uses the HELP window's port, all others use the Control-Panel window port
  (`SetStart.p` header). *Channel: side-effect (current GrafPort per message).*

**`aug.cdev.general` (prefs-commit + a latent bug):**
- **manager-only-commit-has-no-BRAM** — keyboard translation (control 8) is committed via
  `_SetKeyTranslation` and is NOT written to any BRAM byte; the owning manager holds the durable copy. The
  `live_register` spec's blanket "all non-speed settings are persist-only BRAM" is therefore FALSE.
  *Channel: side-effect.*
- **control-index-codec-symmetry** — on-hit ENCODE MUST be the exact inverse of on-init DECODE; any
  asymmetry leaves the popUp showing the wrong item after reopen. *Channel: output.*
- **alertwindow-centering-patches-code-not-template (likely latent bug)** — `daw`@574 patches the
  right-x to `daw+1+6` (the CODE segment) not `dawa+1+6` (the template), leaving the template right=0; the
  "clean screen-mode-aware centering" gloss missed that BOTH edges are patched and that the target is
  suspicious. *Channel: output (porting caveat).*

**`aug.cdev.appleshare` (two dated DAL bug-fixes):**
- **list_hit_index_phantom_row_clamp** — after `UDivide` maps a click Y to `itemNum`, the code MUST
  `_GetCtlTitle` total-items and bail if `itemNum >= total`, else a click below the last member tracks a
  PHANTOM checkbox and indexes past the array (dated 25-Mar-93 DAL 6.0.1d15, `AppleShare.aii` 4010-4030).
  *Channel: list-hit side-effect.*
- **findstring_inverted_zero_flag** — `FindString`@5427-5535 returns Z=1 (eq) when the strings DID NOT
  match (explicit @5498 comment) + the 4-Mar-93 DAL loop-branch fix; a consumer must invert. Load-bearing
  for the AFP version/UAM/ChgPwd capability scans. *Channel: output (Z-flag polarity).*

**`aug.closeview` (shutdown + persistence):**
- **shutdown_erase_hygiene** — on shutdown a resident magnify/overlay tool MUST erase its cursor AND its
  frame-box (and `DelHeartBeat` its VBL task, `RestoreSCBs`, screen-shadowing off) because the foreground
  app may leave the QD screen up (ReleaseNotes + `CoreShutDown` 189-224 + `EraseFrameBox`@4865). Captured
  nowhere. *Channel: revert-residue.*
- **bram_settings_validity_sentinel** — a persisted settings byte MUST be range/parity-validated and fall
  back to a baked default when uninitialized: `$FF` → `cvBRAMDefaults`; power 2..12 AND (even OR ==3)
  (`GetCVDefaults` 4697-4712). *Channel: state.*
- **dual_path_invert_pure_only** — the white-on-black invert is realized by TWO mechanisms that BOTH flip
  ONLY pure-black/pure-white (LUT invert for the magnify path; `FlipColorTables` for the 1× path);
  `byte_expand_lut` captures only the LUT half. *Channel: output.*

**`aug.cdev.network` (build-fidelity — one-line ground truth):**
- **shipped_build_is_ethernet_zero** — the shipped 6.0.1 Network CDEV is the `Ethernet=0` BOOT-OS-ONLY
  variant (`makefile -d Ethernet=0`; links only `network.aii.obj`+`networkdata.aii.obj`); independently
  confirmed by the assembled `network.Load` (strings only "Start up with:/ProDOS 8/GS/OS"; `rCDEVFlags`
  DataRect resolves to the `#else {0,0,50,200}`). The LocalTalk/Ethernet media-icon selector was authored
  but conditionally compiled OUT. *Channel: build-config.*
- **ple_aii_not_linked** — `ple.aii` is NOT compiled or linked into the Network CDEV; it is shared
  CtlPanel utility source kept in the tree, not shipped from this piece. *Channel: build-config.*

**`aug.mediactl` (the P2000 bit-bang timing/framing — discarded by the dedup-collapse):**
- **bitbang_delay_no_page_cross** — the cycle-counted `Delay`/`Delay5` loops MUST NOT cross a page
  boundary (an extra page-crossing cycle corrupts the .5 ms calibration); the source pins them with an
  explicit placement WARNING. *Channel: timing.*
- **bitbang_force_cpu_slow** — before bit-banging, the driver MUST force the CPU to 1 MHz (clear `CYAReg
  $C036` speed bit) and restore the prior bit afterward. *Channel: side-effect.*
- **bitbang_irq_masked_frame** — IRQs MUST be disabled (`php/sei`) for the duration of a `SendIt` frame
  and restored (`plp`) after, so no ISR perturbs the pulse-width timing. *Channel: timing.*
- **remote_cmd_complement_framing** — each frame is leader + sync `$A8,$57` + command byte + its
  1's-complement (`eor #$ff`) — the on-wire error-detection check the device validates. *Channel: output.*
- **sendcmd_clears_error_return** — P2000 `SendCmd` MUST return `clc`/A=0 on success (history D20: "Fixed
  strange error return from MCJogN (did clc, lda #0 in SendCmd)"). *Channel: errcode-value.*
- **gameport_binding_required** — P2000 StartUp MUST verify the selected port string == "GAME PORT" and
  return InvalidPort otherwise (history D23). *Channel: errcode-value.*

**`aug.cdev.namer` (PAP client correctness):**
- **pap_pread_reserved_bytes_bug** — the PRead param block MUST carry 2 trailing reserved bytes
  (`netprinter.h`:248 "needed for bug in pap") because PAP writes past the documented end; `pap_print_session`
  carries no such invariant. *Channel: AppleTalk.PAP.*
- **laserwriter_exitserver_persistence** — renaming a LaserWriter is a TWO-write privileged sequence:
  first `serverdict begin 0 exitserver`<CR> (server mode; password 0 = factory default) THEN `statusdict
  begin(<name>)setprintername end`<CR>; without the `exitserver` unlock the rename is not persisted
  (`rename.aii` 744-756). *Channel: AppleTalk.PAP / PostScript (+ security note).*
- **rename_confirm_by_disappearance** — success is confirmed by polling the OLD name's status up to 100×
  until it returns `$805`/`$808` (the old identity must STOP answering); the loop is bounded so a printer
  that never disappears cannot hang the CDEV (`rtp9` 249-262). *Channel: AppleTalk.PAP.*

**`aug.easyaccess` (two dated bug-fixes + a latent OOB):**
- **two_modifiers_must_not_disable_sticky** — BRC #74897 (ReleaseNotes 1.0d4): pressing a SECOND modifier
  while one is down must NOT turn off sticky keys — the 2-key-exit branch is deliberately commented out
  ("*** omit for compatibility with ROM 03 version *** bne @2KeyExit") for ROM-03 parity. *Channel:
  behavior.*
- **sticky_tapcount_invalidated_by_mouse_move** — the same-key repeat only advances `KeyCount` toward the
  5-tap lock if `EMXPos`/`EMYPos` are UNCHANGED; any mouse movement resets the count to 1. *Channel:
  behavior.*
- **permanent_tpt_must_stub_bootinit** — when a zero-filled tool function-pointer table is installed
  PERMANENTLY (`_SetDefaultTPT`), the BootInit entry (func 1, offset 4) MUST be a valid `rtl` stub, else
  the null BootInit in the permanent default TPT crashes at the next boot-init (why `NewTSFuncPtr` "always
  patches bootinit"). *Channel: side-effect / boot.*
- **rollover_batch_then_emit_ordering** — both rollover keys run the full filter chain BEFORE either is
  posted; posting must not interleave with filtering or key1's injection perturbs the state that filters
  key2. *Channel: ordering.*
- **mousekeys_params_live_repolled_2hz** — MouseKeys delay/accel/speed are re-read from BRAM every ~30
  ticks (2 Hz) off the back of `MyGetNextEvent`, so a Control-Panel change takes effect within ½ s with no
  reinstall. *Channel: timing.*
- **bram_speed_index_underclamped (latent OOB)** — `CheckMKeyParams` masks the BRAM speed byte with `and
  #$0F` (0-15) but `MKSpeedData` has only 10 entries; 10-15 reads PAST the table; a faithful re-impl must
  clamp to the actual table size. *Channel: bounds/fidelity.*

**`gsos.setupfiles` (four dated bug-fix invariants):**
- **fst_absent_fail_soft** — when enumerating the FST registry for a possibly-absent FST, a missing FST
  must default version to 0 and CONTINUE the install, never abort (ATResponder 102 fix 24-Jul-89 MSD).
  *Channel: control-flow.*
- **flush_after_write_removable** — after writing a SETUP/prefs file, issue a Flush (`$15`) immediately so
  write-protected/removable media (UniDisk) do not silently lose the write (ATResponder 10B1 fix).
  *Channel: side-effect.*
- **setup_state_hygiene_leave_no_trace** — a boot-time SETUP file MUST save/restore EVERY global OS state
  it perturbs as one consolidated invariant: prefix 0 (GetPrefix/SetPrefix), the SHR byte `$E1C029`, the LC
  state `$C068` + bank-select, and interrupt state (`sei/plp`). The wave captured SHR, LC-bank, and `sei`
  piecemeal but MISSED the prefix-0 save/restore and never unified them. *Channel: side-effect.*
- **fixed_name_bit_masked_in_char_gate** — when version/characteristics-gating a driver, mask off the
  volatile "Fixed Name" bit before comparing because its value changed across OS releases (QuickConsole
  25-Aug-89 GAB: `and #%1111101111111111` then `cmp #$0B60`). *Channel: record-layout.*
- **console_name_length_cap_31** (minor) — the console prompt name-length cap is 31 not 32 (`ReadCon`
  request count `$0031`, 10B1 fix). *Channel: bounded-input.*

---

## C. DEPTH GAPS (SPECs shallower than the deeper-than-manuals bar)

- **`gsos.p8` — THE dominant depth gap (no gate fired, yet the deepest hole in the wave).** The two BFM
  specs (`bfm_call_preprocess` + `fcb_open_shadow`) describe the file-call SCAFFOLDING — the preprocess-flag
  dispatch byte and the open-conflict FCB scan — but neither references the storage engine the dispatcher
  drives. The specs stop at the dispatcher door: a reader would not learn that ProDOS files are
  tree-structured, that there is a volume bitmap, or how a mark maps to a block. `fcb_open_shadow` captures
  the owner-identity tuple {device,header,dir-block,entry#} but stops short of the full FCB record
  (`fcbstyp`/`fcbidxb`/`fcbdatb`/`fcbmark`/`fcbeof`/`fcbuse` 258-268) — the FCB-as-open-file-state model is
  half-walked. This is below the "deeper-than-the-manuals" bar for the entire file-system surface; PASS-2
  must lift A1-A6 and link them to the dispatcher specs.
- **`aug.mediactl` — the contract spec is shallower than the source on its OWN central claim.**
  `media_transport_driver_contract` enumerates the 27-entry vector and asserts "only the per-command
  bottom-half differs," but presents only TWO bottom-halves (SCSI CDB, ASCII serial) and OMITS the third
  (GPIO bit-bang) that most stresses that transport-independence claim. The spec also never captures that
  some transports are WRITE-MOSTLY: P2000 cannot read position/TOC back over a one-way bit-bang line, so
  `GetPosition`/`GetTimes`/`GetDiscTOC` behave structurally differently than on AppleCDSC/P4200 — the
  "unit-portable position" invariant is qualified by transport capability, a depth gap in both the contract
  spec and `multi_unit_position_codec`. The reply path is also partly DYNAMIC-per-request (`ATPComplete`
  re-queries the live printer + OS-type byte `$E100BC` on each request), which the build-once framing of
  the responder hides.
- **`aug.cdev.setstart`** — `boot_launch_config` is ONE-SIDED: the config-EMIT path (`doBoot`) is deep, but
  the LAUNCH-INSTALL side is shallow — it omits the START file's filetype/auxtype (S16/`$DB03`), its install
  location (`*:System:Start`), and how the GS/OS boot sequence invokes it. `message_center_handoff` asserts
  ownership "transfers to the MessageCenter" but never reconciles this with the source owning the handle via
  the MMStartup master-ID and NEVER disposing it; whether AddMessage copies vs takes the handle is
  unexamined. `menu_path_ellipsize`/`popup_menu_path_binding` model `bootname` as a flat buffer when it is an
  `InsertMItem` item-template carrying the item ID (load-bearing for `SetMItemMark`).
- **`aug.cdev.namer`** — `pap_print_session.spec.md` omits the PAP-bug reserved bytes and the
  confirm-by-disappearance poll (both verified absent), shallower than the deeper-than-manuals bar for a PAP
  client; and `hpe`@1582-1597 has a LATENT BUG the "harvest dated bug-fixes" pass missed (the `cmp #$805 /
  bne hpe1 / cmp #$807 / bne hpe1` chain can never reach `emess13` → `$805` is misreported and `emess13` is
  dead code; contrast `rtp9`'s correct parallel).
- **`aug.easyaccess`** — the file's TOP-LEVEL architecture (ROM-01 software-emulate vs ROM-03
  monitor-the-native-micro) is a textbook `gsos-modification-posture` DUAL-SURFACE example but no
  primitive/invariant captures it as such; and the FOLD zone (`event_stream_filter` mis-fold +
  `sticky_modifier_latch` dismissal) each lost ~2 dated/load-bearing invariants by being treated as "same
  as videokeyboard." Two shipping debug-trigger writes (`sta >$FF8000` per keystroke; `sta >$FFDBAB` per
  task tick) are bus-observable side-effects the bus-trace oracle should expect.
- **`gsos.setupfiles`** — `scm_callpath_interpose` leaves the INC-busy asymmetry unexplained (INCBusy is
  PERMANENTLY NOP'd and re-issued by `entry_patch`, while DEC/Unlock are flag-gated stubs); the Inter-Poll
  Responder reply WIRE SCHEMA (`$25`/`$02`/`$02` IIgs-identity bytes + 4 Pascal-string layout with the
  `$0C00` "must be 12" marker) is a frozen interop format marked "ORIGINAL composition" instead of a
  format-freeze.
- **`aug.cdev.network`** — `exclusive_latch_group.spec.md` (the headline UNIQUE) carries no provenance
  caveat that its source lives in the un-shipped `#if Ethernet` "DoRight" variant; a reader would conclude
  the IIgs Network CP shipped a LocalTalk/Ethernet icon selector — it did not (`network.Load` proves
  boot-OS-only). The behavior is real source; the missing fact is that it never shipped.

## D. CROSS-SUBSYSTEM / CROSS-LEG EDGES still open

**Cross-leg to `diskiigs` (the biggest open family):**
- **`prim.io.prodos_file_storage_tree` + `volume_bitmap_alloc` + `prodos_directory_search` +
  `vcb_volume_mount` + `ram_disk_synthesized_volume` (A1-A4, A6) ↔ `diskiigs`** — `diskiigs` ALREADY
  reads/writes the ProDOS on-disk format (800K/32MB images, extended/forked storage-type `$5`, directory
  extract) per `[[diskiigs-disk-tool]]`, with NO authoritative source. The canonical Apple kernel for that
  exact format is `MliSrc.aii`. These should be one cross-leg primitive family feeding both the P8 leg and
  the `diskiigs` tool, giving `diskiigs`'s hand-rolled logic a from-source oracle.
- **`gsos.p8` file-system engine ↔ the GS/OS ProDOS FST** — the on-disk format is SHARED between the P8 BFM
  and the GS/OS ProDOS FST. This is the file-system analogue of the `prodos_mli_dispatch`↔`syscall_dispatch`
  KEEP-BOTH the wave got right for the call ABI — but the wave paired the CALL fronts and missed pairing the
  STORAGE engines behind them. Plus `A1 ↔ prim.loader.*` (the boot loader / SYS-file launcher reads through
  this storage engine).

**Cross-leg to the A2Fusion card (HW-bus / timing):**
- **`prim.io.bitbang_pwm_remote_xmit` (A7) ↔ A2Fusion card timed-GPIO output** — the annunciator bit-bang
  is the historical analog of the card driving a framed command over a 1-bit timed output line.
- **`prim.io.cycle_exact_busywait_speed_forced` (A8) ↔ `rp2350 clk_sys quantization` / PIO timing** — both
  "guarantee cycle-exact output on a host whose clock can change"; the IIgs speed-force is the period analog
  of fixing the card's `clk_sys` floor.
- **`prim.io.gameport_completion_poll` (A9) ↔ `prim.io.serial_fw_status_poll`** — two ways to learn device
  readiness without consuming data (game-port input pin vs Pascal-1.1 firmware status call).
- **`prim.io.adb_keyboard_interpose` / `register_full_deadlock_breaker` (easyaccess) ↔ `bus-trace-oracle` /
  `pb_scope` (`$C024-$C027` snoop)** — a card snooping MOUSEDATA/KEYMODREG/DATAREG/KMSTATUS must model the
  register-full(bit7)↔int-enable(bit6)↔SRQ interlock; the breaker's invariants ARE the bus contract the
  oracle needs.
- **`aug.cdev.general` `daw` `_GetMasterSCB` 320/640 detect ↔ `[[render-firmware-readiness]]` SHR SCB
  model** — the CDEV reads the master SCB bit-7 the card's SHR scanout interprets per line.
- **`aug.closeview` `GetScreenOffset`/`PixelToByte`/`AlignPixel` (SHR address math) ↔
  `prim.graphics.locinfo_pixelmap`** — `scanout_zoom_resample`'s crossMergeHint CLAIMS it consumes the
  160-byte-stride SHR math from `locinfo_pixelmap`, but no occ-bump/skip was recorded — an asserted-but-
  UNWIRED cross-edge.

**Orchard chrome / interception-bridge family (the long pole):**
- **`prim.system.toolbox_fpt_replace` (A17) ↔ `prim.system.user_trap_vector` ↔ `prim.io.driver_entry_discover_via_trap`
  (A20) ↔ `prim.hi.setting_apply_via_manager` (A22) ↔ the GS/OS-defproc→card-render bridge** — the
  patch-a-toolbox-trap / discover-a-driver-entry / call-the-owning-manager-to-apply-live cluster is exactly
  the substrate Orchard needs to make a live scheme/skin change redraw immediately (cross-leg to the Mac
  Appearance Manager live-apply convention).
- **`aug.easyaccess` `status_glyph_xor_overlay` ↔ `pv_chrome` themed menu-bar + card scanout** — under a
  Kaleidoscope-skinned menu bar, the accessibility glyph's corner placement/metrics and the card's SHR
  scanout must host it.
- **`aug.cdev.appleshare` `control_by_id_dispatch` (A24) / `aug.cdev.general` `control_index_value_codec`
  (A23) ↔ `pv_chrome` Control-Manager model** — the by-ID accessor family + the popUp index↔value codec are
  the convenience layer every Orchard themed dialog/CDEV uses.

**Intra-library re-routing / dedup (occ-bump corrections):**
- **`gsos.setupfiles`: ATResponder net-vs-local path ↔ `prim.io.boot_fst_path_resolve`** (folded to generic
  `pathname_parse`); **QuickConsole Add_Trap/Reset_Trap dance ↔ `prim.system.user_trap_vector`** (folded to
  generic `gsos_device_call_thunk`) — two EXACT canonical entries never referenced.
- **`aug.closeview`: `FastMultiply` ↔ `prim.math.mul_shiftadd`** (not `call_dispatch`); **candidate-7
  cursor-vector splice ↔ `prim.graphics.qd_bottleproc_capture` occ 5→6** (not a duplicate `io/` entry at
  occ 1→2); **`settings_bram_codec` ↔ `prim.io.bram_param_accessor`** (a recorded occ-bump with the new
  sentinel-default+validation layer, not a speculative aside); **`frame_outline_saveunder` ↔
  `saveunder_cursor`** (cross-link the save-under family).
- **`aug.cdev.network` `ple.aii` ↔ `aug.cdev.logon`/`namer`/`netprinter` `ple.aii`** — the IDENTICAL file
  is copied into 4 CtlPanel CDEVs (whitespace-only diffs); a shared-asset/dedup census edge, plus the
  pixel-width middle-ellipsis is the pending `menu_path_ellipsize`→`string_ellipsize` merge witness.
- **`aug.cdev.general` BRAM byte map ↔ `aug.cdev.keyboard`/`monitor`** — BRAM `$29` (monitor lang) and
  `$2a` (kbd lang) are the SAME bytes those CDEVs own; the map is a SHARED multi-CDEV contract, not
  General-private.

**Other authored edges:**
- **`aug.cdev.setstart`: `boot_launch_config` ↔ `aug.finder shell_automation_contract`** (the config-WRITER
  sibling of the runtime-IPC face — the Orchard FOUNDATION-FREEZE startup-automation pairing);
  **`message_center_handoff` ↔ `prim.system.quit_stack`** (the handoff is consumed to feed the GQuit
  launch); **`boot_device_pathname_resolve` ↔ A2Fusion onboard-net / AppleShare netboot** (the `fst_id
  $000D` branch = local-vs-network boot discriminator).
- **`aug.cdev.namer`: `pluggable_compare_sort` (cue) ↔ `modal_filter_hook` (fek)** — both run via the
  IDENTICAL stack-as-DP toolbox-callback trampoline ABI; a shared `prim.system.toolbox_callback_trampoline`
  is warranted. **`nbp_client_session` ↔ `pap_print_session`** — single-AppleTalk-stack mutual exclusion (a
  PAP open MUST `knl` the in-flight NBP lookup first). **`pap_print_session` ↔ `qd_to_postscript_emit`** —
  shared LaserWriter PS query/admin vocabulary.
- **`aug.cdev.appleshare`: `afp_change_password_xchg` ↔ `credential_message_cache`** (a successful change
  must invalidate the cached `.PREP`/message-center credential else AutoLogon is stale).
- **`gsos.setupfiles`: all 3 code files ↔ a `$E1` system-vector-page-map primitive** — the lens names "$E1
  fixed-address system vectors" but no prim/invariant captures the page map referenced across the piece
  (`$E10000` tool/MM, `$E100A8` GS/OS, `$E11014` AppleTalk, `$E10064/$E10068` inc/dec-busy, etc.) — the
  hardware-contract the lens exists to catch.

## E. PROCESS NOTE for PASS-2

WAVE-7 tightened the prims-per-KLOC exemption to PER-BUILD-UNIT. WAVE-8 exposes the NEXT failure mode: the
gate is a PIECE-WIDE AVERAGE and is **blind to REGIONAL imbalance and to category-error mis-folds** — and
this wave NO piece fired the gate, yet the wave's deepest hole (`gsos.p8`) and a verbatim repeat of the
wave-7 category error (`aug.mediactl`) both shipped `done`. The rule must tighten on five fronts:

1. **Per-REGION density spot-check inside the largest build-unit.** `gsos.p8` at 1.03 KLOC/prim looked
   healthy because 10 dense firmware prims inflated the average while the ~3,100-line ProDOS file-system
   engine (~38% of `MliSrc.aii`) produced 2 thin shells. The Reconcile must compute density on the LARGEST
   coherent code region within a piece, not just the piece average; a region that is >~25% of the build-unit
   and yields <1 prim per ~1.5 KLOC is a regional WATCH even when the piece average passes.
2. **The right lens for ProDOS-8 firmware is DUAL.** A single FIRMWARE/HW-BUS lens, applied literally,
   treated the on-disk file-system FORMAT as "software paraphrase." But the on-disk FORMAT is a
   foundation-freeze bus-equivalent contract (`diskiigs` already half-implements it). PASS-2 must walk
   `gsos.p8` (and any FST/driver piece) with BOTH the firmware/HW-bus lens AND an on-disk/wire-FORMAT-freeze
   lens; the storage ENGINES behind a call front must be paired the way the CALL fronts were
   (`prodos_mli_dispatch`↔`syscall_dispatch`).
3. **Category-error mis-fold guard (the recurring wave-7 pattern).** Five hard category errors this wave:
   `mediactl` P2000 bit-bang→P4200 RS-232; `closeview` `FastMultiply`→`call_dispatch`; `setupfiles`
   `trap_handler`→`return_addr_self_locate`; `setupfiles` boot path→`pathname_parse`; `namer` `cnn`
   (case-SENSITIVE no-op-rename guard)→case-fold. Before any near-duplicate fold the Reconcile must ask
   **"is the PHYSICAL/SEMANTIC layer the same?"** (GPIO bit-bang ≠ RS-232; shift-add arithmetic ≠ trap
   dispatch; cross-module entry-capture ≠ self-record-locate; case-sensitive equality ≠ case-fold).
4. **Occ-bump ROUTING discipline (verify the canonical entry by domain+id before bumping).** `setupfiles`
   routed two techniques to weaker GENERIC targets when EXACT canonical entries existed
   (`boot_fst_path_resolve`, `user_trap_vector`); `closeview` routed `qd_bottleproc_capture` to the WRONG
   DOMAIN (`io/` occ 1→2 vs the canonical `graphics/` occ 5→6), which would mint a split-brain duplicate.
   PASS-2 must look up the existing entry's full `domain.name` and reject a bump whose domain mismatches or
   whose target is a strictly-weaker generic when a specific entry exists. The CDEV host-contract occ-bump
   in particular must not absorb specific reusable behaviors (`setstart`'s degraded fallback panel +
   per-message port + default-zero rule; `general`'s dual-commit apply-live + manager-only-commit) — an
   occ-bump records a 2nd WITNESS of the SAME behavior, never a wholesale "it's just the dispatch shell" skip.
5. **Measure the census; consult the build files; ban the "exhaustive" self-claim.** Self-reported KLOC was
   wrong in 5/10 pieces (`setstart` self-flattered 1.1 vs 2.9; `setupfiles` undercounted its largest file
   2×; `easyaccess` undercounted the `.aii` 2×; `mediactl` overcounted ~17 vs 15.3; `closeview` a KB-vs-KLOC
   category error). The census denominator must be a MEASURED CR→LF line count. The `makefile` + assembled
   binary are one-line ground truth (`network`'s `-d Ethernet=0` decides which variant SHIPS and that
   `ple.aii` is unlinked) — the merge pass MUST read them before framing conditionally-compiled code as
   shipped behavior, and the CDEV host-contract occ-bump should record the SHIPPED build config. Finally,
   the "Walked EVERY file / nothing reusable left" self-claim was REFUTED in `setstart`, `closeview`,
   `network`, `gsos.p8`, and `setupfiles` (a 6th source file omitted in `network`; a region never named in
   `gsos.p8`); PASS-2 should treat any "exhaustive" claim as a flag to re-walk, not a pass.
