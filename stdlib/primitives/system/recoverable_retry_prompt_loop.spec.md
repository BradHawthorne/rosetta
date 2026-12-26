# prim.system.recoverable_retry_prompt_loop — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.system.recoverable_retry_prompt_loop`
**TAGS:** `{level: kernel, form: spec-only}`  **DOMAIN:** `system/`

> MODE-S owned-redrawn distillation (GS/OS 6.0.1 System Call Manager, do_type_2). No Apple code copied.
> ROLE: The kernel's "prompt-and-retry until the world changes" control primitive. A two-phase operation attempts a fallible action; on ONE specific *recoverable* failure code (and only when a precondition holds) it enters an interactive loop: it invokes a user-interaction step, and if the user cooperates it re-attempts the identical action — looping while the interaction keeps succeeding but the underlying condition still persists. In the source, phase 1 calls the FSTs; a `vol_not_found` error for a named volume drives phase 2, which puts up the MOUNT dialog and re-calls the FSTs, cycling as long as the user keeps mounting yet the volume is still missing. User cancel, first success, or any *different* error each end the loop.

## ALGORITHM
Phase 1 (attempt): run the fallible action. If it succeeds (carry clear), exit down the success path. If it fails, inspect the error code: unless it equals the single designated recoverable sentinel, propagate that error unchanged — the retry machinery never engages for ordinary failures. Only the sentinel error escalates to phase 2, and only after a guard: a required datum must be present (in the source, a non-null pointer to the volume name). If the guard fails, the sentinel error is returned as-is without ever prompting.

Phase 2 (interactive retry loop): at the loop head, invoke the user-interaction step (the MOUNT dialog) and read its response. If the user declined/cancelled (response not OK), take the cancel exit: return the recoverable sentinel as the final error. If the user cooperated (response OK), re-issue the *identical* attempt (same first-FST, same parameters). Now branch on its result three ways: success -> success exit; a *different*, non-sentinel error -> propagate that error; the *same* sentinel error again -> branch back to the loop head and re-prompt. Thus each successful interaction authorizes exactly one more attempt, and iteration continues only while BOTH the interaction keeps succeeding AND the same recoverable condition keeps recurring. The action itself is unchanged between passes; progress depends entirely on external state (a volume actually appearing) changing in response to the prompt.

## DATA MODEL
- attempt result: {carry = ok/fail, A = error code on fail}. Success = carry clear.
- recoverable sentinel: one constant error code (`vol_not_found` = $45) that alone gates the loop; all other codes propagate.
- entry guard datum: a required piece of state whose presence permits phase 2 (the non-null volume-name pointer); its absence returns the sentinel without prompting.
- interaction result: a response value from the user step (which button was pressed); a distinguished "OK/proceed" value authorizes a retry, anything else means cancel.
- retry invariants: the attempt's inputs (first-FST index + call parameters) are held fixed across all iterations.

## INVARIANTS
- RECOVERABILITY IS ONE SPECIFIC SENTINEL, NOT "ANY ERROR": exactly one error code arms the retry loop; every other failure propagates immediately and unchanged. Misclassifying a non-recoverable error as recoverable would prompt the user pointlessly. [channel: input (error code) -> control (retry vs propagate)]
- A PRECONDITION GUARDS LOOP ENTRY: phase 2 is entered only if a required datum is present (the named-volume pointer); absent it, the sentinel error is returned with no interaction — you never prompt to fix a condition you cannot act on. [channel: input (state) -> control]
- THE INTERACTION IS THE LOOP GATE; THE CONDITION IS THE LOOP BODY: each iteration prompts once, and a successful interaction authorizes exactly one re-attempt. Iteration continues iff BOTH the interaction keeps succeeding AND the same sentinel keeps recurring. [channel: input (interaction result + retry error) -> control]
- THREE DISJOINT TERMINAL EXITS: (1) the attempt finally succeeds -> success path; (2) the attempt returns a *different* error -> propagate that error; (3) the user cancels -> return the original sentinel. The loop cannot fall through to any other disposition. [channel: output (terminal disposition)]
- THE RE-ATTEMPT IS IDENTICAL, PROGRESS IS EXTERNAL: the same action with the same parameters is re-issued each pass; only out-of-band state (the volume becoming mounted) is expected to change between iterations. The prompt is the mechanism by which that external change is solicited. [channel: internal]
- LIVENESS IS USER-BOUNDED, NOT SELF-BOUNDED: there is no attempt counter or backoff — the loop terminates only on success, a different error, or cancel, so an uncooperative user who keeps confirming the prompt for a still-missing resource can iterate unboundedly by design. [channel: control (termination)]

## IMPROVEMENT
none

## EVIDENCE
SCM.src `do_type_2 proc` (L6589); the module header spells out the pattern verbatim — "Automatic mounting strategy: This module makes a first pass through the FSTs. If no FST handles the call, but the 'first FST' returns a volume not found error, this module calls the mount dialog routine and then performs a second pass" (L6578-6581). Phase 1: `pass_1` -> `jsr call_fsts` -> `bcc release_exit1` (success) (L6624-6626). Sentinel gate: `pass_1_failed cmp #vol_not_found / beq check_vol / jmp release_exit2` (L6631-6633). Entry guard: `check_vol` saves the error in Y (`tay`), tests the non-null `volname_vp` and only then `bne pass_2`, else `tya / sec / rts` returns the saved sentinel (L6635-6642). One-time marshaling: `pass_2` dereferences the vp to a real pointer once (`deref2` -> `volname_ptr`) before the loop head (L6647-6665), so the retry re-enters BELOW it and never redoes setup — the re-attempt is truly identical. Loop head + interaction: `ar_1` pushes that volume-name pointer and `jsl s_mount_msg` (L6667-6674), then `tax / beq ar_2` (OK proceeds) (L6675-6676). Cancel exit: `cancel_mount lda #vol_not_found / bra release_exit2` (L6678-6679). Retry + 3-way branch: `ar_2 lda first_fst / jsr call_fsts / bcc release_exit1 / cmp #vol_not_found / beq ar_1 / bra release_exit2` (L6681-6686). The interaction step: `s_mount_msg proc` = the internationalized mount-volume dialog returning "which button was pressed" (proc L20358; header/ABI L20335-20355). The sentinel value `vol_not_found = $45` (L7054). (Recovered by the PASS-2 kernel DEPTH re-walk; source-line-verified.)

## PROVENANCE
GS/OS 6.0.1 System Call Manager (gsos.os / SCM.src, `do_type_2`). Apple 1988-90. occ. 1 (NEW; the kernel's recoverable prompt-and-retry control primitive — a sentinel-gated two-phase attempt with an interaction-gated retry loop — recovered by the PASS-2 kernel DEPTH re-walk, 2026-07-06; the sparse first pass did not capture this control shape). Cross-refs: `s_mount_msg` (the interactive MOUNT-dialog step the loop drives), the FST-bouncing dispatcher `do_type_2` this is factored out of.
