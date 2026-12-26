#!/usr/bin/env python3
r"""Ledger TST-24: no test may put a modal error box on the desktop.

usage: test_test_launcher.py --build-dir DIR --launcher EXE --fixture EXE

1. Every test registered in DIR (all CTestTestfile.cmake files) starts with
   the launcher, so a new add_test that forgets ${ROSETTA_TEST_WRAP} fails here.
2. With THIS process's error mode set to 0 -- what a plain `ctest` gives a
   test -- the launcher's child and grandchild report SEM_FAILCRITICALERRORS,
   SEM_NOGPFAULTERRORBOX and SEM_NOOPENFILEERRORBOX (python.exe only: nothing
   here can fail to load while the mode is 0).
3. Exit codes pass through the launcher unchanged.
4. With the no-dialog mode restored, a program whose DLL is missing ends with
   0xC0000135 and a real access violation with 0xC0000005, each within 30 s.
   A box would block the process until someone clicked it, so a timeout here
   means a box is probably on the screen.  The mode is set in this process
   before these runs on purpose: if the launcher ever regresses, step 2 fails
   and this step still raises nothing.  No "Application Popup" event may name
   either program.

Exit 0 pass, 1 fail, 77 skip (not Windows).
"""
import argparse
import ctypes
import os
import re
import subprocess
import sys
import time
from pathlib import Path

NO_DIALOGS = 0x0001 | 0x0002 | 0x8000   # FAILCRITICAL | NOGPFAULT | NOOPENFILE
FAILS = []


def check(label, ok, detail=""):
    print(("ok   " if ok else "FAIL ") + label + (f" ({detail})" if detail else ""))
    if not ok:
        FAILS.append(label)


def norm(p):
    return os.path.normcase(os.path.normpath(p.strip('"')))


def registered_tests(build_dir):
    # CMake writes add_test(name "cmd" ...), or add_test([=[name]=] ...) when the
    # name needs quoting.
    pat = re.compile(r'^\s*add_test\((?:\[=\[(.+?)\]=\]|([^\s"]+))\s+("([^"]*)"|\S+)')
    for f in Path(build_dir).rglob("CTestTestfile.cmake"):
        for line in f.read_text(encoding="utf-8", errors="replace").splitlines():
            m = pat.match(line)
            if m:
                yield (m.group(1) or m.group(2),
                       m.group(4) if m.group(4) is not None else m.group(3))


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--build-dir", required=True)
    ap.add_argument("--launcher", required=True)
    ap.add_argument("--fixture", required=True)
    a = ap.parse_args()
    if os.name != "nt":
        print("SKIP: Windows only")
        return 77
    k32 = ctypes.windll.kernel32

    # 1. Registration.
    # "add_test(name NOT_AVAILABLE)" is CMake's placeholder for a test that
    # is not built in some configuration; ctest never runs it, so it cannot
    # raise a dialog and is not a registration to check.
    tests = [(n, cmd) for n, cmd in registered_tests(a.build_dir)
            if cmd.strip(chr(34)).rstrip(chr(41)) != "NOT_AVAILABLE"]
    # Multi-config generators (Visual Studio) write one add_test line per
    # configuration into the same CTestTestfile.cmake, each starting with that
    # configuration's launcher (<build>/Debug/... vs <build>/Release/...).
    # ctest runs only the lines for the configuration under test, so a line
    # that starts with the launcher of another configuration is fine; a line
    # that does not start with the launcher at all is the regression.
    launcher_name = os.path.basename(norm(a.launcher))
    bare = [n for n, cmd in tests
            if norm(cmd) != norm(a.launcher)
            and os.path.basename(norm(cmd)) != launcher_name]
    check(f"all {len(tests)} registered tests start with the launcher", tests and not bare,
          ", ".join(bare[:10]) + (" ..." if len(bare) > 10 else ""))

    # 2. Inheritance, from a parent in the dialog-showing default mode.
    probe = ("import ctypes,subprocess,sys;"
             "print(ctypes.windll.kernel32.GetErrorMode(),flush=True);"
             "subprocess.run([sys.executable,'-c',"
             "'import ctypes;print(ctypes.windll.kernel32.GetErrorMode())'])")
    saved = k32.SetErrorMode(0)
    try:
        r = subprocess.run([a.launcher, sys.executable, "-c", probe],
                           capture_output=True, text=True, timeout=60)
    finally:
        k32.SetErrorMode(saved | NO_DIALOGS)
    modes = [int(x) for x in r.stdout.split()] if r.returncode == 0 else []
    check("launcher gives its child and grandchild the no-dialog mode",
          len(modes) == 2 and all(m & NO_DIALOGS == NO_DIALOGS for m in modes),
          f"rc={r.returncode} modes={[hex(m) for m in modes]} {r.stderr.strip()[:200]}")

    # 3. Exit codes.
    for want in (0, 7, 0xC0000135):
        signed = want - (1 << 32) if want >= 1 << 31 else want
        r = subprocess.run([a.launcher, sys.executable, "-c", f"import os; os._exit({signed})"],
                           timeout=60)
        check(f"exit code {want:#x} passes through", r.returncode & 0xFFFFFFFF == want,
              f"got {r.returncode & 0xFFFFFFFF:#x}")

    # 4. Load failure and crash end the process; nothing waits for a click.
    fixture = Path(a.fixture)
    dll_dirs = [d for d in Path(a.build_dir).rglob("*testlaunch_fixture_dll*.dll")]
    check("fixture DLL is built away from the fixture",
          dll_dirs and all(d.parent != fixture.parent for d in dll_dirs),
          ", ".join(str(d) for d in dll_dirs))
    sysroot = os.environ.get("SystemRoot", r"C:\Windows")
    bare_env = dict(os.environ, PATH=os.pathsep.join([sysroot + r"\System32", sysroot]))
    if dll_dirs:
        r = subprocess.run([a.launcher, str(fixture)], timeout=30,
                           env=dict(bare_env, PATH=str(dll_dirs[0].parent) + os.pathsep + bare_env["PATH"]))
        check("control: the fixture runs when its DLL is reachable", r.returncode == 0,
              f"rc={r.returncode & 0xFFFFFFFF:#x}")
    started = time.time()
    try:
        t = time.monotonic()
        r = subprocess.run([a.launcher, str(fixture)], timeout=30, env=bare_env,
                           cwd=os.environ.get("TEMP", sysroot))
        check("missing DLL: 0xC0000135, no box", r.returncode & 0xFFFFFFFF == 0xC0000135,
              f"rc={r.returncode & 0xFFFFFFFF:#x} in {1000 * (time.monotonic() - t):.0f} ms")
    except subprocess.TimeoutExpired:
        check("missing DLL: 0xC0000135, no box", False,
              "still running after 30 s -- a dialog may be waiting on the desktop")
    try:
        t = time.monotonic()
        r = subprocess.run([a.launcher, sys.executable, "-c",
                            "import faulthandler; faulthandler.disable(); faulthandler._read_null()"],
                           capture_output=True, timeout=30)
        check("access violation: 0xC0000005, no box", r.returncode & 0xFFFFFFFF == 0xC0000005,
              f"rc={r.returncode & 0xFFFFFFFF:#x} in {1000 * (time.monotonic() - t):.0f} ms")
    except subprocess.TimeoutExpired:
        check("access violation: 0xC0000005, no box", False,
              "still running after 30 s -- a dialog may be waiting on the desktop")
    window_ms = int(1000 * (time.time() - started)) + 5000
    q = subprocess.run(["wevtutil", "qe", "System", "/f:text", "/rd:true",
                        f"/q:*[System[Provider[@Name='Application Popup'] and "
                        f"TimeCreated[timediff(@SystemTime) <= {window_ms}]]]"],
                       capture_output=True, text=True)
    if q.returncode != 0:
        print(f"note: event log not readable ({q.stderr.strip()[:120]}); popup check skipped")
    else:
        hits = [l.strip() for l in q.stdout.splitlines()
                if "rosetta_testlaunch_fixture" in l or "python" in l.lower()]
        check("no Application Popup event names the fixture or python", not hits, "; ".join(hits[:3]))
    print(f"{len(FAILS)} failure(s)")
    return 1 if FAILS else 0


if __name__ == "__main__":
    sys.exit(main())