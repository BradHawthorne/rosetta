# prim.io.live_register_setting_writethrough — CANONICAL SPEC (a user setting that BOTH persists and immediately mutates the live hardware register)

**CANONICAL PRIMITIVE:** prim.io.live_register_setting_writethrough
**TAGS:** {level: kernel, form: asm}  DOMAIN: io/
OWNED - NO APPLE CODE COPIED.

> MODE-S source-input distillation of the GS/OS 6.0.1 General control panel's system-speed commit (general.aii hhm2, Michael V. Stein 1990). Owned-redrawn. The reusable technique: a setting whose effect is HARDWARE-LIVE (here CPU fast/slow) cannot just be persisted — it must ALSO be applied to the live control register immediately, so the user sees the change now AND it survives the next boot. The commit is therefore a DUAL WRITE: persist to BRAM, then read-modify-write the live register bit(s) from the same chosen value.

## ALGORITHM (language-neutral, owned-redrawn)

On a HIT that changes a hardware-live setting (value v from the control, 0-based after the -1 convention):
1. PERSIST: WriteBParam(v, brmIndex) — store the durable copy so it is reapplied at boot (here BRAM $20 = system speed).
2. APPLY LIVE (read-modify-write the register): reduce v to the register's bit form (here `lsr a / ror a` rotates the low bit into the carry/high bit position the register expects), OR it into the live register's current value (preserving the register's OTHER bits), and store back to the live register (here >$E1C036, the CYA/FPI speed control). The change takes effect on the next instruction.
3. The two writes use the SAME source value, so the persisted state and the live state can never disagree.

## DATA MODEL
- the chosen value v (from the control, after the +1/-1 control<->index convention).
- the BRAM parameter index (the durable copy) — see prim.io.bram_param_accessor.
- the LIVE register address + the bit position(s) the setting occupies in it (here the FPI speed bit in $E1C036); a read-modify-write preserves the register's unrelated bits.

## INVARIANTS
1. DUAL-WRITE FROM ONE VALUE: persist AND apply-live both derive from the SAME chosen value in one handler — never persist without applying (the change wouldn't take effect until reboot) nor apply without persisting (it wouldn't survive reboot).
2. THE LIVE WRITE IS READ-MODIFY-WRITE: the register holds OTHER bits (speed shares its register with unrelated controls); OR the setting's bit(s) into the read value, never store a bare field (it would clobber neighbors). (hhm2: `ora >$e1c036 / sta >$e1c036` after reducing v.)
3. PERSIST FIRST, THEN APPLY: store BRAM before poking the register (hhm2 does wbp $20 then the register RMW) — so if the live poke faults the durable copy is already correct.
4. THE REGISTER IS BANK-EXPLICIT: the live control register is addressed long/bank-explicit (>$E1C036, the soft-switch/CYA bank) — not a DP/data-bank-relative store — because it is a fixed hardware address regardless of the caller's data bank.
5. VALUE->BIT IS A FIXED MAP: the reduction from the menu value to the register bit form (here lsr/ror) is the setting's fixed encoding; it is part of the hardware contract, frozen.

## EVIDENCE
- general.aii hhm2 (the 'set the system speed' hit case): `pha` (save v) `/ ldx #$20 / jsr wbp` (persist to BRAM $20) `/ pla / shortm / lsr a / ror a / ora >$e1c036 / sta >$e1c036 / longm` (apply to the live CYA speed register, RMW) `/ rts`.
- cross-ref general.aii: contrast the OTHER hit cases (cursor-flash $2f, mouse $33, dclick $2e, monitor $29, kbd $2a, sort-DA $5F) which are persist-ONLY (no live register) — they take effect via the relevant manager later; speed is the one that needs the immediate hardware poke. This delineates exactly WHICH settings are hardware-live.
- prim.io.free_counter_speed_ratio shows the SAME CYA/$C036 register family used to measure the speed this setting commits.

## PROVENANCE
GS/OS 6.0.1 General control panel — Michael V. Stein, 1990. (c) Apple 1990. occ. 1. CROSS-REF prim.io.bram_param_accessor (the persist half), prim.io.free_counter_speed_ratio (the same register, measurement). MODE-S; no Apple code copied.

## IMPL (LAYER 2)
asm house macro `_SettingWriteThrough &val,&brmIdx,&liveReg,&valToBit` expanding to WriteBParam(val,idx) then the `<valToBit> / ora >liveReg / sta >liveReg` live RMW. INPUT: value in A, BRAM index, the long register address. CLOBBERS: A. Any control-panel setting that is both persisted and hardware-live (mode/speed/cursor) consumes this (persist + live register).
