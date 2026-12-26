#!/usr/bin/env python3
"""Measure CTRL round-trip latency, atomic rail versus the legacy 20 ms guard.

Ledger LOOPX-02 item 1.  Boots the pinned image twice, sends N `cpu` commands
in each mode, and writes the medians to --out (latency.json).  The legacy run
unsets A2GSPU_CTRL_ATOMIC and skips the handshake check, which would rightly
refuse that rail.  Exit 1 unless the atomic median is under --max-ms and at
least --min-speedup times faster than legacy.

usage: ctrl_latency.py --image <boot.po> [--n 200] [--out latency.json]
"""
from __future__ import annotations

import argparse
import json
import statistics
import sys
import time
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent.parent / "differential"))
from emulator import CtrlSession, GssquaredDriver  # noqa: E402


def measure(image: Path, n: int, atomic: bool) -> list[float]:
    extra = {} if atomic else {"A2GSPU_CTRL_ATOMIC": ""}
    original = CtrlSession.protocol_problem
    if not atomic:
        CtrlSession.protocol_problem = staticmethod(lambda reply: None)
    try:
        with CtrlSession(GssquaredDriver(), image, extra_env=extra) as s:
            proto = s.replies[0].text
            if atomic != ("cmd_guard=none" in proto):
                raise SystemExit(f"mode not in force: {proto}")
            times = []
            for _ in range(n):
                t = time.perf_counter()
                r = s.send("cpu")
                times.append((time.perf_counter() - t) * 1000.0)
                if not r.ok:
                    raise SystemExit(f"cpu failed: {r.text}")
            return times
    finally:
        CtrlSession.protocol_problem = original


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--image", type=Path, required=True)
    ap.add_argument("--n", type=int, default=200)
    ap.add_argument("--out", type=Path)
    ap.add_argument("--max-ms", type=float, default=10.0)
    ap.add_argument("--min-speedup", type=float, default=4.0)
    a = ap.parse_args()
    atomic = measure(a.image, a.n, True)
    legacy = measure(a.image, a.n, False)
    doc = {"schema": "rosetta-ctrl-latency-v1", "n": a.n,
           "atomic_median_ms": round(statistics.median(atomic), 2),
           "legacy_median_ms": round(statistics.median(legacy), 2),
           "atomic_p95_ms": round(sorted(atomic)[int(a.n * 0.95) - 1], 2),
           "legacy_p95_ms": round(sorted(legacy)[int(a.n * 0.95) - 1], 2)}
    doc["speedup"] = round(doc["legacy_median_ms"] / doc["atomic_median_ms"], 1)
    print(json.dumps(doc, indent=2))
    if a.out:
        a.out.parent.mkdir(parents=True, exist_ok=True)
        a.out.write_text(json.dumps(doc, indent=2) + "\n", encoding="utf-8")
    ok = doc["atomic_median_ms"] < a.max_ms and doc["speedup"] >= a.min_speedup
    print("PASS" if ok else "FAIL", f"atomic median < {a.max_ms} ms and >= {a.min_speedup}x")
    return 0 if ok else 1


if __name__ == "__main__":
    sys.exit(main())
