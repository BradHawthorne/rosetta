# prim.io.driver_interrupt_install_fork — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.io.driver_interrupt_install_fork`
**TAGS:** `{level: structural, form: spec-only}`  **DOMAIN:** `io/`

> MODE-S owned-redrawn distillation (GS/OS 6.0.1). No Apple code copied.

## algorithm
A resident slot driver must register an interrupt handler, but the RIGHT mechanism depends on how the machine booted and which OS is live, because the driver must STAY installed across GS/OS<->ProDOS-8 switches: (A) NET-BOOT: the driver loads BEFORE GS/OS, so it patches the raw IRQ.OTHER vector ($E1005C) directly (sei-bracketed save-old + install JML), assuming the reactivate burden itself (see interrupt_exrom_reactivate); GS/OS then will not remove it, so it survives every OS switch without re-binding. (B) LOCAL-BOOT under GS/OS: use the class-1 BindInt call (refnum saved for a later UnbindInt), the cooperative path. (C) LOCAL-BOOT switched into ProDOS-8: use ProDOS-8's ALLOC_INTERRUPT ($BF00 + $40), reached by copying a small ALLOC_INTERRUPT code template into page 2 ($0200), calling it via the firmware entry, and restoring page 2. The OS-switch chain (os_switch_chain) re-runs the install: on each switch the handler reads os_kind, and if the OS changed it BINDS (GS/OS) or ALLOCS+PERMITS (P8) the handler for the now-live OS and re-issues the naming mode. The fork is thus a startup decision (NetBoot compile flag) crossed with a runtime decision (os_kind at each switch).

## data model
NetBoot = a compile-time flag selecting arm A vs {B,C}. os_kind ($E100BC) = 0 P8 / 1 GS/OS / $FF in-between — selects B vs C at runtime. IRQ.OTHER = $E1005C (arm A target). BindIntPB (class-1 $2031) / UnbindIntPB ($2032) (arm B). ALLOC_INTERRUPT = $BF00 entry + cmd $40, template relocated to $0200 (arm C, using dp_code_template_relocate). last_os_kind = the switch handler's memory of the prior OS.

## invariants
- the install mechanism is chosen by net-boot-ness FIRST (compile flag), then by the live OS (os_kind) at each switch — a net-boot driver NEVER uses BindInt/AllocInterrupt (it owns IRQ.OTHER raw and must survive without GS/OS's help).
- the direct IRQ.OTHER patch is sei-bracketed (php/sei ... plp) so the install is atomic against an interrupt landing mid-patch (15-Dec-92 fix).
- the BindInt refnum is captured at bind time and stored for the matching UnbindInt — losing it leaks the binding across a switch.
- the ProDOS-8 AllocInterrupt path runs a code TEMPLATE copied into page 2 then restores page 2 (the MLI ALLOC_INTERRUPT must be called from a low-memory, P8-reachable context) — the template is dp_code_template_relocate.
- the OS-switch handler re-runs the correct arm on EVERY OS change (bind on ->GS/OS, alloc+permit on ->P8) and re-issues naming — a resident driver that does not re-install on switch is silently deaf after the first switch.
- the net-boot arm's handler returns carry-clear if it claimed the interrupt and chains (jmp ToOther) to the previous IRQ.OTHER owner if not (additive vector chain).

## evidence
Patch (ETalk.aii): `IF NetBoot THEN jsr DoPatchIRQ ELSE jsr DoBindInt ENDIF`. DoPatchIRQ: `php/sei` (15-Dec-92), save IRQ_Other->ToOther, install ToHandler. DoBindInt: `jsl $E100A8 / dc.w $2031 (BindInt) / dc.l BindIntPB`; save refnum -> UnbindIntPB+2. DoAllocInt: copy AllocInterrupt template into $0200, `lda #$0200/jsr FWEntry`, restore Page2Save. OurSwitch: `lda >os_kind/and #$00FF/cmp last_os_kind`; on change, `cmp #0/bne gsos`: P8 -> DoAllocInt + Permit + P8-naming + patch $BF01; gsos -> DoBindInt + Permit + GS/OS-naming. Header note 2-Apr-92 MSD (the IRQ-handler-and-OS-switch reorg) + 4-Jun-92 (os_p8_switch when EITHER OS shuts down).

## provenance
Mark S. Day (MSD, the 2-Apr-92 reorg), David A. Lyons (DAL); Apple 1992. EtherTalk driver ETalk.aii (Patch / DoPatchIRQ / DoBindInt / DoAllocInt / OurSwitch). MODE-S owned-redrawn. occ. 1.

## improvement note
forward-stub (Apple-HI fill-candidate, weak): the RamGoComp arm ($E1100C) is documented 'Not supported (yet)' in the original header and was only filled 5-Aug-92 — the fork itself is an Apple I/O-architecture convention (a driver must survive OS transitions transparently), NOT an HI convention. Tagged forward-stub for the (yet) marker but classified Apple-I/O-architecture-general, NOT Mac-HI (a driver-install policy is a system seam, not a chrome seam). DATE 1992 / AUTHOR MSD+DAL.

## blast radius note
system-wide because it touches IRQ.OTHER / the OS-switch chain (high fan-in) — pre-set owned_status: delegated per the distill-time fence pre-conditioning (a system-wide entry stays delegated until heap-delta+silicon).
