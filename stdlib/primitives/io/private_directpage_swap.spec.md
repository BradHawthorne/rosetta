# prim.io.private_directpage_swap -- CANONICAL SPEC (the driver private-direct-page borrow with param-shadow + deferred restore)

**CANONICAL PRIMITIVE:** `prim.io.private_directpage_swap`
**TAGS:** `{level: kernel, form: asm}`  **DOMAIN:** `io/`

> MODE-S source-input distillation of the GS/OS 6.0.1 SCSI driver front-end. Owned-redrawn.
> A loadable device driver runs on GS/OS's direct page but needs PRIVATE, call-stable storage. On entry it
> SWAPS IN its own DP page, having first SHADOW-COPIED the leading N bytes (the GS/OS call params) into the
> private page so the handler still sees them; on exit it copies them back and restores GS/OS's DP -- UNLESS a
> premature-termination flag says control left early (then the swap-back is deferred). No byte-copy.

## ALGORITHM (language-neutral, owned-redrawn)

The driver keeps THREE direct-page anchors in its static data: `direct_page` (the address of its own allocated DP page; 0 = not yet allocated), `gsos_dpage` (where GS/OS's DP is saved on entry), and `exit_dpage` (a defer-restore flag). On every call:

1. set the data bank to the driver's own (phb/phk/plb).
2. read `direct_page`. If 0 -> this MUST be the one-time startup call (the page is allocated there); skip the swap.
3. else SHADOW the params: compute source = (GS/OS DP via tdc) + paramOffset and dest = direct_page + paramOffset, and `move_info` the first N bytes (the GS/OS device-call DP params: dev#, call#, buf-ptr, req-cnt, ...) from GS/OS's DP into the private page -- so after the swap the handler reads the same params.
4. `tcd` to direct_page (the swap).
5. run the call.
6. on exit: if `exit_dpage` is set, control terminated prematurely (a nested re-entry borrowed the page) -> do NOT swap back; just pop and return. Else copy the (possibly mutated) leading bytes back to GS/OS's DP, `tcd` to gsos_dpage, and if `direct_page` is now 0 (the final shutdown) clear `exit_dpage` too.

The save/restore helpers (save_dp/restore_dp/set_our_dp) factor the same swap for code that runs BEFORE the page exists (startup borrows GS/OS's DP, allocates, then adopts its own).

## DATA MODEL

- `direct_page:W` -- the driver's private DP page address (0 = unallocated; the startup sentinel).
- `gsos_dpage:W` -- GS/OS's DP saved across the swap.
- `exit_dpage:W` -- the defer-restore flag (non-0 = control left early; don't swap back).
- the shadowed param window: the first N DP bytes (the GS/OS device-call params: dev_num..dib_ptr) copied both ways via the block-move system service.

## INVARIANTS

- the param window is shadowed BOTH ways: in on entry (so the handler sees the real call params on the private page), out on exit (so any param the handler updated -- e.g. transfer count -- reaches GS/OS's DP).
- `direct_page == 0` is the startup sentinel: the swap is skipped because the page is being allocated by THIS call; never assume the page exists.
- the swap is re-entrancy-aware: `exit_dpage` defers the restore when a nested call already owns the page, so the outer frame does not stomp GS/OS's DP back prematurely.
- the data bank is set to the driver's own (phb/phk/plb) around the whole call and restored on exit.
- on the FINAL shutdown (`direct_page` cleared) the defer flag is also cleared -- no stale defer survives a teardown.

## EVIDENCE

SCSI Driver main drvr_main: `ldx |direct_page / beq @chk_startup` (the 0-sentinel), the `tdc / sta |gsos_dpage / adc #dev_num` source + `lda |direct_page / adc #dev_num` dest + `pushlong #dib_ptr+4 / move_sinc_dinc / jsl move_info` (the param shadow), `lda |direct_page / tcd` (the swap); the exit path `lda |exit_dpage / beq @purge_me` (defer test), the reverse move_info, `lda |direct_page / bne @purge_me / stz |exit_dpage` (final-shutdown clear). save_dp/restore_dp/set_our_dp factor the pre-page swap. move_info = $01FC70.

## PROVENANCE

GS/OS 6.0.1 SCSI driver (Matt Gulick, May 1988; the $100-byte private DP added 8-Jul-88). (C) Apple 1988-93. occ. 1 (this piece); cross-piece occ. = likely every gsos.drv.* block driver. MODE-S; no Apple code copied.

## IMPL (LAYER 2)

asm: a macro pair `_BorrowPrivateDP &privPage,&gsosSave,&paramBytes` (entry: shadow params, swap) and `_ReleasePrivateDP &deferFlag` (exit: defer-test, reverse-shadow, restore). The block move is the system-service move_info. Tests: a double-expansion + a behavioral case (param visible after swap; mutated param reaches GS/OS DP; defer flag suppresses restore).

---
