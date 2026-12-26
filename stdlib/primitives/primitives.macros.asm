;-----------------------------------------------------------
; primitives.macros.asm - Rosetta Primitive Library master include
;
; The OWNED MACRO LIBRARY grown by the DISTILL phase of source recovery. Each
; entry is a canonical, re-authored, parameterized macro form of an idiom
; RECOGNIZED in the abandoned Apple-ecosystem corpus during source recovery.
; Owned IP (understood + redrawn, never byte-copied).
;
; USAGE:
;   INCLUDE 'primitives/primitives.macros.asm'   ; everything
; or a single domain / entry:
;   INCLUDE 'primitives/math/fpmul.macros.asm'
;
; Callable from asmiigs macros AND from cciigs inline-asm. The catalog +
; curation rules live in INDEX.md / CURATION.md alongside this file.
;-----------------------------------------------------------

;----- system / memory primitives -----
        INCLUDE 'primitives/system/blockmove.macros.asm'
; GS/OS leg (pass-1 wave-1) asm kernels:
        INCLUDE 'primitives/system/call_memlock.macros.asm'        ; prim.system.call_memlock
        INCLUDE 'primitives/system/bounded_table_lookup.macros.asm' ; prim.system.bounded_table_lookup (DATA twin of call_dispatch)
        INCLUDE 'primitives/system/sorted_index_bsearch.macros.asm' ; prim.system.sorted_index_bsearch
        INCLUDE 'primitives/system/tool_callframe.macros.asm'      ; prim.system.tool_callframe (WCM shared frame)
        INCLUDE 'primitives/system/tool_dispatch.macros.asm'       ; prim.system.tool_dispatch (two-level TPT->FPT)
; SPEC-PRIMARY system entries (form: spec-only — no asm to include): lru_cache,
; quit_stack, msg_table, syscall_dispatch, dib_devlist, dispatch_table_install,
; manager_lifecycle_fanout, mm_handle_model, mm_compact_slide, mm_purge_oomqueue.

;----- math primitives -----
        INCLUDE 'primitives/math/fpmul.macros.asm'

;----- graphics primitives -----
; GS/OS leg (pass-1 wave-2) — the QuickDraw II / QDAux draw SUBSTRATE.
; The graphics/ domain was FOUNDED this wave (31 entries: tb.qd 23 + tb.qdaux 7 +
; tb.fontmgr bitmap_scale_blit). All land SPEC-PRIMARY (form: asm | spec-only) — their
; LAYER-1 canonical SPECs live at graphics/<name>.spec.md; the LAYER-2 asm kernels
; (span_blit_raster / unrolled_span_razor / word_pixel_shift / shifted_slice_blit /
; edge_mask_setup / slab_path_select / rect_clip_intersect / copybits_dda / seedfill_flood /
; special_rect / icon_blit / bitmap_scale_blit) are authored + threaded ON DEMAND.
; See INDEX.md taxonomy + the PASS-1 WAVE-2 note.

;----- io primitives -----
; (keyboard/speaker/paddle idioms; seeded from recovery)
; GS/OS FST idioms (MODE-S distillation of the AppleShare FST):
        INCLUDE 'primitives/io/pblock.macros.asm'        ; prim.io.pblock_field (asm kernel)
        INCLUDE 'primitives/io/calldispatch.macros.asm'  ; prim.io.call_dispatch (asm)
        INCLUDE 'primitives/io/errcode_xlate.macros.asm' ; prim.io.errcode_xlate (asm)
; SPEC-PRIMARY io entries (form: spec-only — no asm to include): afp_marshal,
; filename_judge, device_probe, metadata_xlate, pathname_parse, fst_module.
; Their LAYER-1 SPECs live at io/<name>.spec.md; impl filled ON DEMAND.
; GS/OS leg (pass-1 wave-3) — the FST family (gsos.fst.msdos/hfs/dos33), the
; print/desk/misc/sysresources seams + TeachText: 37 io/ entries land SPEC-PRIMARY
; (cluster_chain_fat/bpb_volume_probe/packed_datetime_codec/dos_shortname_canon/
; fork_emulation_subdir/btree_engine/alloc_bitmap_firstfit/extents_log2phys/
; fst_param_marshal_table/ts_list_traverse/driver_dispatch_seam/system_resource_set/
; mac_resource_fork_reader/trace_history_log/tool_trap_break/...). The asm-form
; kernels (null_object_stub / btree_node_offsets / alloc_bitmap_firstfit /
; fst_error_priority / c1string_convert) author their LAYER-2 macro ON DEMAND.
; GS/OS leg (pass-1 wave-next + wave-next-2) — the audio/FP/animation toolsets,
; the driver/firmware floor, the CDEV host (wave-next, 107), then the
; firmware/driver/audio/FST stratum (wave-next-2, 71): the SWIM/ISM MFM controller
; (ism_fifo_codec/mfm_track_format_engine/swim_mode_handshake), the SCC serial UART
; + $Cn00 ROM (scc_register_port/cn00_pascal_firmware_rom/ring_buffer_queue/
; flow_control_arbiter), the SCSI supervisory floor (supervisory_driver_sib/
; auto_request_sense/scsi_phase_sequencer), the MIDI/NoteSynth/MIDISynth voice+DSP
; family (priority_voice_steal/segment_envelope_engine + the math kernels
; equal_temperament_pitch/log_exp_amplitude/lfo_phase_accumulator), the 5.25/RAM-card/
; RAM5 block drivers (linear_addr_window = the canonical 24-bit linear address latch +
; single auto-increment data port scanout-window shape; windowed_block_store), and the
; High-Sierra/ISO-9660 read-only FST
; (read_only_fst_gate/iso_path_table_search). ALL 71 land SPEC-PRIMARY (form:
; spec-only) — NO asm threaded here; the kernel-level entries author their LAYER-2
; macro ON DEMAND. See INDEX.md (the WAVE-NEXT-2 note) + CURATION-LOG.md.
; GS/OS leg (pass-1 wave-next-3, 101) — the card-firmware/net-boot/AppleTalk-stack/
; diagnostics/CDEV/Finder/ADB/audio-codec stratum: numustang (the peripheral-card-as-
; device idiom — pseudorom_bank_window = expansion-card RAM paged into host $C800-$CFFF,
; shared_ram_mailbox, cnxx_firmware_image, galois_ram_test), gsos.drv.atram (the
; AppleTalk RAM-driver stack + its firmware-bus layer), tb.appletalk (founds the
; network transport family in io/ — sdlc_scc_frame_engine, csma_ca_backoff,
; windowed_transaction, name_registry_wildcard + prng_lcg/intrusive_freelist_pool),
; gsos.netboot (staged_bootstrap_chain + exrom_boot_identity_gate), fw.diagnostics
; (the POST/board-test firmware stratum), aug.cdev.logon (the DES-56 crypto family
; root des_block_cipher/bit_addressed_permute), aug.cdev.directconnect
; (cdev_client_contract), aug.finder (the desktop-shell stratum —
; desktop_shell_loop/icon_object_model/shell_automation_contract), tb.adb (the ADB
; controller protocol), tb.ace (the ADPCM audio-codec compression family). ALL 101
; land SPEC-PRIMARY (form: spec-only) — NO asm threaded here; kernel entries author
; their LAYER-2 macro ON DEMAND. Cross-piece: DES folded netboot+logon -> ONE
; math/des_block_cipher; net/ normalized -> io/. See INDEX.md (the WAVE-NEXT-3
; note) + CURATION-LOG.md.
; GS/OS leg (pass-1 wave-7, 68) — the PRINT/RASTER-IMAGING + intelligent-peripheral/
; network-ROM/Pascal-FST/disk-tool/CDEV/installer/accessibility/card-bus stratum:
; tb.printerdrivers FOUNDS the print/raster-imaging root (graphics/ ordered_dither_screen,
; rgb_to_kcmy_separation, white_run_skip_scan, page_band_raster_loop, qd_bottleproc_capture =
; the GS/OS-native QD-grafProcs draw-interception; io/
; printer_driver_dispatch, rle_escape_packetizer, hybrid_mem_disk_spooler, qd_to_postscript_emit;
; system/ print_record_metrics_model). gsos.drv.unidisk35 founds the intelligent-peripheral
; code-injection family (peripheral_code_download_execute = the canonical host->peripheral
; code-download-and-execute idiom + peer_dispatcher_splice_patch + decimal_flag_sidechannel).
; gsos.drv.atrom resolves
; the wave-6 DEFERRED net gaps (lap_csma_link_arbitration + ddp_header_dispatch) + the firmware-bus
; contracts (scc_speed_safe_timing_bracket $C036 accelerator-defeat, cnxx_expansion_rom_select).
; gsos.drv.etalk founds the host<->slot-coprocessor peripheral-card bus (card_call_gate $Cn1E,
; interrupt_exrom_reactivate $CFFF, interrupt_forbid_semaphore). gsos.fst.pascal = the
; DLE-text-codec FST tail. aug.adu = on-disk-format WRITER (apple_partition_map_author) +
; class-1 device-call thunk. aug.installer = the additive-deploy idiom
; (environment_probed_additive_amend + conditional_deploy_policy never clobber-newer).
; aug.videokeyboard founds synthetic_key_injection (the input-replay PRODUCER) +
; event_stream_filter (the input-side event twin). aug.cdev.monitor founds
; video_config_settings_map (the IIgs scanout/cursor configuration model). ALL 68 land
; SPEC-PRIMARY (form: asm | spec-only) — NO asm threaded here; the 25 kernel entries author their
; LAYER-2 macro ON DEMAND. Cross-piece folds: atp_windowed_transaction + rotate_add_datagram_checksum
; (atrom) -> occ-bumps of the wave-6 windowed_transaction/rotadd; bank0_dispatch_image_relocate ->
; sp_param_list_marshal; volume_charset_signature -> fs_format_signature_match; selfmod_upcase_strcmp
; -> compare_table_matcher. See INDEX.md (the WAVE-7 note) + CURATION-LOG.md.

;----- loader primitives -----
; (RWTS / nibble-loader / decompressor idioms; seeded from recovery)
; GS/OS System Loader (OMF) asm kernels:
        INCLUDE 'primitives/loader/omf_reloc_patch.macros.asm'      ; prim.loader.omf_reloc_patch
        INCLUDE 'primitives/loader/omf_super_decompress.macros.asm' ; prim.loader.omf_super_decompress
; SPEC-PRIMARY loader entries (form: spec-only): omf_segheader,
; handle_registry_list, expressload_pretable.

;----- hi primitives (Mac-leg HI behavior) -----
; SPEC-PRIMARY entries (form: spec-only) carry NO asm artifact to include —
; their LAYER-1 canonical SPEC lives at hi/<name>.spec.md and the LAYER-2
; cciigs-C / pciigs-Pascal / asm impl is filled ON DEMAND (then threaded here
; if it has an asm form). See INDEX.md (the two-layer entry format) +
; hi/defproc_dispatch.spec.md (prim.hi.defproc_dispatch, spec-only).

;----- PASS-1 WAVE-NEXT4 (the 8th GS/OS leg wave) -----
; +75 spec-primary entries across 11 pieces (aug.cdev.setstart/general/appleshare/
; network/namer, aug.closeview, aug.mediactl, aug.easyaccess, gsos.p8,
; gsos.setupfiles) — all form: spec-only, NO asm artifact to INCLUDE (the asm-form
; candidates landed spec-primary, impl-on-demand, matching the wave-7 precedent).
; FOUNDS the patch/ domain (version_gated_runtime_patch / scm_callpath_interpose /
; reentrant_signal_patch_window) + the
; scanout-zoom (graphics/scanout_zoom_resample) + media-transport-driver
; (io/media_transport_driver_contract) families. See INDEX.md (the WAVE-NEXT4 note)
; + CURATION-LOG.md.

;----- PASS-1 WAVE-9 (the 9th GS/OS leg wave) -----
; +44 spec-primary entries across 10 A.U.G/CtlPanel pieces (the 9 remaining CDEVs +
; the CtlPanel NDA host shell) -- COMPLETES the Control Panel CDEV family. All form: spec-only,
; NO asm artifact to INCLUDE (incl. the lone C-form folderpriv; impl-on-demand, matching the
; wave-7/8 precedent). ctlpanel.nda FOUNDS the cdev_host_contract PROVIDER side. Peripheral/
; slot-config entries: slot_config_settings_map (slot routing) / segmented_datetime_control +
; Time RTC (DS3231) / ramdisk_size_contract (gsos.p8 Ram.n sibling). See INDEX.md (the WAVE-9
; note) + CURATION-LOG.md.
