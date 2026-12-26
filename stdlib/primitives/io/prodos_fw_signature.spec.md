# prim.io.prodos_fw_signature — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.io.prodos_fw_signature`
**TAGS:** `{level: structural, form: spec-only}`  **DOMAIN:** `io/`

> MODE-S owned-redrawn distillation (GS/OS 6.0.1 SmartPort firmware). No Apple code copied.

## LAYER-1 CANONICAL SPEC

**ALGORITHM.** Mark a slot's $Cn ROM as a ProDOS block device by placing the fixed identification bytes at
the ProDOS-mandated $Cn-page offsets: the device-type/ID bytes ($PCID2, $PDIDBYTE = the ProDOS ID byte),
a total-blocks word (here 0 to force a Status call), and the low byte of the ProDOS driver entry point.
The auto-boot signature ($Cn00 = $20 $00 $03 pattern) doubles as the boot entry. ProDOS reads these to
discover the device, its size, and where to call.

**DATA MODEL.** PCID2=$C0 (extended/additional SmartPort cmds id), PDIDBYTE=$BF (ProDOS attributes/ID),
total-blocks word, the ProDOS entry-point low byte; the $Cn00 autoboot pattern.

**INVARIANTS.**
- the ID bytes + entry-point byte sit at ProDOS-fixed $Cn offsets — the contract is positional and frozen.
- a zero total-blocks word deliberately forces ProDOS to issue a Status call to learn the real size
  (devices whose size is dynamic, like the chain).
- the autoboot pattern at $Cn00 is the same bytes ProDOS/the monitor scan for to find a bootable slot.

**EVIDENCE.** C5XXcode's trailing DC.B PCID2 / DC.W 0 / DC.B PDIDBYTE / DC.B PRODOSENTRY block; the
$Cn00 LDX-pattern signature. This is the firmware-publish side; the GS/OS-side discovery is
`prim.io.device_probe` (cross-leg consumer edge: the probe READS what this PUBLISHES).

**PROVENANCE.** GS/OS 6.0.1 SmartPort `C5XXcode.aii` signature block + `equates.aii` PCID2/PDIDBYTE
(Michael Askins 1985, Ray Montagne). occ. 1. MODE-S, owned-redrawn.

## PROVENANCE
GS/OS 6.0.1 (owned-redrawn distillation; no Apple code copied). occ. 1.
