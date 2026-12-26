# prim.io.evt_modifier_transcode — CANONICAL SPEC (Event-Manager modifier word -> $C025 hardware key-modifier byte)

**CANONICAL PRIMITIVE:** prim.io.evt_modifier_transcode
**TAGS:** {level: kernel, form: spec-only}  DOMAIN: io/

> MODE-S distillation of the GS/OS 6.0.1 Console Driver modifier re-pack (read_key em_active arm). Owned-redrawn. A fixed bit-PERMUTATION that maps the Event Manager modifiers word into the IIgs $C025 key-modifier-register byte, so a key read via the toolbox looks identical to one polled from the hardware. No byte-copy.

## ALGORITHM (language-neutral, owned-redrawn)

The two layouts differ in bit ORDER:
```
EM modifiers (high byte): .. .. KP CT OP CL SH AP B0 B1 ..
$C025 (target byte):                          AP OP 00 KP 00 CL CT SH
```
Build the target by shifting the EM modifier byte left bit-by-bit, and for each EM flag that is set, OR in its $C025-position bit:
- KP (keypad) -> target bit (the $C025 keypad position),
- CT (control) -> $02,
- OP (open-apple) -> $40,
- CL (caps-lock) -> $04,
- SH (shift) -> $01,
... (AP, etc., each to its fixed target bit).
The construction is a straight-line `asl src; bpl skip; ora #bit` ladder — one branch per flag, accumulating into A. A pure function: EM word in, hardware byte out.

## DATA MODEL

- input: the Event Manager modifiers word (the high byte carries the flag bits).
- output: the $C025-format modifier byte.
- the fixed bit-position map (EM bit -> $C025 bit) is the constant the permutation encodes.

## INVARIANTS

- it is a PERMUTATION + drop (some EM bits, e.g. B0/B1 button bits, are not represented in $C025 and are discarded; some $C025 bits are always 0).
- pure: no state, no side effects; same input -> same output.
- the output must MATCH the raw-hardware read of $C025 for the same physical modifier state (the correctness criterion — the two key sources must be indistinguishable to the caller; this is dual_source_key_read's load-bearing invariant).

## EVIDENCE

The em_act_1..N ladder: `asl dp_temp_1; bpl em_act_k; ora #%bit` repeated per flag, after seeding dp_temp_1 from evt_modifiers+1 and clearing A. The target bit constants ($10 KP, $02 CT, $40 OP, $04 CL, $01 SH, ...) are the $C025 positions. The comment block in-source states both layouts explicitly.

## PROVENANCE

GS/OS 6.0.1 Console Driver (Console.aii read_key) — Andy Stadler; Apple 1985-88. occ.1. MODE-S; no code copied.

## IMPL (LAYER 2) — ON DEMAND

asm: an evt_modifier_transcode kernel (EM word in, $C025 byte out) as the bit-ladder or a 256-entry LUT; co-located spec.
