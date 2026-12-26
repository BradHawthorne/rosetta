#!/usr/bin/env python3
"""lineprofile_dual: the per-line profile on two oracles (LOOPX-19, with LOOPX-05).

The same compiled fixture as lineprofile_sim (tools/test_lineprofile.py) is
linked once as a flat binary at $00:2000 with -g, so ONE sidecar (org
$002000, no relocation) serves both runs:

  * sim_runner --profile on the OMF link of the same objects;
  * GSSquared, in a CTRL session (tools/value_dual.py's Fork: zeroed bank 0,
    the image loaded, sim's start registers), with `cov on <image>` and
    `cov counts on` armed, run to sim's stop PC, then `cov counts write`.

Both a2profile-v1 documents go through tools/lineprofile.py with the same
sidecar and assembly.  Per C line, the INSTRUCTION counts must agree exactly
(the fork stops before the wrapper's STP, which is unlined, so C lines are
unaffected).  Cycles are two models -- lib65816's and the emulator's -- and
are reported side by side as witnesses, never gated: where they differ is
where SIM-06's understatement sits, by line.

Control: a cross-wired comparison (the sim profile of the +8 NOP build against
the fork profile of the plain build) must disagree on line 5 and only there.

Skips (77) without GSSquared or the boot image; ROSETTA_REQUIRE_GSSQUARED=1
makes that a failure.  Evidence is kept under --out.
"""
from __future__ import annotations

import json
import os
from pathlib import Path
import re
import shutil
import subprocess
import sys
import tempfile

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
sys.path.insert(0, str(HERE.parent / "scripts" / "differential"))
import value_harness as vh  # noqa: E402  (reads --cc/--as/--ln/--sim)
from value_dual import Fork, LOAD  # noqa: E402
from emulator import CtrlError, EmulatorConfigError, GssquaredDriver, require_gssquared  # noqa: E402
import test_lineprofile as tl  # noqa: E402

ROOT = HERE.parent


def _arg(flag, default=None):
    return sys.argv[sys.argv.index(flag) + 1] if flag in sys.argv else default


def sh(cmd, cwd):
    r = subprocess.run([str(c) for c in cmd], cwd=cwd, capture_output=True, text=True, timeout=300)
    if r.returncode:
        raise RuntimeError(f"{' '.join(map(str, cmd))} -> rc={r.returncode}\n{r.stdout}{r.stderr}")
    return r


def build(work: Path, tag: str, rt: str, patch=None):
    c = work / f"{tag}.c"
    c.write_text(tl.FIXTURE, encoding="utf-8")
    s = work / f"{tag}.s"
    sh([vh.CC, "-g", c, "-o", s], work)
    if patch:
        s.write_text(patch(s.read_text(encoding="utf-8")), encoding="utf-8")
    sh([vh.AS, "-g", s, "-o", work / f"{tag}.omf"], work)
    if not (work / "wrap.omf").exists():
        (work / "wrap.s").write_text(tl.WRAPPER, encoding="utf-8")
        sh([vh.AS, work / "wrap.s", "-o", work / "wrap.omf"], work)
    objs = [work / "wrap.omf", work / f"{tag}.omf", rt]
    binary, dbg = work / f"{tag}.bin", work / f"{tag}.flat.dbg"
    sh([vh.LN, "-g", "--debug-file", dbg, "--format", "binary", "--base", f"0x{LOAD:X}"]
       + objs + ["-o", binary], work)
    omf = work / f"{tag}.img"
    sh([vh.LN] + objs + ["-o", omf], work)
    prof = work / f"{tag}.sim.json"
    r = sh([vh.RUN, f"--profile={prof}", omf, f"{LOAD:X}", "1B000:16=002D"], work)
    stat = dict(re.findall(r"(\w+)=(\S+)", re.search(r"^SIMSTAT (.*)$", r.stdout, re.M).group(1)))
    return {"s": s, "dbg": dbg, "bin": binary, "sim": prof, "stat": stat}


def join(work: Path, s, dbg, prof):
    r = subprocess.run([sys.executable, "-I", str(HERE / "lineprofile.py"), "--profile", str(prof),
                        "--debug", str(dbg), "--compiler-assembly", str(s)],
                       cwd=work, capture_output=True, text=True, timeout=120)
    if r.returncode:
        raise RuntimeError(f"lineprofile refused {prof.name}: {r.stderr.strip()}")
    return json.loads(r.stdout)


def fork_profile(fork: Fork, art: dict, out: Path):
    lo, hi = LOAD, LOAD + art["bin"].stat().st_size - 1
    fork._ok(f"cov on {lo:06X}-{hi:06X}")
    fork._ok("cov counts on")
    stop_pc = int(art["stat"]["stop_pc"].lstrip("$"), 16)
    budget = int(art["stat"]["insns"]) * 2 + 1000
    res = fork.run(art["bin"], stop_pc, budget, [(0x01B000, 16, 0x2D)], out.stem)
    if not res.get("reached"):
        raise CtrlError(f"fork did not reach ${stop_pc:06X}: {res.get('stop_reason')}")
    fork._ok(f"cov counts write {out}")
    fork._ok("cov off")
    return res


def compare(sim_doc, fork_doc):
    s, f = tl.by_line(sim_doc), tl.by_line(fork_doc)
    rows, diffs = [], []
    for ln in sorted(set(s) | set(f)):
        a, b = s.get(ln, {}), f.get(ln, {})
        rows.append({"line": ln, "sim_instructions": a.get("instructions", 0),
                     "fork_instructions": b.get("instructions", 0),
                     "sim_cycles": a.get("cycles", 0), "fork_cycles": b.get("cycles", 0)})
        if a.get("instructions", 0) != b.get("instructions", 0):
            diffs.append(ln)
    return rows, diffs


def main() -> int:
    out_dir = Path(_arg("--out", str(ROOT / "build-clean" / "lineprofile_dual"))).resolve()
    image = Path(_arg("--image", os.environ.get("ROSETTA_BOOT_IMAGE", "")))
    rt = _arg("--rt")
    rt = str(Path(rt).resolve()) if rt else None
    for name in ("CC", "AS", "LN", "RUN"):          # builds run in a scratch cwd
        if getattr(vh, name):
            setattr(vh, name, str(Path(getattr(vh, name)).resolve()))
    try:
        exe = GssquaredDriver.detect()
    except EmulatorConfigError as e:
        print(f"FAIL: lineprofile_dual - {e}")
        return 1
    missing = [n for n, t in (("cciigs", vh.CC), ("asmiigs", vh.AS), ("linkiigs", vh.LN),
                              ("sim_runner", vh.RUN), ("--rt", rt)) if not t]
    why = ("GSSquared.exe not found" if not exe else
           f"boot image not present ({image})" if not image.exists() else
           f"missing {', '.join(missing)}" if missing else None)
    if why:
        if require_gssquared():
            print(f"FAIL: lineprofile_dual - {why} [ROSETTA_REQUIRE_GSSQUARED is set]")
            return 1
        print(f"SKIP: lineprofile_dual - {why}")
        return 77

    if out_dir.exists():
        shutil.rmtree(out_dir)
    out_dir.mkdir(parents=True)
    work = Path(tempfile.mkdtemp(prefix="lpdual_"))
    errors = []
    try:
        plain = build(work, "plain", rt)

        def nops(text):
            m = re.search(r"^;@rosetta-source-v1 line=5 filehex=\S+\n", text, re.M)
            return text[:m.end()] + "        NOP\n" * 8 + text[m.end():]
        nop = build(work, "nop", rt, patch=nops)

        with Fork(image, work) as fork:
            fork_res = fork_profile(fork, plain, work / "plain.fork.json")
        sim_doc = join(work, plain["s"], plain["dbg"], plain["sim"])
        fork_doc = join(work, plain["s"], plain["dbg"], work / "plain.fork.json")
        rows, diffs = compare(sim_doc, fork_doc)
        if diffs:
            errors.append(f"per-line instruction counts disagree on C lines {diffs}")
        if not rows or not any(r["fork_instructions"] for r in rows):
            errors.append("the fork profile attributed nothing to C lines")
        nop_doc = join(work, nop["s"], nop["dbg"], nop["sim"])
        _rows, cross = compare(nop_doc, fork_doc)
        if cross != [5]:
            errors.append(f"control: the +8 NOP sim profile against the plain fork profile "
                          f"should differ on line 5 only, differs on {cross}")

        evidence = {"schema": "rosetta-lineprofile-dual-v1",
                    "fork_exe": str(exe), "boot_image": str(image),
                    "fork_run": {k: fork_res.get(k) for k in ("insns", "cycles")},
                    "sim_run": {k: plain["stat"].get(k) for k in ("insns", "cycles")},
                    "lines": rows, "instruction_disagreements": diffs,
                    "control_disagreements": cross,
                    "cycle_note": "two cycle models; witnesses, not gated"}
        (out_dir / "dual.json").write_text(json.dumps(evidence, indent=1) + "\n", encoding="utf-8")
        for name in ("plain.sim.json", "plain.fork.json", "plain.flat.dbg", "plain.s"):
            shutil.copy(work / name, out_dir / name)
    except (CtrlError, RuntimeError) as e:
        errors.append(str(e))
    finally:
        shutil.rmtree(work, ignore_errors=True)

    for e in errors:
        print("FAIL:", e)
    if errors:
        return 1
    print(f"PASS: per-line instruction counts agree on both oracles; evidence in {out_dir}")
    for r in rows:
        if r["sim_cycles"] != r["fork_cycles"]:
            print(f"  cycle witness line {r['line']}: sim {r['sim_cycles']} fork {r['fork_cycles']}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
