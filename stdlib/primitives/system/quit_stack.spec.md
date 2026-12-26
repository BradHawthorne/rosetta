# prim.system.quit_stack — CANONICAL SPEC (application quit/launch return-stack + screen-state arbitration)

**CANONICAL PRIMITIVE:** `prim.system.quit_stack`
**TAGS:** `{level: manager, form: spec-only}`  **DOMAIN:** `system/`

> Source-input distillation of the GS/OS 6.0.1 GQuit. Owned-redrawn.

## ALGORITHM (language-neutral)

GS/OS application launch/quit is a STACK discipline. When app A launches app B (a Quit call with a 'return' flag), A's identity is pushed on a quit-return stack; when B quits, the OS pops and re-launches A. Mechanics:
- LAUNCH P16: load the next app via the System Loader's InitialLoad. On failure (e.g. OutOfMemory loading the START app like the Finder), present a NON-FATAL restart-or-return dialog; if there is NO launching app on the quit stack, do NOT loop retrying the same failing START app (the infinite-OutOfMemory-loop guard).
- LAUNCH P8: switch to ProDOS-8; verify the target volume's FS is P8-recognizable (ProDOS or AppleShare) and warn+offer restart/return if not; pass an optional second filename.
- SCREEN-STATE arbitration: inspect the target app's auxtype to decide desktop support. If yes, leave the screen as found (SHR/desktop); if no, force text. Avoids the wrong-mode flash.
- BOOT options: honor the shift key at boot to skip INITs/DAs.

## DATA MODEL

- the quit-return stack: entries of {launching-app path, restart-vs-return flag}.
- the auxtype desktop-support predicate (per app file metadata).
- the InitialLoad result (success / OutOfMemory / other) driving the dialog.

## INVARIANTS

- No-launching-app => no retry loop (the explicit infinite-loop guard).
- Screen mode follows the TARGET's auxtype, set BEFORE the app draws.
- P8 launch gated on a P8-recognizable FS; an unrecognized FS yields an informational dialog + restart/return, never a silent failure.
- The quit stack is LIFO: B returns to its immediate launcher A.

## EVIDENCE

Distilled from GQuit's change log: the launch_p16_app OutOfMemory loop guard (9/06), the auxtype screen arbitration (2/17), the P8 FS-recognizability gate (08/02), the second-P8-filename support (8/22), the shift-key INIT/DA skip (05/31), the InitialLoad2-failure non-fatal dialog (07/30).

## PROVENANCE

GS/OS 6.0.1 GQuit (System Disk 6.0) — G. Branche. (c) 1987,1988 Apple Computer, Inc. Owned-redrawn; no Apple code copied.

## IMPL (LAYER 2) — ON DEMAND

spec-only: the app launch/quit lifecycle contract a desktop shell consumes as its launch behavior; impl on demand when the launcher is owned.
