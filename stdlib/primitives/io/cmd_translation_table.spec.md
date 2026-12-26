# prim.io.cmd_translation_table -- CANONICAL SPEC (the table-driven device-command-packet marshal)

**CANONICAL PRIMITIVE:** `prim.io.cmd_translation_table`
**TAGS:** `{level: structural, form: spec-only}`  **DOMAIN:** `io/`

> Source-input distillation of the GS/OS 6.0.1 SCSI Main Driver + Command Table. Owned-redrawn.
> Build a fixed-width target command packet from a caller's command data using a PER-COMMAND TRANSLATION
> TABLE: look the command up, read its flags + timeout, then either copy the bytes as-is or walk a list of
> (sourceOffset, destOffset) pairs OR-ing each caller byte into its place in the target packet. No byte-copy.

## ALGORITHM (language-neutral, owned-redrawn)

Two tables. The INDEX table is a list of {commandNumber:W, lowAddrOfEntry:W} pairs, $FFFF-terminated (the entries live in the same bank so only the low address word is stored). The lookup tolerates a TWO-WIDTH key: the caller's leading word is masked to 12 bits (for vendor/extended commands) AND to 8 bits (for standard commands); a table commandNumber matching EITHER width wins. A miss returns a bad-command error.

Each ENTRY is: `{flags:W, timeoutTicks:W, (translation words)... , null}`. The FLAGS word encodes the I/O direction (send/receive/status/control/data/device), whether the command carries a block number, must-be-first-if-linked, internal-only, issue-a-disk-switch, the request-count disposition (none / bytes / blocks), and an AS-IS bit. The TIMEOUT word is the per-command tick budget handed to the transport.

If the AS-IS bit is set, the caller's command bytes are already in target format -> block-copy max_cmd_len bytes. Else the target packet is first ZEROED, then for the command byte and each non-null translation word: the HIGH byte is a source offset into the caller's command, the LOW byte is a destination offset into the target packet; read one byte from the source offset, OR it into the destination offset (OR, never store -- so multiple translation words can compose bits into one target byte, and previously-set bits survive). A null translation word ends the command.

The flags also drive: a capability gate (see capability_bitmap_gate), a logical->physical block translate + a saturating length stuff (see logical_physical_block_xlate), and a timeout scaled by block count.

## DATA MODEL

- INDEX table: `{cmd#:W, entryLowAddr:W}[]`, $FFFF-terminated.
- ENTRY: `{flags:W, timeout:W, xlate:W[], null:W}` where each xlate = (srcOffset<<8 | dstOffset).
- FLAGS bits: tx/rx/status/control/data/device | hasBlockNum | firstIfLinked | internalOnly | issueDiskSwitch | goesOffline | rsv | asIs | rsv | reqCntInBlocks | reqCntInBytes.
- the target command packet: a fixed-width (max_cmd_len) byte buffer inside the DIB.

## INVARIANTS

- the key match is dual-width (12-bit then 8-bit) so one table serves standard + extended/vendor commands; a miss is a bad-command error, never a silent default.
- the target packet is ZEROED before a translated build (so unset fields are 0, and the OR-in is additive over a clean slate).
- translation is OR-IN, never store: multiple (src,dst) words may compose bits into one destination byte; reserved/fixed bits placed by the table survive.
- the AS-IS bit bypasses translation entirely (a straight block-copy) -- the table author opts a command out of remap.
- a null translation word terminates the command's translation (variable-length entries).
- the flags word is the single source of per-command policy (direction, block#, timeout-by-block, count disposition, capability check) -- behavior is DATA, not code.

## EVIDENCE

SCSI Main Driver s_trans_ptr: `lda (scsi_zp2) / cmp |cur_cmd / beq / cmp |cur_cmd2` (dual-width match), `cmp #$ffff / beq @no_cmd_fnd` (terminator), the +4 stride; translate: `and #scsid_asis / beq @translate` (as-is bypass) then the `@move_cmd` block-copy, else the `@loop lda (scsi_zp2) / beq @rts` walk with `and #bit_0..3` source/dest nibble split, `shortm / lda [scsi_mdrvr],y / ora [scsi_zp4],y / sta` (the OR-in). The SCSI Command Table file documents the {cmd#,lowAddr} index + the {flags,timeout,(src<<8|dst)...,null} entry format verbatim.

## PROVENANCE

GS/OS 6.0.1 SCSI Main Driver + SCSI Command Table (Matt Gulick, May 1988). (C) Apple 1988-93. occ. 1. No Apple code copied.

## IMPL (LAYER 2) -- ON DEMAND

spec-only: a `marshal_command(callerCmd*, table*, targetPacket*)` that does the dual-width lookup, the as-is/translate fork, and the OR-in (src,dst) walk; parameterized by the flags vocabulary. A device-command surface re-uses the data-driven remap (a new target command set = a new table, no code).
