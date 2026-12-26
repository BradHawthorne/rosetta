#!/usr/bin/env python3
# verify_sigdb.py -- VERIFY step for C-SIGDB. Re-parses data/sigdb.tsv (no compile),
# counts, spot-checks known call numbers, and runs the GetNewID authority proof.
import os, sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)
TSV = os.path.join(ROOT, "data", "sigdb.tsv")

tools = {}   # name -> (toolset, func, callnum, ret, params)
gsos = {}
with open(TSV, encoding="utf-8") as f:
    for line in f:
        if line.startswith("#") or not line.strip():
            continue
        parts = line.rstrip("\n").split("\t")
        kind, toolset, func, callnum, name = parts[0], parts[1], parts[2], parts[3], parts[4]
        ret = parts[5] if len(parts) > 5 else ""
        params = parts[6] if len(parts) > 6 else ""
        if kind == "TOOL":
            tools[name] = (toolset, func, callnum, ret, params)
        else:
            gsos[name] = (callnum,)

print("=== COUNTS (re-parsed from sigdb.tsv) ===")
print("  toolbox functions : %d" % len(tools))
print("  gsos class-1 calls: %d" % len(gsos))
print("  distinct toolsets : %d" % len(set(v[0] for v in tools.values())))

print("\n=== SPOT-CHECKS (callnum 0xFFTT; toolset=lo8, func=hi8) ===")
expect = {
    "NewWindow":  "0x090E",
    "TaskMaster": "0x1D0E",
    "MMStartUp":  "0x0202",
    "NewHandle":  "0x0902",
    "DrawString": "0xA504",
    "NewControl": "0x0910",
    "PaintRect":  "0x5404",
}
ok = True
for name, want in expect.items():
    got = tools.get(name, (None,)*3)[2]
    status = "OK" if got == want else "MISMATCH"
    if got != want:
        ok = False
    print("  %-12s want %s got %s  [%s]" % (name, want, got, status))

# GS/OS spot-check
print("\n=== GS/OS SPOT-CHECKS (class-1 0x20NN, dispatcher $E100A8) ===")
gsexpect = {"CreateGS": "0x2001", "OpenGS": "0x2010"}
for name, want in gsexpect.items():
    got = gsos.get(name, (None,))[0]
    status = "OK" if got == want else "MISMATCH"
    if got != want:
        ok = False
    print("  %-12s want %s got %s  [%s]" % (name, want, got, status))

print("\n=== GETNEWID AUTHORITY PROOF (pain #1) ===")
gn = tools.get("GetNewID")
gt = tools.get("GetTick")
print("  Authoritative DB (from ORCACDefs/misctool.h):")
print("    GetNewID  callnum=%s  toolset=%s (Misc Tool Set $03)  func=%s" % (gn[2], gn[0], gn[1]))
print("    GetTick   callnum=%s  toolset=%s  func=%s" % (gt[2], gt[0], gt[1]))
print("  Mis-numbered stdlib (design/rosetta-toolbox-macro-audit.md:40):")
print("    shipped GetNewID as $1C03  (the M0 bug; corrected to $2003)")
print("  PROOF: authoritative GetNewID=%s != stdlib-bug $1C03; and GetNewID(%s) != GetTick(%s)."
      % (gn[2], gn[2], gt[2]))
gn_ok = (gn[2] == "0x2003" and gt[2] == "0x2503")
print("    [%s]" % ("OK" if gn_ok else "MISMATCH"))

print("\n=== VERDICT: %s ===" % ("ALL GREEN" if (ok and gn_ok) else "FAILURES PRESENT"))
sys.exit(0 if (ok and gn_ok) else 1)
