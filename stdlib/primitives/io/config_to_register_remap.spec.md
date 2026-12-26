# prim.io.config_to_register_remap -- CANONICAL SPEC (materialize a high-level settings table into packed hardware register bitfields)

**CANONICAL PRIMITIVE:** prim.io.config_to_register_remap
**TAGS:** {level: kernel, form: spec-only}  DOMAIN: io/

> MODE-S distillation of the GS/OS 6.0.1 Serial Firmware Default routine (serialdrvr.aii Default + DBitMap/BitTab/LenTab). Owned-redrawn. The step that turns a set of human-level configuration values (parity = odd/even/none, stop bits = 1/2, data bits = 5/6/7/8, a handful of boolean flags) into the EXACT packed bit layout the hardware registers (and the driver's mode flags) require -- each field mapped through a small per-field shift/fold/lookup so the bit ends up in the position the SCC register wants. No byte-copy.

## ALGORITHM (language-neutral, owned-redrawn)

For each configurable field, read the value from the per-port settings table (GetSysDflt -> the BRAM default block), then place it into the destination register's bit position:
- STOP BITS (DefDForm bit): `and #1; sec; rol` -> 000000S1 (the SCC WR4 stop-bit encoding).
- PARITY (DefParity, 0=odd/1=even/2=none): the 'merry-go-round' -- a sequence of XBA/ROL/LSR/XBA that folds the 2-bit parity selector + the parity-enable into WR4 bits without a branch (the comment literally calls it a merry-go-round); the result OR'd with the X16-clock-mode bit -> WR4.
- DATA BITS (DefDForm): index DBitMap[bits] -> the WR3 receive-word-length bits; shift -> the WR5 transmit-word-length bits.
- the 5 boolean flags (XON/XOFF, echo, add-LF, delete-LF, port-mode): a loop that, for each, reads the boolean and OR's BitTab[field] (a per-field single-bit-in-the-right-position constant) into an accumulator -> the FLAGS byte (with the LF-filter sense reversed by an EOR at the end).
- LINE LENGTH (DefLen, 0=unlimited..4=132): index LenTab[sel] -> the literal column count -> PWDTH.
- BUFFERING + DCD-handshake booleans -> SERMODE2 bits.

The escape char default, the column counter, and the mode bytes are zeroed/initialized. If buffering is enabled, ResetQs + EnableInt are called.

## DATA MODEL

- the settings table (per-port BRAM block, indices DEFTYPE..DEFXONHS).
- the per-field placement tables: DBitMap[4] (data-bits -> WR3/WR5 bits), BitTab[12] (flag -> FLAGS bit position), LenTab[5] (length sel -> column count).
- the destinations: WR3/WR4/WR5 (SCC shadow), FLAGS, SERMODE2, PWDTH, ESCHAR.

## INVARIANTS

- each field is placed by a per-field rule (a shift, an indexed lookup, or the branchless parity fold) so the value lands in the EXACT register bit the hardware decodes -- the mapping is field-specific, not a uniform copy.
- the parity fold is branchless (the merry-go-round) -- a deliberate space optimization that is the load-bearing subtlety (a naive branch tree was 13 bytes larger per the ModeBits comment).
- the boolean-flag loop uses BitTab so each flag's single bit goes to its FLAGS position regardless of the source bit position (decoupling the settings-table layout from the register layout).
- the LF-filter sense is REVERSED at the end (eor #$08) -- a documented polarity inversion between the setting and the flag.
- materialization is idempotent and complete: Default fully reconstructs every register from the settings table (it is the 'reset to configured state' operation), then conditionally starts buffering.
- the whole thing is BRAM-driven (GetSysDflt) so the configured state survives power-off (the persistent-settings consumer).

## EVIDENCE

Default: the stop-bit `and #1 / sec / rol`; the parity merry-go-round (`xba/ror/xba/rol/xba/lsr/xba/rol` folding DefParity into WR4); DBitMap indexing for WR3/WR5; the BitTab flag loop (`tl1: jsr GetSysDflt / lsr / bcc tl2 / ora BitTab,x`); LenTab for PWDTH; the `eor #%00001000` LF-sense reversal; the buffering `bit #BfrngMask / ResetQs / EnableInt`. ModeBits' comment about the 13-byte-smaller elegant routine that had to be 'shotgunned' for the screen-hole swap is the provenance of the placement complexity.

## PROVENANCE

GS/OS 6.0.1 IIgs Serial Firmware (serialdrvr.aii Default) -- Michael Askins (MSA); Apple 1986. occ.1. MODE-S; no code copied.

## IMPL (LAYER 2) -- ON DEMAND

spec-only first: a config_to_register_remap<Settings,Regs> driven by per-field placement rules (shift / lookup-table / branchless-fold); the 'settings record -> packed device registers' materializer; consumes bram_param_accessor for the source, fills scc_shadow_reg_init's shadow.
