# prim.io.coprocessor_cmd_reply — CANONICAL SPEC (card-coprocessor command/reply mailbox + bank-switched buffer harvest)

**CANONICAL PRIMITIVE:** `prim.io.coprocessor_cmd_reply`
**TAGS:** `{level: structural, form: spec-only}`  **DOMAIN:** `io/`

> MODE-S source-input distillation of the GS/OS 6.0.1 AppleDisk-3.5 driver (the NuMustang FDHD-card multi-block
> read: Send_CPU_Cmd / the c8/cA mailbox + bank-switched buffer harvest). Owned-redrawn. The host hands a command
> to an on-CARD coprocessor through a shared-memory mailbox, polls a reply, and harvests result blocks from
> bank-switched card RAM as they complete. No byte-copy.

## ALGORITHM (language-neutral, owned-redrawn)

An external "Mustang"/FDHD controller card has its OWN CPU and its own RAM, mapped into the host's $C800 slot
expansion space (and switchable banks). The host offloads a multi-block read to the card:

1. **mailbox handshake (Send_CPU_Cmd):** poll a command-message cell (c8_cmd_msg $C800) until the card signals
   READY (high bit); marshal the command block (cmd-mode | $40 "extended", unit#, block#, count) into the card's
   parameter cells ($C802..); clear the reply cell to $FF; write the command byte LAST (the write that triggers
   the card). A ready-timeout returns drvr_busy.
2. **reply poll:** spin on the reply cell ($C801) high bit for completion / error; read the error cell ($C856).
   A disk-switched error MUST be reported by the host immediately (it can't be deferred to the card).
3. **streamed harvest (the producer/consumer):** the card reads blocks into a ring of buffers in its banked RAM
   and publishes a count (cA_rcount) + a per-buffer status table (cA_rtable). The host watches the count race
   ahead of its own, and for each newly-ready buffer: select the card RAM bank holding it ($C080+slot, $C081),
   COPY the 512 bytes out to the user buffer (Move_blk_buffer, a fast dey/dey unrolled copy), mark the table
   slot moved ($80), and advance. A lost $C800 space (count out of range) -> drvr_busy retry.
4. **chunking:** large requests are split into hunks; each hunk is one CalcBlks + ReadNBlks cycle, the buffer
   base and tran_count advanced between hunks.

This is a textbook host<->coprocessor offload: shared-memory mailbox + trigger-on-last-write + producer/consumer
ring + bank-switched DMA-style harvest — the canonical shape for a host<->coprocessor-card offload.

## DATA MODEL

c8_cmd_msg/c8_reply/c8_parms/c8_xfr_cnt/c8_error (the mailbox cells), cA_rcount/cA_rtable (the producer count +
per-buffer status ring), Slotx16/Cn00 (the slot's $Cs00/$00s0 addressing), Mu_cmdmode/Mu_unitnum/Mu_blk_num/
Mu_blk_cnt (the marshalled command block), block_ctr/tail_cnt/beg_blk_num (the hunk bookkeeping).

## INVARIANTS

- the command is triggered by the LAST write (the command byte) after the parameter cells are filled — a
  write-ordering contract with the card's CPU.
- the reply cell is pre-cleared to $FF before the trigger so a stale reply isn't mistaken for completion.
- the harvest is a producer/consumer race: the host consumes buffers the card has marked ready, never ahead of
  the published count; an out-of-range count means the $C800 space was switched out -> retry as busy.
- a disk-switched error is host-reported immediately (not deferrable to the card).
- card RAM is harvested by selecting the right bank ($C080/$C081 + slot) then copying — bank selection is part
  of the address of each buffer.
- the whole offload is an OPTIMIZATION: any error falls back to the slow per-block path (do_error).

## EVIDENCE

Multi_blk_Ext / Send_CPU_Cmd / Move_blk_buffer / Select_BufX / Enable_SlotN / SelectBank0/1 in AD3.5.read; the
c8/cA equates in ad3.5.src. Dated: 30-Aug-91 JOA (begin NuMustang/FDHD support), 11/15/91 JOA (disk-switched
must be reported by host now).

## PROVENANCE

GS/OS 6.0.1 AppleDisk-3.5 driver NuMustang offload — JOA (8/91-9/91). (C) Apple 1991. occ. 1 in this piece.
MODE-S; no Apple code copied.

## IMPL (LAYER 2) — ON DEMAND

asm/c: a `_coproc_cmd mailbox, cmdblk` trigger-on-last-write + a `_harvest_ring count, table, banksel, copy`
producer/consumer; the mailbox + trigger-ordering + bank-switched ring is the reusable host<->card offload
model. This is the canonical GS/OS-native host<->coprocessor offload protocol.
