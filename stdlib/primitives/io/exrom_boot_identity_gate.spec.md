# prim.io.exrom_boot_identity_gate — CANONICAL SPEC (the expansion-card boot-vs-run identity transition + readiness-state probe)

**CANONICAL PRIMITIVE:** prim.io.exrom_boot_identity_gate
**TAGS:** {level: structural, form: spec-only}  DOMAIN: io/  (HARDWARE-BUS CONTRACT)

> MODE-S distillation of the GS/OS 6.0.1 net-boot card detection (Boot.aii not_ETalk gate; atinit.aii slot scan). Owned-redrawn. The $Cn-space contract by which a slot card advertises (a) its presence+type via a fixed ID signature, (b) its readiness via a hardware-type STATE byte, and (c) whether it is STILL the boot device via a self-mutating bootable-mask byte. This is a HARDWARE-BUS CONTRACT, not a software idiom. No byte-copy.

## ALGORITHM (language-neutral, owned-redrawn)

A workstation/EtherTalk card lives in slot n; its $Cn00..$CnFF expansion-ROM page carries a fixed contract the boot code reads (always in 8-bit / emulation mode, the card-firmware environment):

1. SIGNATURE: 4 ID bytes at $CnF9..$CnFC spell 'ATLK' (the card-family magic). The boot code scans slots high-to-low ($C7..$C1) testing this signature; on the GS the slot can be derived from the boot-unit number ($n0 -> $Cn).
2. READINESS STATE byte at $Cn+4 (the hardware-type byte): $01 = workstation card, $02 = server card, $F0 = STILL RUNNING POWER-ON DIAGNOSTICS (re-read until it changes), $FF = FAILED diagnostics (alert + abort). A 'don't-know' value (anything else) means RESUME SCANNING other slots (the card may be a different family / the GS built-in LocalTalk).
3. VERSION gate: a 2-byte version at $CnF8 (high) / $CnF7 (low) must meet a minimum (here EtherTalk >= 2.0d25) or the card is ignored (fall back to LocalTalk).
4. BOOT-IDENTITY TRANSITION: the keystone. While a card is the bootable device it presents a 'bootable' marker ($Cn01 == $20). AFTER it initializes (has handed off the boot), the card REWRITES its own ID bytes to look like a DIFFERENT device (a printer). So the boot code's test 'did we boot FROM this card?' is: signature matches AND version ok AND $Cn01 != $20 (i.e. it is NO LONGER advertising bootable -> it must have just booted us). If $Cn01 is still $20 the card is freshly bootable -> we did NOT boot from it.

## DATA MODEL

- $CnF9..$CnFC: 4-byte family signature ('ATLK').
- $Cn+4 (hardware-type / readiness): {01 workstation, 02 server, F0 diagnostics-running, FF diagnostics-failed, else unknown}.
- $CnF8/$CnF7: version high/low (a min-version gate).
- $Cn01: the bootable-mask ($20 = currently-bootable; cleared/changed after the card boots us).

## INVARIANTS

- all $Cn reads happen in 8-bit/emulation mode (the card-firmware environment); the boot block sets emulation mode first.
- the readiness byte is a STATE MACHINE the card drives: $F0 means RE-READ (poll), never abort; $FF means abort with an alert; unknown means CONTINUE the slot scan (do not stop on the first non-match).
- the boot-identity test is a TRANSITION test, not a static read: a card that still says '$Cn01==$20' is NOT the one we booted from (it self-clears that on boot). Reading it wrong inverts the LocalTalk/EtherTalk decision.
- the version gate is byte-ordered high($CnF8)/low($CnF7); a too-old card is treated as ABSENT (fall back), never as an error.
- the slot is derivable from the boot-unit number ($n0 form) on the GS; on the //e the scan finds it.

## EVIDENCE

atinit.aii: the $CnF9 'ATLK' 4-byte ckloop; the $Cn+4 classify (cmp #1 workstation / #2 server -> ServerFlag / #$f0 -> loop back 'still doing diagnostics' / #$ff -> BadCard / else 'NoMatch try other slots' per the 6-Aug-91 + 29-Jun-92 MSD fixes). Boot.aii: the boot_unit -> $Cn derivation ('lsr x4; ora #$C0'); the $CnF9 atlk1 ('ATLK',$01) check; the $CnF8 version 'cmp #$20' (>=2.0) + the 2-Apr-93 $CnF7 'cmp #$25' min-build gate; the 24-Mar-93 DAL '$Cn01 cmp #$20 / beq not_ETalk -- it still looks bootable so we are NOT booting from it' transition test (the header note 'when the card initializes, it changes its ID bytes to look like a printer instead').

## PROVENANCE
Mark Day (MSD), Richard B. Hoiberg (RBH), Greg Seitz, David A. Lyons (DAL), David Su (DES); Apple 1983-1993. Owned-redrawn; DES against public FIPS-46; no Apple bytes copied. occ. 1.
