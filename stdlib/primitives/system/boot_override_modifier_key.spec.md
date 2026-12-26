# prim.system.boot_override_modifier_key — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.system.boot_override_modifier_key`
**TAGS:** `{level: kernel, form: spec-only}`  **DOMAIN:** `system/`

> MODE-S owned-redrawn distillation (GS/OS 6.0.1). No Apple code copied.

## ALGORITHM
At the boot stage (QuickDraw not running), read the keyboard modifier latch DIRECTLY at soft-switch $E0C025 (8-bit read of the I/O page, not a toolbox EventMgr call -- the toolbox isn't up yet), mask the open-apple bit (%10000000). If set, SKIP the configured action and (for visual feedback) signal the host to draw an X through the boot icon via the passed data1 flag; if clear, proceed and clear the X flag. The key check is a single direct latch read -- no debouncing, no event queue, because it runs in the bare boot environment.

## DATA MODEL
$E0C025 = the IIgs keyboard modifier register (open-apple = bit 7). data1 = a 1-byte flag the host reads (1 => X-out icon). sep #$20 for the 8-bit hardware read.

## INVARIANTS
- DIRECT LATCH READ, NOT EVENTMGR: at boot only MiscTool+ResourceMgr are up; the key state must come from the raw $E0C025 latch. [channel: HW-bus read]
- HELD => SKIP + X-ICON; CLEAR => PROCEED: the modifier is a pure bypass; the icon-X is the only side effect of the held branch besides skipping. [channel: output (data1 flag) + side-effect (no action)]
- 8-BIT READ WINDOW: the latch read is bracketed sep/rep #$20 so only the byte is sampled. [channel: HW-bus]

## EVIDENCE
doBoot.aii: sep #$20; lda >$E0C025; rep #$20; and #%0000000010000000 (open-apple); bne skip_it (skip startup app); sta [flag] on the not-held branch (don't draw X). The host's BootCDEV contract: data1 bit => X-out the boot icon (per cdev_host_contract msg 2).

## PROVENANCE
Greg Branche / Darryl Lovato. occ. 1 (NEW; the boot-bypass-modifier contract; HW-bus lens).
