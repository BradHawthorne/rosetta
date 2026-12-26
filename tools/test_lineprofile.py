"""lineprofile_sim: per-source-line machine profiles, end to end (LOOPX-19).

cciigs -g -> asmiigs -g -> linkiigs -g -> sim_runner --profile -> lineprofile.

A C fixture whose dynamic behaviour is known from its text:
  * `s += i` (line 5) runs exactly 10 times, so EVERY PC on that line must
    carry instructions == 10;
  * touch() runs 3 times and stores one byte each to $00:C030 (I/O, line 9),
    $E1:2000 (Mega II side, line 10) and $00:0400 (shadowed text page,
    line 11), so each of those lines must show exactly 3 of its own address
    class and 0 of the others, and no other line any;
  * the loop lines 4-5 are the hottest at -O0 and at -O2;
  * every counter conserves: line, unlined and unplaced buckets sum to the
    profile totals, and the function roll-up names sum, touch, main and the
    wrapper's `start`.

Negative controls (each must change the outcome, or the gate is not looking):
  (a) eight NOPs inserted after line 5's source marker add exactly 80
      instructions and 160 cycles (native NOP = 2 cycles) to line 5 and
      change no other line;
  (b) a placement two bytes off is refused;
  (c) a profile with one row deleted (totals now disagree) is refused;
  (d) a relocatable segment without --place is refused;
  (e) a PC outside every placed segment is refused, and accepted with
      --allow-unplaced, which the output records.
"""
import argparse
import json
from pathlib import Path
import re
import subprocess
import sys
import tempfile

FIXTURE = """int sum(int n) {
    int s = 0;
    int i;
    for (i = 0; i < n; i++)
        s += i;
    return s;
}
void touch(void) {
    *(volatile char *)0x00C030L = 0;
    *(volatile char *)0xE12000L = 1;
    *(volatile char *)0x000400L = 2;
}
void main(void) {
    int k;
    for (k = 0; k < 3; k++)
        touch();
    *(volatile int *)0x01B000L = sum(10);
}
"""
WRAPPER = ("        LONGA ON\n        LONGI ON\n"
           "start   START\n        IMPORT main\n        PHK\n        PLB\n"
           "        JSL main\n        STP\n        END\n")
LOAD = 0x2000
ACCESS = {9: "io", 10: "slow", 11: "shadow"}


def sh(cmd, cwd, ok=True):
    r = subprocess.run([str(c) for c in cmd], cwd=cwd, capture_output=True, text=True, timeout=300)
    if ok and r.returncode:
        raise RuntimeError(f"{' '.join(map(str, cmd))} -> rc={r.returncode}\n{r.stdout}{r.stderr}")
    return r


class Lane:
    def __init__(self, a, work):
        self.a, self.work = a, work
        self.lp = Path(a.root) / "tools" / "lineprofile.py"

    def build(self, tag, opt, patch=None):
        w = self.work
        c = w / f"{tag}.c"
        c.write_text(FIXTURE, encoding="utf-8")
        s = w / f"{tag}.s"
        sh([self.a.cc] + ([opt] if opt else []) + ["-g", c, "-o", s], w)
        if patch:
            s.write_text(patch(s.read_text(encoding="utf-8")), encoding="utf-8")
        sh([self.a.asm, "-g", s, "-o", w / f"{tag}.omf"], w)
        if not (w / "wrap.omf").exists():
            (w / "wrap.s").write_text(WRAPPER, encoding="utf-8")
            sh([self.a.asm, w / "wrap.s", "-o", w / "wrap.omf"], w)
        image, dbg = w / f"{tag}.img", w / f"{tag}.link.dbg"
        sh([self.a.link, "-g", "--debug-file", dbg, w / "wrap.omf", w / f"{tag}.omf", self.a.rt,
            "-o", image], w)
        prof = w / f"{tag}.prof.json"
        r = sh([self.a.sim, f"--profile={prof}", image, f"{LOAD:X}", "1B000:16=002D"], w)
        if "[PASS]" not in r.stdout:
            raise RuntimeError(f"{tag}: the fixture computed the wrong value\n{r.stdout}")
        return s, dbg, prof

    def join(self, s, dbg, prof, place=f"1@{LOAD:06X}", extra=()):
        cmd = [sys.executable, "-I", self.lp, "--profile", prof, "--debug", dbg,
               "--compiler-assembly", s] + (["--place", place] if place else []) + list(extra)
        r = sh(cmd, self.work, ok=False)
        return r.returncode, (json.loads(r.stdout) if r.returncode == 0 else r.stderr)


def by_line(doc):
    return {l["line"]: l for l in doc["lines"] if l["file"].endswith(".c")}


def check_shape(label, doc, errors):
    lines = by_line(doc)
    body = lines.get(5)
    if not body or body["instructions"] != 10 * body["pcs"]:
        errors.append(f"{label}: line 5 should run each of its PCs 10 times, got {body and (body['pcs'], body['instructions'])}")
    hottest = max(lines.values(), key=lambda l: l["cycles"])["line"]
    if hottest not in (4, 5):
        errors.append(f"{label}: hottest line is {hottest}, want the loop (4 or 5)")
    for ln, l in lines.items():
        for cls in ("io", "slow", "shadow"):
            want = 3 if ACCESS.get(ln) == cls else 0
            if l.get(cls, 0) != want:
                errors.append(f"{label}: line {ln} {cls}={l.get(cls, 0)}, want {want}")
    tot = doc["totals"]
    for k in ("instructions", "cycles", "reads", "writes", "io", "slow", "shadow"):
        s = sum(b.get(k, 0) for b in doc["buckets"].values())
        if s != tot.get(k):
            errors.append(f"{label}: {k} buckets sum {s} != total {tot.get(k)}")
    funcs = {f["name"] for f in doc["functions"]}
    if not {"sum", "touch", "main", "start"} <= funcs:
        errors.append(f"{label}: function roll-up {sorted(funcs)} lacks sum/touch/main/start")
    if sum(f["instructions"] for f in doc["functions"]) + doc["buckets"]["unplaced"].get("instructions", 0) \
            != tot["instructions"]:
        errors.append(f"{label}: function roll-up does not conserve instructions")


def main():
    ap = argparse.ArgumentParser()
    for k in ("cc", "asm", "link", "sim", "rt", "root"):
        ap.add_argument("--" + k, required=True)
    a = ap.parse_args()
    for k in ("cc", "asm", "link", "sim", "rt", "root"):
        setattr(a, k, str(Path(getattr(a, k)).resolve()))
    errors = []
    with tempfile.TemporaryDirectory(prefix="lineprof_") as tmp:
        lane = Lane(a, Path(tmp))
        results = {}
        for tag, opt in (("o0", None), ("o2", "-O2")):
            s, dbg, prof = lane.build(tag, opt)
            rc, doc = lane.join(s, dbg, prof)
            if rc:
                errors.append(f"{tag}: join refused: {doc}")
                continue
            check_shape(tag, doc, errors)
            results[tag] = (s, dbg, prof, doc)

        if "o0" in results:
            s, dbg, prof, base = results["o0"]

            # (a) +8 NOPs on line 5
            def nops(text):
                m = re.search(r"^;@rosetta-source-v1 line=5 filehex=\S+\n", text, re.M)
                return text[:m.end()] + "        NOP\n" * 8 + text[m.end():]
            ps, pdbg, pprof = lane.build("nop", None, patch=nops)
            rc, doc = lane.join(ps, pdbg, pprof)
            if rc:
                errors.append(f"(a) join refused: {doc}")
            else:
                b, n = by_line(base), by_line(doc)
                d5 = (n[5]["instructions"] - b[5]["instructions"], n[5]["cycles"] - b[5]["cycles"])
                if d5 != (80, 160):
                    errors.append(f"(a) +8 NOPs on line 5 moved it by {d5}, want (80, 160)")
                moved = [ln for ln in b if ln != 5 and
                         (n[ln]["instructions"], n[ln]["cycles"]) != (b[ln]["instructions"], b[ln]["cycles"])]
                if moved:
                    errors.append(f"(a) NOPs on line 5 also changed lines {moved}")

            # (b) shifted placement
            rc, msg = lane.join(s, dbg, prof, place=f"1@{LOAD + 2:06X}")
            if rc != 1:
                errors.append("(b) a placement two bytes off was not refused")

            # (c) a deleted row
            doc = json.loads(prof.read_text(encoding="utf-8"))
            doc["pcs"] = doc["pcs"][1:]
            cut = Path(tmp) / "cut.json"
            cut.write_text(json.dumps(doc), encoding="utf-8")
            rc, msg = lane.join(s, dbg, cut)
            if rc != 1 or "total" not in str(msg):
                errors.append(f"(c) a profile missing a row was not refused: rc={rc} {msg}")

            # (d) no placement
            rc, msg = lane.join(s, dbg, prof, place=None)
            if rc != 1 or "--place" not in str(msg):
                errors.append(f"(d) a relocatable segment without --place was not refused: rc={rc}")

            # (e) an unplaced PC
            doc = json.loads(prof.read_text(encoding="utf-8"))
            doc["pcs"].append({"pc": 0xFE0000, "instructions": 1, "cycles": 4})
            doc["total_instructions"] += 1
            doc["total_cycles"] += 4
            doc["hi"] = 0xFE0000
            far = Path(tmp) / "far.json"
            far.write_text(json.dumps(doc), encoding="utf-8")
            rc, msg = lane.join(s, dbg, far)
            if rc != 1:
                errors.append("(e) a PC outside every placed segment was not refused")
            rc, doc = lane.join(s, dbg, far, extra=["--allow-unplaced"])
            if rc or doc["unplaced_pcs"] != ["FE0000"] or not doc["allowed"]["unplaced"]:
                errors.append(f"(e) --allow-unplaced did not record the PC: rc={rc}")

    for e in errors:
        print("FAIL:", e)
    if errors:
        return 1
    print("PASS: per-line profile exact at -O0 and -O2; NOP, placement, deleted-row, "
          "unplaced and missing-placement controls all discriminate")
    return 0


if __name__ == "__main__":
    sys.exit(main())
