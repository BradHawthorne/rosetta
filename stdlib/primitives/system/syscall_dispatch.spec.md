# prim.system.syscall_dispatch — CANONICAL SPEC (GS/OS class-1 trap front door + call-class typing + FST bounce)

**CANONICAL PRIMITIVE:** `prim.system.syscall_dispatch`
**TAGS:** `{level: manager, form: spec-only}`  **DOMAIN:** `system/`

> Source-input distillation of the GS/OS 6.0.1 System Call Manager ("SCuM").
> Owned-redrawn, never byte-copied.

## ALGORITHM (language-neutral)

The System Call Manager is the single front door for every GS/OS application/system call. A call arrives by one of two ABIs: a stack-based dispatch (a JSL to the dispatch vector with the call number + a pointer to a caller-owned parameter block) or an INLINE form (the call number and an embedded param-block pointer follow the call site; the manager fixes the return address up past the embedded operands). The manager then:
1. VALIDATES the call number against the implemented set (range-check; out-of-range -> a defined 'unimplemented call' error, carry set).
2. CLASSIFIES the call into a small set of TYPES (here type 0..7). The type encodes how the call is serviced: handled wholly by the manager (prefix/refnum housekeeping), routed to the device layer, or BOUNCED to a File System Translator. The type, not the call number, selects the service path.
3. For path-bearing calls, BOUNCES: parse the leading path to discover which mounted volume (hence which FST) owns it, then re-dispatch into that FST's entry table (see `prim.io.fst_module` / `prim.io.call_dispatch`). The manager POST-PROCESSES the FST's returned error to PRIORITIZE it (a more-specific error supersedes a generic one) before returning.
4. RESTORES the caller ABI on exit (callee-pops for the stack form; return-address fixup for the inline form), returning A=errcode + carry.

## DATA MODEL

- call number (16-bit) + a per-class implemented-call ceiling.
- the TYPE table: call-number -> service-type (0..7).
- the parameter block: a caller-owned class-1 record (pCount-prefixed; read/written by documented offset, never reordered).
- the prioritized error: the final errcode is the most-specific of (manager parse error, FST error).

## INVARIANTS

- The caller's parameter block is NOT mutated by the manager except documented result fields (1991 do_type_7 fix).
- A NULL result-buffer pointer is TOLERATED on every result-buffer call (post-4.00d2 relaxation).
- Dispatch is by call CLASS/TYPE, not raw call number: adding a call means assigning its type (additive).
- Error PRIORITIZATION is deterministic: the same call+path yields the same final errcode regardless of which layer first detected the fault.

## EVIDENCE

Distilled from SCM's do_type_0..do_type_7 entry set, the inline-vs-stack ABI fixup, the pathname 'bouncing' post-processing (4.00d3..d13 change log: do_type_7 reqFileSysID, error $65, the leading-digit prefix heuristic), and the NULL-result-buffer relaxation (4.00d2). Correctness argued from the by-type + pblock-immutability invariants.

## PROVENANCE

GS/OS 6.0.1 System Call Manager — Mike Askins, Jim Jatczynski, Bryan Atsatt, Cary Farrier, Greg Branche (GAB), Dave Lyons. (c) 1987-93 Apple Computer, Inc. Source-input distillation; no Apple code copied.

## IMPL (LAYER 2) — ON DEMAND

spec-only first (the trap-front-door behavior contract; an impl is filled when the SCM front door is owned — a system-wide blast radius).
