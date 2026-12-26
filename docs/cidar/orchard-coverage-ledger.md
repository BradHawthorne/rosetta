# Orchard distillation — COVERAGE LEDGER + subsystem PARTITION

**Status**: Pre-flight Rail 3 of the Orchard distillation campaign (foundation-first gate) — **REBUILT against the AUTHORITATIVE-COMPLETE tree**.
**Date**: 2026-06-30 · **Branch**: `cidar-methodology`.
**Implements**: charter Rail 3 (`design/orchard-distillation-campaign.md`) — *"the source trees
enumerated + partitioned into self-contained pieces, status-tracked (pending / in-progress / done /
skipped+why). Measured completion + resume state + parallel unit."*
**Source tree (AUTHORITATIVE-COMPLETE)**: a licensed GS/OS 6.0.1 system-source tree (the
directory containing `GSFirmware/`, `GS.OS/` and `GSToolbox/`, referred to
elsewhere as `GSOS_SRC`) -- the absolute path that stood here was one
machine's and is removed per ledger DOC-08
→ staged into a local working copy for the campaign.
(GS/OS 6.0.1 system source — the FORGE leg, leg 1 of 3).
**Census-verified counts**: **1419 real files / 240 dirs**. ⚠️ **The 838 below is the OLD ext-ALLOWLIST count.** The M15 blocklist census (which includes `.src` — the kernel `SCM.src` — `.fst` FSTs, and extensionless asm) finds the **TRUE source total = 1090 files / 1270 KLOC** (the 1419-vs-`E:` gap is `__MACOSX` AppleDouble metadata only — 0 real source missing). The piece table below was partitioned under the OLD census (its `f` column sums to 838); the +252 newly-counted files fold into EXISTING pieces (kernel `SCM.src`, FSTs, extensionless asm) — **re-summing the piece `f` to 1090 is a PASS-2 ledger task** (tracked). Old manifest: `design/gsos-source-manifest.tsv` (838 rows).
**Golden-neutral**: this is a docs-only manifest (no `apps/*/src`, no `libs/`, no stdlib entry changes).

> **REBUILD NOTE (2026-06-27)**: the pre-flight ledger was built against an an incomplete local mirror
> (`a2os/.../OS7-old/.../IIGS.601.SRC` = **569 files**) that was MISSING the largest subsystems —
> **GSToolbox (337 src), GSFirmware (47), GSInfo, MountImageGS, NuMustang, SD.ODDS.N.Ends, ToolBoxMisc**.
> The census proved the AUTHORITATIVE-COMPLETE tree is `the complete local IIGS.601.SRC tree` (1419/838). This ledger is
> rebuilt against the COMPLETE tree; the **completeness invariant `ledger.source_set == census(838)`**
> now HOLDS (reconciled below: 838 source files, **ZERO orphans**).

---

## 1. What a PIECE is (the partition rule — from the pilot)

The refinement unit is a **piece = a self-contained subsystem**, NOT a file (charter: *"the piece (a
subsystem/directory — the refinement unit, NOT per-file)"*). The pilot (`appleshare-fst.reference.md`)
fixed the rule it must satisfy — a piece is a directory (or a directory subtree that forms one
build/clean-import unit) that is:

- **a build-unit boundary** — one directory / one `.make` (its files assemble/link as a unit);
- **a clean import/export boundary** — what it imports from outside is a small, namable set of
  *cross-leg edges* (marked AUTHORED/pending), not a tangle (the AppleShare FST imports only the
  Device Dispatcher + the ASP/AppleTalk transport leaves + FST-registration/VCR/SCM);
- **idiom-dense + self-contained** — its internal call graph is the distillation's working set;
  the piece can be walked to completion without first owning a sibling.

The partition tracks at the **directory granularity** the tree already provides. Where a directory
subtree forms one build/clean unit it ROLLS UP into a single piece with the EXACT recursive source
count (e.g. `GSToolbox/QD` rolls `QD`+`QDAlone`+`QDEquates` = 28; `GSToolbox/PrinterDrivers` rolls
all 12 driver dirs = 60; `GS.OS/Drivers/ATRam` rolls the `ATPatch/ASP|PAP|RPM|ZIP`+`ATStart`+`PFI`
leaves = 33). Where a directory is too large/coupled to be self-contained it is **partition-internal**
(walked as sub-build-units during DISTILL, e.g. the Finder, the Logon CDEV, the Toolbox Patch set).
The piece IS the **parallel unit** (Rail 4: one stage-1 distill job per piece) and the **resume unit**.

**The partition is COUNT-EXACT against the census**: every source file maps to EXACTLY ONE piece by
longest-prefix (verified programmatically against the 838 manifest rows → **0 orphans**, sum = 838).

## 2. Status vocabulary + the measured-completion rule

`pending` (not yet walked) · `in-progress` (a distill job staged candidates, reconcile not folded) ·
`done` (distilled + curated + reference written + library re-assembles green) · `skipped(+reason)`
(out of scope for the OS distillation — e.g. an app NDA, a build-tool dump, a non-65816 host tool).

**Completion is MEASURED against this ledger, not asserted** (charter). "GS/OS leg complete" = no
`pending`/`in-progress` row in the in-scope partition AND a differential pass that yields below the
saturation threshold (§5/§6). **AppleShare-FST = done** (the pilot); everything else = **pending**
or **skipped+reason**.

---

## 3. THE PARTITION (GS/OS leg — leg 1) — COMPLETE TREE

`f` = the EXACT recursive source-file count under the piece (census-reconciled). `xleg` = the named
cross-leg/import edges (AUTHORED/pending until their endpoint piece exists). The table IS the manifest;
the `f` column sums to **838** across §3a–§3h.

### 3a. GS.OS/ — kernel, OS services, FSTs, drivers (the guts; HIGHEST value, walked first)

| piece | path | f | self-contained? | status | notes / cross-leg edges |
|---|---|---|---|---|---|
| `gsos.os` | `GS.OS/OS` | 20 | partition-internal | **done** | **THE KERNEL PROPER** — 8 prims (syscall_dispatch/errcode_xlate/lru_cache/dib_devlist/quit_stack/call_memlock/bounded_table_lookup/msg_table). Resolved the pilot `device_probe`/`call_dispatch` xleg edges. PASS-1 WAVE-1. |
| `gsos.loader` | `GS.OS/Loader` (+ `ExpressLoad`) | 20 | yes (own .make) | **done** | the System Loader + ExpressLoad — 5 prims (omf_segheader/omf_reloc_patch/omf_super_decompress/handle_registry_list/expressload_pretable); the OMF/S16 load contract. PASS-1 WAVE-1. |
| `gsos.fst.appleshare` | `GS.OS/FSTs/AppleShare` | 26 | yes (1 dir, clean import) | **done** | **PILOT** — 8 `prim.io.*` + `appleshare-fst.reference.md`. xleg: Device Dispatcher (`gsos.os`), ATalk transport, FST-reg/VCR/SCM (`gsos.os/SCM`). |
| `gsos.fst.msdos` | `GS.OS/FSTs/MSDos` | 7 | yes | **done** | the FAT FST — 8 prims (cluster_chain_fat/bpb_volume_probe/packed_datetime_codec/dos_shortname_canon/fork_emulation_subdir/suffix_type_map/fst_specific_tunable/reentrant_dp_save); HARDENS `fst_module` occ.2. PASS-1 WAVE-3. |
| `gsos.fst.dos33` | `GS.OS/FSTs/DOS3.3` | 2 | yes | **done** | DOS 3.3 FST — 7 prims (ts_list_traverse/fs_format_signature_match/param_block_fill_table/delimited_read_transfer/synth_volume_name/dos_filetype_eof_synth/deleted_entry_sentinel); the legacy disk-format engine. PASS-1 WAVE-3. |
| `gsos.fst.hfs` | `GS.OS/FSTs/HFS` | 1 | yes | **done** | HFS FST — 8 prims (btree_engine/btree_node_offsets/reg68k_pseudostack/alloc_bitmap_firstfit/extents_log2phys/fst_param_marshal_table/fst_error_priority + node-search merge); `prim.fs.*`->`io/` normalized. PASS-1 WAVE-3. |
| `gsos.fst.highsierra` | `GS.OS/FSTs/HighSierra` | 1 | yes | done (wave 5) | High Sierra (CD) FST. |
| `gsos.fst.pascal` | `GS.OS/FSTs/Pascal` | 1 | yes | done (W7) | Pascal FST. DLE-text-codec FST tail (pascal_text_dle_codec/logical_byte_mark_index/pascal_flat_dir_decode). |
| `gsos.fst.prodos` | `GS.OS/FSTs/ProDOS` | 3 | yes | pending | the NATIVE ProDOS FST (`ProDOS.FST` 531KB — the LARGEST single source file in the tree; the core class-1 filesystem). **ORPHAN caught by the partition guardrail 2026-06-29** (never assigned to a piece); ties to the gsos.p8 FS-engine debt + the boot-disk PRO.FST ownership. |
| `gsos.fst.character` | `GS.OS/FSTs/Character` | 1 | yes | pending | the Character-device FST (`Character.FST` 40KB). **ORPHAN caught by the partition guardrail 2026-06-29.** |
| `gsos.common` | `GS.OS/Common` | 5 | yes | pending | shared equates/macros — likely a *data dictionary* piece (REDUNDANT-heavy). |
| `gsos.boot` | `GS.OS/Boot` | 1 | yes | pending | boot block; xleg → ROM + Device Dispatcher. |
| `gsos.desk_accessories` | `GS.OS/DeskAccessories` | 1 | yes | pending | NDA shell; low idiom yield (candidate `skipped` after recon). |
| `gsos.netboot` | `GS.OS/NetBoot` | 31 | partition-internal | **done** (reconciled) | net-boot subsystem (Aristotle, Console, Logon, Selector, …); HI/transport behavior. NOW PRESENT. [ledger-reconciled vs the yield table] |
| `gsos.p8` | `GS.OS/P8` (+ `P8.Drivers`) | 2 | yes | **done** (WN4) | the ProDOS-8 compatibility seam — 12 prims (prodos_mli_dispatch [the class-0 $BF00 MLI front door = KEEP-BOTH sibling of class-1 syscall_dispatch, completing the dual-call-class compat story]/smartport_call_thunk/smartport_device_enum/page_protect_bitmap [$BF58]/reloc_move_table/block_driver_vector_table/irq_claim_chain/thunderclock_yeartable/bank_resident_trampoline/disk_ii_rwts [$C08x GCR]/bfm_call_preprocess/fcb_open_shadow); FIRMWARE/BUS lens. PASS-1 WAVE-NEXT4. |
| `gsos.setupfiles` | `GS.OS/SetupFiles` | 4 | yes | **done** (WN4) | ATInit/ATResponder/ConsPatch/QuickConsole setup patches — 7 prims; FOUNDS the `patch/` domain (the gsos-modification-posture P-tier: version_gated_runtime_patch [verify-footprint-before-write]/scm_callpath_interpose/reentrant_signal_patch_window) + setup_file_resize_resident/atp_responder_listener/nbp_name_dedup_bump/console_prompt_box; ATInit deadcode finding. PASS-1 WAVE-NEXT4. |
| `gsos.supervisory` | `GS.OS/SupervisoryDrivers` | 3 | yes | done (wave 5) | SCC + SCSI managers (supervisory-driver contract). NOW PRESENT. |
| `gsos.drv.appledisk35` | `GS.OS/Drivers/AppleDisk3.5` | 2 | yes | **done** | block driver — 15 prims (iwm_serial_link/stepper_seek/gcr_decode_6and2/block_geometry_map/track_scatter_read/block_cache_coherent_io/sp_param_list_marshal/calibrated_busy_wait/hw_env_save_bracket/firmware_hook_patch/coprocessor_cmd_reply/downloaded_access_sentinel/shadow_ram_reachability/slot_scan_enum/timing_critical_codegen); the A2Fusion snoop/serve/coprocessor ancestor cluster; `driver_file_header`->`driver_module` DATA-side MERGE. PASS-1 WAVE-NEXT. |
| `gsos.drv.appledisk525` | `GS.OS/Drivers/AppleDisk5.25` | 2 | yes | done (wave 5) | block driver. |
| `gsos.drv.unidisk35` | `GS.OS/Drivers/UniDisk3.5` | 2 | yes | **done** (W7) | block driver — 3 prims (peripheral_code_download_execute = the A2Fusion host->card code-staging ancestor [SmartPort set-addr/download/execute ABI] / peer_dispatcher_splice_patch / decimal_flag_sidechannel); `bank0_dispatch_image_relocate`->`sp_param_list_marshal` MERGE; IWM/stepper/GCR belong to AppleDisk3.5. PASS-1 WAVE-7. |
| `gsos.drv.scsi` | `GS.OS/Drivers/SCSI.Drivers` | 2 | yes | **done** | SCSI block driver — 9 prims (private_directpage_swap/cmd_translation_table/capability_bitmap_gate/logical_physical_block_xlate/partition_map_build/deferred_result_latch/sector_size_adapter/canned_command_issuer/return_addr_self_locate); the `driver_module` sibling; `exact_divide_or_fail`->`div_shiftsub` MERGE; `partition_map_build` folds toward diskiigs APM. PASS-1 WAVE-NEXT. |
| `gsos.drv.console` | `GS.OS/Drivers/Console.Driver` | 2 | yes | **done** | character driver — 9 prims (console_state_machine/text_screen_charcell/textport_save_stack/char_display_map/field_input_editor/dual_source_key_read/evt_modifier_transcode/terminator_list_match/user_trap_vector); `console_state_machine` = the ANSI/VT escape-engine ancestor; `driver_module` char-instance occ-bump. PASS-1 WAVE-NEXT. |
| `gsos.drv.atalk` | `GS.OS/Drivers/ATalk` | 4 | yes | **done** | 4 prims (transport_dispatch/supervisor_handshake/driver_module/async_callback_vector); `transport_dispatch` RESOLVED the pilot `afp_marshal` SendPacket/SPCommand IMPORT xedge; `driver_module` = the `gsos.drv.*` sibling of `fst_module`. PASS-1 WAVE-1. |
| `gsos.drv.atboot` | `GS.OS/Drivers/ATBoot` | 1 | yes | pending | net-boot transport. |
| `gsos.drv.atram` | `GS.OS/Drivers/ATRam` | 33 | partition-internal | **done** (reconciled) | RAM-resident AppleTalk: ATPatch/{ASP,PAP,RPM,ZIP} + ATStart + PFI. Split per build-unit. [ledger-reconciled vs the yield table] |
| `gsos.drv.atrom` | `GS.OS/Drivers/ATRom` | 3 | yes | **done** (W7) | ROM AppleTalk — 10 prims; RESOLVES the wave-6 DEFERRED LAP RTS/CTS (lap_csma_link_arbitration) + DDP short/long header (ddp_header_dispatch) gaps; firmware-bus contracts scc_speed_safe_timing_bracket ($C036 accelerator-defeat) + cnxx_expansion_rom_select; atp_windowed_transaction/rotate_add_datagram_checksum folded -> wave-6 occ-bumps. PASS-1 WAVE-7. |
| `gsos.drv.etalk` | `GS.OS/Drivers/ETalk` | 1 | yes | **done** (W7) | EtherTalk driver — 5 prims; the host<->slot-3-coprocessor card-bus: card_call_gate ($Cn1E JML + MSLOT + dead-card $0101) + interrupt_exrom_reactivate ($CFFF CLRROM at IRQ) + interrupt_forbid_semaphore + driver_interrupt_install_fork + firmware_fatal_screen_alert. PASS-1 WAVE-7. |
| `gsos.drv.ram5` | `GS.OS/Drivers/RAM5` | 1 | yes | done (wave 5) | RAM disk driver. |
| `gsos.drv.slinky` | `GS.OS/Drivers/Slinky` | 1 | yes | done (wave 5) | /RAM Slinky driver. |

> **NOTE — the GS/OS kernel proper is NOW IN-TREE.** The pre-flight `gsos.kernel.dispatcher`
> PENDING/EXTERNAL row is RETIRED: `GS.OS/OS` (Device Dispatcher, InitManager, SCM, BankZero, …) and
> `GS.OS/Loader` (System Loader) are real pieces in the complete tree. The highest-value resolve-edge
> piece is now `gsos.os`, walked with the source in hand.

### 3b. A.U.G/ — Apple User Group (Finder, Control Panel, installers, NDAs)

The Finder is the largest ORIGINAL block — distilled for *behavior understanding* (Mac-leg spec value),
not ported as guts. CDEVs are HI-behavior pieces (feed the defproc/component model). NDAs/game payload
are mostly `skipped` after recon.

| piece | path | f | status | notes |
|---|---|---|---|---|
| `aug.finder` | `A.U.G/Finder` (+ EasyMount, KeyboardNav) | 43 | **done** (reconciled) | the **Finder paradigm** — largest ORIGINAL block; distill for behavior spec (HI), do NOT port as guts. Partition-internal. [ledger-reconciled vs the yield table] |
| `aug.ctlpanel.core` | `A.U.G/CtlPanel` | 3 | **done** | the Control-Panel host — 11 prims (cdev_host_contract/capability_gated_dispatch/code_resource_bind/reentrant_host_state/rtl_trampoline_call/plugin_registry_cache/machine_capability_gate/shared_service_refcount/resfile_depth_isolate/dst_rule_engine/bram_param_accessor); `cdev_host_contract` = the GS/OS pre-figuration of the Orchard component model + Kaleidoscope skin-host (highest A.U.G overlay value). PASS-1 WAVE-NEXT. |
| `aug.ctlpanel.intfs` | `A.U.G/CtlPanel/CtlPanelIntfs` | 7 | **done** | the CDEV interface contract — 4 prims (plugin_discovery_cache/plugin_capability_probe/stack_rewrite_indirect_call/control_template) + 2 MERGE (defproc_dispatch occ7->8 with the want-bitmask; code_resource_converter occ1->2 + resource_store evidence). PASS-1 WAVE-NEXT. |
| `aug.ctlpanel.nda` | `A.U.G/CtlPanel/CtlPanelNDA` | 2 | **done** (W9) | the Control Panel NDA shell = the cdev_host_contract PROVIDER — 7 prims (icon_label_list_cell/named_request_dispatch/bram_commit_to_system/window_palette_arbitration/window_pos_resource_persist/dst_clock_autoadjust/plugin_about_card); the device-list/panel-switch/apply-revert/BRAM-commit UI. PASS-1 WAVE-9. |
| `aug.cdev.appleshare` | `A.U.G/CtlPanel/AppleShareCDEV` | 5 | **done** (WN4) | HI-behavior CDEV (asm rewrite) — 3 asm-only prims (stack_squeeze_callee_pops/edit_code_dispatch/apw_asm_idiom_macros); 11 occ-bumps vs aug.cdev.logon (incl 3rd des_block_cipher site). PASS-1 WAVE-NEXT4. |
| `aug.cdev.directconnect` | `A.U.G/CtlPanel/DirectConnectCDEV` | 16 | **done** (reconciled) | HI-behavior CDEV. [ledger-reconciled vs the yield table] |
| `aug.cdev.folderpriv` | `A.U.G/CtlPanel/FolderPrivCDEV` | 3 | **done** (W9) | HI-behavior CDEV — 6 prims (afp_folder_privilege_model/privilege_popup_bitfield_codec/preset_or_custom_coupling/sysprefs_suppress_bracket/c_heap_over_handle/afp_settings_file_lifecycle); the lone C-language CDEV (cciigs-path evidence): AFP folder-privilege ACL editor; occ-bumps vs the cdev_host_contract. PASS-1 WAVE-9. |
| `aug.cdev.general` | `A.U.G/CtlPanel/GeneralCDEV` | 3 | **done** (WN4) | HI-behavior CDEV — 3 prims (lazy_tool_load_revert/localized_menu_truncate/live_register_setting_writethrough [dual-write BRAM $20 + the live $E1C036 speed register]); alphabetize_das_capability forward-stub. PASS-1 WAVE-NEXT4. |
| `aug.cdev.keyboard` | `A.U.G/CtlPanel/KeyboardCDEV` | 3 | **done** (W9) | HI-behavior CDEV — 4 prims (kbd_setting_bram_map/cdev_bram_hw_reapply/tabled_setting_control_bind/capability_gated_setting_range); ADB/keyboard BRAM lens (repeat/delay, the ToBRAMSetup firmware-reapply delegation); occ-bumps vs the cdev_host_contract. PASS-1 WAVE-9. |
| `aug.cdev.logon` | `A.U.G/CtlPanel/LogonCDEV` | 28 | **done** (reconciled) | largest CDEV; partition-internal. [ledger-reconciled vs the yield table] |
| `aug.cdev.midi` | `A.U.G/CtlPanel/MIDICDEV` | 3 | **done** (W9) | HI-behavior CDEV — 3 prims (midi_device_routing_config/listmgr_dynamic_member_build/prefs_file_default_materialize); MIDI/SCC routing + driver-folder enumerate + ListMgr build; occ-bumps vs the cdev_host_contract. PASS-1 WAVE-9. |
| `aug.cdev.modem` | `A.U.G/CtlPanel/ModemCDEV` | 3 | **done** (W9) | HI-behavior CDEV — 3 prims (serial_port_config_schema/personality_conditional_cdev/reactive_cdev_rebuild); serial-port config schema + personality-conditional layout; occ-bumps vs the cdev_host_contract. PASS-1 WAVE-9. |
| `aug.cdev.monitor` | `A.U.G/CtlPanel/MonitorCDEV` | 3 | **done** (W7) | HI-behavior CDEV — 6 (mutual_exclusion_menu_gate/popup_embedded_menu_edit/indexed_popup_setting_bind/raw_tool_dispatch/video_config_settings_map = the IIgs display-config contract the A2Fusion scanout honors/coupled_settings_panel scaffold); VIDEO HW-bus lens. PASS-1 WAVE-7. |
| `aug.cdev.namer` | `A.U.G/CtlPanel/NamerCDEV` | 6 | **done** (WN4) | HI-behavior CDEV — 7 prims (nbp_client_session [RESOLVES tb.appletalk name_registry_wildcard]/async_poll_completion_retry/live_rescan_diff_rebuild/pap_print_session/nbp_tuple_buffer_walk/pstring_copy_clamp/dialog_escape_to_cancel); ple deadcode retired. PASS-1 WAVE-NEXT4. |
| `aug.cdev.netprinter` | `A.U.G/CtlPanel/NetPrinterCDEV` | 6 | **done** (W9) | HI-behavior CDEV — 6 prims (network_printer_binding/printer_config_persist/robust_config_file_access/postscript_device_query/pap_bulk_download_keepalive/text_field_input_filter); AppleTalk NBP/PAP printer select (folds vs aug.cdev.namer NBP + printerdrivers PAP); occ-bumps vs the cdev_host_contract. PASS-1 WAVE-9. |
| `aug.cdev.network` | `A.U.G/CtlPanel/NetworkCDEV` | 4 | **done** (WN4) | HI-behavior CDEV — 1 prim (exclusive_latch_group = the owner-side companion of sticky_toggle_track); persisted_enum_repair_on_read->indexed_popup_setting_bind folded. PASS-1 WAVE-NEXT4. |
| `aug.cdev.printer` | `A.U.G/CtlPanel/PrinterCDEV` | 3 | **done** (W9) | HI-behavior CDEV — 3 prims (serial_port_bram_settings/cdev_live_reconfigure_poll/restore_defaults_button); local printer-port BRAM settings + live-reconfigure poll; occ-bumps vs the cdev_host_contract. PASS-1 WAVE-9. |
| `aug.cdev.ramdisk` | `A.U.G/CtlPanel/RamDiskCDEV` | 3 | **done** (W9) | HI-behavior CDEV — 2 prims (ramdisk_size_contract/scrollbar_value_spinner); RAM-disk size contract (resize-needs-reboot; ties to gsos.p8 Ram.n) + scrollbar spinner; occ-bumps vs the cdev_host_contract. PASS-1 WAVE-9. |
| `aug.cdev.setstart` | `A.U.G/CtlPanel/SetStartCDEV` | 6 | **done** (WN4) | HI-behavior CDEV — 13 prims (boot_launch_config [the startup-app/boot-automation contract, FOUNDATION-FREEZE] + message_center_handoff/boot_device_pathname_resolve/config_file_rw_resize/prefix_save_restore/boot_override_modifier_key/bram_anomaly_repair/current_app_identify/cdev_dynamic_rect/popup_menu_path_binding/sf_typelist_filter); 3 folds. PASS-1 WAVE-NEXT4. |
| `aug.cdev.slots` | `A.U.G/CtlPanel/SlotsCDEV` | 2 | **done** (W9) | HI-behavior CDEV — 4 prims (slot_config_settings_map/serial_port_type_coupling/dependent_setting_corrector/machine_variant_control_set); slot-config settings map (internal/external/your-card routing -- card-relevant); occ-bumps vs the cdev_host_contract. PASS-1 WAVE-9. |
| `aug.cdev.sound` | `A.U.G/CtlPanel/SoundCDEV` | 4 | **done** (W7) | HI-behavior CDEV — 5 (resident_perm_code_install/system_vector_chain_filter/page_one_stack_rescue/vbl_border_flash/content_keyed_named_store); the resident-extension/vector-chain layer; selfmod_upcase_strcmp->compare_table_matcher MERGE. PASS-1 WAVE-7. |
| `aug.cdev.time` | `A.U.G/CtlPanel/TimeCDEV` | 3 | **done** (W9) | HI-behavior CDEV — 6 prims (segmented_datetime_control/linked_field_layout_patch/autorepeat_spin_track/calendar_field_arithmetic/digit_rollin_numeric_entry/monospace_field_geometry); RTC/clock (DS3231-relevant): the segmented date/time CDEF + autorepeat; occ-bumps vs the cdev_host_contract. PASS-1 WAVE-9. |
| `aug.adu` | `A.U.G/ADU` | 14 | **done** (W7) | AppleDisk Utility — 6 (apple_partition_map_author = the APM+DDM WRITER twin of the wave-4 partition_map_build, KEEP-BOTH / gsos_device_call_thunk class-1 / buffered_block_wipe / self_mod_bank_fill / boot_code_rotadd_cksum / byte_sex_field_swap); disk-tooling WRITER + class-1 host glue. PASS-1 WAVE-7. |
| `aug.installer` | `A.U.G/Installer` | 9 | **done** (W7) | installer engine — 11; THE gsos-modification-posture additive-deploy ancestor (environment_probed_additive_amend + conditional_deploy_policy never-clobber-newer); deploy_filespec_record/install_script_compiler/boot_block_install/gsos_string_typeconv_matrix (string-lib root)/cdef_default_message_stub (forward-stub Apple-HI). PASS-1 WAVE-7. |
| `aug.mediactl` | `A.U.G/MediaCtl` | 8 | **done** (WN4) | media control — 11 prims; FOUNDS the media-transport driver family (media_transport_driver_contract [27-entry DriverVtrs] + canned_scsi_passthru_block/mnemonic_command_string_table/line_read_timeout_terminated/request_reply_error_char/serial_fw_status_poll/multi_unit_position_codec/feature_table_with_probe/channel_binding_reconcile/periodic_device_status_display [pv_chrome dashboard ancestor]/mode_set_control_swap [forward-stub HIG tabbed-pane]); cross-edge to tb.mediactltool (#211 pending); dynamic_pop_exit_ladder->tool_callframe. PASS-1 WAVE-NEXT4. |
| `aug.videomix` | `A.U.G/VideoMix` | 4 | pending | video-mix behavior (INIT + NDA). |
| `aug.videokeyboard` | `A.U.G/VideoKeyboard` | 6 | **done** (W7) | on-screen-keyboard — 9; founds synthetic_key_injection (ADB-micro keyCode = the ADR-0009 input-replay PRODUCER, resolves journal_tap/event_queue producer edges) + event_stream_filter (the input-side twin of the ADR-0007 draw bridge) + sticky_modifier_latch/hw_modifier_reconcile/floating_windoid/screen_damage_detect/scancode_keymap_table/caller_rtl_identify/nda_contract. PASS-1 WAVE-7. |
| `aug.closeview` | `A.U.G/CloseView` | 6 | **done** (WN4) | screen-magnifier (accessibility) — 9 prims; FOUNDS the scanout-zoom/region-resample family (scanout_zoom_resample [ADR-0007 card-offload seam] + virtual_shadow_screen [the A2Fusion two-buffer carrier] + scb_per_scanline_replicate [per-line scanout contract] + byte_expand_lut/cursor_tracking_viewport/toolbox_fpt_permanent_patch/firmware_id_probe/app_compat_blocklist/accessibility_hotkey_filter); qd_bottleproc_capture 2nd-witness occ-bump. PASS-1 WAVE-NEXT4. |
| `aug.easyaccess` | `A.U.G/EasyAccess` | 2 | **done** (WN4) | sticky-keys/mouse-keys (accessibility) — 9 prims (pointer_velocity_ramp/keypad_pointer_drive/signed_axis_clamp/fake_pointer_inject [twin of synthetic_key_injection]/adb_keyboard_interpose/defensive_repatch_after_callee/register_full_deadlock_breaker [$C024-27 KMSTATUS]/status_glyph_xor_overlay/boot_modifier_install_gate); ADB/HW-bus lens; 8 occ-bumps vs aug.videokeyboard. PASS-1 WAVE-NEXT4. |
| `aug.cdremote` | `A.U.G/CDRemote` | 6 | pending | CD-remote NDA. |
| `aug.applebowl` | `A.U.G/Apple.Bowl` (+ Compiler) | 9 | **skipped** | game NDA + its toy BASIC compiler — app payload, no OS technique. |
| `aug.gscalcnda` | `A.U.G/GSCalcNDA` | 2 | **skipped** | calculator NDA — app payload. |

> The `A.U.G/InstallerScripts` (59) + `…/SoundCDEV/Sounds` (18) + `MediaCtl` install content are
> NON-SOURCE (`.r`/data/noext) — not in the 838 census set, so they carry no ledger row (the census
> already excluded them). The partition covers only the 225 A.U.G SOURCE files.

### 3c. Top-level leaf pieces

| piece | path | f | status | notes |
|---|---|---|---|---|
| `basic_system` | `BASIC.SYSTEM` | 2 | pending | the ProDOS-8/BASIC.SYSTEM bridge (class-0/class-1 seam idioms). |
| `debugger` | `Debugger` | 9 | **done** | the system debugger — 13 prims (disasm_65816_table/keyword_command_parse/infix_expr_eval/code_breakpoint_overlay/range_attr_guard/singlestep_xeq/trace_history_log/monitor_install_vectors/tool_trap_break/callnum_name_table/cpu_context_save/dsect_offsets/record_template_dsl); the ADR-0009 oracle/journal + strangle revert-hygiene ancestors; PASS-2 merge sibling of `fw.monitor`. PASS-1 WAVE-3. |

### 3d. GSFirmware/ — the IIgs ROM firmware (NOW PRESENT — was MISSING pre-flight)

The firmware floor: SmartPort, the AppleDisk-3.5 driver, the Monitor, Serial, Applesoft, AppleTalk,
diagnostics. The *hardware-contract* leg (the lowest level the OS pieces sit on).

| piece | path | f | status | notes |
|---|---|---|---|---|
| `fw.core` | `GSFirmware` (root) | 2 | pending | firmware top-level equates/glue. |
| `fw.monitor` | `GSFirmware/Monitor` | 19 | **done** | the ROM Monitor — 7 prims (mini_assembler_encode/packed_oplen_table/hw_register_handshake/dual_checksum_validate/memdump_walk/line_input_editor/literal_entry_mode) + 3 MERGE (mode_selected_dispatch->call_dispatch, exrom_signature_probe->rom_resource_fallback, stack_room_carve->tool_callframe) + grounded 5 `debugger` prims (occ-bumps); the firmware ancestor the debugger derived from (PASS-2 merge sibling). PASS-1 WAVE-NEXT. |
| `fw.ad35driver` | `GSFirmware/AD3.5Driver` | 7 | done (wave 5) | the AppleDisk-3.5 ROM driver (the GS/OS `gsos.drv.appledisk35` HW counterpart). |
| `fw.smartport` | `GSFirmware/SmartPort` | 7 | **done** | the SmartPort firmware — 16 prims (gcr_7and1_codec/req_bsy_handshake/glitch_safe_mode_write/bus_enumerate_assign/multi_entry_fw_vector/native_mode_bracket/const_divisor_table/rwts_boot_read/fw_zp_screenhole_map/context_swap_brackets/aux_addr_futz/param_block_reshape/bounded_irq_window/cmd_shape_table/prodos_fw_signature/fw_block_boot) + 5 FOLDS (call_dispatch/driver_module/errcode_xlate/bounded_table_lookup/pblock_field); the block-device CONTRACT FLOOR under `gsos.drv.*`; `stepper_seek` = intra-wave dup of appledisk35 (occ-bump). PASS-1 WAVE-NEXT. |
| `fw.serial` | `GSFirmware/Serial` | 5 | done (wave 5) | the SCC serial firmware. |
| `fw.diagnostics` | `GSFirmware/Diagnostics` | 5 | **done** (reconciled) | power-on self-test. [ledger-reconciled vs the yield table] |
| `fw.applesoft` | `GSFirmware/Applesoft` | 1 | pending | Applesoft BASIC ROM glue. |
| `fw.atalk` | `GSFirmware/ATALK` | 1 | pending | AppleTalk firmware glue. |

### 3e. GSToolbox/ — the Toolbox managers (NOW PRESENT — was MISSING pre-flight; 337 src, the LARGEST subsystem)

The HI + media managers — the richest idiom source for the Orchard back-end (the WDEF/CDEF/MDEF
defproc model, QuickDraw, TextEdit, the manager dispatch). **Highest Orchard-overlay value after the
kernel.** Each manager = one build-unit piece.

| piece | path | f | status | notes |
|---|---|---|---|---|
| `tb.core` | `GSToolbox` (root) | 1 | pending | Toolbox top-level glue/equates. |
| `tb.controlmgr` | `GSToolbox/ControlMgr` | 13 | **done** | **Control Manager** — 2 prims (cdef_dispatch/control_record) = the GS/OS guts of `defproc_dispatch` (cross-leg MERGE); the `orchard.control.button` COMPONENT guts. PASS-1 WAVE-1. |
| `tb.windmgr` | `GSToolbox/WindMgr` | 8 | **done** | **Window Manager** — 2 prims (defproc_handoff = THE ADR-0007 interception point / defproc_subrequest); WDEF folds into `defproc_dispatch`. PASS-1 WAVE-1. |
| `tb.menumgr` | `GSToolbox/MenuMgr` | 5 | **done** | **Menu Manager** — 5 prims (mdef_dispatch/tool_callframe/menu_record/popup_cdef_bridge + toolset_fpt fold); MDEF folds into `defproc_dispatch`. PASS-1 WAVE-1. |
| `tb.dialogmgr` | `GSToolbox/DialogMgr` | 2 | **done** | **Dialog Manager** — 5 prims (dialog_item_as_control/modal_event_pump/alert_stage_ladder/param_substitution/fake_handle_struct); items ARE Control-Mgr controls -> folds `defproc_dispatch` (occ.7); `stack_localframe`->tool_callframe, `dynamic_longcall`->defproc_handoff. PASS-1 WAVE-2. |
| `tb.qd` | `GSToolbox/QD` (+ QDAlone, QDEquates) | 28 | **done** | **QuickDraw II** — the draw substrate (the QD2 moat). **23 net-new FOUNDING graphics/ prims** (span/razor fill, word-pixel shift, shifted-slice blit, blit orchestrator, scroll-via-blit, rect-clip, region model/scanconvert/boolean/clip-walker, edge-mask/slab dispatch, line/ellipse, save-under cursor, SHR hw control = the card-snoop contract, LocInfo/font-strike/rect-algebra, dirty-DP cache, zp-overlay, text-buffer composite). PASS-1 WAVE-2. |
| `tb.qdaux` | `GSToolbox/QDAux` | 17 | **done** | **QuickDraw Auxiliary** — 7 prims (copybits_dda/region_runcode/seedfill_flood/special_rect/icon_blit/picture_record/textface_smear); `special_rect` feeds the WAVE-1 Control/Wind/Menu mgrs. PASS-1 WAVE-2. |
| `tb.textedit` | `GSToolbox/TextEdit` | 25 | **done** | **TextEdit** — 8 prims (piece_chain_text/run_interval_map/editable_text_model/anchored_selection/text_metrics_map/incremental_reflow/draw_filter_hook/text_draw_seam); `draw_filter_hook` = an in-SOURCE ADR-0007 look-only seam; TE-is-a-CDEF folds `defproc_dispatch`. PASS-1 WAVE-2. |
| `tb.lineedit` | `GSToolbox/LineEdit` | 6 | **done** | **LineEdit** — 10 prims (lineedit_record/text_selection_model/caret_blink/gap_buffer_edit/hilite_invert_hook/password_render_filter/key_class_table/word_boundary_scan/toolcall_save_restore_frame/toolset_patch_loader); the LineEdit CDEF = the ADR-0007 un-skinnable-hole seam (visual-fidelity gap). PASS-1 WAVE-2. |
| `tb.fontmgr` | `GSToolbox/FontMgr` | 4 | **done** | **Font Manager** — 5 prims (bitmap_scale_blit/scale_multiple_lut/parallel_handle_registry/best_fit_rank/gs_font_record). PASS-1 WAVE-2. |
| `tb.listmgr` | `GSToolbox/ListMgr` | 3 | **done** | **List Manager** — 6 prims (scrolling_list_viewport/list_selection_model/type_select_prefix/list_iterator/pluggable_compare_sort/intl_upcase_xlate) + the `list_member_draw` PROVIDER fold (occ.2, RESOLVES both pending edges) + `polymorphic_ref_deref` IMPROVE. PASS-1 WAVE-3. |
| `tb.resourcemgr` | `GSToolbox/ResourceMgr` | 3 | **done** | Resource Manager — 4 prims (sorted_index_bsearch/resource_store/typed_converter_registry/client_login_session); `resource_store` = THE rfork-mint seam (owned-fork==stock-fork gate). PASS-1 WAVE-1. |
| `tb.stdfile` | `GSToolbox/StdFile` | 6 | **done** | **Standard File** — 8 prims (multi_entry_marshal/dialog_item_template/dialog_template_relocate/modal_filter_hook/list_member_draw/list_compare_sort/notification_queue_client/gsos_to_pstring); `list_member_draw` RESOLVES the `popup_cdef_bridge` consumer edge. PASS-1 WAVE-2. |
| `tb.scrap` | `GSToolbox/Scrap` | 4 | **done** | **Scrap (clipboard) Manager** — 6 prims (handle_lock_deref/inline_prodos_call/typed_blob_store/dual_residence_store/os_active_probe/broadcast_request_hook); the inter-app transfer model; `tool_callframe` REFINEd. PASS-1 WAVE-2. |
| `tb.desk` | `GSToolbox/desk` | 6 | **done** | **Desk Manager** — 6 prims (da_accessory_model/da_event_router/periodic_tick_service/tail_dispatch_thunk/machine_state_bracket/text_screen_list_ui); `da_accessory_model` = the Orchard component-model ancestor; `da_event_router` RESOLVES the `event_queue` consumer edge. PASS-1 WAVE-3. |
| `tb.events` | `GSToolbox/EVENTS` | 2 | **done** | **Event Manager** — 4 prims (event_queue/interrupt_event_source/deadkey_xlate/journal_tap); `event_queue` = the input STATE every HI mgr reads; `journal_tap` = ancestor of the ADR-0009 oracle input-replay. PASS-1 WAVE-2. |
| `tb.mm` | `GSToolbox/MM` | 5 | **done** | Memory Manager — 3 prims (mm_handle_model/mm_compact_slide/mm_purge_oomqueue, all system-wide rule-5 delegated) + the toolset call-table fold into `call_dispatch`. PASS-1 WAVE-1. |
| `tb.scheduler` | `GSToolbox/Scheduler` | 1 | pending | the Scheduler. |
| `tb.intmath` | `GSToolbox/INTMATH` | 1 | **done** | **Integer Math** — 8 prims (div_shiftsub/sign_magnitude/fixedpoint_muldiv/fix_convert/poly_eval_fixed/int_sqrt/radix_format/radix_parse) + `mul_shiftadd` IMPROVE-bump; the FixRound INT_MAX saturation corner harvested (cont.9 vector home). PASS-1 WAVE-2. |
| `tb.sane` | `GSToolbox/SANE` | 4 | **done** | **SANE** — the IEEE softfloat numeric-kernel FAMILY, 19 prims (softfloat_engine[ROOT]/float_unpack_pack/float_round_modes/float_normalize/float_addsub/float_muldiv/float_sqrt/float_classify_compare/fbcc_predicate/decimal_binary_codec/float_decstr_scanner/poly_eval_extended/elem_func_engine/argument_reduction/rational_minimax_approx/power_by_squaring_float/exception_env_word/halt_vector_trap/linear_congruential_rng); sibling to the `tb.intmath` fixed-point family; fills the math/ FP+RNG slots. PASS-1 WAVE-NEXT. |
| `tb.ace` | `GSToolbox/ACE` | 1 | **done** (reconciled) | Audio Compression/Expansion. [ledger-reconciled vs the yield table] |
| `tb.adb` | `GSToolbox/ADB` | 1 | **done** (reconciled) | Apple Desktop Bus toolset. [ledger-reconciled vs the yield table] |
| `tb.appletalk` | `GSToolbox/AppleTalk` | 3 | **done** (reconciled) | the AppleTalk toolset (sibling to the GS.OS ATalk driver). [ledger-reconciled vs the yield table] |
| `tb.common` | `GSToolbox/common` | 1 | pending | shared Toolbox glue (data-dictionary piece). |
| `tb.animation` | `GSToolbox/Animation` | 10 | **done** | Animation toolset — 8 prims (compiled_sprite_blit/saveunder_double_buffer/script_bytecode_interp/sprite_actor_model/sprite_stage_clip/bitmap_hflip_derive/palette_cycle_task/bank_reservation_squeeze) + 4 MERGE (dirty_rect_reblit_codegen->compiled_sprite_blit, partial_unrolled_razor->unrolled_span_razor, tock_task_queue->heartbeat_task_chain, dp_register_cache->dirty_dp_cache); `compiled_sprite_blit` + `saveunder_double_buffer` = compositor/card ancestors. PASS-1 WAVE-NEXT. |
| `tb.sound` | `GSToolbox/Sound` | 12 | **done** | Sound toolset — 7 prims (glu_register_port[FOUNDING ROOT]/autoincr_dma_window/hw_codec_reset/logical_channel_map/double_buffer_stream_voice/irq_source_demux/pluggable_isr_vector); OPENS the io/ hardware-register-port FAMILY the library lacked — directly card-relevant ($C0nF GLU port + scanout-ring + IRQ demux are these exact shapes). PASS-1 WAVE-NEXT. |
| `tb.midi` | `GSToolbox/Midi` | 17 | done (wave 5) | MIDI tools + the Apple/Card6850 MIDI drivers. Partition-internal. |
| `tb.midisynth` | `GSToolbox/MIDISynth` | 11 | done (wave 5) | MIDI synthesizer. |
| `tb.notesynth` | `GSToolbox/NoteSynth` | 11 | done (wave 5) | Note Synthesizer. |
| `tb.noteseq` | `GSToolbox/NoteSeq` | 4 | pending | Note Sequencer. |
| `tb.mediactltool` | `GSToolbox/MediaCtlTool` | 4 | pending | the Media Control toolset (sibling to A.U.G MediaCtl). |
| `tb.printmgr` | `GSToolbox/PrintMgr` | 5 | **done** | **Print Manager** — 5 prims (driver_dispatch_seam/null_object_stub/lazy_resource_load_cache/config_file_store/typed_dir_enum); the manager/caller side of `driver_module` — validates QD2 as a real draw consumer. PASS-1 WAVE-3. |
| `tb.printerdrivers` | `GSToolbox/PrinterDrivers` | 60 | **done** (W7) | **the 12 printer drivers** (IW/LW/LQ/Epson/HP.DESKJET/Modem/TABASCO/…). FOUNDS the print/raster-imaging root — 10 prims (ordered_dither_screen/rgb_to_kcmy_separation/rle_escape_packetizer/white_run_skip_scan/page_band_raster_loop/printer_driver_dispatch/hybrid_mem_disk_spooler/print_record_metrics_model/qd_bottleproc_capture = the ADR-0007 draw-skin PRECEDENT/qd_to_postscript_emit); prdev/scc-bypass/Cn00-card MERGE-folds. PASS-1 WAVE-7. |
| `tb.patch` | `GSToolbox/Patch` | 23 | **done** | the Toolbox ROM patches — 3 prims (patch_fpt_overlay/patch_tail_forward/patch_vector_intercept) = the canonical [[gsos-modification-posture]] P-tier source; per-.pch bodies marked ORIGINAL(composed). PASS-1 WAVE-1. |
| `tb.toolpatch` | `GSToolbox/ToolPatch` | 2 | pending | tool-dispatch patch glue. |
| `tb.sysresources` | `GSToolbox/Sys.Resources` | 7 | **done** | **the system resource set (THE chrome seam)** — 10 prims (system_resource_set/typed_resource_ref/custom_cdef_template_init/color_nibble_smear/indicator_fill_control/sticky_toggle_track/tool_version_probe/bank0_stack_dp_alloc/menubar_title_draw/alertwindow_template); `system_resource_set`+`typed_resource_ref` = the data-side Kaleidoscope skin hooks; RESOLVES the `resource_store` rfork-mint consumer edge. PASS-1 WAVE-3. |
| `tb.misctools` | `GSToolbox/MISC.TOOLS` | 7 | **done** | **Miscellaneous Toolset** — 12 prims (epoch_calendar_codec/indirect_param_remap/smc_jml_vector_table/signed_queue_link/heartbeat_task_chain/typed_id_allocator/interrupt_state_snapshot/packbytes_rle/buffer_munge/firmware_native_bridge/rom_resource_fallback/code_resource_converter); `rom_resource_fallback` RESOLVES the `deadkey_xlate` ktrans-ROM edge. PASS-1 WAVE-3. |
| `tb.texttools` | `GSToolbox/TEXT.TOOLS` | 1 | pending | the Text toolset. |
| `tb.videomix` | `GSToolbox/VideoMix` | 2 | pending | the VideoMix toolset (sibling to A.U.G VideoMix). |
| `tb.tl` | `GSToolbox/tl` | 9 | **done** | the Tool Locator — 3 prims (tool_dispatch = the $E10000 contract IntMath installs against / dispatch_table_install = the SetTSPtr install vector / manager_lifecycle_fanout). PASS-1 WAVE-1. |
| `tb.kidding` | `GSToolbox/Kidding` | 2 | **skipped** | a developer joke/test toolset — no OS technique (candidate confirm at recon). |

### 3f. ToolBoxMisc/ — Teach + FindFile (NOW PRESENT — was MISSING pre-flight)

| piece | path | f | status | notes |
|---|---|---|---|---|
| `tbm.core` | `ToolBoxMisc` (root) | 1 | pending | top-level glue. |
| `tbm.teach` | `ToolBoxMisc/Teach` | 19 | **done** | **TeachText** — the reference desktop-app CONSUMER, 12 prims (desktop_app_shell/taskmaster_event_shell/menu_command_router/message_center_launch/oom_reserve_watchdog/doc_translator_pipeline/mac_resource_fork_reader/macwrite_nibble_decompress/db_save_restore_bracket/c1string_convert/case_fold_substr_search/control_dirty_flag_probe); validates the WAVE-2 TextEdit/StdFile/Dialog/Menu/Font prims + resolves 4 consumer edges. PASS-1 WAVE-3. |
| `tbm.findfile` | `ToolBoxMisc/FindFileGS` | 3 | pending | the Find-File desk accessory. |

### 3g. NuMustang/ — the next-gen system component (NOW PRESENT — was MISSING pre-flight)

| piece | path | f | status | notes |
|---|---|---|---|---|
| `numustang` | `NuMustang` | 14 | **done** (reconciled) | the "NuMustang" system component — recon to classify (system vs app) before scope. [ledger-reconciled vs the yield table] |

### 3h. MountImageGS / SD.ODDS.N.Ends / GSInfo (NOW PRESENT — were MISSING pre-flight)

| piece | path | f | status | notes |
|---|---|---|---|---|
| `mountimagegs` | `MountImageGS` | 1 | pending | disk-image mount NDA (sibling to our diskiigs tool). |
| `sd.odds_ends` | `SD.ODDS.N.Ends` | 1 | **skipped** | the SD odds-and-ends dump — 1 src amid 28 non-source (APW build scripts); no OS technique. |

> **GSInfo** = 9 files, **0 SOURCE** (all `.r`/docs/data per the census) → carries **NO ledger row**
> (it contributes nothing to the 838 set). Noted here so a reader can confirm GSInfo is not orphaned —
> it is correctly outside the source partition by classification, not by omission.

---

## 4. The other two legs (cataloged as PENDING blocks; not yet enumerated)

Per the leg order: the method is FORGED on GS/OS, then the *hardened* method runs the Mac legs.
Tracked as block rows so completion can't claim "done" before they exist.

| leg | source | status | notes |
|---|---|---|---|
| **leg 2 — System 7.1** | (Mac 7.1 variants; spec-primary, 68k) | **pending/external** | Mac HI behavior — the `hi/` factor of the COMPONENT model. Enumerate + partition when mounted. |
| **leg 3 — Copland** | `the Copland reference tree` (Appearance SDK + themes) | **pending/external** | advanced Appearance; the scheme/theme-resolve behavior. Enumerate + partition when mounted. |

---

## 5. Completion metric (the curve made visible)

In-scope = `pending` + `in-progress` + `done` (excludes `skipped`). The `f` column sums to **838**
across all rows (skipped + in-scope), reconciled to the census (§7).

| leg | pieces (total) | done | in-progress | pending | skipped | source files (sum f) |
|---|---|---|---|---|---|---|
| GS/OS (leg 1) | **118** | **92** (WAVE-1..WAVE-NEXT4 = 82 + PASS-1 WAVE-9's 10: the Control Panel CDEV family `aug.cdev.folderpriv`/`aug.cdev.keyboard`/`aug.cdev.midi`/`aug.cdev.modem`/`aug.cdev.netprinter`/`aug.cdev.printer`/`aug.cdev.ramdisk`/`aug.cdev.slots`/`aug.cdev.time` + `aug.ctlpanel.nda`) | 0 | **21** (+2 FST orphans `gsos.fst.prodos`/`gsos.fst.character` caught by the partition guardrail 2026-06-29) | 5 (`applebowl`, `gscalcnda`, `tb.kidding`, `sd.odds_ends` + … ) | **1090** (corrected: prior **838** undercounted — the EXT-allowlist census missed `.src`/`.fst`/`.main` AND all EXTENSIONLESS asm source [`BASIC.SYSTEM/MAIN` 4828L, `A.U.G/Finder/Finder` 1594L, …]; the extensionless-aware blocklist census measures **1090 OS source files / 1270 KLOC**. `GSInfo` excluded = Apple reference docs. Partition guardrail: 0 orphans.) |
| 7.1 (leg 2) | — | 0 | 0 | block-pending | — | — |
| Copland (leg 3) | — | 0 | 0 | block-pending | — | — |

**Skipped pieces (5)**: `aug.applebowl` (9, game payload), `aug.gscalcnda` (2, calc payload),
`tb.kidding` (2, dev joke), `sd.odds_ends` (1, build dump). (4 pieces / 14 source files; the 5th slot
is reserved for `gsos.desk_accessories` IF recon confirms it skippable.) In-scope source = 838 − 14 = **824**.

**Resume state**: GS/OS leg PASS-1 WAVE-NEXT-3 (wave 6) **done** (10 more pieces, **101 net-new prims** —
the card-firmware/net-boot/AppleTalk-stack/diagnostics/CDEV/Finder/ADB/audio-codec stratum:
`numustang` [12 — **the A2Fusion card-as-device ancestor**: `pseudorom_bank_window` = card RAM in host
`$C800-$CFFF` via a `$C080` false-read bank-latch, `shared_ram_mailbox`, `cnxx_firmware_image`,
`galois_ram_test`], `gsos.drv.atram` [20 — the AppleTalk RAM-driver stack + its firmware-bus layer],
`tb.appletalk` [15 — **founds the network transport family in io/**: `sdlc_scc_frame_engine`/
`csma_ca_backoff`/`windowed_transaction`/`name_registry_wildcard` + `prng_lcg`/`intrusive_freelist_pool`],
`gsos.netboot` [8], `fw.diagnostics` [11 — the POST/board-test firmware stratum], `aug.cdev.logon`
[9 — **the DES-56 crypto family root** `des_block_cipher`/`bit_addressed_permute`], `aug.cdev.directconnect`
[4 — `cdev_client_contract`], `aug.finder` [11 — **the desktop-shell stratum**: `desktop_shell_loop`/
`icon_object_model`/`shell_automation_contract`], `tb.adb` [3], `tb.ace` [8 — the ADPCM compression family
= an A2Fusion compression-lever ancestor]. **Cross-piece dedup:** DES folded netboot+logon → ONE
`prim.math.des_block_cipher`. **Domain-coherence:** `prim.net.*` normalized → `prim.io.*` (no taxonomy
churn). All 101 PASS the gate (FAIL=0) + assemble-green + golden-neutral + owned-redrawn (0.1-4.1%).
**62/116 pieces done.**
**PASS-1 WAVE-7 resume** = the remaining pending pieces: `tb.printerdrivers` (the 12 driver build-units,
`driver_dispatch_seam`/`driver_module` consumers), the remaining `gsos.drv.*` (`unidisk35` + the `atalk`
re-walk for `transport_dispatch` xedges), the remaining `gsos.fst.*` tail (`pascal`, `proDOS`,
`appleshare-cd`), `tb.midi*`/`tb.notesynth`/`tb.noteseq` if any remain, `tb.sane` tail, and the
`aug.*` desktop-app payloads not yet walked. 49 in-scope pieces remain pending.
**(superseded resume text below kept for the PASS-2 gap pointers)**
**PASS-1 WAVE-5 resume** = the next-value pending pieces: `tb.midi*`/`tb.notesynth`/`tb.noteseq`
(the remaining audio toolsets), `tb.printerdrivers` (the 12 driver build-units, the
`driver_dispatch_seam`/`driver_module` consumers), the remaining `gsos.drv.*` block
(`appledisk525`/`unidisk35`/`ram5`/`slinky` — `driver_module` siblings, recognition-skip-heavy after
wave 4), `gsos.netboot`/`gsos.supervisory`/`gsos.atram`, the `aug.cdev.*` HI-behavior CDEV pieces (the
plug-ins the now-distilled `cdev_host_contract` hosts), `aug.finder` (the largest ORIGINAL block),
`fw.ad35driver`/`fw.serial` (re-exhibit the SmartPort handshake/context-swap/glitch-write — SmartPort is
the canonical home, expect recognition-skip-heavy), `gsos.fst.highsierra`/`gsos.fst.pascal`. 69 in-scope
pieces remain pending. **Then the OUTER differential PASS-2** re-walks
WAVE-1/2/3 pieces for cross-subsystem merges now resolvable (the FastFontCache `bitmap_scale_blit` x
`text_buffer_composite` merge from `tb.fontmgr`; the `btree_node_search` x `sorted_index_bsearch` merge;
the dos33 `block_addr_translate`/`masked_string_compare`/chained-sector-list merge candidates; the
debugger `disasm_65816_table` x `fw.monitor` INSDS merge). **WAVE-3 critic gaps for PASS-2 are logged**
in `docs/cidar/waves/orchard-pass2-gaps-wave3.md` — chiefly the HFS B*tree WRITE-path (split/rebalance/
map-node-alloc/catalog-thread/extent-tree-reuse/diacritical-collation, all folded into the single
`btree_engine`), the Sys.Resources custom-CDEF rasterizer family (`indicator_scale_fill`/
`pen_geometry_320_640`/`pattern_color_smear_build`/`extended_ctl_default_messages`), the
`record_template_dsl` repeat-count grammar gap, and the `prchooser.asm` dead-file provenance flag. The
FST interiors were under-walked with the contract-surface lens; PASS-2 re-walks them kernel-first.
**WAVE-4 critic gaps for PASS-2 are logged** in `docs/cidar/waves/orchard-pass2-gaps-wave4.md` — chiefly the
`fw.monitor` slot/bus arbitration cluster (the A2Fusion-critical, HIGHEST-value miss: `slot_arbiter_grant`/
`system_speed_control`/`slot3_expansion_rom_claim` [$C8xx claim] + `bram_clock_serial_codec`/
`bram_default_restore`, all missed because the 19-file firmware piece was walked with the debugger-ancestor
lens, not the hardware-bus-contract lens — the WAVE-4 analog of the WAVE-3 FST-interior lens gap), plus the
`gsos.drv.console` `text_viewport_scroll`+auto-wrap, the `gsos.drv.scsi` `scsi_auto_request_sense`/
`scsi_read_ahead_cache` error/recovery path, and the `fw.smartport` external-Liron FM-packet framing
(fold-vs-split confirm). PASS-2 re-walks `fw.monitor` bus-contract-first; the gaps log proposes a
prims-per-file census check in the completeness critic to auto-surface an under-walked large piece.
**WAVE-5 critic gaps for PASS-2 are logged** in `docs/cidar/waves/orchard-pass2-gaps-wave5.md` — chiefly the
`gsos.supervisory` SCSI-manager UNDER-WALK (6 prims from the ~470KB single largest driver in the leg): the
A2Fusion-critical (1) SCSI **pseudo-DMA blind-transfer with 64K-bank-crossing two's-complement split**
(`DMA_do_bank_chk`, distinct from the Sound-provenanced `autoincr_dma_window`), (2) the **dual-controller
variant dispatch** (NCR-5380 `oscsi_*` vs Cocoon `cocoon_*` vector tables — the captured `scsi_phase_sequencer`
walked only the 5380 path), and (3) the resident **bus-SNOOPER hook** (`snooper_ptr` — the GS/OS-guts ancestor
of the A2Fusion read-only snoop); plus `gsos.fst.highsierra` XA/XAR Mode-2 extended-attribute layer (11413
lines → 7 prims, the FST-interior pattern recurs), the `fw.ad35driver` SmartPort **receiver-side** sub-code +
ext/std-call decode, the MISSED cross-piece witness `cmd_shape_table` ← AD35 `PARMCTAB`+`FNTABLE` (an omitted
occ-bump), and the SCC baud→time-constant computation (fold-vs-split). PASS-2 re-walks `gsos.supervisory` and
`gsos.fst.highsierra` hardware-abstraction/DMA/snoop-first; the gaps log escalates the prims-per-KLOC census
check from a soft note to a proposed HARD Reconcile gate (the detector fired on supervisory and was not heeded).
**WAVE-6 critic gaps for PASS-2 are logged** in `docs/cidar/waves/orchard-pass2-gaps-wave6.md` — DOMINATED by the
`aug.finder` UNDER-WALK: the single largest piece in the entire 838-file leg (~90 KLOC) yielded only 11 prims
(~8 KLOC/prim, the worst ratio in the campaign, worse than the wave-5 SCSI flag) and shipped `done` walked at
SHELL-OUTLINE depth. Missed Finder engines: (1) the **icon-bundle / desktop-DATABASE type→icon matcher**
(`match.aii`, `LoadRBundle`/`MatchFileToIcon`/`QueryDatabase` — the KS-tile-by-ID ancestor), (2) the **multi-VIEW
window renderer** (`icons2.aii`, viewBy icon/small/name/kind/date/size with per-view layout+hit-test), (3) the
**spatial+alphabetic keyboard-NAV engine** (`KeyboardNav.aii`, Mac-7.0-parity 2-D nearest + Tab-alpha +
type-select), (4) the **File-operation engine** (`File.aii` 8854 lines, copy/move/trash/verify — not even walked
this critic pass), (5) the **volume/drive online model** (`drives.aii`), and (6) a **THIRD DES instance**
(`EasyMount/DES.aii`) the dedup missed (DES is in 5 sites, occ claimed 2 → should be ≥5: + EasyMount +
AppleShareCDEV + AppleShare-FST/Destroy). Secondary: `tb.adb` walked with a software (not hardware-bus) lens —
the **ADB microcontroller talk/listen register protocol** ($C026 CMDREG/KMSTATUS) + the **SRQ per-device
completion-vector poll-list** ($E1154A SRQTBL) un-lifted (3 prims / 1747 lines of a HARDWARE bus toolset);
`tb.appletalk` deferred the **LAP RTS/CTS link-arbitration handshake** + **DDP short/long header dispatch**
(below ATP, above the captured SDLC frame engine); and missed cross-piece witnesses (netboot-Console = a 2nd
`console_state_machine`; netboot-Selector LaunchApp = a `shell_automation_contract` workstation-launcher sibling;
ATRam ASP SP_* = possible `cmd_shape_table` re-exhibit). PASS-2 MUST re-walk `aug.finder` file-by-file
HI-behavior-first (expect ≥6-8 more prims) and `tb.adb` bus-contract-first; the gaps log makes the strongest case
yet that the prims-per-KLOC census check be promoted to a HARD `done`-blocking Reconcile gate (a ≥15-KLOC piece
below the ratio floor blocks `done` until a per-file re-walk justifies the count).
**WAVE-7 critic gaps for PASS-2 are logged** in `docs/cidar/waves/orchard-pass2-gaps-wave7.md` — DOMINATED by
the `tb.printerdrivers` UNDER-WALK: the wave's largest piece (~85.8 KLOC / 10 prims = ~8.6 KLOC/prim, the
WORST ratio in the campaign, worse than `aug.finder`) shipped `done` on a MISAPPLIED replicated-architecture
exemption. The exemption is valid for the ImageWriter family (IW/NEW.IW/LQ/Epson/HP.DESKJET/TABASCO share
the imager/printloop/metrics/dialog skeleton) but was silently extended over TWO architecturally-distinct
build-units that were thereby UN-WALKED: (1) **`LW` (the LaserWriter QuickDraw→PostScript translator,
~11.8 KLOC)** collapsed into one spec-stub `qd_to_postscript_emit`, losing the **PostScript prolog/dictionary
download engine** (`prepfile.asm` `/GSd 200 dict`, the card-command-list-prolog ancestor), the
**bitmap-font→PS-font transcode/re-encoder** (`MakeBMFont`), the **halftone/spot-function/setscreen control**
(the device-side twin of the lifted `ordered_dither_screen`), and the **PicComment encapsulated-PostScript
passthrough** (codes 190-194 — the look-THROUGH escape twin of `qd_bottleproc_capture`); and (2) **`AppleTalk`
(the PAP print-session driver)** was MIS-FOLDED into `Cn00-card` — a category error (PAP is a network session,
not a $Cn00 card output) — losing the **spooled-session-over-network lifecycle** (PAPOpen 2-second open-
arbitration, async-write timeout-watchdog, guarded close). Secondary: the IW **TPrint subrecord ABI family**
(TPrJob/TPrStl/TprXInfo/TPrStatus) + the **color-print palette path** under-lifted; the installer's 2-bit
INSTALL×REMOVE action-matrix + nested-SuperScript container partly captured; a 3-way escape-codec occ-bump
candidate (`pascal_text_dle_codec` ‖ `rle_escape_packetizer` ‖ `packbytes_rle`) and the A1↔unidisk35
`peripheral_code_download_execute` "stage-then-drive-downstream" root edge open. PASS-2 MUST re-walk `LW` +
`AppleTalk` on their own merits (the IW-family exemption legitimately covers the other ~6 drivers), expecting
≥5 more prims; the gaps log TIGHTENS the HARD census gate: a replicated-architecture exemption applies ONLY
per-build-unit that demonstrably SHARES the skeleton, MUST be justified build-unit-by-build-unit, and
build-units that do not share it (LW, AppleTalk) are counted against the gate (the SMALL/MEDIUM WAVE-7 pieces
— videokeyboard/etalk/adu/monitor/sound/atrom/unidisk35/pascal — did NOT exhibit the gap; their self-check ran).
**WAVE-8 (WAVE-NEXT4) critic gaps for PASS-2 are logged** in `docs/cidar/waves/orchard-pass2-gaps-wave8.md` — NO census
gate fired (worst `aug.cdev.appleshare` 3.19 KLOC/prim; wave avg 0.83 = 62.5 KLOC / 75 prims), and that clean
average is exactly the problem: the wave's dominant gap is INVISIBLE to a piece-wide census. (1) **`gsos.p8` (the
headline)** — a single FIRMWARE/BUS lens, applied literally, mis-scoped the largest coherent region of the piece:
the ProDOS **on-disk file-system engine** (`MliSrc.aii` ~3992-7100, ~3,100 lines = ~38% of the file) was reduced to
2 thin call-front shells (`bfm_call_preprocess`/`fcb_open_shadow`), neither reaching the storage algorithms behind
the dispatcher door. The piece-wide 1.03 KLOC/prim looks fine because 10 dense firmware prims inflate the average
and MASK the regional starvation. 4-6 deep, directly-`diskiigs`-relevant prims were walked past:
`prodos_file_storage_tree` (seedling/sapling/tree + sparse blocks), `volume_bitmap_alloc` (the on-disk free-block
bitmap — DISTINCT from the `$BF58` MEMORY `page_protect_bitmap`), `prodos_directory_search`, `vcb_volume_mount`,
`file_mark_eof_model`, + `Ram.n` synthesized-volume MIS-FOLDED into `block_driver_vector_table` (under-scoped to "a
vector"). The on-disk FORMAT is a foundation-freeze bus-equivalent contract `diskiigs` already half-implements from
no authoritative source. (2) **`aug.mediactl` (the repeated wave-7 error)** — the Pioneer-2000 driver (`P2000.aii`,
2,847 lines) was COLLAPSED into the P4200 RS-232 occ-bump as a "same serial transport," but it is a THIRD,
categorically distinct HW-bus transport: PWM remote command codes bit-banged over the annunciator GPIO
(`$C058/$C059`), device-done read off the game-port pushbuttons (`$C060-63`), CPU forced to 1 MHz (`$C036`) for
cycle-exact timing — the EXACT "AppleTalk-PAP folded into Cn00-card" category error repeated (and the bit-bang
transport is MORE frontier/HW-bus relevant than either captured transport). Secondary: 5 hard category-error
mis-folds (P2000→P4200, `FastMultiply`→`call_dispatch`, `trap_handler`→`self_locate`, boot-path→`pathname_parse`,
case-sensitive-`cnn`→case-fold); occ-bump ROUTING failures (`closeview` `qd_bottleproc_capture` routed to the WRONG
DOMAIN `io/` vs the canonical `graphics/`; `setupfiles` to weaker generics when exact entries exist); and `network`
framed `#if Ethernet`-compiled-OUT code as shipped behavior. The gaps log TIGHTENS the census gate on 5 fronts:
(a) a per-REGION density spot-check inside the largest build-unit (a >~25%-of-file region yielding <1 prim per
~1.5 KLOC is a WATCH even when the piece average passes); (b) ProDOS-8/FST firmware needs a DUAL lens (HW-bus AND
on-disk/wire-FORMAT-freeze) — pair the storage ENGINES the way the CALL fronts were paired
(`prodos_mli_dispatch`↔`syscall_dispatch`); (c) a category-error mis-fold guard ("is the PHYSICAL/SEMANTIC layer
the same?" — GPIO bit-bang ≠ RS-232; shift-add ≠ trap dispatch; case-sensitive equality ≠ case-fold); (d) occ-bump
routing discipline (verify the canonical entry's full `domain.name` before bumping; never absorb a specific
reusable behavior into a generic host-contract bump); (e) a MEASURED CR→LF census denominator + read the
makefile/binary for the SHIPPED build config + treat any "exhaustive / nothing left" self-claim as a flag to
re-walk (refuted in setstart/closeview/network/p8/setupfiles this wave).
**WAVE-9 critic gaps for PASS-2 are logged** in `docs/cidar/waves/orchard-pass2-gaps-wave9.md` + filed in
`gaps-debt.md` — NO census gate fired (worst `aug.ctlpanel.nda` 1.19 KLOC/prim; wave avg 0.61), but the
wave-9 failure mode is the INVERSE of wave-8's under-walk: **OVER-MINTING.** The over-mint check (new this
wave) fired — ~11 of 44 kept-NEW prims fold across 5 cross-piece clusters. DOMINANT: the **modem↔printer
byte-identical twins minted TWICE** (`serial_port_config_schema`≡`serial_port_bram_settings`;
`reactive_cdev_rebuild`≡`cdev_live_reconfigure_poll`) — and the two unlinked copies DISAGREE, each carrying a
CORRECTNESS error the other got right (printer 1-based vs modem 0-based popup cells; modem inverts
Echo/Buffering `$10/$11` — byte-confirmed wrong vs `GSFirmware/Serial/equates.aii` DEFECHO=4/DEFBUFF=5).
SHARPEST: `aug.ctlpanel.nda` `bram_commit_to_system` is a hard dup of the W9 keyboard `cdev_bram_hw_reapply`
(which literally pre-reserved that occ-bump for "a future CtlPanelNDA distillation"). Plus the setting-bind
family (scattered 5 ways) + the personality/control-set family (minted ×2, mis-folded ×2) each want ONE root
+ variants. Credit: `aug.cdev.ramdisk` + `aug.cdev.time` shipped ZERO over-mint (the correct posture). This
wave **EMPIRICALLY VALIDATES [methodology-v2](cidar-methodology-v2.md) #2** (explicit per-candidate
`disposition` + a cross-piece byte-identical-twin dedup at reconcile would have caught the modem≡printer pair
before it shipped with a drift). The 2 CORRECTNESS errors + the ~11-prim over-mint consolidation are filed
HIGH in `gaps-debt.md` for the first PASS-2 pass.

---

## 6. PER-PASS YIELD (the convergence curve — appended each outer-loop pass)

The outer multi-pass loop (method doc §1 "Outer loop") runs the whole leg repeatedly as **differential
passes** (recognition-skip pieces unchanged since the last pass) until the YIELD diminishes below the
saturation threshold. GS/OS — the forge leg — earns the MOST passes. Each pass appends one row:

| pass # | pieces walked | new-prims | merges | resolved-xedges | gaps-closed | invariants-found | refinement-rate | YIELD (Σ) | notes |
|---|---|---|---|---|---|---|---|---|---|
| 0 (pilot) | 1 (`appleshare-fst`) | 8 | 0 | 0 (4 xedges AUTHORED) | 0 | 5 | — (forging) | 8 | the pilot forged the method; xedges to `gsos.os` queued |
| 1 / wave 1 | 10 (`gsos.os`/`gsos.loader`/`gsos.drv.atalk`/`tb.controlmgr`/`tb.windmgr`/`tb.menumgr`/`tb.tl`/`tb.resourcemgr`/`tb.patch`/`tb.mm`) | 37 | ~6 (1 cross-leg `defproc_dispatch` + 5 cross-subsystem `call_dispatch` folds) | 1 (`afp_marshal`->`transport_dispatch`; + `device_probe`/`call_dispatch`/`fst_module` cross-edges grounded) | 0 | ~40 (harvested from dated fixes across the 10 pieces) | high (forging continues) | 44 | first full-leg WAVE; 11 owned asm kernels assemble-green; all 37 entries PASS the gate; 3 REDUNDANT occ-bumps (call_dispatch/pblock_field/blockmove) |
| 1 / wave 2 | 10 (`tb.qd`/`tb.qdaux`/`tb.scrap`/`tb.dialogmgr`/`tb.events`/`tb.intmath`/`tb.stdfile`/`tb.fontmgr`/`tb.textedit`/`tb.lineedit`) | 84 | ~9 (cross-leg `defproc_dispatch` +3 instances -> occ.7; cross-subsystem `tool_callframe`/`handle_lock_deref`/`mul_shiftadd`-IMPROVE/`defproc_handoff` folds) | 1 (`popup_cdef_bridge`->`list_member_draw` consumer edge RESOLVED; the `special_rect`->Control/Wind/Menu xleg grounded) | 0 | ~90 (dated-fix invariants across 10 pieces: WAP-guard, 1-based FixRatio, $3FFF sentinel, additive-message, FixRound INT_MAX corner, …) | high (forging continues; v3 candidate refinements folded) | 184 | the GSToolbox HI + QD2 substrate WAVE; **graphics/** domain FOUNDED (31 entries, was empty); 84 spec-primary entries (0 asm threaded — impl on demand), all PASS the gate; 0 byte-copy (218 files < 25% overlap); 7 REDUNDANT-family occ-bumps; YIELD ratio W2/W1 = 184/44 = **4.2x** (RISING — the corpus is far from saturated; the GSToolbox is the largest subsystem and WAVE-1 only touched its edges) |
| 1 / wave 3 | 10 (`gsos.fst.msdos`/`gsos.fst.hfs`/`gsos.fst.dos33`/`tbm.teach`/`tb.desk`/`tb.printmgr`/`tb.misctools`/`tb.sysresources`/`debugger`/`tb.listmgr`) | 85 | ~8 (`fst_module` HARDEN occ.4; `list_member_draw` provider FOLD occ.2; `optimized_pascal_frame`->`tool_callframe`, `int2dec_version_format`->`radix_format`, `busy_reentrancy_bracket`->`tool_callframe` merges; `polymorphic_ref_deref` IMPROVE of `handle_lock_deref`; `btree_node_search`->`sorted_index_bsearch` merge-sibling) | 4 (`event_queue`<-`da_event_router`; `deadkey_xlate`<-`rom_resource_fallback`; `resource_store`<-`system_resource_set`; `list_member_draw` provider+consumer FULLY resolved) | 0 | ~55 (FST dated-fixes: sparse-text holes, all-zero-list, vol-label reject, VCR-walk broadcast, GBUF-preserve; the 5-May-92 UpcaseTranslate lower-bound; the 6.0.1 bit-31 tail-ABI; the dithering even+parity icon-X) | low->0 (no method refinement landed — v3 held; the EXHAUSTIVE bar + completeness-critic ran unchanged = converging) | 147 | the FST family + the desktop-app/desk/print/misc/resource seams + the debugger; 85 spec-primary entries (0 asm threaded — impl on demand), all PASS the gate (FAIL=0) + assemble-green; `prim.fs.*`->`io/` normalized (domain-coherence critic); YIELD ratio W3/W2 = 147/184 = **0.80** (FALLING — the corpus is starting to saturate as the largest-subsystem interior is exhausted; still above the 0.15 stop threshold, so PASS-1 continues to WAVE-4) |
| 1 / wave 4 (next) | 11 (`fw.monitor`/`fw.smartport`/`aug.ctlpanel.core`/`aug.ctlpanel.intfs`/`gsos.drv.appledisk35`/`gsos.drv.console`/`gsos.drv.scsi`/`tb.sound`/`tb.animation`/`tb.sane`) | 107 | ~10 decision-MERGE (mode_selected_dispatch/exrom_signature_probe/stack_room_carve [fw.monitor]; driver_file_header->driver_module; exact_divide_or_fail->div_shiftsub; dirty_rect_reblit/partial_unrolled_razor/tock_task_queue/dp_register_cache [animation]; defproc_dispatch occ7->8; code_resource_converter occ1->2) + ~30 cross-subsystem occ-bumps | 3 (`fw.monitor` grounds 5 `debugger` prims incl `disasm_65816_table` PASS-2; `resource_store`<-`code_resource_converter` evidence; `div_shiftsub`<-`exact_divide_or_fail` cross-piece) | 0 | ~70 (dated-fix invariants across 11 pieces: SP.REV.HIST handshake/glitch-write/multi-entry; the DAL CtlPanel host fixes 16-Apr/8-Jul/29-Sep-91; the LastBlock-on-NextWave sound fix; the FDHD/warm-start AppleDisk fixes; SANE round/sticky + approx-pi/2 limits) | low->0 (no distill-method refinement; only the v4 overlay-normalization MECHANICS extended [flow-style->block-style regenerate] = a Reconcile-side robustness fold, not a distill-method change) | 190 | the audio/FP/animation toolsets + the driver/firmware floor + the CDEV/Control-Panel host; 107 spec-primary entries (0 asm threaded — impl on demand), all PASS the gate (FAIL=0) + assemble-green + golden-neutral + owned-redrawn (0 byte-copy vs source); **2 FOUNDING families opened**: io/ hardware-register-port (`glu_register_port` root) + math/ IEEE-softfloat (`softfloat_engine` root); YIELD ratio W4/W3 = 190/147 = **1.29** (RISING again — opening two new FOUNDING families [HW-register + FP] re-expanded the unrecognized set; NOT drift — the firmware/audio/FP floor is a genuinely new technique stratum the HI-heavy W1-W3 never touched; still above 0.15 so PASS-1 continues) |

| 1 / wave 5 (next-2) | 10 (`fw.ad35driver`/`fw.serial`/`gsos.supervisory`/`tb.midi`/`tb.midisynth`/`tb.notesynth`/`gsos.drv.appledisk525`/`gsos.drv.slinky`/`gsos.drv.ram5`/`gsos.fst.highsierra`) | 71 | ~8 (**6 CROSS-PIECE audio MERGEs** the parallel distill could not see — voice_allocation_steal->priority_voice_steal, segmented_envelope->segment_envelope, log_domain_mul->log_exp_amplitude, equal_tempered_freq->equal_temperament_pitch, periodic_tick_irq+doc_oscillator->periodic_oscillator_tick, midi_packet_assembler->stream_packet_framer; + absolute_zp_borrow->hw_env_save_bracket, glu_status_data_addr->glu_register_port) + ~30 cross-subsystem occ-bumps (fst_module occ.4->5, driver_module, call_dispatch, slot_scan_enum, patch_vector_intercept, machine_state_bracket, const_divisor_table, ...) | 2 (`auto_request_sense` RESOLVES the wave-4 `gsos.drv.scsi` A3 error-recovery gap [the supervisory home] + the `supervisor_handshake` provider + `deferred_result_latch` producer edges; `stack_fw_thunk` RESOLVES the `firmware_native_bridge` _FWEntry consumer edge) | 0 | ~80 (dated-fix invariants across 10 pieces: the JOA FDHD/SWIM 1440K path, the GAB integral-block + drvr_bad_count fixes, the SS read-only-bit + ISO bounce, the Mark-Day disk-switch retry, the DAL MIDISynth fixes, the Matt-Denman NoteSynth legal-range/old-vector) | low->0 (no distill-method refinement; the v4 overlay REGENERATE proven robust to a THIRD authored shape [overlay-in-prose .md, alongside wave-4 flow-style + wave-3 partial-block] = a Reconcile-mechanics fold, not a distill-method change) | 159 | the firmware/driver/audio/FST stratum; 71 spec-primary entries (0 asm threaded — impl on demand), all PASS the gate (FAIL=0) + assemble-green (exit 0) + golden-neutral; the **completeness-critic CROSS-PIECE dedup fired hard** (the 3 parallel audio distillers independently named the same 6 techniques — folded to one canonical each at the serial Reconcile, exactly the §3a critic's purpose); A2Fusion-relevant captures: `linear_addr_window` = the PSRAM-window ancestor, the ISM/SWIM MFM 1440K-snoop decoder contract, the SCC/$Cn00 serial slot stratum; YIELD ratio W5/W4 = 159/190 = **0.84** (FALLING — the firmware/audio floor opened in W4 is now exhausting as predicted; still above the 0.15 stop threshold, so PASS-1 continues — remaining pending = the netboot/atram/cdev HI + the pascal/AppleShare-CD FST tails) |
| 1 / wave 6 (next-3) | 10 (`numustang`/`gsos.drv.atram`/`tb.appletalk`/`gsos.netboot`/`fw.diagnostics`/`aug.cdev.logon`/`aug.cdev.directconnect`/`aug.finder`/`tb.adb`/`tb.ace`) | 101 | ~8 (**1 CROSS-PIECE DES MERGE** the parallel distill could not see — `gsos.netboot` `prim.io.des_block_cipher` + `aug.cdev.logon` `prim.math.des_block_cipher` -> ONE canonical `prim.math.des_block_cipher`, crypto=math family; + the per-piece decision-MERGEs rotadd_checksum->dual_checksum_validate, drift_corrected_tick_scheduler->heartbeat_task_chain, reentrant_list_manager IMPROVE->list_iterator, custom_list_member_draw->list_member_draw, modal_filter_keyequiv->modal_filter_hook, ordered_toolset_bringup->manager_lifecycle_fanout, death_trap_intercept->patch_vector_intercept) + ~14 cross-subsystem occ-bumps (transport_dispatch, afp_marshal, glu/hw/scc/speed register-ports, hw_register_handshake occ2->3 [ADB], supervisor_handshake, async_callback_vector, blockmove, call_dispatch, tool_callframe) | 3 (`gsos.drv.atram` RESOLVES the `tb.appletalk`<->`gsos.drv.atalk` `transport_dispatch` edge [the manager/caller side]; `aug.finder` RESOLVES the `resource_store` rBundle + `broadcast_request_hook` consumer edges; `aug.cdev.directconnect` RESOLVES the `cdev_host_contract`<->`cdev_client_contract` family edge) | 0 | ~85 (dated-fix invariants across 10 pieces: the JOA NuMustang interleave/checksum fixes, the gws ASP/PAP/ZIP IRQ-window resync, the Mark-Day disk-switch retry, the DAL key-equiv/blink/sort/re-entrancy 1991 fixes, the Matt/Todd self-test fixes, the FIPS-46 DES round-trip evidence, the 4 ACE dated saxel fixes) | low->0 (no distill-method refinement; the v4 overlay REGENERATE met a 4th mixed staging set [specText + JSON-dict-overlay + prose-`.md`] and a fence-tripping authored `dual_surface` [defproc-bridge-feed/opt-in-enhancement over-claim] -> the regenerate now SNAPS dual_surface to a safe value, a Reconcile-mechanics fold, not a distill-method change) | 198 | the card-firmware/net-boot/AppleTalk-stack/diagnostics/CDEV/Finder/ADB/audio-codec stratum; 101 spec-primary entries (0 asm threaded — impl on demand), all PASS the gate (FAIL=0) + assemble-green (asmiigs exit 0, 2897 PASS) + golden-neutral + owned-redrawn (0.1-4.1% 5-gram overlap); the **completeness-critic CROSS-PIECE dedup fired** (DES distilled 2x under 2 domains -> 1 canonical) + the **domain-coherence critic** normalized a NEW `prim.net.*` prefix (7 prims) -> `prim.io.*` (no taxonomy churn, mirroring `fs`->`io`); A2Fusion-relevant captures: `pseudorom_bank_window` = the card-as-memory-window (host `$C800-$CFFF`) contract, `shared_ram_mailbox`/`cnxx_firmware_image` = the device-side mailbox + `$CnXX` firmware-ROM contract, `device_debug_backdoor` = the pb-scope telemetry ancestor, `sdlc_scc_frame_engine`/`csma_ca_backoff` = the SCC-bus network floor; YIELD ratio W6/W5 = 198/159 = **1.25** (RISING — wave 6 left the firmware/audio floor and entered FOUR genuinely new strata [card-as-device firmware, network transport, software crypto, the desktop SHELL], each re-expanding the unrecognized set; NOT drift — the stop rule is per-ratio not per-direction, the corpus is multi-stratum, and the remaining pieces are the printer-driver/FST-tail recognition-skip set that will FALL sharply; still above 0.15 so PASS-1 continues to WAVE-7) |
| 1 / wave 7 | 10 (`tb.printerdrivers`/`gsos.drv.unidisk35`/`gsos.drv.atrom`/`gsos.fst.pascal`/`aug.adu`/`aug.cdev.monitor`/`aug.cdev.sound`/`aug.installer`/`aug.videokeyboard`/`gsos.drv.etalk`) | 68 | ~8 (the per-piece MERGE-folds: `prdev_port_driver_contract`->`driver_module`, `scc_direct_baud_bypass`->SCC-port, `slot_firmware_card_output`->Cn00-card [keep-guts-fold-evidence], `bank0_dispatch_image_relocate`->`sp_param_list_marshal`, `volume_charset_signature`->`fs_format_signature_match` [heuristic variant], `selfmod_upcase_strcmp`->`compare_table_matcher`, `atp_windowed_transaction`->`windowed_transaction` [ROM witness], `rotate_add_datagram_checksum`->`rotadd_checksum`) + ~26 cross-subsystem occ-bumps (driver_module/transport_dispatch/pblock_field/tool_callframe/cdef_dispatch/bram_param_accessor/journal_tap/event_queue/adb_command_protocol/fpt_overlay/...) | 3 (`gsos.drv.atrom` RESOLVES the wave-6 DEFERRED LAP RTS/CTS + DDP short/long header gaps [`lap_csma_link_arbitration`/`ddp_header_dispatch`]; `aug.videokeyboard` RESOLVES the `journal_tap` + `event_queue` PRODUCER edges [`synthetic_key_injection`]; `aug.adu` RESOLVES the wave-4 `partition_map_build` reader edge [`apple_partition_map_author` = the WRITER twin, KEEP-BOTH]) | 2 (the wave-6 explicit DEFERRED LAP/DDP network gaps closed by atrom) | ~70 (dated-fix invariants across 10 pieces: the Ben-Koning re-entrant LQ/DeskJet architecture + the Jason-Harper imaging routine, the GAB UniDisk restore-image byte-stride fixes [4-Jan/4-Sep-90], the TGH/MSD 1991-92 ATRom accelerator/wildcard/timing fixes, the Don-J-Brady VideoKeyboard ROM-bug/EventAvail/masterSCB/CloseView fixes, the DAL Monitor smooth-cursor + the cdev-sound stack-rescue/vector-chain fixes, the Ron-Lichty/Jay installer additive-deploy match-gates) | low->0 (no distill-method refinement; the v4 overlay REGENERATE met a 5th mixed staging set [printer JSON-block + unidisk/adu `specText`+`overlay`-string + etalk flat-`orchard_overlay`-in-spec-dict + TWO distinct MD header dialects: atrom `### N.` and videokeyboard `## CANDIDATE N —`] and produced FAIL=0; the regenerate's `defproc-bridge-feed` scalar-snap fired on `qd_bottleproc_capture` [synthesized a fence-safe drawCntl(0)-only bridge] — a Reconcile-mechanics fold, not a distill-method change) | 151 | the PRINT/raster-imaging + intelligent-peripheral/network-ROM/Pascal-FST/disk-tool/CDEV/installer/accessibility/card-bus stratum; 68 spec-primary entries (0 asm threaded — 25 kernel entries impl on demand), all PASS the gate (FAIL=0) + assemble-green (asmiigs exit 0, 3305 PASS) + golden-neutral + owned-redrawn (0.4-3.2% 5-gram overlap); **FOUNDS the print/raster-imaging root** the library had no entry for (dither/RGB-KCMY-UCR/RLE/white-scan/page-band/spool/metrics) + the **QD-grafProcs draw-interception** (`qd_bottleproc_capture` = the GS/OS-native ADR-0007 draw-skin PRECEDENT) + **`synthetic_key_injection`** (the ADR-0009 input-replay PRODUCER) + the **host->card code-injection family** (`peripheral_code_download_execute`) + the **host<->slot-3-coprocessor card-bus** (`card_call_gate`/`interrupt_exrom_reactivate`); A2Fusion captures: `video_config_settings_map` = the IIgs display-config contract the scanout honors, `scc_speed_safe_timing_bracket` = the $C036 accelerator-defeat cycle-align; YIELD ratio W7/W6 = 151/198 = **0.76** (FALLING as predicted — the wave-6 multi-stratum bump exhausting; the printer/FST/driver recognition-skip tail landed [pascal-FST 18 occ-bumps, unidisk 9, atrom 8]; still above 0.15 so PASS-1 continues [39 pending: the remaining CDEVs, the AppleShare-CD FST tail, the misc apps]) |
| 1 / wave-next4 (wave 8) | 10 (`aug.cdev.setstart`/`aug.cdev.general`/`aug.cdev.appleshare`/`aug.cdev.network`/`aug.cdev.namer`/`aug.closeview`/`aug.mediactl`/`aug.easyaccess`/`gsos.p8`/`gsos.setupfiles`) | 75 | 5 (true folds into EXISTING entries: `qd_bottleproc_capture` [2nd witness], `persisted_enum_repair_on_read`->`indexed_popup_setting_bind`, `dynamic_pop_exit_ladder`->`tool_callframe`, `shared_toolset_refload`->`shared_service_refcount`, the `FORWARD-STUB.alphabetize_das_capability` tag) + the per-piece occ-bumps (11 vs aug.cdev.logon incl 3rd `des_block_cipher`; 8 vs aug.videokeyboard; 4 p8; ~14 namer) | 2 (`nbp_client_session` RESOLVES the `tb.appletalk` `name_registry_wildcard` consumer edge; `exclusive_latch_group` RESOLVES the `sticky_toggle_track` owner-side companion) | 0 (no wave-explicit DEFERRED gaps owed; the media_transport_driver_contract->`tb.mediactltool` edge #211 stays AUTHORED-pending until that piece exists) | ~85 (dated-fix invariants: the Lovato 29-Oct-92 checkbox/BRAM + 15-Jan-93 BRAM-repair, the DAL FakeMouse XBA-modifier 6-Jun-91 + the AutoLogon 13-Mar-91 re-entrancy, the JLM/Mensch ROM-01 level-test, the D49 media-line-read timeout, the GAB QuickConsole signal-patch split 7-Aug-89, the MSD stray-`STA >$0A0000` removal 30-Jan-91, the Huston/DAL SmartPort >2-device + the Disk-II page-boundary-critical GCR) | low->0 (no distill-method refinement; the v4 overlay REGENERATE met a 6th mixed staging set [setstart `orchard_overlay`-dict + general/namer `specText`+`overlay`-dict + appleshare `spec`-dict+`overlay`-dict + closeview/p8/mediactl `specText`-ONLY (overlay SYNTHESIZED from level/form/disposition) + two MD dialects: easyaccess `## NEW CANDIDATE N` and setupfiles `### N.`] and produced FAIL=0; NEW Reconcile-mechanics fold = a plane-sanitizer that maps a firmware-tier `plane: apple2-firmware` overlay -> `plane: ProDOS/class-1` (+ a `compat_tier_note`) so the role-ledger enum stays valid while the firmware tier is preserved — a Reconcile-mechanics fold, not a distill-method change) | 168 | the CDEV-plugin / boot-startup-automation / ProDOS-8-firmware-seam / media-transport-driver / accessibility-input / system-extension-patch stratum; 75 spec-primary entries (0 asm threaded — the asm-form candidates land impl-on-demand, matching wave-7), all PASS the gate (FAIL=0) + assemble-green (asmiigs exit 0, 4158 PASS) + golden-neutral + owned-redrawn (0.0-10.0% 5-gram overlap vs source); **FOUNDS the `patch/` domain** (the gsos-modification-posture P-tier: `version_gated_runtime_patch`/`scm_callpath_interpose`/`reentrant_signal_patch_window`) + the **scanout-zoom/region-resample family** (`scanout_zoom_resample`/`virtual_shadow_screen`/`scb_per_scanline_replicate` = the A2Fusion two-buffer + per-line scanout carrier model) + the **media-transport driver family** (`media_transport_driver_contract` = the 27-entry DriverVtrs vector); **completes the GS/OS dual-call-class compat story** (`prodos_mli_dispatch` = the class-0 $BF00 MLI = KEEP-BOTH sibling of class-1 `syscall_dispatch`); A2Fusion captures: `virtual_shadow_screen` (card two-buffer), `scb_per_scanline_replicate` (per-line scanout contract), `scanout_zoom_resample` (ADR-0007 region-sample card-offload seam), `periodic_device_status_display` (pv_chrome dashboard ancestor), `register_full_deadlock_breaker` ($C024-27 KMSTATUS); YIELD ratio W8/W7 = 168/151 = **1.11** (slightly RISING — the wave entered TWO genuinely new strata [the ProDOS-8 class-0 firmware seam + the system-extension patch/ family] that re-expanded the unrecognized set; NOT drift — the printer/FST recognition-skip tail is behind us and the class-0/patch strata are a real new technique floor; still well above the 0.15 stop threshold, so PASS-1 continues [29 pending: the remaining CDEVs/NDAs, the AppleShare-CD FST tail, the misc apps, the Finder interior]) |
| 1 / wave 9 | 10 (the Control Panel CDEV family: `aug.cdev.folderpriv`/`keyboard`/`midi`/`modem`/`netprinter`/`printer`/`ramdisk`/`slots`/`time` + `aug.ctlpanel.nda` host shell) | 44 | 3 folds into EXISTING entries (driver_folder_class_enumerate->plugin_capability_probe, cdev_live_memory_gauge->periodic_device_status_display, radio_family_setting_bind->checkbox_bram_bind) + ~99 cross-piece occ-bumps (the CDEVs are recognition-saturated against the wave-7/8 cdev_host_contract + setting-bind family) | ~2 (ctlpanel.nda FOUNDS the cdev_host_contract PROVIDER side = the host of the 12-message contract the wave-8 CDEVs consumed; ramdisk_size_contract = the gsos.p8 Ram.n synthesized-volume CDEV sibling) | 0 (no wave-explicit DEFERRED gaps owed) | ~197 (dated-fix + MUST/NEVER invariants across the 44 specs: the Benaresh time.date.ctl double-draw swallow, the keyboard ToBRAMSetup reapply, the modem title-pointer transposition, the netprinter robust-config retry) | low->0 (no distill-method refinement; the v4 overlay REGENERATE met an 11th staging set [10 uniform spec-dict+overlay-dict CDEV pieces] FAIL=0) | 47 | the Control Panel CDEV-completion stratum (the HI-behavior CDEV tail + the NDA host shell); 44 spec-primary entries (0 asm threaded — impl on demand, including the lone C-form folderpriv), all PASS the gate (FAIL=0) + assemble-green (asmiigs exit 0) + golden-neutral; MILESTONE = the entire Control Panel CDEV family owned; A2Fusion captures: slot_config_settings_map (slot-3 routing), segmented_datetime_control + Time RTC (DS3231), ramdisk_size_contract, the cdev_host_contract PROVIDER; YIELD ratio W9/W8 = 246/168 = **1.46** (the NEW-PRIM count FELL as expected for the occ-bump-heavy, recognition-saturated CDEV tail [44 vs wave-8's 75], but the COMPOSITE yield RISES because the mature, heavily-bug-fixed Control Panel code is INVARIANT-DENSE — ~197 dated-fix / MUST-NEVER invariants harvested across the 44 specs [~4.5/spec, well above the firmware-wave norm]; a DEPTH-of-invariant signal, NOT a new-technique-stratum bump like wave-6; still far above the 0.15 stop threshold, so PASS-1 continues [19 pending: the GSToolbox glue/sibling-toolsets, the remaining NDAs/firmware glue, BASIC.SYSTEM, mountimagegs]) |

`YIELD(pass) = new-prims + merges + resolved-xedges + gaps-closed + invariants-found`. **Stop rule**:
when `YIELD(pass_n) / YIELD(pass_{n-1}) < threshold` (default 0.15) AND `refinement-rate → 0` AND
process-rows read `no-change` (method doc §3a), the leg is **saturated/forged** → gate to leg 2.
A `max-pass` cap (default 6) is the safety backstop (a finite source guarantees diminishing yield).
**Differential-pass rule**: a piece whose source bytes + method-version + import-edges are unchanged
since its last walk is **recognition-skipped** (counted as `walked: skip`, contributes 0 to yield) —
so each pass's cost shrinks toward only the changed/newly-resolvable pieces.

---

## 7. CENSUS RECONCILIATION (the completeness invariant — VERIFIED)

```
ledger.source_file_set  ==  census.source_file_set   (== the 838 rows of gsos-source-manifest.tsv)
```

Reconciled programmatically against `design/gsos-source-manifest.tsv` (838 source rows): every source
file maps to **EXACTLY ONE piece** by longest-prefix assignment. Result:

| check | value |
|---|---|
| census SOURCE files | **838** |
| Σ piece `f` (this ledger) | **838** |
| **ORPHANS** (source file in no piece, not skipped) | **0** |
| double-counted (in >1 piece) | **0** |
| top-level subsystems covered | 10/10 (A.U.G 225, GSToolbox 337, GS.OS 179, GSFirmware 47, ToolBoxMisc 23, NuMustang 14, Debugger 9, BASIC.SYSTEM 2, MountImageGS 1, SD.ODDS.N.Ends 1) |
| previously-MISSING subsystems now covered | GSToolbox ✓ GSFirmware ✓ GSInfo ✓(0-src, noted) MountImageGS ✓ NuMustang ✓ SD.ODDS.N.Ends ✓ ToolBoxMisc ✓ |

The COMPLETENESS INVARIANT **HOLDS**: 838 census == 838 ledger, 0 orphans. `__MACOSX/` (1654 junk) +
the 581 NON-SOURCE files (incl all 9 GSInfo files) are the only things intentionally outside the set.

---

*Rail 3 satisfied (REBUILT against the COMPLETE tree): the GS/OS tree is enumerated (1419 files / 838
source) and partitioned into **116 self-contained status-tracked pieces** covering ALL 10 subsystems
(GSToolbox/GSFirmware/GSInfo/MountImageGS/NuMustang/SD.ODDS.N.Ends/ToolBoxMisc NOW INCLUDED);
AppleShare-FST = done, the rest = pending/skipped; the source set reconciles to the census **838 with
ZERO orphans**; the per-pass YIELD curve (§6) + the multi-pass stop rule are wired. Measured completion
replaces assertion.*
