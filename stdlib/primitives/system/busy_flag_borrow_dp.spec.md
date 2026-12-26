# prim.system.busy_flag_borrow_dp — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.system.busy_flag_borrow_dp`
**TAGS:** `{level: manager, form: spec-only}`  **DOMAIN:** `system/`

> MODE-S owned-redrawn distillation (GS/OS 6.0.1 Window Manager). No Apple code copied.
> ROLE: The "skanky" fast device_id lookup — a Toolbox manager reaches PAST the public `DInfo` GS/OS call (which does real, slow device access) by grabbing the GS/OS busy flag as a one-bit test-and-set mutex, borrowing GS/OS's OWN hard-coded direct page, bracketing the memory configuration, and calling the low-level device dispatcher directly to pull a DIB and read `device_id` out of it. The busy flag is used here not as its usual read-only "is the OS busy?" query but as an actual lock the routine SETS for the duration so it may safely commandeer the GS/OS direct page. Non-blocking: a busy OS yields `DeviceID = 0` (caller reads that as offline/unknown), never a stall.

## ALGORITHM
Clear the `DeviceID` output. **Acquire:** read the GS/OS busy word `$E100BE`; if bit15 is already set (OS busy / GS/OS DP in use) branch straight to `rts` with `DeviceID = 0` — a non-blocking test, no spin. Otherwise `ora #$8000 / sta` to set bit15, taking the lock so the GS/OS direct page is ours for the critical section. **Borrow the DP:** `phd` the caller's Direct register, then `lda #$bd00 / tcd` so `<dp` accesses land in GS/OS's own hard-coded direct page at `$BD00`. **Bracket the memory config:** push `STATEREG` (`$E0C068`), then read `$E0C08B` twice to bring up the language-card RAM bank the dispatcher path expects. **Build the dispatcher param block** in the borrowed DP: `<0 = 0` (device number 0 = the special "finding DIBs" mode), `<2 = 1` (get_dib_ptr command), `<4 = DInfoDevNum` (the driver number). `jsl $01FC00` — the GS/OS device dispatcher — which returns a DIB pointer at `<$20`. Read `device_id` from DIB offset `$34` (`ldy #$0034 / lda [$20],y`) into `DeviceID`. **Unwind:** pop `STATEREG` back to `$E0C068`, `pld` the caller's Direct register. **Release:** re-read `$E100BE` and clear ONLY bit15 via `asl a / lsr a` (the in-source equivalent of the commented-out `and #$7fff`), a read-modify-write that preserves whatever the low 15 bits now hold, then write back. `rts`. The whole release/restore tail runs only on the acquired path; the busy-bail exits before any state is touched.

## DATA MODEL
- `$E100BE`: the GS/OS busy word. bit15 = GS/OS-busy / DP-in-use. Used here as a 1-bit test-and-set mutex (SET on acquire, cleared on release); elsewhere in the same file it is only read-tested (`bpl`/`bmi`).
- `$BD00`: the hard-coded base of the GS/OS direct page, borrowed via `tcd` for the duration.
- `$01FC00`: the GS/OS device-dispatcher entry vector (device number 0 = special "finding DIBs" mode).
- Dispatcher param block (in the borrowed DP): `<0` device# (0), `<2` command (1 = get_dib_ptr), `<4` driver number; on return `<$20` = DIB pointer.
- DIB offset `$34` = `device_id`.
- `STATEREG` `$E0C068` + LC-bank switch `$E0C08B`: memory config saved, flipped, and restored around the call.
- `DeviceID`: 16-bit output var (0 = not obtained / treated as offline/unknown by the caller).

## INVARIANTS
- TEST-AND-SET MUTEX, NON-BLOCKING: acquire = read `$E100BE`, bail if bit15 already set, else set it; the routine never waits or spins — a busy OS returns `DeviceID = 0`, not a stall. The busy flag is repurposed from a read-only status query into an actual held lock. [channel: side-effect]
- DP BORROW IS STACK-BRACKETED: the caller's Direct register is `phd`-saved before `tcd #$BD00` and `pld`-restored before return, so commandeering the GS/OS direct page is invisible to the caller. [channel: internal]
- MEMORY CONFIG SAVED/RESTORED: `STATEREG` is pushed and the LC bank is switched only inside the critical section, then `STATEREG` is popped back — the caller's shadow/LC configuration is byte-identical on exit. [channel: HW-bus]
- DIRECT-DISPATCHER SHORTCUT: the public `DInfo` GS/OS call (which performs real device access, too slow to do here) is bypassed by hand-building a get_dib_ptr block and calling `$01FC00`, then reading `device_id` straight from DIB+`$34`. [channel: internal]
- RELEASE PRESERVES THE LOW 15 BITS: unlock is a read-modify-write clearing only bit15 (`asl a / lsr a` ≡ `and #$7fff`), never a blind store, so any busy-word state the dispatcher left behind is retained. [channel: side-effect]
- BALANCED ONLY ON THE ACQUIRED PATH: the `STATEREG` pop, `pld`, and bit15 clear run ONLY after a successful acquire; the busy-bail branches to `rts` before any register/config/flag is touched, so that path has nothing to undo. [channel: internal]

## IMPROVEMENT
none

## EVIDENCE
WindMgr/NewCalls.asm, `@GetDeviceID` proc (self-described "skanky"; the `DeviceID` var is even commented `dev_id from skanky @GetDeviceID`). Acquire: `lda >$e100be / bmi @osBusy / ora #$8000 / sta >$e100be`. DP borrow: `phd / lda #$bd00 / tcd`. Config bracket: `lda >$e0c068 / pha … lda >$e0c08b` (twice) `… pla / sta >$e0c068`. Param block + call: `lda DInfoDevNum / sta <4 / stz <0 / stz <2 / inc <2 / jsl $01fc00`. Result: `ldy #$0034 / lda [$20],y / sta DeviceID`. Release: `lda >$e100be / asl a / lsr a / sta >$e100be` (with `;;; and #$7fff` left in source as the documented equivalent). The header comment states "$E100BE bit 15 is the GS/OS busy flag… I check the bit & then keep it set while I'm doing the work" and "$01FC00 is the device dispatcher. DevNum = 0 does special stuff, like finding DIBs." Caller contract (the DInfo-status routine): `jsr @GetDeviceID / lda DeviceID / beq @returnStat` (0 → treat as offline). Cross-check that bit15 is the GS/OS-busy flag: the update-region routine in the same file reads it read-only as `lda >$e100be / bpl @notBusy`. Source-line-verified against the CR-terminated original (labels trusted over drifting line numbers).

## PROVENANCE
GS/OS 6.0.1 Window Manager (GSToolbox/WindMgr/NewCalls.asm, `@GetDeviceID`). Apple 1988-92. occ. 1 (NEW; PASS-2 Toolbox DEPTH re-walk 2026-07-07; the sparse first pass missed this manager-borrows-kernel-state trick). Note the source is Apple's own dev variant layered atop released 6.0.1 — trust the source, not byte-identity. Cross-refs: `prim.system.app_context_callback` (the other DP/bank-swap-for-a-scoped-call pattern in the same manager), the GS/OS device dispatcher `$01FC00` (Reserved-region collision audit: the `$01FC00` dispatch vectors).
