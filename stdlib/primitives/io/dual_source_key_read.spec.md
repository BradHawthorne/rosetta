# prim.io.dual_source_key_read — CANONICAL SPEC (read a key from the Event Manager if active, else from bare keyboard hardware)

**CANONICAL PRIMITIVE:** prim.io.dual_source_key_read
**TAGS:** {level: kernel, form: spec-only}  DOMAIN: io/

> MODE-S distillation of the GS/OS 6.0.1 Console Driver key reader (read_key). Owned-redrawn. A keyboard read that works whether or not the Event Manager is running: it probes EM, and either pulls a key-down event OR falls back to polling the $C000/$C010 hardware, normalizing the modifier byte to ONE format either way. No byte-copy.

## ALGORITHM (language-neutral, owned-redrawn)

1. Probe: call EMStatus. If the Event Manager is NOT active:
   - Read $C000 (kbd): if bit7 clear, no key -> return carry-clear (no key).
   - Else mask off bit7 (the ASCII), read $C025 (keymodreg) and mask `and #$D7` (remove bits 3 and 5 — the spurious bits), clear the strobe ($C010), return the char + the hardware modifier byte, carry set.
2. If the Event Manager IS active:
   - GetNextEvent for the mask $0428 (key-down + auto-key + desk-accessory) into an event record.
   - If no event, return no-key.
   - Else extract the char (low byte of evt_message) and TRANSCODE evt_modifiers into the SAME $C025 hardware modifier format (evt_modifier_transcode) so the caller sees one uniform modifier layout regardless of source.

## DATA MODEL

- output: A = char (carry set), X = hardware-format modifier byte; carry clear = no key.
- the event record (evt_what/message/when/where/modifiers) for the EM path.
- hardware: $C000 (kbd data+strobe-bit), $C010 (clear strobe), $C025 (keymodreg).

## INVARIANTS

- the modifier byte is ALWAYS the hardware ($C025) format on exit, whichever source produced the key (the transcode in the EM path is what makes the two sources interchangeable to the caller).
- the EM path requests key-down + auto-key + DA events ($0428) — it cooperates with desk accessories.
- the raw path masks the ASCII (bit7) and the modifier spurious bits ($D7) and clears the strobe — a clean single-key read.
- carry is the key/no-key signal (a no-wait poll — it never blocks).

## EVIDENCE

read_key: pea 0 / EMStatus / pla / bne em_active is the probe. The raw arm reads kbd, masks $7F, reads keymodreg masks $D7, clears kbdstrb. The em_active arm GetNextEvent's $0428 and then the asl/bpl bit-walk over evt_modifiers rebuilds the $C025 format (-> evt_modifier_transcode). carry = key present.

## PROVENANCE

GS/OS 6.0.1 Console Driver (Console.aii read_key) — Andy Stadler; Apple 1985-88. occ.1. MODE-S; no code copied.

## IMPL (LAYER 2) — ON DEMAND

asm: a dual_source_key_read returning (char, hwMods, carry); the EM-vs-metal source gate + the uniform modifier exit; the early-boot/no-toolbox-safe key read.
