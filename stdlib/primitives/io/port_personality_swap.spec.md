# prim.io.port_personality_swap -- CANONICAL SPEC (a shared hardware port arbitrated between two protocol owners by a per-port flag, with hardware-touch deference)

**CANONICAL PRIMITIVE:** prim.io.port_personality_swap
**TAGS:** {level: structural, form: spec-only}  DOMAIN: io/

> MODE-S distillation of the GS/OS 6.0.1 Serial Firmware AppleTalk arbitration (serialdrvr.aii NewBasVec/NewPasVec/NewExtVec/Which + the pervasive ApTalkFlag guards). Owned-redrawn. How a single hardware port (an SCC channel) is shared between two mutually-exclusive protocol stacks (the serial firmware and AppleTalk): a per-port OWNER FLAG selects which stack a call routes to, and EVERY routine that touches the shared hardware first checks the flag and either acts or DEFERS to the other owner ('don't touch the SCC, AppleTalk owns it'). No byte-copy.

## ALGORITHM (language-neutral, owned-redrawn)

A per-port flag (ApTalkFlag, high bit = AppleTalk/AppleShare owns this port) records the current owner. The OS-facing entry vectors (NewBasVec for BASIC, NewPasVec for Pascal, NewExtVec for the extended interface) FORK on ownership:
- NewBasVec/NewPasVec call Which to decide, then JMP to either the serial patch (SerBasPatch/SerPasPatch) OR the AppleTalk handler (ASBas/ASPas).
- Which inspects the port's default-type byte (DefPort1[0] >= 2 => AppleShare) and SETS ApTalkFlag accordingly (the ownership is derived from the configured port type at vector time).

Every hardware-touching routine (ResetSCC, InitSerial, ClearInt, EnableInt, the output path SerOut, the input GetData, DEFAULT, the break command, ATDeQ) opens with `lda ApTalkFlag,x / bmi <defer>`: if AppleTalk owns the port, the serial code does NOT touch the SCC -- output is routed to ATOut (the AppleTalk transmit), input comes from ATIn, status from ATStat, background-print from ATBRP. The SCC register init is skipped entirely ('SCC no touch').

When a non-AppleTalk entry is made, the C1Flag default-tracking is reset so a subsequent $Cn00 entry re-defaults the port (the ownership change is observable through the defaults flag).

## DATA MODEL

- ApTalkFlag[port] (high bit = AppleTalk owns).
- the entry vectors: NewBasVec/NewPasVec/NewExtVec (the OS-facing fork points) + SerBasPatch/SerPasPatch/SerExtPatch (serial) + ASBas/ASPas (AppleTalk).
- the AppleTalk hook addresses: ATStat/ATOut/ATIn/ATBRP (the alternate-owner service points).
- DefPort1/DefPort2 type bytes (the configured port type Which reads).

## INVARIANTS

- exactly ONE owner per port at a time (the flag is a single high bit); the two stacks never both drive the SCC.
- every hardware-touch routine checks the flag FIRST and defers if not the owner -- the deference is pervasive and uniform (`bmi isout` / `bmi <atroutine>`); a missed check would let two owners fight the hardware (the load-bearing safety).
- ownership is DERIVED at vector time from the configured port type (Which reads DefPort), not held as separate global state -- the flag is recomputed from the source of truth.
- when AppleTalk owns the port, ALL serial I/O is rerouted to the AT hooks (out->ATOut, in->ATIn, status->ATStat, bgprint->ATBRP) -- a complete substitution, not a partial bypass.
- the SCC is left UNTOUCHED (no reset, no init) when AppleTalk owns it -- AppleTalk configures it itself; the serial firmware must not clobber that config.
- an ownership change resets the defaults-tracking (C1Flag) so the port re-initializes correctly on the next firmware entry.

## EVIDENCE

NewBasVec: `jsr which / bcs bpat / jmp SerBasPatch ; bpat: jmp ASBas`. Which: `lda DefPort1,x / cmp #$02 / bcc npnas / lda #$80 / sta ApTalkFlag,x`. The pervasive guard: ResetSCC/InitSerial/ClearInt/EnableInt/Default all open `lda ApTalkFlag,x / bmi <defer>`. The I/O reroute: SerOut3 `lda ApTalkFlag,x / rol / bcc regler / jsl ATOut`; GetData `bpl gd1 / jsl ATIn`; GetStat `bpl gstnoat / jsl ATStat`; BGPRINT `bpl bp6 / jsl ATBRP`. The C1Flag reset on non-CN00 entry (BASIC: `sta C1Flag,x`).

## PROVENANCE

GS/OS 6.0.1 IIgs Serial Firmware (serialdrvr.aii NewBasVec/Which + the ApTalkFlag arbitration) -- Michael Askins (MSA); Apple 1986 (the 04-Apr-86 AppleTalk hooks, the 23-Apr-86 BRP call). occ.1. MODE-S; no code copied.

## IMPL (LAYER 2) -- ON DEMAND

spec-only first: a port_personality_swap<OwnerA,OwnerB> = a per-resource owner flag + a fork at the entry vectors + a deference guard at every shared-hardware touch + a complete I/O reroute to the other owner's hooks. The 'one device, flag-arbitrated owners' model any shared-bus resource with two protocol owners reuses.
