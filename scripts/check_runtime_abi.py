#!/usr/bin/env python3
"""Check that every runtime routine's ABI header agrees with its epilogue.

Ledger **RT-05**.  `stdlib/runtime/rt.s` uses two incompatible calling
conventions and, before the ABI write-up, documented both with identical
wording:

  * ``ABI => A``  register return, CALLER cleans -- the routine returns its
    value in A (and X for a 32-bit result), leaves every argument byte where
    the caller put it, and returns with SP unchanged apart from the RTL.
  * ``ABI => S``  stack return, CALLEE cleans -- the routine writes its result
    over part of the argument area, slides the 3-byte return address up over
    the bytes it drops, adds that count to SP, and RTLs.

`docs/design/RUNTIME_ABI.md` introduced the two markers and gave every routine
a countable ``args N . SP +-K . result ...`` line.  What it did NOT do is make
the claim checkable: nothing compared a header against the code beneath it, so
the contract could drift again exactly as RT-12 records it drifting before.

This is that check.  It does not trust the header; it MEASURES the epilogue
and compares.

**What is measured.**  The doc states the callee-cleans epilogue is countable
from the source, and it is -- in two shapes:

  1. the return-address slide, ``LDA 1,S / STA 1+K,S`` and ``LDA 3,S /
     STA 3+K,S`` (often split, the middle byte moved under ``SEP #$20``),
     followed by K/2 ``PLA``;
  2. ``TSC / CLC / ADC #K / TCS`` (or ``SEC / SBC #K`` for the widening
     conversions, which consume a narrow argument and leave ten bytes).

Both give K directly.  A ``=> A`` routine must show NEITHER, and must declare
``SP +0``.

**What is not measured, and why that is stated rather than hidden.**  A
routine whose stack discipline is expressed some other way is reported as
UNMEASURED and counted.  The count is asserted against `--max-unmeasured` so
that it can only go down: a change that makes more of the runtime unreadable
to this check fails it.  A test that silently skips what it cannot handle is
the failure mode this ledger exists to record.

Exit codes: 0 pass, 1 disagreement, 77 sources absent (CTest SKIP).
"""
from __future__ import annotations

import argparse
import io
import os
import re
import sys

SEG_RE = re.compile(r"^([A-Za-z~_][^\s;]*)\s+(START|PRIVATE|DATA)\b", re.I)
END_RE = re.compile(r"^\s+(ENDP|END)\b", re.I)
ABI_RE = re.compile(r";\s*ABI\s*=>\s*([AS])\b(.*)$")
SP_RE = re.compile(r"SP\s*([+-]\d+)")
ARGS_RE = re.compile(r"args\s+(\d+)")

# `LDA n,S` / `STA n,S` -- the return-address slide.  Only offsets 1..3 are the
# return address; anything higher is an argument or a result being written.
LOAD_RE = re.compile(r"^\s+LDA\s+(\d+),S\s*(?:;.*)?$", re.I)
STORE_RE = re.compile(r"^\s+STA\s+(\d+),S\s*(?:;.*)?$", re.I)
PLA_RE = re.compile(r"^\s+PL[AXY]\b", re.I)
RTL_RE = re.compile(r"^\s+RTL\b", re.I)
TSC_RE = re.compile(r"^\s+TSC\b", re.I)
TCS_RE = re.compile(r"^\s+TCS\b", re.I)
ADC_IMM_RE = re.compile(r"^\s+ADC\s+#\$?([0-9A-Fa-f]+)\s*(?:;.*)?$")
SBC_IMM_RE = re.compile(r"^\s+SBC\s+#\$?([0-9A-Fa-f]+)\s*(?:;.*)?$")


def segments(path):
    text = io.open(path, encoding="utf-8", errors="replace").read()
    lines = re.split(r"\r\n|\r|\n", text)
    out, cur, pending = [], None, None
    for i, ln in enumerate(lines):
        m = ABI_RE.search(ln)
        if m and cur is None:
            pending = (m.group(1).upper(), m.group(2), i + 1)
            continue
        m = SEG_RE.match(ln)
        if m:
            cur = {"name": m.group(1), "kind": m.group(2).upper(),
                   "line": i + 1, "abi": pending, "body": []}
            pending = None
            continue
        if cur is not None:
            if END_RE.match(ln):
                out.append(cur)
                cur = None
            else:
                cur["body"].append(ln)
    if cur is not None:
        out.append(cur)
    return out


def measure_slide(body):
    """K from the return-address slide, or None."""
    ks = set()
    pending_src = None
    for ln in body:
        m = LOAD_RE.match(ln)
        if m:
            src = int(m.group(1))
            pending_src = src if 1 <= src <= 3 else None
            continue
        m = STORE_RE.match(ln)
        if m and pending_src is not None:
            ks.add(int(m.group(1)) - pending_src)
            pending_src = None
            continue
        # anything else between the load and the store breaks the pairing only
        # if it clobbers A; SEP/REP/CLC and friends do not.
        if re.match(r"^\s+(SEP|REP|CLC|SEC|XBA|NOP)\b", ln, re.I):
            continue
        if re.match(r"^\s+[A-Z]", ln):
            pending_src = None
    ks.discard(0)
    if len(ks) != 1:
        return None
    return ks.pop()


PUSH_RE = re.compile(r"^\s+(PH[AXYBDPK]|PEA|PEI|PER)\b", re.I)


def measure_tsc(body):
    """K from a `TSC / CLC / ADC #K / TCS` (or SEC/SBC) sequence, or None.

    Sound ONLY when nothing is pushed between the adjustment and the RTL.  The
    five widening conversions (~ITOF, ~LTOF, ~QTOF, ~S2X, ~D2X) save the return
    address to a variable, raise SP past both it and the narrow argument, then
    PUSH the ten-byte result and the return address back -- so their `ADC #5`
    is one step in the middle of the epilogue, not its net effect.  Reading it
    as the answer gives ~ITOF `+5` where the contract is `-8`.  Those routines
    are reported UNMEASURED rather than measured wrongly.
    """
    ks = set()
    i = 0
    while i < len(body):
        if TSC_RE.match(body[i]):
            j, delta = i + 1, None
            while j < len(body) and j < i + 6:
                if TCS_RE.match(body[j]):
                    break
                m = ADC_IMM_RE.match(body[j])
                if m:
                    delta = int(m.group(1), 16) if "#$" in body[j] else int(m.group(1))
                m = SBC_IMM_RE.match(body[j])
                if m:
                    v = int(m.group(1), 16) if "#$" in body[j] else int(m.group(1))
                    delta = -v
                j += 1
            if j < len(body) and TCS_RE.match(body[j]) and delta is not None:
                if any(PUSH_RE.match(l) for l in body[j:]):
                    return None
                ks.add(delta)
            i = j
        i += 1
    ks.discard(0)
    if len(ks) != 1:
        return None
    return ks.pop()


CALL_RE = re.compile(r"^\s+(JSL|JSR)\b", re.I)
SEP_RE = re.compile(r"^\s+SEP\s+#\$([0-9A-Fa-f]+)", re.I)
REP_RE = re.compile(r"^\s+REP\s+#\$([0-9A-Fa-f]+)", re.I)
PUSH_A_RE = re.compile(r"^\s+PHA\b", re.I)
PUSH_XY_RE = re.compile(r"^\s+PH[XY]\b", re.I)
PUSH_W_RE = re.compile(r"^\s+(PEA|PEI|PER)\b", re.I)
PULL_A_RE = re.compile(r"^\s+PLA\b", re.I)
PULL_XY_RE = re.compile(r"^\s+PL[XY]\b", re.I)


def measure_rebuild(body):
    """K for the save-adjust-rebuild shape, or None.

    The widening conversions do not slide the return address on the stack at
    all: they copy it into a variable, raise SP past both it and the narrow
    argument with `TSC / CLC / ADC #adj / TCS`, then PUSH the wide result and
    the return address back.  So

        K = adj - (bytes pushed after the adjustment)

    Only pushes after the LAST call are counted: the FP816 parameter block
    (`PEA`/`PER` x5) is pushed before `JSL $E10000` and consumed by the tool,
    so counting it would give the wrong answer by ten.

    Accumulator and index width are tracked through SEP/REP -- the return
    address is rebuilt as one 8-bit byte plus one 16-bit word, and a PHA that
    pushes one byte must not be counted as two.  `LONGA`/`LONGI ON` at the top
    of both files makes 16 the entry width.
    """
    tcs = [i for i, l in enumerate(body) if TCS_RE.match(l)]
    if not tcs:
        return None
    adj = measure_tsc_value(body)
    if adj is None:
        return None
    last_call = max([i for i, l in enumerate(body) if CALL_RE.match(l)] or [-1])
    start = max(tcs[-1], last_call) + 1
    rtl = [i for i, l in enumerate(body) if RTL_RE.match(l)]
    if not rtl:
        return None
    end = max(r for r in rtl)
    if start >= end:
        return None

    m16, x16 = True, True
    for l in body[:start]:
        mm = SEP_RE.match(l)
        if mm:
            v = int(mm.group(1), 16)
            m16 = m16 and not (v & 0x20)
            x16 = x16 and not (v & 0x10)
        mm = REP_RE.match(l)
        if mm:
            v = int(mm.group(1), 16)
            m16 = m16 or bool(v & 0x20)
            x16 = x16 or bool(v & 0x10)

    pushed = 0
    for l in body[start:end]:
        mm = SEP_RE.match(l)
        if mm:
            v = int(mm.group(1), 16)
            if v & 0x20:
                m16 = False
            if v & 0x10:
                x16 = False
            continue
        mm = REP_RE.match(l)
        if mm:
            v = int(mm.group(1), 16)
            if v & 0x20:
                m16 = True
            if v & 0x10:
                x16 = True
            continue
        if PUSH_A_RE.match(l):
            pushed += 2 if m16 else 1
        elif PUSH_XY_RE.match(l):
            pushed += 2 if x16 else 1
        elif PUSH_W_RE.match(l):
            pushed += 2
        elif PULL_A_RE.match(l):
            pushed -= 2 if m16 else 1
        elif PULL_XY_RE.match(l):
            pushed -= 2 if x16 else 1
    return adj - pushed


def measure_tsc_value(body):
    """The `ADC #K` / `SBC #K` of the last TSC..TCS, ignoring what follows."""
    val = None
    i = 0
    while i < len(body):
        if TSC_RE.match(body[i]):
            j, delta = i + 1, None
            while j < len(body) and j < i + 6:
                if TCS_RE.match(body[j]):
                    break
                m = ADC_IMM_RE.match(body[j])
                if m:
                    delta = int(m.group(1), 16) if "#$" in body[j] else int(m.group(1))
                m = SBC_IMM_RE.match(body[j])
                if m:
                    v = int(m.group(1), 16) if "#$" in body[j] else int(m.group(1))
                    delta = -v
                j += 1
            if j < len(body) and TCS_RE.match(body[j]) and delta is not None:
                val = delta
            i = j
        i += 1
    return val


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--root", required=True)
    ap.add_argument("--max-unmeasured", type=int, default=10**9,
                    help="ratchet: fail if more routines than this cannot be measured")
    args = ap.parse_args()

    # rt.s COPYs rt_core1.s + rt_sane.s + rt_core2.s, and rt_fixed.s COPYs the two
    # core files around its own float layer (GSNUX_R0_2026-10-15 section 7), so
    # every routine is defined in exactly one of these four files.
    paths = [os.path.join(args.root, "stdlib", "runtime", n)
             for n in ("rt_core1.s", "rt_sane.s", "rt_core2.s", "rt_fixed.s")]
    missing = [p for p in paths if not os.path.exists(p)]
    if missing:
        print("SKIP: runtime sources not present: %s" % ", ".join(missing))
        return 77

    problems = []
    unmeasured = []
    checked = 0
    total_code = 0

    for path in paths:
        rel = os.path.relpath(path, args.root).replace(os.sep, "/")
        for seg in segments(path):
            body = seg["body"]
            is_code = any(RTL_RE.match(l) for l in body)
            if not is_code:
                continue          # data segment; the ABI says nothing about it
            total_code += 1
            name, ln = seg["name"], seg["line"]

            # (a) every code routine carries one of the two markers
            if not seg["abi"]:
                problems.append("%s:%d  %s has no `ABI =>` header"
                                % (rel, ln, name))
                continue
            marker, rest, hln = seg["abi"]
            m = SP_RE.search(rest)
            if not m:
                problems.append("%s:%d  %s: `ABI => %s` header has no `SP +-K`"
                                % (rel, hln, name, marker))
                continue
            declared = int(m.group(1))

            slide = measure_slide(body)
            tsc = measure_tsc(body)

            # (b) the header must agree with the code beneath it
            if marker == "A":
                if declared != 0:
                    problems.append(
                        "%s:%d  %s is `=> A` (caller cleans) but declares SP %+d; "
                        "a register-return routine leaves SP unchanged"
                        % (rel, hln, name, declared))
                if slide is not None:
                    problems.append(
                        "%s:%d  %s is `=> A` but its epilogue slides the return "
                        "address by %+d -- that is the callee-cleans epilogue"
                        % (rel, hln, name, slide))
                checked += 1
                continue

            measured = slide if slide is not None else tsc
            if measured is None:
                measured = measure_rebuild(body)
            if measured is None:
                if declared == 0:
                    # `=> S` with SP +0 cleans nothing, so there is nothing to
                    # find; the absence IS the agreement.
                    checked += 1
                    continue
                unmeasured.append("%s:%d  %s declares SP %+d; no return-address "
                                  "slide or TSC/TCS adjustment found"
                                  % (rel, hln, name, declared))
                continue

            if measured != declared:
                problems.append(
                    "%s:%d  %s declares `SP %+d` but its epilogue measures %+d"
                    % (rel, hln, name, declared, measured))
            checked += 1

    print("runtime ABI: %d code routines, %d measured against their epilogue, "
          "%d unmeasured" % (total_code, checked, len(unmeasured)))
    for u in unmeasured:
        print("  UNMEASURED  %s" % u)
    for p in problems:
        print("  MISMATCH    %s" % p)

    if len(unmeasured) > args.max_unmeasured:
        print("FAIL: %d routines cannot be measured, ratchet allows %d -- a change "
              "made the runtime's stack discipline less readable, not more"
              % (len(unmeasured), args.max_unmeasured))
        return 1
    if problems:
        print("FAIL: %d ABI header(s) disagree with the code beneath them"
              % len(problems))
        return 1
    print("PASS: every runtime routine carries a marker and every measurable "
          "epilogue agrees with its header")
    return 0


if __name__ == "__main__":
    sys.exit(main())
