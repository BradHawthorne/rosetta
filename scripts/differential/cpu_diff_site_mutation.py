"""Mutation-test every DBR (or PBR) bank term in sim.c against the CPU differential.

Ledger LOOPA-06 (audit A15/A16).  lib65816 forms effective addresses in several
parallel places, so a vector per addressing mode does not reach every code path.
For each site, replace the bank term with 0 in a scratch copy of sim.c, build
ros_side against it, and compare its output with the UNMUTATED build's.  A site
whose mutation changes no vector is not covered.  The reference output
(gsq.txt, which a normal run_cpu_differential.py run records in its work
directory) is used only to refuse a vacuous comparison: a lib65816 mutation
cannot change it.  Needs gcc on PATH; builds serially.  Exit 1 if any site is
uncovered.

usage: cpu_diff_site_mutation.py <repo> <gsq.txt> <scratch-dir> [dbr|pbr]
"""
import os
import re
import subprocess
import sys

repo, gsq_exe, work = sys.argv[1:4]
reg = sys.argv[4] if len(sys.argv) > 4 else "dbr"
os.makedirs(work, exist_ok=True)
lib = os.path.join(repo, "libs", "lib65816")
srcs = [f for f in os.listdir(os.path.join(lib, "src")) if f.endswith(".c")]
sim_path = os.path.join(lib, "src", "sim.c")
sim = open(sim_path, encoding="utf-8").read().split("\n")

ref = (open(gsq_exe).read().splitlines() if gsq_exe.endswith(".txt") else
       subprocess.run([gsq_exe], capture_output=True, text=True, cwd=work).stdout.splitlines())
assert len(ref) > 100, f"reference produced {len(ref)} lines: refusing a vacuous comparison"
pat = re.compile(r"\(\(uint32_t\)ctx->regs\.%s << 16\)|\(ctx->regs\.%s << 16\)" % (reg, reg))
sites = [i for i, l in enumerate(sim) if pat.search(l)]


def case_of(i):
    labels = []
    for j in range(i, max(0, i - 400), -1):
        m = re.findall(r"case (0x[0-9A-Fa-f]{2}):", sim[j])
        if m:
            labels = m + labels
            k = j - 1
            while k >= 0 and re.search(r"^\s*case 0x", sim[k]):
                labels = re.findall(r"case (0x[0-9A-Fa-f]{2}):", sim[k]) + labels
                k -= 1
            return ",".join(labels)
        if re.match(r"^static .*\(", sim[j]):
            return "fn " + sim[j].split("(")[0].split()[-1]
    return "?"


inc = ["-I" + os.path.join(lib, "include"), "-I" + os.path.join(repo, "platform", "include"),
       "-I" + os.path.join(lib, "tests", "differential")]
others = [os.path.join(lib, "src", f) for f in srcs if f != "sim.c"]
base_objs = []
for f in others:
    o = os.path.join(work, os.path.basename(f) + ".o")
    if not os.path.exists(o):
        subprocess.run(["gcc", "-O1", "-c", f, "-o", o, *inc], check=True)
    base_objs.append(o)

uncovered = []
baseline = None
for i in [None] + sites:
    mut = list(sim)
    if i is not None:
        mut[i] = pat.sub("0", mut[i], count=1)
    mp = os.path.join(work, "sim_mut.c")
    open(mp, "w", encoding="utf-8").write("\n".join(mut))
    exe = os.path.join(work, "ros_mut.exe")
    r = subprocess.run(["gcc", "-O1", *inc, "-I" + os.path.join(lib, "src"),
                        os.path.join(lib, "tests", "differential", "ros_side.c"), mp, *base_objs,
                        "-o", exe], capture_output=True, text=True)
    if r.returncode:
        print(f"line {i+1}: build failed: {r.stderr[:200]}")
        continue
    out = subprocess.run([exe], capture_output=True, text=True, cwd=work).stdout.splitlines()
    assert len(out) == len(ref), (len(out), len(ref))
    # Count only vectors whose OUTPUT changes relative to the unmutated build
    # (some differ from the reference already: stop policy, fork A12).
    if i is None:
        baseline = out
        print(f"baseline: {sum(a != b for a, b in zip(out, ref))} vectors differ from the reference")
        continue
    new = [a.split("  ")[0] for a, b in zip(out, baseline) if a != b]
    tag = case_of(i)
    print(f"line {i+1:5d} [{tag}]: {len(new)} vector(s) turn red" + (" -- UNCOVERED" if not new else f" e.g. {new[0].strip()}"))
    if not new:
        uncovered.append((i + 1, tag, sim[i].strip()))
print(f"\n{len(sites)} {reg.upper()} sites, {len(uncovered)} uncovered")
for u in uncovered:
    print("  ", u)
sys.exit(1 if uncovered else 0)
