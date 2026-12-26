# prim.io.irq_claim_chain -- CANONICAL SPEC (the ProDOS-8 priority interrupt claim chain + registry)

**CANONICAL PRIMITIVE:** `prim.io.irq_claim_chain`
**TAGS:** `{level: structural, form: spec-only}`  **DOMAIN:** `io/`

> Distillation of GS/OS 6.0.1 ProDOS-8 (intmgr/irqrecev). Owned-redrawn.
> ProDOS 8 lets up to FOUR handlers register for hardware interrupts (the ALLOC_INTERRUPT/
> DEALLOC_INTERRUPT MLI calls $40/$41). On an IRQ the kernel snapshots volatile state, then OFFERS the
> interrupt to each registered handler in priority order; the first to CLAIM it (return carry clear)
> stops the chain. If none claims, an unclaimed counter is bumped, and after 255 unclaimed interrupts
> the system dies ($01 badirq).

## ALGORITHM (language-neutral, owned-redrawn)

1. ALLOC (intmgr, cmd 0): scan the 4 vector slots (intrupt1..4) for a free one (high byte 0). The
   handler address must NOT be in zero page (else badlstcnt). Store it; return the interrupt NUMBER
   (1..4 = priority) to the caller. Full table => $25 (intblful).
2. DEALLOC (cmd 1): validate the number (1..4) and zero that slot.
3. ON IRQ (irqrecev): save A/X/Y; for new ROMs pull the return address into intaddr (old ROMs differ);
   re-enable the $Cn00 ROM (from $7F8); SAVE 16 stack bytes + 6 zero-page bytes to scratch (the handlers
   may clobber them).
4. POLL: for slot 1..4, if its vector is non-zero, JSR it; if it returns carry CLEAR it CLAIMED the
   interrupt -> done (restore + RTI). If it returns carry set, try the next slot.
5. If no slot claims: bump irqcount; if it has not yet wrapped 255, just return (tolerate a transient).
   On the 256th unclaimed, jump to system death with $01 (badirq) -- an unclaimed interrupt is fatal.

## DATA MODEL

- intrupt1..4: four {lo,hi} handler-address slots (priority 1 highest). irqcount: unclaimed counter.
- Scratch save areas: svstack[16], svzerop[6]. irqflag: 0=old ROMs, 1=new ROMs (vector handling differs).

## INVARIANTS

- A handler address may not be in zero page (badlstcnt $53). channel: errcode-value.
- The chain is PRIORITY-ORDERED: slot 1 is offered first; the first carry-clear return claims + stops.
  channel: control-flow.
- Volatile state (16 stack bytes + 6 zp bytes) is saved before polling and restored after -- handlers run
  in a clean borrowed context. channel: side-effect.
- New ROMs (IRQ vector < $D000) vs old ROMs change how the return frame is recovered; irqflag selects.
  channel: side-effect.
- 255 unclaimed interrupts are tolerated (rev #35); the 256th is system death $01. channel: errcode-value.
- Max 4 concurrent handlers (intblful $25). channel: errcode-value.

## EVIDENCE

- intmgr alloc/dealloc (the 4-slot scan, the zp-address reject, the priority-number return); irqrecev
  (the save, the $Cn00 re-enable, the intrupt1..4 poll with goint1..4, the carry-clear claim, the
  irqdeath-after-255). Dated rev #35 (the 255-tolerance).

## PROVENANCE

- **Source**: GS/OS 6.0.1 ProDOS-8 MLI `MliSrc.aii` (intmgr/irqrecev/intrupt1..4)
- **Authors**: James R. Huston (JRH) -- original interrupt manager; David A. Lyons (DAL) -- maintenance
- **Owned-redrawn**: re-authored; no Apple code copied.
