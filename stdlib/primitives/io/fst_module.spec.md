# prim.io.fst_module — CANONICAL SPEC (the GS/OS FST module contract: header + dispatch + lifecycle)

**CANONICAL PRIMITIVE:** `prim.io.fst_module`
**TAGS:** `{level: manager, form: spec-only}`  (FST module shape; impl on demand)
**DOMAIN:** `io/`

> **Source-input distillation** of the AppleShare FST `Header.aii` (GS/OS 6.0.1) — the *module
> contract* every GS/OS File System Translator implements. Re-authored, never byte-copied.

---

## ALGORITHM (language-neutral)

An FST is a **loadable module** GS/OS calls through a fixed contract. The module is four parts:

**(1) The FST header (the registration record).** A constant block GS/OS reads when it loads the FST:
a magic tag ('FST '), the two entry-point addresses (application calls + system calls), the **FST-ID**
(the unique file-system identifier — the number that routes a volume to this FST), an **attributes** word
(block-vs-character FST, case sensitivity, format capability), a **version**, the FS block size, and the
volume/file size limits. Plus human strings (the FS name shown at format/boot, a credit line). GS/OS uses
the header to register the FST and to pick it for a matching volume.

**(2) The dispatch tables.** Two `dc.w handler` tables — one for **application calls** (Create, Open, Read,
GetFileInfo, JudgeName, …, indexed by GS/OS call number) and one for **system calls** (startup, shutdown,
remove-VCR, deferred-flush). Each entry point range-checks the call number and indirect-jumps through its
table (see `prim.io.call_dispatch`); every GS/OS call the FST does not implement points at a shared
*bad-call-number* handler, so the table is a total map over the call space. The entry convention passes the
call number × 2 in X and the class × 2 in Y.

**(3) The lifecycle (startup / shutdown).** **startup** captures the system I/O buffer + completion-return
address, **probes for required drivers** (see `prim.io.device_probe`), installs any interrupt/timer vector
the FST needs (here a "quarter-second" timer handler stuffed into a vector under interrupts-off), starts the
memory manager user-ID, and — on a COLD start only — initializes defaults (a WARM start preserves them).
**shutdown** is the mirror: on a cold shutdown it un-installs the vector it stuffed (writing a bare
return-long over the vector under interrupts-off); a warm shutdown leaves it. This **cold-vs-warm**
asymmetry is the standing rule — install/init once, preserve across warm cycles.

**(4) The completion thunk.** A self-modifying jump (`go_comp`) patched at startup with the GS/OS
completion-return address, so asynchronous/queued operations return through the right place.

## DATA MODEL

- **header** — {'FST ' tag, app-entry, sys-entry, fst-id, attributes, version, block-size, max/min vol
  size, max file size, FS-name string, credit string}.
- **cmd_tbl / sys_tbl** — word arrays of handler addresses, one slot per call number; `max_cmd`/`max_sys`
  = the byte extents for the bounds check.
- **lifecycle state** — system I/O buffer pointer, GS/OS DP address, memory user-ID, the installed vector,
  the cold/warm flag, the patched completion-return.

## INVARIANTS

- **The header is the registration truth** — the FST-ID routes volumes to this FST; the attributes word
  declares its kind; GS/OS picks the FST from these fields, so they must be correct and constant.
- **Dispatch is total + bounded** — every call number in range maps to a handler or the shared
  bad-call-number handler; an out-of-range number cannot wild-jump (the `prim.io.call_dispatch` guard).
- **Cold initializes, warm preserves** — defaults and vector installs happen on cold start; a warm cycle
  must NOT re-init or double-install (the asymmetry is load-bearing — the original gates every default on
  the warm/cold flag).
- **Vector edits are interrupt-safe** — installing/removing the timer vector is bracketed by save/disable
  and restore of the interrupt state.
- **Driver dependency is checked at startup** — if a required transport driver is absent (and not the
  documented network-boot exception), the FST declines to install so GS/OS unloads it.

## EVIDENCE

Distilled from `Header.aii`: the `dc.b 'FST '` header with app/sys entries, fst-id, attributes, version,
sizes and the credit string; `cmd_tbl`/`sys_tbl` as `dc.w` arrays with `max_cmd`/`max_sys`; `app_entry`'s
`cpx #max_cmd+1 / bge cmd_err / jmp (cmd_tbl-2,x)` with the entry convention (X = call#×2, Y = class#×2);
`startup`'s driver probe + QtrHandler vector stuff (interrupts off) + cold-only default init gated on
`warm_cold_flag`; `shutdown`'s mirror vector removal; and the self-modifying `go_comp` completion thunk.
Correctness argued from the total-dispatch + cold-init/warm-preserve + interrupt-safe-vector invariants.

## PROVENANCE

GS/OS 6.0.1 AppleShare FST `Header.aii` (`header`/`cmd_tbl`/`app_entry`/`startup`/`shutdown`/`go_comp`) —
**Mark Day (MSD)**, with thanks to **Rob Turner** (FST structure + source examples), 6.0.1 maintenance
**David A. Lyons (DAL)** and **(SS)** (final version bump). Source-input distillation; no Apple code copied.

## IMPL (LAYER 2) — ON DEMAND

- **`c`:** an FST skeleton — the header struct + a dispatch-table generator + a startup/shutdown
  lifecycle scaffold (cold/warm aware) — a natural form for hosting/owning an FST, authored from this SPEC.
- **`asm`:** the header block + the two dispatch macros (`prim.io.call_dispatch`) are the
  GS/OS-native form when an FST is built as a real loadable IIgs module.
