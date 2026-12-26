#!/usr/bin/env python3
"""Dual-oracle value lane: every eligible value case on sim_runner AND GSSquared.  Ledger LOOPX-05.

The value battery (tools/value_harness.py) had one oracle, lib65816's
simulator, and the only fork value case was rt_fixed_fmul_value.  LOOP-04's
CPU differential checks single instructions, never compiled code.  This lane
runs the same linked program on both and compares what each computed.

Per case:
  1. value_harness.run_case builds and runs it on sim_runner, keeping the
     objects, the SIMSTAT outcome vector and the store log.
  2. Eligible cases -- loaded at $00:2000, no toolbox call (float/toolbox
     cases belong to the GS/OS lane, LOOPX-06), stopped at STP, image below
     $C000 -- are linked again as a flat binary (linkiigs --format binary
     --base 0x2000) and run in ONE GSSquared CTRL session: bank 0 $0000-$BFFF
     and the result window are zero-filled (sim memory starts at zero), the
     image is loaded, registers are set to sim_runner's start state (native,
     16-bit, S=$1FFF, D=0, PC=$2000; P=$04 rather than $00 so the booted
     machine's IRQs stay out -- P is compared with I masked; the wrapper's
     PHK/PLB sets DBR, which the rail cannot), and the run goes to sim's own
     stop_pc with a budget.  The fork stops BEFORE the STP, so its
     instruction count must be sim's minus one.
  3. Compared: every asserted byte's value, the whole result window, A/X/Y/SP,
     P&~I, and the instruction count.  Cycles do not gate.

Classes: agree-pass, agree-fail, sim-only-pass, fork-only-pass, divergence
(verdicts agree, state does not), incomplete (the fork did not reach the
stop), ineligible (with a reason).  Exit 1 on any sim-only-pass,
fork-only-pass, divergence or incomplete in the battery, or a failed control.

Controls (always run): a cross-wired assert (ashr32's image against shl32's
expected value) is agree-fail; a budget of 10 is incomplete, never a pass;
the window comparator reports shl32 vs ashr32 as different.

usage: value_dual.py <value_harness tool flags> [--image BOOT.po] [--out DIR] [--only SUBSTR]
"""
from __future__ import annotations

import hashlib
import json
import os
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = HERE.parent
sys.path.insert(0, str(HERE))
sys.path.insert(0, str(ROOT / "scripts" / "differential"))
import value_harness as vh  # noqa: E402  (reads the same --cc/--as/... flags)
from emulator import (CtrlError, CtrlSession, CtrlStop, EmulatorConfigError,  # noqa: E402
                      GssquaredDriver, require_gssquared)

LOAD = 0x2000
ZERO_TOP = 0xC000                    # bank 0 RAM below the I/O page
RESULT_LO, RESULT_N = vh.RESULT_SLOT, vh.RESULT_WINDOW
P_I = 0x04


def _arg(flag, default=None):
    if flag in sys.argv:
        i = sys.argv.index(flag)
        if i + 1 < len(sys.argv):
            return sys.argv[i + 1]
    return default


def sha256(path) -> str:
    return hashlib.sha256(Path(path).read_bytes()).hexdigest()


def cases():
    base = [("selftest", c) for c in vh.SELFTEST] + [("regress", c) for c in vh.REGRESSION] + \
           [("float", c) for c in vh.FLOAT] + [("pascal", c) for c in vh.PASCAL] + \
           [("xfail", c) for c in vh.XFAIL]
    o2 = [("O2:" + g, c) for g, c in base if c.get("lang") in ("c", "pascal")]
    only = _arg("--only")
    out = base + o2
    return [(g, c) for g, c in out if not only or only in c["name"]]


def ineligible_reason(case, art) -> str | None:
    st = art.get("simstat") or {}
    if case.get("gsos") or art.get("load", LOAD) != LOAD:
        return "not loaded at $00:2000 by the wrapper"
    if not st:
        return "sim produced no outcome vector"
    if st.get("toolbox_calls", "0") != "0":
        return f"toolbox calls ({st['toolbox_calls']}): GS/OS lane (LOOPX-06)"
    if st.get("stop") != "stp":
        return f"sim stopped by {st.get('stop')}, not STP"
    hi = int(st.get("image", "$0-$0").split("-")[1].lstrip("$"), 16)
    if hi >= ZERO_TOP:
        return f"image reaches ${hi:06X}, above bank-0 RAM"
    return None


def sim_final(art, image: bytes) -> dict:
    """addr -> final byte on sim: its last store, else the image byte, else 0."""
    final = {}
    try:
        for line in open(art["writes"], encoding="utf-8"):
            if line.strip():
                w = json.loads(line)
                final[int(w["addr"].lstrip("$"), 16)] = int(w["val"].lstrip("$"), 16)
    except OSError:
        pass

    def byte(a):
        if a in final:
            return final[a]
        if LOAD <= a < LOAD + len(image):
            return image[a - LOAD]
        return 0
    return {"byte": byte, "stores": len(final)}


def assert_bytes(asserts):
    """(addr, width, value) rows -> [(byte_addr, expected_byte)], little-endian."""
    rows = []
    for a, w, v in asserts:
        v &= (1 << w) - 1
        for k in range(w // 8):
            rows.append((a + k, (v >> (8 * k)) & 0xFF))
    return rows


def flat_binary(art, out: Path) -> tuple[bytes | None, str]:
    r = subprocess.run([vh.LN] + art["objs"] + ["--format", "binary", "--base",
                       f"0x{LOAD:X}", "-o", str(out)], capture_output=True, text=True)
    if r.returncode or not out.exists():
        return None, f"linkiigs --format binary rc={r.returncode} {r.stderr.strip()}"
    return out.read_bytes(), ""


class Fork:
    def __init__(self, image: Path, scratch: Path):
        self.scratch = scratch
        self.s = CtrlSession(GssquaredDriver(), image, timeout_seconds=60)
        self.zero_bank0 = scratch / "zero_bank0.bin"
        self.zero_bank0.write_bytes(bytes(ZERO_TOP))
        self.zero_window = scratch / "zero_window.bin"
        self.zero_window.write_bytes(bytes(RESULT_N))

    def __enter__(self):
        self.s.__enter__()
        r = self.s.send("run 60")                 # past reset, so the rail owns a live CPU
        if r.status != "OK":
            raise CtrlError(f"boot run failed: {r.text[:160]}")
        return self

    def __exit__(self, *exc):
        self.s.__exit__(*exc)

    def _ok(self, cmd):
        r = self.s.send(cmd)
        if r.status != "OK":
            raise CtrlError(f"{cmd!r} -> {r.text[:200]}")
        return r

    def run(self, binary: Path, stop_pc: int, budget: int, asserts, tag: str) -> dict:
        self._ok(f"load 000000 {self.zero_bank0}")
        self._ok(f"load {RESULT_LO >> 16:02X}:{RESULT_LO & 0xFFFF:04X} {self.zero_window}")
        self._ok(f"load 00:{LOAD:04X} {binary}")
        for reg, val in (("e", "0"), ("p", "04"), ("sp", "1FFF"), ("d", "0"),
                         ("a", "0"), ("x", "0"), ("y", "0"), ("pc", f"{LOAD:06X}")):
            self._ok(f"setreg {reg} {val}")
        res = {"reached": False}
        try:
            reply = self.s.run_until(stop_pc, budget)
            res.update(reached=True, insns=reply.instructions, cycles=reply.cycles,
                       regs=(reply.execution or {}).get("cpu_after", {}).get("registers", {}))
        except CtrlStop as stop:
            res.update(stop_reason=stop.stop_reason, insns=stop.reply.instructions)
            return res
        verdicts = []
        for a, v in assert_bytes(asserts):
            r = self.s.assert_(f"peek:{a:06X}==${v:02X}")
            verdicts.append({"addr": a, "want": v, "status": r.status,
                             "unevaluated": r.unevaluated})
        res["asserts"] = verdicts
        win = self.scratch / f"{tag}.window.bin"
        self._ok(f"read {RESULT_LO >> 16:02X}:{RESULT_LO & 0xFFFF:04X} {RESULT_N} {win}")
        res["window"] = win.read_bytes().hex()
        return res


def compare(art, image, fork) -> dict:
    st = art["simstat"]
    sf = sim_final(art, image)
    rows = assert_bytes(art["asserts"])
    sim_pass = all(sf["byte"](a) == v for a, v in rows)
    out = {"sim_value_pass": sim_pass, "sim_ok": art["sim_ok"]}
    if not fork.get("reached"):
        out["class"] = "incomplete"
        out["detail"] = f"fork stop_reason={fork.get('stop_reason')}"
        return out
    unevaluated = any(v["unevaluated"] for v in fork["asserts"])
    fork_pass = not unevaluated and all(v["status"] == "PASS" for v in fork["asserts"])
    out["fork_value_pass"] = fork_pass
    diffs = []
    sim_win = bytes(sf["byte"](RESULT_LO + i) for i in range(RESULT_N)).hex()
    if fork["window"] != sim_win:
        k = next(i for i in range(RESULT_N) if fork["window"][2*i:2*i+2] != sim_win[2*i:2*i+2])
        diffs.append(f"result window first differs at ${RESULT_LO + k:06X}: "
                     f"sim={sim_win[2*k:2*k+2]} fork={fork['window'][2*k:2*k+2]}")
    regs = fork["regs"]
    for name, key, mask in (("a", "a_storage", 0xFFFF), ("x", "x", 0xFFFF), ("y", "y", 0xFFFF),
                            ("sp", "sp", 0xFFFF), ("p", "p", 0xFF & ~P_I)):
        sv = int(st[name].lstrip("$"), 16) & mask
        fv = int(regs.get(key, -1)) & mask if key in regs else None
        if sv != fv:
            diffs.append(f"{name}: sim=${sv:X} fork={'?' if fv is None else f'${fv:X}'}")
    if fork.get("insns") is not None and int(st["insns"]) - 1 != fork["insns"]:
        diffs.append(f"insns: sim={st['insns']} (incl. STP) fork={fork['insns']} (before STP)")
    if unevaluated:
        diffs.append("an assert clause was unevaluated")
    out["diffs"] = diffs
    if sim_pass and fork_pass:
        out["class"] = "divergence" if diffs else "agree-pass"
    elif not sim_pass and not fork_pass:
        out["class"] = "divergence" if diffs else "agree-fail"
    else:
        out["class"] = "sim-only-pass" if sim_pass else "fork-only-pass"
    return out


def main() -> int:
    out_dir = Path(_arg("--out", str(ROOT / "build-clean" / "value_dual"))).resolve()
    image = Path(_arg("--image", os.environ.get("ROSETTA_BOOT_IMAGE", "")))
    try:
        exe = GssquaredDriver.detect()
    except EmulatorConfigError as e:
        print(f"FAIL: value_harness_dual - {e}")
        return 1
    missing = [n for n, t in (("asmiigs", vh.AS), ("linkiigs", vh.LN), ("sim_runner", vh.RUN))
               if not t]
    why = ("GSSquared.exe not found" if not exe else
           f"boot image not present ({image})" if not image.exists() else
           f"missing {', '.join(missing)}" if missing else None)
    if why:
        if require_gssquared():
            print(f"FAIL: value_harness_dual - {why} [ROSETTA_REQUIRE_GSSQUARED is set]")
            return 1
        print(f"SKIP: value_harness_dual - {why}")
        return 77

    if out_dir.exists():
        shutil.rmtree(out_dir)
    out_dir.mkdir(parents=True)
    scratch = Path(tempfile.mkdtemp(prefix="vdual_"))
    results, kept = [], {}
    try:
        with Fork(image, scratch) as fork:
            for group, case in cases():
                opt = "-O2" if group.startswith("O2:") else None
                tag = ("O2_" if opt else "") + case["name"]
                art: dict = {}
                ok, log = vh.run_case(case, opt=opt, artifacts=art)
                row = {"case": case["name"], "group": group, "opt": opt}
                try:
                    reason = "build or run skipped" if ok is None else ineligible_reason(case, art)
                    if reason:
                        row.update({"class": "ineligible", "reason": reason})
                        results.append(row)
                        continue
                    binary = scratch / f"{tag}.bin"
                    data, err = flat_binary(art, binary)
                    if data is None:
                        row.update({"class": "ineligible", "reason": err})
                        results.append(row)
                        continue
                    st = art["simstat"]
                    stop_pc = int(st["stop_pc"].lstrip("$"), 16)
                    budget = int(st["insns"]) * 2 + 1000
                    fres = fork.run(binary, stop_pc, budget, art["asserts"], tag)
                    row.update(compare(art, data, fres))
                    row.update({"sim_insns": int(st["insns"]), "fork": {
                        k: fres.get(k) for k in ("reached", "insns", "cycles", "stop_reason")}})
                    cdir = out_dir / tag
                    cdir.mkdir(parents=True, exist_ok=True)
                    if os.path.exists(art["writes"]):
                        shutil.copy(art["writes"], cdir / "sim.ndjson")
                    (cdir / "run.json").write_text(json.dumps(
                        {**row, "fork_detail": fres, "sim_log": log}, indent=2) + "\n",
                        encoding="utf-8")
                    if case["name"] in ("shl32", "ashr32") and not opt:
                        kept[case["name"]] = (binary, art, data, fres)
                    results.append(row)
                finally:
                    if art.get("tmp") and case["name"] not in ("shl32", "ashr32"):
                        shutil.rmtree(art["tmp"], ignore_errors=True)
                print(f"  {row['class']:<15} {tag}" +
                      (f"  ({row.get('reason') or '; '.join(row.get('diffs') or []) or row.get('detail', '')})"
                       if row["class"] not in ("agree-pass", "agree-fail") else ""))

            controls = run_controls(fork, kept)
    finally:
        for name, (_b, art, _d, _f) in kept.items():
            shutil.rmtree(art.get("tmp", ""), ignore_errors=True)
        shutil.rmtree(scratch, ignore_errors=True)

    tally = {}
    for r in results:
        tally[r["class"]] = tally.get(r["class"], 0) + 1
    bad = [r for r in results if r["class"] in
           ("sim-only-pass", "fork-only-pass", "divergence", "incomplete")]
    # Expectation from the battery: every eligible case whose sim value
    # verdict passed must be agree-pass.
    sim_pass = sum(1 for r in results if r.get("sim_value_pass") and r["class"] != "ineligible")
    agree_pass = tally.get("agree-pass", 0)
    summary = {
        "schema": "rosetta-value-dual-v1",
        "rosetta_sha": subprocess.run(["git", "-C", str(ROOT), "rev-parse", "HEAD"],
                                      capture_output=True, text=True).stdout.strip(),
        "sim_runner_sha256": sha256(vh.RUN), "gssquared_exe": str(exe),
        "gssquared_exe_sha256": sha256(exe), "image": str(image),
        "tally": tally, "sim_value_pass": sim_pass, "agree_pass": agree_pass,
        "controls": controls,
        "ineligible": sorted({f"{r['case']}: {r['reason']}" for r in results
                              if r["class"] == "ineligible"}),
        "problems": [{k: r.get(k) for k in ("case", "group", "class", "diffs", "detail")}
                     for r in bad],
    }
    (out_dir / "summary.json").write_text(json.dumps(summary, indent=2) + "\n", encoding="utf-8")
    print(f"\nvalue dual: {tally}  (sim value-pass {sim_pass}, agree-pass {agree_pass})")
    for c in controls:
        print(f"  control {'PASS' if c['ok'] else 'FAIL'}: {c['name']} -> {c['got']}")
    failed_controls = [c for c in controls if not c["ok"]]
    if bad or failed_controls or agree_pass != sim_pass:
        print(f"FAIL: value_harness_dual - {len(bad)} case problem(s), "
              f"{len(failed_controls)} control(s) failed; see {out_dir / 'summary.json'}")
        return 1
    print(f"PASS: value_harness_dual - agree-pass == sim value-pass ({agree_pass}); controls hold")
    return 0


def run_controls(fork: Fork, kept) -> list:
    out = []
    if "shl32" not in kept or "ashr32" not in kept:
        return [{"name": "controls need shl32 and ashr32 in the run", "ok": False,
                 "got": "absent (--only filtered them out?)"}]
    shl_bin, shl_art, shl_data, shl_fork = kept["shl32"]
    ash_bin, ash_art, ash_data, ash_fork = kept["ashr32"]
    st = ash_art["simstat"]
    stop_pc, budget = int(st["stop_pc"].lstrip("$"), 16), int(st["insns"]) * 2 + 1000

    # (c) cross-wired: ashr32's image checked against shl32's expected value.
    crossed = dict(ash_art, asserts=shl_art["asserts"])
    fres = fork.run(ash_bin, stop_pc, budget, shl_art["asserts"], "ctl_cross")
    got = compare(crossed, ash_data, fres)["class"]
    out.append({"name": "cross-wired assert is agree-fail on both oracles",
                "ok": got == "agree-fail", "got": got})
    # (d) a budget of 10 cannot reach the stop: incomplete, never a pass.
    fres = fork.run(ash_bin, stop_pc, 10, ash_art["asserts"], "ctl_budget")
    got = compare(ash_art, ash_data, fres)["class"]
    out.append({"name": "budget 10 is incomplete", "ok": got == "incomplete", "got": got})
    # (e) the comparator separates two different streams (the fork's
    # watchdiff false-agree class, F1).
    same = shl_fork.get("window") == ash_fork.get("window")
    out.append({"name": "shl32 and ashr32 result windows compare different",
                "ok": not same, "got": "same" if same else "different"})
    return out


if __name__ == "__main__":
    sys.exit(main())
