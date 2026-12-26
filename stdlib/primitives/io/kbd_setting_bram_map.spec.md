# prim.io.kbd_setting_bram_map — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.io.kbd_setting_bram_map`
**TAGS:** `{level: structural, form: spec-only}`  **DOMAIN:** `io/`

> MODE-S owned-redrawn distillation (GS/OS 6.0.1 A.U.G Control Panel). No Apple code copied.
> ROLE: The keyboard control panel's complete PERSISTENT-SETTINGS contract: which battery-RAM parameter cell holds which keyboard HARDWARE behavior and the value encoding of each -- the frozen BRAM<->keyboard-hardware data model that the ADB key-micro is later reprogrammed from (the data face; the apply face is cdev_bram_hw_reapply).

## ALGORITHM
Two cell families, all addressed by Misc-Tool battery-PARAMETER NUMBERS (not raw addresses) via ReadBParam/WriteBParam. (A) REPEAT/TRANSLATION family (controls 1..6): $2C = key auto-repeat SPEED (chars/sec); $2D = repeat DELAY-before-repeat (.25/.50/.75/1.0 sec / No-repeat); $32 = 'dual speed' (Normal/Fast); $2B = keyboard buffering (on/off); $30 = shift-caps/lowercase translation (on/off); $31 = fast space/delete (on/off). (B) MOUSE-KEYS family (keypad-as-mouse, controls idDelay/idAccel/idSpeed = 10/11/12): $55 = initial DELAY; $56 = ACCELERATION time; $57 = max SPEED (pixels/sec). ENCODINGS: popup cells store a 0-based enum (control value = stored+1, so menu item 1 == stored 0); checkbox cells store 0/1 (any nonzero read == on); the Mouse-Keys cells read $FF when never-initialized and are substituted with defaults (delay menu item 3, accel item 3, speed item 7 -> stored 2/2/6). The CELL NUMBERS are the contract; the keyboard hardware (ADB key-micro repeat/delay registers + the translation soft-switches) is reprogrammed from these cells by firmware, NOT by this CDEV.

## DATA MODEL
9 battery-parameter numbers: repeat/translation {$2B buffering, $2C repeat-speed, $2D repeat-delay, $30 shift-caps, $31 fast-space/delete, $32 dual-speed} + mouse-keys {$55 delay, $56 accel, $57 speed}. control-id->cell table (keyboard.aii) `params dc.b $2c,$2d,$32,$2b,$30,$31` (controls 1..6, 1-indexed via params-1,x) + named equates bpMKeysDelay=$55 / bpMKeysAccel=$56 / bpMKeysSpeed=$57. Repeat-speed value domain is ROM-gated (see capability_gated_setting_range).

## INVARIANTS
- THE CELL NUMBERS ARE THE FROZEN HW CONTRACT: each parameter number is a fixed keyboard-hardware meaning shared by the CDEV (writer) AND firmware ToBRAMSetup (the applier); reordering or repurposing a cell breaks every consumer. [channel: record-layout (cell map)]
- ENCODING BY CONTROL KIND: popup cells = 0-based enum (control value = stored+1, paired +1/-1); checkbox cells = 0/1 (nonzero==on). [channel: record-layout (encoding)]
- $FF == UNINITIALIZED -> DEFAULT (read-time): a never-set Mouse-Keys cell reads $FF and is presented as a sane default (2/2/6), never as $FF. [channel: output (default substitution)]
- THE CDEV IS A PURE BRAM EDITOR: it NEVER reads or writes the live keyboard hardware ($C02x KMSTATUS / ADB key-micro) directly -- the cell values reach the hardware only via the deferred firmware re-apply (cdev_bram_hw_reapply). [channel: side-effect (no direct HW write)]

## IMPROVEMENT
none

## EVIDENCE
keyboard.aii: `params dc.b $2c,$2d,$32,$2b,$30,$31`; `bpMKeysDelay equ $55 / bpMKeysAccel equ $56 / bpMKeysSpeed equ $57`; icc default-on-uninitialized (`cmp #255 / bne / lda #2` for delay & accel, `lda #6` for speed); hhm write dispatch (cmp #10/#11/#12 -> bpMKeys*; cmp #4 split popup/checkbox -> params-1,x). KeyboardData.aii menus give the human encodings (Speed '1..40 Chars/Sec', Delay '.25..1.0 Sec / No repeat', Mouse '8..180 Pixels/Sec', Accel '6.0..0.0 Sec'). Keyboard.r rCDEVFlags includes updateSSfromBRAM (the apply hook).

## PROVENANCE
Michael V. Stein (keyboard.aii 01/08/90, KeyboardData.aii 03/01/90), Darryl Lovato (v1.1). occ. 1 (NEW; the keyboard-hardware BRAM cell map + encodings).
