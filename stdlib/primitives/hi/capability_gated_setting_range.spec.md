# prim.hi.capability_gated_setting_range — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.hi.capability_gated_setting_range`
**TAGS:** `{level: manager, form: spec-only}`  **DOMAIN:** `hi/`

> MODE-S owned-redrawn distillation (GS/OS 6.0.1 A.U.G Control Panel). No Apple code copied.
> ROLE: Offer only the SETTING VALUES the machine's hardware supports -- gate a popup control's menu (its value RANGE) on a ROM/hardware-capability probe, so an impossible setting is never presented.

## ALGORITHM
At control creation (CreateCDEV), probe the ROM version via _FWEntry($FE1F) -> Y. If Y < 2 (ROM 1) keep the popup's default menu pointer (the smaller repeat-speed menu: 8 rates, 1..24 chars/sec); if Y >= 2 (ROM 3) PATCH the popup template's menu-pointer field (keyptr) IN PLACE to the extended menu (10 rates, adds 30 & 40 chars/sec) BEFORE NewControl2 reads the template. The newer ROM's auto-repeat hardware supports faster rates, so the panel exposes them only there. The probe gates the VALUE RANGE (menu content) -- distinct from gating which controls APPEAR (cdev_dynamic_rect, which gates panel size) but using the SAME _FWEntry probe.

## DATA MODEL
_FWEntry $FE1F (via _FWEntry tool) -> Y = ROM version; keyptr = the Speed popup template's menuRef field, default keyboardr1Menu, patched to keyboardr3menu; keyboardr1Menu = items 1..8 (max 24 Chars/Sec), keyboardr3menu = items 1..10 (adds 30 & 40 Chars/Sec). The two menus differ ONLY in their tail items.

## INVARIANTS
- VALUE RANGE FOLLOWS HARDWARE: the popup offers exactly the repeat rates the ROM/key-micro supports; a rate impossible on this machine is never shown. [channel: output (menu items)]
- PATCH-BEFORE-BUILD: the menu pointer is swapped before NewControl2 reads the template (the probe MUST precede control creation). [channel: ordering]
- SAME PROBE, DIFFERENT SURFACE than cdev_dynamic_rect: _FWEntry $FE1F gates menu CONTENT here vs panel SIZE there; the shared underlying probe is machine_capability_gate. [channel: output]

## IMPROVEMENT
none

## EVIDENCE
keyboard.aii ccc: `pushw #$fe1f / _FWEntry / ply / ... / cpy #2 / bcc ccc1 (keep r1 menu) / lda #keyboardr3menu / sta keyptr / lda #^keyboardr3menu / sta keyptr+2` then NewControl2 with KeyboardList. KeyboardData.aii: `keyptr dc.l keyboardr1Menu` (default), keyboardr1menu (to '24 Chars/Sec'), keyboardr3menu (to '40 Chars/Sec').

## PROVENANCE
Michael V. Stein (keyboard.aii ccc). occ. 1 (NEW; HW-conditional SETTING RANGE; HW-bus lens via _FWEntry ROM probe). Sibling of setstart's cdev_dynamic_rect.
