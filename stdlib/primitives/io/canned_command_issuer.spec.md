# prim.io.canned_command_issuer -- CANONICAL SPEC (the internal canned-command template)

**CANONICAL PRIMITIVE:** `prim.io.canned_command_issuer`
**TAGS:** `{level: kernel, form: asm}`  **DOMAIN:** `io/`

> MODE-S source-input distillation of the GS/OS 6.0.1 SCSI driver internal commands. Owned-redrawn.
> A driver issues many fixed device commands of its own (test-ready, read-capacity, mode-sense, start/stop).
> Each is the SAME template: mark the command INTERNAL (so the capability/type gate allows a driver-private
> command), point the command-data pointer at a STATIC packet, set the call type, and dispatch to the builder.
> The template is the primitive; the per-command packet is ORIGINAL data. No byte-copy.

## ALGORITHM (language-neutral, owned-redrawn)

To issue an internal command:
1. set the INTERNAL flag (bit 15 of `internal`) -- the command-type validator (val_cmd_typ) requires this for a command marked internal-only in its translation entry, and the partition/status-type gate is satisfied by it.
2. set the command-data pointer (scsi_mdrvr, a DP long) to the address of a STATIC command packet (the SCSI command bytes for this fixed operation).
3. (optionally) set the request count + buffer pointer for commands that transfer data (read-capacity, mode-sense return data to an internal buffer).
4. set the call type (status vs control) to match the command's translation-entry direction.
5. dispatch to the command builder (jmp/jsr main_drvr), which looks the command up, gates it, builds + ships it.

The builder clears the internal flag after the command. Some issuers also save/restore DIB state (chk_play_mode disables auto-sense around its probe; set_512_mode flips the device into 512-byte mode).

## DATA MODEL

- the static command packet: a fixed byte array (the SCSI command + reserved bytes) per canned command (ORIGINAL data per command).
- the internal flag (bit 15) + the call-type word + the command-data pointer + (optional) the request count/buffer.

## INVARIANTS

- the internal flag gates a driver-private command past the type/capability checks -- a caller cannot forge an internal command (the flag is set only by the driver's own code).
- the static packet is read-only template data; the builder copies/translates it, never mutates the source.
- the call type must match the command's translation-entry direction (status vs control) -- a mismatch is rejected by val_cmd_typ.
- the internal flag is cleared by the builder after the command (it does not leak to the next caller command).
- data-returning canned commands set their own buffer + request count (the builder does not assume the caller's).

## EVIDENCE

SCSI Driver Mgmt test_unit_rdy: `dec |internal / lda #@test_unit_p / sta <scsi_mdrvr / lda #scsit_stat / sta |call_type / jmp |main_drvr` + the static `@test_unit_p dc.b $00,...` packet. The same template in read_capacity/mode_sense/start_unit/stop_unit/set_512_mode/read_pm_blk (with buffer + count set for data commands), and chk_play_mode (with auto-sense save/restore). val_cmd_typ: `and #scsic_int / beq @non_int / bit |internal / bpl @no_cmd_fnd` (the internal gate).

## PROVENANCE

GS/OS 6.0.1 SCSI driver (Matt Gulick 1988). (C) Apple 1988-93. occ. many (one per canned command); the TEMPLATE occ. 1, the packets ORIGINAL. MODE-S; no Apple code copied.

## IMPL (LAYER 2)

asm: a macro `_IssueCanned &packet,&callType[,&buf,&count]` that sets the internal flag, the command-data pointer, the (optional) buffer/count, the call type, and tail-calls the builder. The per-command packet bytes are ORIGINAL data the macro is invoked with. Tests: a double-expansion + a behavioral case (internal flag set + cleared by the builder; a forged non-internal call rejected).

---
