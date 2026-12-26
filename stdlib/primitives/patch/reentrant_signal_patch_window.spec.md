# prim.patch.reentrant_signal_patch_window — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.patch.reentrant_signal_patch_window`
**TAGS:** `{level: kernel, form: asm}`  **DOMAIN:** `patch/`

> MODE-S owned-redrawn distillation (GS/OS 6.0.1 GS.OS/SetupFiles). No Apple code copied.

**TAGS:** `{level: kernel, form: asm}` · domain `patch`
**improvement:** `suboptimal` — a self-modify of live OS code to skip a signal-dispatch is a sharp tool; an owned
console driver would offer a "no-signal" fast-write mode instead. Own-to-improve.

**LAYER-1 CANONICAL SPEC.** OWNED — NO APPLE CODE COPIED. To speed a hot path through the OS, **temporarily
self-modify a live OS instruction to a NOP, run the fast path, then restore the original instruction on the next
entry** — but ONLY in the direction where the skipped work is provably unneeded. QuickConsole's case: across a
console **WRITE** it overwrites the `JSR Signal_dispatch` (`$AB20`/`$E2EC` = "JSR $ECAB / SEP #$20") with two NOPs
(`$EAEA`), so the write does not pay the CDA-signal-handler cost; but on a console **READ** it SKIPS the NOP-out
(the read path's User-Input-Routine legitimately uses the signal handler to keep the CDA menu reachable while
blocked on input). The NEXT non-fast OS call restores the original `JSR Signal_dispatch` bytes.

**INVARIANTS (full):**
- (i1) **Direction-conditional** — patch-out the signal dispatch ONLY on the WRITE leg; the READ leg must leave it
  intact (the UIR depends on it). [GAB 7-Aug-89 fix: the original blanket patch broke Rob's improved console
  driver's input-while-busy.]
- (i2) **Always restore on the next call** — the interposer's pass-through exit re-writes the original
  `signal_check1/2` bytes, so the window where the OS runs NOP'd is bounded to exactly one fast write.
- (i3) **Footprint-verify the signal site** before ever NOP-ing it (the `$AB20`/`$E2EC` signature) — never NOP an
  instruction you have not confirmed.
- (i4) The companion **busy-flag + ForceUnlock suppression** is the same shape generalized to a *flag* instead of a
  code-NOP: a `LockFlag_and_DECFlag` word tells the patched-in `INCBusy`/`DECBusy`/`ForceUnlock` entry points
  whether to no-op or run, so the fast path can skip the lock/unlock pair it does not need and the SLOW path keeps
  them — captured as an invariant here (a runtime guard-flag gating spliced-in OS service entry points).

**LAYER-2 impl `{kernel, asm}`** — `patch/reentrant_signal_patch_window.macros.asm` (on demand): the
verify→NOP-on-write→restore-on-exit window + the guard-flag-gated service-entry skip.

**PROVENANCE:** Rob Turner + Greg Branche (GAB, the read/write split 7-Aug-1989), Apple 1989.

---

## PROVENANCE
SetupFiles - Branche/Turner/Harrington/Day/Seitz (Apple 1986-92). MODE-S owned-redrawn. occ. 1.
