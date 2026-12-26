# prim.io.scc_shadow_reg_init -- CANONICAL SPEC (RAM-shadowed write-only register file + the vendor-ordered bring-up sequence)

**CANONICAL PRIMITIVE:** prim.io.scc_shadow_reg_init
**TAGS:** {level: structural, form: spec-only}  DOMAIN: io/

> MODE-S distillation of the GS/OS 6.0.1 Serial Firmware SCC initializer (serialdrvr.aii InitSerial/ResetSCC + the WR3/WR4/WR5/WRCD shadow). Owned-redrawn. How to bring up and reconfigure a device whose control registers are WRITE-ONLY: keep a RAM shadow of every write register, mutate the shadow on a setting change, and (re)write the whole set to the silicon in the vendor-recommended order. No byte-copy.

## ALGORITHM (language-neutral, owned-redrawn)

The SCC write registers (WR0..WR15) cannot be read back. The firmware therefore mirrors the load-bearing ones in $E1 RAM, indexed by channel: WR3 (Rx control/word-length/enable), WR4 (clock mode + stop bits + parity), WR5 (Tx control/word-length/DTR/RTS/break), WRCD (the baud-rate-generator time-constant index). A configuration command (parity/baud/data-format/DTR) does a read-modify-write on the SHADOW (eor/and/eor to fold one field, store back to the shadow), then calls InitSerial to push the whole shadow to the chip.

ResetSCC: writes WR9 with the channel reset bits (a channel-specific reset, NV = no-vector) from a per-channel ResetTabl.

InitSerial (the Zilog-recommended order):
1. Touch cmd to force the pointer to a known state.
2. WR4 (clock/stop/parity) from shadow.
3. WR1 := 0 (interrupts off during setup).
4. WR3 from shadow but with the Rx-ENABLE bit MASKED OFF (don't enable yet).
5. WR5 from shadow but with the Tx-ENABLE bit MASKED OFF.
6. WR11 (clock source: which channel uses the crystal -- channel A and B differ by a XTAL bit).
7. WR12/WR13 := the baud time-constant low/high (from the BaudTab indexed by the WRCD shadow).
8. WR14 := 0 then WR14 := BRG-enable (enable the baud-rate generator).
9. NOW WR5 |= Tx-enable; WR3 |= Rx-enable (enable Rx/Tx LAST, after the clock is running).
10. WR15 := 0 (external/status interrupt enables cleared).

All of this is suppressed entirely if the port is in AppleTalk mode (ApTalkFlag high bit set -> 'SCC no touch').

## DATA MODEL

- WR3/WR4/WR5/WRCD: the per-channel RAM shadow (2 bytes each, indexed -$3B by the channel SCC-index).
- ResetTabl[chan]: the WR9 reset value per channel.
- the BaudTabL/BaudTabH time-constant table (indexed by WRCD low nibble).
- the enable bits that are masked-then-set-last (WR3 bit0 Rx-enable, WR5 bit3 Tx-enable).

## INVARIANTS

- the shadow is the ONLY readable copy of the write-only registers -- a single-field change is a read-modify-write of the SHADOW, never of the chip. (Every cmd routine that changes one bit folds it into the shadow with eor/and/eor.)
- Rx and Tx are enabled LAST, after the clock + BRG are configured and running -- enabling a receiver before its clock is set risks framing garbage (the masked-then-OR'd enable bits encode this ordering).
- the WR11 clock-source bit differs by channel (channel A drives the crystal); the init picks the right WR11 by comparing the channel index ($3C vs $3B).
- AppleTalk ownership is an absolute veto: if ApTalkFlag is set the init does nothing (AppleTalk drives the SCC itself; the serial firmware must not touch it).
- ResetSCC precedes InitSerial on a cold/format change (ISerCold drifts into ISerWarm) -- a channel reset before the configure.

## EVIDENCE

InitSerial's write order (WR4, WR1=0, WR3 and-$FE, WR5 and-$F7, WR11 by `cpy #$3C`, WR12/WR13 from BaudTabL/H, WR14=0 then WR14=1, then WR5 ora-$08 / WR3 ora-$01, WR15=0) is the literal vendor sequence. The shadow read-modify-writes: CmdP (parity) `eor WR4,x / and #$03 / eor WR4,x`; CmdD (data format) folds WR3/WR5/WR4; CmdDTR `lda WR5,x ... sta WR5,x`. ResetSCC: `lda ResetTabl,x / ldx #9 / WriteSCC`. The `lda ApTalkFlag,x / bmi isout` guard heads ResetSCC/InitSerial/ClearInt/EnableInt.

## PROVENANCE

GS/OS 6.0.1 IIgs Serial Firmware (serialdrvr.aii InitSerial/ResetSCC) -- Michael Askins (MSA); Apple 1986. occ.1. The init ORDER is the Zilog 8530 recommended bring-up. MODE-S; no code copied.

## IMPL (LAYER 2) -- ON DEMAND

spec-only first: a scc_shadow_reg_init<chan> that owns the WR shadow + emits the vendor-ordered (re)configure; composes scc_register_port for each write. The bring-up any served-UART or config-mirror needs.
