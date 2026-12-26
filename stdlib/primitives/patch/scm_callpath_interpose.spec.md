# prim.patch.scm_callpath_interpose — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.patch.scm_callpath_interpose`
**TAGS:** `{level: kernel, form: asm}`  **DOMAIN:** `patch/`

> MODE-S owned-redrawn distillation (GS/OS 6.0.1 GS.OS/SetupFiles). No Apple code copied.

**TAGS:** `{level: kernel, form: asm}` · domain `patch`
**improvement:** `suboptimal` — this is a fragility-laden hand-patch of the SCM internals (hard LC addresses,
`return_check=$2BAB`, signal-dispatch self-trashing) that an owned SCM would expose as a first-class pre-call hook;
own-to-improve (replace the byte-splice with a supported dispatch shim).

**LAYER-1 CANONICAL SPEC.** OWNED — NO APPLE CODE COPIED. The mechanism by which a SETUP file inserts itself into
**the GS/OS call-dispatch path so it sees the front of EVERY OS call** (QuickConsole's `entry_patch`, installed by
`patch_os`). The technique:

- **Splice point**: a `JSL entry_patch` is written over a known instruction at a fixed offset in the SCM's
  language-card image (`patch_address=$00D5A0`, gated by `patch_check1/2`), so control reaches our code *after the
  SCM prologue but before the call is serviced*.
- **Recover the call number + param block from the splice site**: the patch must reconstruct what call is in
  flight. GS/OS supports TWO call forms — **inline** (call number + param-pointer follow the JSL in the caller's
  code: read them via `[user_stack]` at fixed offsets) and **stack-based** (the parameters are on the stack: the
  call-block pointer is computed from the user stack pointer + 5). A flag (`entry_type=$00A025`) selects which.
  From the resolved call-block, fetch `call_number` (offset 1) and `param_blk_ptr` (offsets 3/5, including bank).
- **Decode + selectively fast-path**: branch on the call number — class-1 write `$2013` / class-0 write `$0013`
  (the .CONSOLE speed-up), DRead `$202F`, DWrite `$2030`, close `$2014`. For a matching console write, run the
  fast in-line driver call and patch the transfer-count back into the caller's param block at the class-correct
  offset; otherwise fall through to the normal OS.
- **Hand back to the OS or return to the caller**: on a fast-path, fix the stack (pull the SCM return address) and
  `jml return_address` ($00D5BD, just past the splice) to rejoin the SCM exit; on a non-fast call, `rtl` lets the
  OS continue normally.

**INVARIANTS (full):**
- (i1) **The splice site is footprint-verified** before install (`patch_check1=$3A22`, the `$2BAB` return code, the
  signal/busy/unlock JSLs all present) — same defensive gate as `version_gated_runtime_patch`; a drifted SCM is
  left unpatched.
- (i2) **Two call-ABIs must both be handled** — inline (call#/param follow the JSL) vs stack (param block on
  stack); the `entry_type` flag chooses, and the call-block pointer is computed differently for each (the
  inline-vs-stack call-block locate is the reusable core).
- (i3) **Preserve the caller's full register/flag state** — the interposer is transparent: phb on entry, plb +
  exact register restore on the non-fast exit; a fast-path exit reconstructs the SCM's own return frame.
- (i4) **Write the transfer-count back at the CLASS-CORRECT offset** — class-0 write transfer-count goes at one
  param offset, class-1 at another (and only if the caller's pCount actually includes it); getting this wrong
  silently corrupts the caller's results.
- (i5) **Self-trashing of the signal-dispatch is conditional and must be RESTORED** — see prim #3
  (`reentrant_signal_patch_window`); the interposer NOPs the `JSR Signal_dispatch` only across a console WRITE and
  restores it on the next call.
- (i6) **FRAGILITY (suboptimal/dated):** every address (`$00D5A0`, `$00D5BD`, `$009EC9`, `$009E38`, `$009EC0`,
  `$00D5B9`, `$00B742`, `$00B73A`) is a HARD GS/OS-3.03 internal — the header explicitly warns "MUST be changed if
  GS/OS is changed." This is the exact fragility that owning the internals removes.

**LAYER-2 impl `{kernel, asm}`** — `patch/scm_callpath_interpose.macros.asm` (on demand): the splice install +
the inline/stack call-block locate + the class-decode skeleton; spec-primary because the splice ADDRESSES are
build-specific (the technique is reusable, the constants are not).

**PROVENANCE:** Rob Turner (the Fast.Access interposer, 25-Jun-1989) + Greg Branche (GAB, 1989-90), Apple 1989-90.

---

## PROVENANCE
SetupFiles - Branche/Turner/Harrington/Day/Seitz (Apple 1986-92). MODE-S owned-redrawn. occ. 1.
