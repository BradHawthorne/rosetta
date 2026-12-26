#!/usr/bin/env python3
"""Every GSSquared launch from the test harness is headless.  Ledger TST-25.

The owner rule is that emulators run headless.  The harness starts GSSquared
with `-n`, which only makes the window unfocusable and sends it to the back of
the z-order; the window was still shown.  A test boot at 02:44 on 2026-11-18
put a visible "Apple IIgs" window on the desktop.  GssquaredDriver._spawn_env()
now selects SDL's `offscreen` video driver, which creates no window.

Checks, with no emulator needed:
  1. _spawn_env() sets SDL_VIDEO_DRIVER=offscreen even when the caller's
     environment says otherwise.
  2. Every script under scripts/ that builds a GSSquared command line
     (`"-p", "5"` with `"-n"`) takes its environment from _spawn_env(), or
     spawns nothing itself and launches through GssquaredDriver, so a new
     launch site cannot bring the window back.
"""
from __future__ import annotations

import os
import re
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
from emulator import GssquaredDriver  # noqa: E402

ROOT = HERE.parents[1]
failures: list[str] = []


def check(label: str, ok: bool, detail: str = "") -> None:
    print("  %s  %s%s" % ("PASS" if ok else "FAIL", label, ("   " + detail) if detail else ""))
    if not ok:
        failures.append(label)


def main() -> int:
    os.environ["SDL_VIDEO_DRIVER"] = "windows"
    env = GssquaredDriver._spawn_env()
    check("_spawn_env selects the offscreen SDL video driver",
          env.get("SDL_VIDEO_DRIVER") == "offscreen", repr(env.get("SDL_VIDEO_DRIVER")))

    launch = re.compile(r'"-p",\s*"5".*"-n"')
    sites = []
    for path in sorted((ROOT / "scripts").rglob("*.py")):
        if path.name == Path(__file__).name:
            continue
        text = path.read_text(encoding="utf-8", errors="replace")
        if launch.search(text):
            sites.append(path)
            # A script that only records the argv (scripts/gsq/reexec.py writes
            # it into a manifest) and launches through GssquaredDriver spawns
            # nothing itself.
            spawns = re.search(r"subprocess|Popen|os\.system", text) is not None
            check("%s takes its environment from _spawn_env()" % path.relative_to(ROOT).as_posix(),
                  "_spawn_env()" in text or (not spawns and "GssquaredDriver" in text))
    check("the census found the harness launch sites", len(sites) >= 6, "%d files" % len(sites))

    print()
    if failures:
        print("FAIL: headless_launch - %d assertion(s): %s" % (len(failures), failures))
        return 1
    print("PASS: headless_launch")
    return 0


if __name__ == "__main__":
    sys.exit(main())
