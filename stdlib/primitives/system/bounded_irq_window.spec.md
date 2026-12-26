# prim.system.bounded_irq_window — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.system.bounded_irq_window`
**TAGS:** `{level: kernel, form: asm}`  **DOMAIN:** `system/`

> MODE-S owned-redrawn distillation (GS/OS 6.0.1 SmartPort firmware). No Apple code copied.

## LAYER-1 CANONICAL SPEC

**ALGORITHM.** Briefly open an interrupt-service window inside an otherwise interrupts-disabled firmware
routine, so a latency-sensitive peripheral can be serviced WITHOUT keeping IRQs enabled across the whole
operation. The window: check an entry-time enable flag (skip if IRQs were already masked by the app);
swap the firmware's ZP out and the system's ZP in (so the system IRQ handler sees its environment);
restore the caller's speed/CYA; `CLI; NOP; SEI` (the actual one-instruction window); re-save the (possibly
control-panel-changed) speed; restore fast mode; swap ZP back. The window is kept MINIMAL ("Liron gets
sleepy if away too long" — the device needs frequent brief attention, not a long IRQ-enabled stretch).

**DATA MODEL.** `IntEnbl` (entry IRQ state); the FW/Sys ZP swap (CANDIDATE 11); CyaSave/CyaReg (speed);
the CLI/NOP/SEI window.

**INVARIANTS.**
- the window is gated by the entry-time enable flag — never enable IRQs the app had masked.
- the firmware ZP is swapped OUT and the system ZP swapped IN for the window (the IRQ handler runs in the
  system context), then swapped back — the window cannot run in the borrowed firmware DP.
- the speed/CYA is re-read after the window (the control panel may change speed during the IRQ) and reset
  to fast; the window itself is one NOP wide (kept minimal for device keep-alive).

**EVIDENCE.** OpenWndw's IntEnbl gate + SavFWzp/ResSysZp swap + CLI/NOP/SEI + CYA re-read; the
"800uS / Liron gets sleepy" comments. Recognized: this is a specialization of the save-orig-install IRQ
idiom toward a MINIMAL bounded window, distinct from `prim.io.interrupt_event_source` (which installs a
handler); here the firmware briefly YIELDS to the existing handler.

**PROVENANCE.** GS/OS 6.0.1 SmartPort `smartdrvr.aii` OpenWndw/CloseWndw (Michael Askins, John Arkley).
occ. 1. MODE-S, owned-redrawn.

## PROVENANCE
GS/OS 6.0.1 (owned-redrawn distillation; no Apple code copied). occ. 1.
