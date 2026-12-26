# prim.io.device_debug_backdoor — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.io.device_debug_backdoor`
**TAGS:** `{level: structural, form: spec-only}`  **DOMAIN:** `io/`

> MODE-S owned-redrawn distillation (GS/OS 6.0.1). No Apple code copied.

## LAYER-1 CANONICAL SPEC

**ALGORITHM (language-neutral, owned-redrawn).** A set of control-channel commands that give the host direct
DEBUG access to the on-card CPU's memory and execution: PEEK (read a card RAM byte to a result cell), POKE
(write a card RAM byte), SET-ADDRESS (latch a card target address), DOWNLOAD (copy a host-supplied byte block
into card RAM at the latched address — code injection), and EXECUTE (call an arbitrary card routine with
caller-supplied A/X/Y/P, returning the post-call registers). These are routed through the standard Control
command dispatch (`cctable` codes 12/16/17/18/19) and are unit-zero-permitted (card-level, not drive-level).
EXECUTE (`CallROut`) loads A/X/Y/P from the control list, JMPs `(indirect)` to the target, and saves the
returned registers into a result cell — a full remote-call primitive.

**DATA MODEL.** `dwnldaddr` (the latched card target address), `wrblkadd` (the control-list buffer the
parameters arrive in), `execregs` (the saved A/X/Y/P after EXECUTE), the `cctable` control-code slots
(DoPeek/DoPoke/DoSetAddr/DoDwnLoad/DoExec).

**INVARIANTS.**
- DOWNLOAD + EXECUTE = arbitrary code injection + invocation on the card CPU — this is a DEBUG/diagnostic
  back-door (the firmware exposes its own internals to the host through the control channel).
- EXECUTE passes AND returns the full register set (A/X/Y/P) — a true remote procedure call, not just a jump.
- these are unit-zero (card-scope) control codes, gated by the `uzctable` unit-zero-allowed bitmask.
- the target address is latched separately (SET-ADDRESS) before PEEK/POKE/DOWNLOAD so multi-step debug
  sequences share an address cursor.

**EVIDENCE.** StatusControl.aii `DoPeek`/`DoPoke`/`DoSetAddr`/`DoSetAddrA`/`DoDwnLoad`/`DoExec`/`CallROut` +
the `cctable` slots 12/16/17/18/19 + the `uzctable` unit-zero permissions.

## PROVENANCE
John O. Arkley (JOA, card firmware 1991) + Todd Rudin (checksum.c + self-test 1991); disk-codec layer inherits SmartPort/AD3.5 lineage (M.Askins, R.Montagne, G.A.); (C) Apple 1991. MODE-S owned-redrawn, no Apple code copied. occ. 1.
