# prim.io.smartport_call_thunk -- CANONICAL SPEC (the ProDOS-8 call -> SmartPort call translator)

**CANONICAL PRIMITIVE:** `prim.io.smartport_call_thunk`
**TAGS:** `{level: structural, form: spec-only}`  **DOMAIN:** `io/`

> MODE-S distillation of GS/OS 6.0.1 ProDOS-8 (MliSrc.aii, remap_sp). Owned-redrawn.
> When a SmartPort interface hosts MORE than two devices, the legacy ProDOS device model (2 drives per
> slot) cannot name them. P8 mounts the extra devices into spare device-table slots whose driver vector
> points at THIS routine. It repackages the ProDOS block call (in zero page) into a SmartPort parameter
> block and dispatches it to the card's SmartPort entry point, translating the result back to a ProDOS
> error.

## ALGORITHM (language-neutral, owned-redrawn)

1. Capture the ProDOS command number ($42) into `cmdNum`. Default the SmartPort parm count to 3.
2. If the command is STATUS (0), the caller did not supply a buffer -- BORROW a small scratch buffer
   (sp_status_list, carved just below the global page) and synthesize the ProDOS params ($44/$45 = its
   address, $46 = status-code 0) so the rest of the path is uniform.
3. If the command is FORMAT (3), the SmartPort call has only 1 parameter -- set the count to 1.
4. INDEX BY UNIT: take the ProDOS unit byte ($43), shift it to a 0-based slot index, and load from three
   parallel tables: `sp_unitnums[i]` (the real SmartPort unit number) -> the SmartPort parm block, and
   `sp_vector_lo/hi[i]` (the card's SmartPort entry address) -> a self-modified JSR target.
5. COPY the 4-byte {buffer-pointer, block-number} pair from the ProDOS zero-page params into the
   SmartPort parameter block (sp_bufptr/sp_blknum).
6. DISPATCH: a self-modifying `JSR 0` whose operand `sp_vector` was filled in step 4 (`org *-2`), then the
   inline SmartPort call spec {cmd-byte, parm-ptr}. The card's SmartPort firmware executes the call.
7. On return: if it was a STATUS call, decode the returned status byte -- bit 4 = disk-present (else
   return OFFLINE $2F); mask writeAllowed/writeProtected and EOR to leave carry clear on write-allowed,
   else return WRITE-PROTECTED $2B. (This status->error step is an `errcode_xlate` instance.)

## DATA MODEL

- Three parallel per-unit tables (15 entries, 1-based with a slot-0 pad): sp_unitnums, sp_vector_lo,
  sp_vector_hi -- filled by smartport_device_enum at mount time.
- The SmartPort parm block: StatParms(count), sp_unitnum, sp_bufptr(word), sp_blknum(3-byte address).
- ProDOS zero-page call: $42 cmd, $43 unit, $44/45 buffer, $46/47/48 block.

## INVARIANTS

- The device-table vector for a mirrored device points at THIS routine -- it IS a driver from the device
  manager's view (it honors the same zp ABI + carry=error return). channel: output.
- STATUS with no buffer borrows scratch memory below the global page (sp_status_list = orig-$14). The
  borrow is safe because STATUS results are tiny + the buffer is MLI-private. channel: side-effect.
- FORMAT is the only 1-parameter SmartPort call; every other is 3. channel: record-layout.
- The dispatch is a self-modified JSR (`jsr 0` + `org *-2 ; sp_vector dc.w 0`) -- the vector is patched
  per-call from the unit table. (Dated fix 2.0d12: the HIGH byte of the block number must be copied too;
  2.0d13: the status byte must be translated to a ProDOS error; 2.0.1: EOR not CMP to leave carry clear
  on no-error.) channel: errcode-value.

## EVIDENCE

- remap_sp source: cmdNum capture, the @not_status borrow, the @ov3 format-count, the unit-index x3
  table load, the 4-byte copy loop, the `jsr 0 / org *-2 / sp_vector` self-mod, the @got_disk decode.
- Three dated bug-fixes (2.0d12 hi-block, 2.0d13 status-xlate, 2.0.1 EOR) = load-bearing invariants.

## PROVENANCE

- **Source**: GS/OS 6.0.1 -- `GS.OS/P8/MliSrc.aii` (remap_sp, sp_unitnums/sp_vector_lo/sp_vector_hi)
- **Mode**: CIDAR MODE-S source-input
- **Authors**: David A. Lyons (DAL) -- the SmartPort >2-device support + all dated fixes 1991-92; James R. Huston (JRH) -- the device-driver ABI it honors
- **Leg / piece**: GS/OS forge leg · `gsos.p8`
- **occ.**: 1
- **Owned-redrawn**: re-authored; no Apple code copied.
