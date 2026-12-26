#!/usr/bin/env python3
"""Record a SPIKE run as a manifest; re-execute it under A2GSPU_EXPECT_RUN.  Ledger LOOPX-02 items 5-6.

This is MANIFEST RE-EXECUTION gated by the fork's run hash, not replay (the
fork reports full_replay=false).  `run=` folds instructions executed, CPU
stores, the screen hash and cycles, so a MATCH says the re-run did the same
work, not merely drew the same picture.

The manifest (rosetta-run-manifest-v1) is also the identity expectation store:
it names the emulator executable by sha256, the PINS exe=/rom=/build= fields
and the image by sha256.  Re-execution refuses BEFORE launch when the
executable or image changed, and after launch when PINS disagree.  Either is
reported as "re-bless needed" with exit 2 -- distinct from a failure (1),
because a new emulator build is not evidence that the run regressed.

    reexec.py record  --image I [--frames 600] --out manifest.json
    reexec.py run     manifest.json [--repeat 1] [--frames N]   # N: negative control only
    reexec.py --selftest --image I --out DIR                    # record, 3 MATCHes, controls
"""
from __future__ import annotations

import argparse
import hashlib
import json
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent.parent / "differential"))
from emulator import GssquaredDriver  # noqa: E402

SCHEMA = "rosetta-run-manifest-v1"
REBLESS = 2


def sha256(path) -> str:
    h = hashlib.sha256()
    with open(path, "rb") as f:
        for block in iter(lambda: f.read(1 << 20), b""):
            h.update(block)
    return h.hexdigest()


def _exe() -> Path:
    exe = GssquaredDriver.detect()
    if not exe:
        raise SystemExit("FAIL: GSSquared.exe not found (set ROSETTA_EMULATOR_GSSQUARED)")
    return Path(exe).resolve()


def record(image: Path, frames: int) -> dict:
    exe, image = _exe(), image.resolve()
    state = GssquaredDriver().run_to_prompt(image, deterministic=True, frames=frames)
    t = state.telemetry
    g = t.get("gsdiag") or {}
    if state.exit_reason != "prompt-reached" or not g.get("run"):
        raise SystemExit(f"FAIL: the recording run did not succeed with a run hash: "
                         f"{state.exit_reason} {state.error}")
    pins = t.get("pins") or {}
    return {
        "schema": SCHEMA,
        "tool": {"path": str(exe), "sha256": sha256(exe),
                 "argv": [str(exe), "-p", "5", "-d", f"s7d1={image}", "-n"]},
        "inputs": {"image": str(image), "image_sha256": sha256(image)},
        "conditions": {"frames": frames, "seed": t.get("seed"), "faketime": t.get("faketime"),
                       "bram": t["preconditions"].get("bram")},
        "env": t.get("env"),
        "pins": {"line": pins.get("line"), "exe": pins.get("exe"), "rom": pins.get("rom"),
                 "build": pins.get("build")},
        "gsdiag": g.get("line"),
        "run": g["run"],
        "shr_hash": t.get("shr_hash"),
        "host_fst": t.get("host_fst") or {"dir": None, "pinned": False},
    }


def identity_problem(m: dict) -> str | None:
    """Why the recorded identity no longer holds, checked before launch."""
    if m.get("schema") != SCHEMA:
        return f"not a {SCHEMA} manifest"
    exe = _exe()
    if sha256(exe) != m["tool"]["sha256"]:
        return (f"the emulator executable changed (sha256 {sha256(exe)[:16]}... vs "
                f"recorded {m['tool']['sha256'][:16]}...)")
    image = Path(m["inputs"]["image"])
    if not image.exists():
        return f"the recorded image is missing: {image}"
    if sha256(image) != m["inputs"]["image_sha256"]:
        return "the image changed since it was recorded"
    return None


def reexec(m: dict, frames: int | None = None) -> tuple[int, str, dict]:
    problem = identity_problem(m)
    if problem:
        return REBLESS, f"re-bless needed: {problem}", {}
    c = m["conditions"]
    state = GssquaredDriver().run_to_prompt(
        Path(m["inputs"]["image"]), deterministic=True,
        frames=c["frames"] if frames is None else frames,
        seed=c["seed"] or 1, faketime=c["faketime"],
        extra_env={"A2GSPU_EXPECT_RUN": m["run"]})
    t = state.telemetry
    pins = t.get("pins") or {}
    drift = [k for k in ("exe", "rom", "build") if pins.get(k) != m["pins"].get(k)]
    info = {"exit_reason": state.exit_reason, "expect_run": t.get("expect_run"),
            "shr_hash": t.get("shr_hash"), "pins": pins.get("line")}
    if drift:
        return REBLESS, f"re-bless needed: PINS {', '.join(drift)} changed", info
    er = t.get("expect_run") or {}
    if state.exit_reason == "prompt-reached" and er.get("verdict") == "MATCH":
        return 0, f"EXPECT_RUN MATCH run={m['run']}", info
    return 1, f"FAIL: {state.exit_reason}: {state.error}", info


def selftest(image: Path, out: Path) -> int:
    out.mkdir(parents=True, exist_ok=True)
    log = []

    def note(label, rc, want, msg, info=None):
        ok = rc == want
        log.append({"check": label, "rc": rc, "want": want, "ok": ok, "message": msg,
                    "info": info or {}})
        print(f"  {'PASS' if ok else 'FAIL'}  {label}: rc={rc} (want {want}) {msg}")
        return ok

    m = record(image, 600)
    (out / "manifest.json").write_text(json.dumps(m, indent=2) + "\n", encoding="utf-8")
    print(f"recorded run={m['run']} shr={m['shr_hash']}")
    ok = True
    for i in range(3):
        rc, msg, info = reexec(m)
        ok &= note(f"re-execution {i + 1} matches", rc, 0, msg, info)
    rc, msg, info = reexec(m, frames=m["conditions"]["frames"] + 1)
    ok &= note("negative control: frames+1 is EXPECT_RUN MISMATCH", rc, 1, msg, info)
    ok &= note("  ...with the same SHR hash (only the run hash can see it)",
               0 if info.get("shr_hash") == m["shr_hash"] else 1, 0,
               f"shr={info.get('shr_hash')}")
    wrong = json.loads(json.dumps(m))
    wrong["tool"]["sha256"] = "0" * 64
    rc, msg, _ = reexec(wrong)
    ok &= note("an identity store expecting another exe is re-bless-needed, never pass",
               rc, REBLESS, msg)
    (out / "reexec.log.json").write_text(json.dumps(log, indent=2) + "\n", encoding="utf-8")
    print("PASS" if ok else "FAIL", f"reexec selftest ({out})")
    return 0 if ok else 1


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("cmd", nargs="?", choices=("record", "run"))
    ap.add_argument("manifest", nargs="?", type=Path)
    ap.add_argument("--image", type=Path)
    ap.add_argument("--frames", type=int)
    ap.add_argument("--repeat", type=int, default=1)
    ap.add_argument("--out", type=Path)
    ap.add_argument("--selftest", action="store_true")
    a = ap.parse_args()
    if a.selftest:
        if not (a.image and a.out):
            ap.error("--selftest needs --image and --out")
        return selftest(a.image, a.out)
    if a.cmd == "record":
        if not (a.image and a.out):
            ap.error("record needs --image and --out")
        m = record(a.image, a.frames or 600)
        a.out.parent.mkdir(parents=True, exist_ok=True)
        a.out.write_text(json.dumps(m, indent=2) + "\n", encoding="utf-8")
        print(f"recorded run={m['run']} -> {a.out}")
        return 0
    if a.cmd == "run":
        if not a.manifest:
            ap.error("run needs a manifest")
        m = json.loads(a.manifest.read_text(encoding="utf-8"))
        worst = 0
        for _ in range(a.repeat):
            rc, msg, _info = reexec(m, a.frames)
            print(msg)
            worst = max(worst, rc)
            if rc == REBLESS:
                break
        return worst
    ap.error("choose record, run or --selftest")
    return 2


if __name__ == "__main__":
    sys.exit(main())
