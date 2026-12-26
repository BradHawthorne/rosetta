#!/usr/bin/env python3
"""The ORCA compatibility layer must agree with our own fact table.  ORCA-01.

`stdlib/orca-compat/M16.*` lets ORCA-dialect source assemble without ORCA's
`AInclude/` installed. Tool macros use the fixed calling sequence:

    a tool macro IS  ldx #<call number>  /  jsl $E10000

Direct entry points, inline parameter-block calls and debugger NAME markers
have separate contracts. This checks the recognized forms and compares every
available call number against `data/sigdb.tsv`.

**This gate needs no licensed tree**, which is the point. The corpus gates that
prove the layer end-to-end -- assembling real GS/OS modules against it and
requiring byte-identical output -- cannot run without `GSOS_SRC`, so on hosted
CI they skip (ledger TST-14). This one runs anywhere and catches the failure
modes that matter for a generated file:

  * a macro whose call number contradicts `sigdb.tsv` -- the layer and the fact
    table cannot both be right, and source assembled against a wrong number
    calls the wrong tool with no diagnostic;
  * a dispatcher address that is not a known entry point, or a single file
    mixing two of them;
  * a macro name defined twice with different numbers;
  * an empty or truncated file, which would make every `MCOPY` silently resolve
    to nothing.

A macro absent from `sigdb.tsv` is reported but NOT failed: the table is a
signature database and does not claim to be exhaustive over every toolset. The
asymmetry is deliberate -- disagreement is a defect, absence is a gap.
"""
from __future__ import annotations

import argparse
import os
import re
import sys

# Known dispatch entry points.  $E10000 is the Tool Dispatcher; $E10220 is
# HyperCard's XCMD callback entry, which `M16.HYPERXCMD` legitimately uses.
# This gate originally asserted $E10000 universally and failed the layer on 12
# HyperCard macros -- the generator had faithfully reproduced the real address
# and the CHECK was wrong.  Kept as an allow-list rather than dropped: a macro
# dispatching somewhere unknown is still worth flagging, and a per-file
# consistency check catches a value corrupted in generation.
DISPATCHERS = {0xE10000: "Tool Dispatcher",
               0xE10220: "HyperCard XCMD callback"}
MACRO = re.compile(
    r"^\s*MACRO\s*$\s*^&\w+\s+(_\w+)\s*$\s*^&\w+\s+ldx\s+#\$([0-9A-Fa-f]+)\s*$"
    r"\s*^\s*jsl\s+\$([0-9A-Fa-f]+)\s*$", re.M)
INLINE = re.compile(
    r"^\s*MACRO\s*$\s*^&\w+\s+(_\w+)\s+&params\s*$"
    r"\s*^&\w+\s+jsl\s+\$([0-9A-Fa-f]+)\s*$"
    r"\s*^\s*dc\s+i2'\$([0-9A-Fa-f]+)'\s*$"
    r"\s*^\s*dc\s+i4'&params'\s*$\s*^\s*MEND\s*$", re.M | re.I)
DIRECT = re.compile(
    r"^\s*MACRO\s*$\s*^&\w+\s+(_\w+)\s*$"
    r"\s*^&\w+\s+jsl\s+\$([0-9A-Fa-f]+)\s*$"
    r"\s*^\s*MEND\s*$", re.M | re.I)
DIRECT_ENTRIES = {"_midiinputpoll": 0xE101B2}
DEBUG = re.compile(
    r"^\s*MACRO\s*$\s*^&lab\s+name\s*$\s*^&lab\s+ANOP\s*$"
    r"\s*^\s*AIF\s+DebugSymbols=0,\.omit\s*$"
    r"\s*^\s*BRL\s+__rosetta_name_end&syscnt\s*$"
    r"\s*^\s*DC\s+I2'\$7771'\s*$\s*^\s*DC\s+I1'L:&lab',C'&lab'\s*$"
    r"\s*^__rosetta_name_end&syscnt\s+ANOP\s*$\s*^\.omit\s*$"
    r"\s*^\s*MEND\s*$", re.M | re.I)


def load_owned(path):
    owned = {}
    with open(path, encoding="utf-8", errors="replace") as fh:
        for line in fh:
            if line.startswith("#") or not line.strip():
                continue
            p = line.rstrip("\n").split("\t")
            if len(p) > 4:
                try:
                    owned[p[4].strip().lower()] = int(p[3], 16)
                except ValueError:
                    pass
    return owned


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--layer", required=True)
    ap.add_argument("--sigdb", required=True)
    args = ap.parse_args()

    if not os.path.isdir(args.layer):
        print("SKIP: no compatibility layer at %s" % args.layer)
        return 0
    owned = load_owned(args.sigdb)
    if not owned:
        print("FAIL: %s yielded no call numbers -- the gate cannot check "
              "anything and a silent pass would be worse than none" % args.sigdb)
        return 1

    seen, problems, absent, total = {}, [], [], 0
    direct_count = inline_count = 0
    debug_count = 0
    per_file = {}
    files = sorted(f for f in os.listdir(args.layer) if f.lower().startswith("m16."))
    if not files:
        print("FAIL: %s contains no M16.* files" % args.layer)
        return 1

    for fn in files:
        text = open(os.path.join(args.layer, fn), encoding="utf-8",
                    errors="replace").read()
        found = MACRO.findall(text)
        inline, direct = INLINE.findall(text), DIRECT.findall(text)
        debug = DEBUG.findall(text) if fn.lower() == "m16.debug" else []
        debug_count += len(debug)
        if not found and not inline and not direct and not debug:
            problems.append("%s defines no macros -- every MCOPY of it would "
                            "resolve to nothing" % fn)
            continue
        declared = len(re.findall(r"^\s*MACRO\s*$", text, re.M))
        if declared != len(found) + len(inline) + len(direct) + len(debug):
            problems.append("%s contains an unrecognized macro body" % fn)
        for name, call_s, disp_s in found:
            total += 1
            call, disp = int(call_s, 16), int(disp_s, 16)
            if disp not in DISPATCHERS:
                problems.append("%s: %s dispatches to $%06X, which is not a "
                                "known entry point (%s)"
                                % (fn, name, disp,
                                   ", ".join("$%06X" % d for d in sorted(DISPATCHERS))))
            per_file.setdefault(fn, set()).add(disp)
            key = name[1:].lower()
            if key in owned and owned[key] != call:
                problems.append("%s: %s is $%04X here and $%04X in sigdb.tsv -- "
                                "both cannot be right, and the wrong one calls "
                                "the wrong tool silently"
                                % (fn, name, call, owned[key]))
            elif key not in owned:
                absent.append(name)
            if name in seen and seen[name] != call:
                problems.append("%s defined twice with different numbers "
                                "($%04X, $%04X)" % (name, seen[name], call))
            seen[name] = call

        for name, disp_s, call_s in inline:
            inline_count += 1
            call, disp = int(call_s, 16), int(disp_s, 16)
            if disp != 0xE100A8 or not 0 <= call <= 0xFFFF:
                problems.append("%s: %s has an invalid inline call contract" % (fn, name))
            key = name[1:].lower()
            if key in owned and owned[key] != call:
                problems.append("%s: %s inline call disagrees with sigdb.tsv" % (fn, name))
            elif key not in owned:
                absent.append(name)
            if name in seen and seen[name] != call:
                problems.append("%s has conflicting call numbers" % name)
            seen[name] = call
        for name, disp_s in direct:
            direct_count += 1
            if DIRECT_ENTRIES.get(name.lower()) != int(disp_s, 16):
                problems.append("%s: %s has an unknown direct entry point" % (fn, name))

    for fn, ds in sorted(per_file.items()):
        if len(ds) > 1:
            problems.append("%s mixes dispatchers %s -- a generated file should "
                            "target one entry point"
                            % (fn, ", ".join("$%06X" % d for d in sorted(ds))))

    print("ORCA compatibility layer")
    print("  files            : %d" % len(files))
    print("  tool macros      : %d" % total)
    print("  inline calls     : %d" % inline_count)
    print("  direct entries   : %d" % direct_count)
    print("  debug markers    : %d" % debug_count)
    print("  agree with sigdb : %d" % (total + inline_count - len(absent) - len(problems)))
    print("  absent from sigdb: %d (reported, not failed)" % len(absent))
    if absent:
        print("     e.g. %s" % ", ".join(sorted(set(absent))[:6]))

    if problems:
        print()
        for p in problems[:12]:
            print("FAIL: " + p)
        return 1
    print()
    for d, nm in sorted(DISPATCHERS.items()):
        n = sum(1 for f, ds in per_file.items() if d in ds)
        if n: print("  via $%06X (%s): %d file(s)" % (d, nm, n))
    print()
    # IP hygiene checks (ROS-7): ensure syntax-compatible labeling, trademark
    # notice presence, and that known verbatim vendor-typo strings do not
    # reappear in data/equates.tsv, stdlib/orca-compat/, or interfaces/owned/orca/.
    repo_root = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))
    ip_errors = []
    for fn in files:
        head = open(os.path.join(args.layer, fn), encoding="utf-8", errors="replace").read(400)
        if "ORCA syntax compatible" not in head:
            ip_errors.append("%s missing 'ORCA syntax compatible' header" % fn)
    banned = (
        "fst handled call, but result is wierd",
        "can't reset error the event manager",
        "laser prep in laser writer incompatible",
        "additional space neeed in the windrec",
        "please use picthepat",
    )
    scan_paths = [
        os.path.join(repo_root, "data", "equates.tsv"),
    ]
    for d in (args.layer, os.path.join(repo_root, "interfaces", "owned", "orca")):
        if os.path.isdir(d):
            for fn in sorted(os.listdir(d)):
                fp = os.path.join(d, fn)
                if os.path.isfile(fp):
                    scan_paths.append(fp)
    for fp in scan_paths:
        if not os.path.isfile(fp):
            continue
        low = open(fp, encoding="utf-8", errors="replace").read().lower()
        for b in banned:
            if b in low:
                ip_errors.append("%s contains banned vendor prose (%s)" % (os.path.relpath(fp, repo_root), b))
    notice_p = os.path.join(repo_root, "NOTICE.md")
    if os.path.isfile(notice_p):
        nt = open(notice_p, encoding="utf-8", errors="replace").read()
        for req in ("ORCA is a trademark", "Apple, APW", "Rosetta is an independent implementation"):
            if req not in nt:
                ip_errors.append("NOTICE.md missing required trademark text: %s" % req)
    if ip_errors:
        print()
        for e in ip_errors[:12]:
            print("FAIL: " + e)
        return 1

    print("PASS: recognized call contracts use known entry points; all call "
          "numbers present in sigdb agree (absent entries remain reported)")
    return 0


if __name__ == "__main__":
    sys.exit(main())
