#!/usr/bin/env python3
"""RezIIGS in an MPW makefile compiles the file's resource fork.  GSOS61-63.

Twenty GS/OS makefiles end with a resource compile, as Apple wrote them:

    reziigs {CDEV}.r -o {CDEV} -t "C7  " -c "pdos"          (A.U.G/CtlPanel/*CDEV)
    duplicate -y Read.Me.text Read.Me
    reziigs Read.Me.r -o Read.Me -t $70505445                (ToolBoxMisc/ReadMeFiles)
    reziigs {OPTIONS} {CDEV}.r -o {CDEV} ...  OPTIONS = -d Ethernet=0   (NetworkCDEV)
    reziigs -rd sys.resources.r -o SYS.RESOURCES -t "F9  "   (GSToolbox/Sys.Resources)

mpwmake stopped at each of them with MISSING-TOOL.  RezIIGS writes the resource fork of
its -o file and leaves the data fork alone; a ProDOS file's identity is then data fork,
resource fork, type and aux.  Here the data fork is the file, the resource fork is
`<file>.rsrc` (the name `diskiigs extract --rsrc` already writes) and the type, aux and
creator are the `.rosetta-meta` sidecar.  The shipped 6.0.1 CDEVs are type $C7 aux 0 and
SYS.RESOURCES $F9 aux 0, which is what the "C7  " and "F9  " forms stamp.

Checks:
  - `-t "C7  " -c "pdos"`: <file>.rsrc is byte-identical to reziigs run directly on the
    same source; an empty data fork is created; meta is type $C7 aux 0 creator pdos;
    TypesIIGS-style includes come from {RIIGSIncludes} (--var);
  - after `duplicate`, the data fork keeps the text and `-t $70505445` stamps $50/$5445;
  - `-d NAME=VALUE` defines NAME for the compile (the `#if` arm it selects is the one
    in the fork); `-rd` is accepted;
  - Duplicate copies the resource fork with the data fork;
  - an option with no translation (`-a`, append) is refused, and so is a missing
    --reziigs; a source that does not compile fails the step and leaves no fork.
"""
from __future__ import annotations

import argparse
import json
import subprocess
import sys
import tempfile
from pathlib import Path

INC = '#define rPString $8006\ntype rPString { pstring; };\n'
SRC = '#include "mytypes.r"\nresource rPString (1) { "Control" };\n'
OPT = ('#include "mytypes.r"\n#if Flag\nresource rPString (2) { "on" };\n'
       '#else\nresource rPString (2) { "off" };\n#endif\n')
BAD = 'resource rPString (1) { "unterminated };\n'
MAKE = (
    "cdev ƒ\n"
    "    reziigs a.r -o Cdev -t \"C7  \" -c \"pdos\"\n"
    "readme ƒ\n"
    "    duplicate -y Read.Me.text Read.Me\n"
    "    reziigs -rd a.r -o Read.Me -t $70505445\n"
    "opt ƒ\n"
    "    reziigs {OPTIONS} o.r -o Opt\n"
    "OPTIONS = -d Flag=1\n"
    "dup ƒ cdev\n"
    "    duplicate -y Cdev Copy\n"
    "append ƒ\n"
    "    reziigs -a a.r -o App\n"
    "bad ƒ\n"
    "    reziigs bad.r -o Bad\n"
)

failures: list[str] = []


def check(label: str, ok: bool, detail="") -> None:
    print(f"  {'PASS' if ok else 'FAIL'}  {label}" + (f"   {detail}" if detail else ""))
    if not ok:
        failures.append(label)


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--reziigs", type=Path, required=True)
    ap.add_argument("--mpwmake", type=Path, required=True)
    a = ap.parse_args()
    rez = a.reziigs.resolve()
    with tempfile.TemporaryDirectory(prefix="mpwmake-rez-") as tmp:
        cwd = Path(tmp) / "w"
        inc = Path(tmp) / "RIIGSIncludes"
        cwd.mkdir()
        inc.mkdir()
        (inc / "mytypes.r").write_text(INC, encoding="ascii", newline="\n")
        for name, text in (("a.r", SRC), ("o.r", OPT), ("bad.r", BAD)):
            (cwd / name).write_text(text, encoding="ascii", newline="\n")
        (cwd / "Read.Me.text").write_bytes(b"Read me\r")
        (cwd / "Makefile").write_text(MAKE, encoding="utf-8", newline="\n")

        def run(target: str, with_rez: bool = True):
            cmd = [sys.executable, str(a.mpwmake.resolve()), "--file", "Makefile",
                   "--target", target, "--root", str(cwd),
                   "--var", f"RIIGSIncludes={inc}/"]
            if with_rez:
                cmd += ["--reziigs", str(rez)]
            return subprocess.run(cmd, cwd=cwd, capture_output=True, text=True, timeout=120)

        def direct(src_text: str) -> bytes:
            d = Path(tmp) / "direct"
            d.mkdir(exist_ok=True)
            (d / "s.r").write_text(src_text, encoding="ascii", newline="\n")
            subprocess.run([str(rez), "-I", str(inc), str(d / "s.r"), "-o", str(d / "s.rsrc")],
                           check=True, capture_output=True, timeout=120)
            return (d / "s.rsrc").read_bytes()

        def meta(name: str) -> dict:
            p = cwd / (name + ".rosetta-meta")
            return json.loads(p.read_text(encoding="utf-8")) if p.is_file() else {}

        r = run("cdev")
        msg = (r.stderr + r.stdout).strip()
        check("reziigs -o Cdev -t \"C7  \" -c \"pdos\" builds", r.returncode == 0, msg[-200:])
        fork = cwd / "Cdev.rsrc"
        check("  the resource fork is Cdev.rsrc, as reziigs writes it",
              fork.is_file() and fork.read_bytes() == direct(SRC))
        check("  an empty data fork is created", (cwd / "Cdev").is_file()
              and (cwd / "Cdev").stat().st_size == 0)
        check("  type $C7 aux 0 creator pdos", meta("Cdev") == {"creator": "pdos", "type": 0xC7, "aux": 0},
              meta("Cdev"))

        r = run("readme")
        msg = (r.stderr + r.stdout).strip()
        check("duplicate, then reziigs -rd -t $70505445 builds", r.returncode == 0, msg[-200:])
        check("  the data fork keeps the text", (cwd / "Read.Me").is_file()
              and (cwd / "Read.Me").read_bytes() == b"Read me\r")
        check("  Read.Me.rsrc is written", (cwd / "Read.Me.rsrc").is_file()
              and (cwd / "Read.Me.rsrc").read_bytes() == direct(SRC))
        check("  type $50 aux $5445", meta("Read.Me").get("type") == 0x50
              and meta("Read.Me").get("aux") == 0x5445, meta("Read.Me"))

        r = run("opt")
        msg = (r.stderr + r.stdout).strip()
        check("reziigs {OPTIONS} with OPTIONS = -d Flag=1 builds", r.returncode == 0, msg[-200:])
        got = (cwd / "Opt.rsrc").read_bytes() if (cwd / "Opt.rsrc").is_file() else b""
        check("  -d Flag=1 selects the #if arm",
              got == direct("#define Flag 1\n" + OPT) and got != direct("#define Flag 0\n" + OPT))

        r = run("dup")
        msg = (r.stderr + r.stdout).strip()
        check("duplicate copies the resource fork", r.returncode == 0 and (cwd / "Copy.rsrc").is_file()
              and (cwd / "Copy.rsrc").read_bytes() == fork.read_bytes(), msg[-200:])

        r = run("append")
        msg = (r.stderr + r.stdout).strip()
        check("an untranslated option (-a) is refused by name",
              r.returncode != 0 and "-a" in msg and not (cwd / "App.rsrc").exists(), msg[-200:])

        r = run("cdev", with_rez=False)
        msg = (r.stderr + r.stdout).strip()
        check("no --reziigs is an error naming it", r.returncode != 0 and "reziigs" in msg.lower()
              and "MISSING-TOOL" not in msg, msg[-200:])

        r = run("bad")
        msg = (r.stderr + r.stdout).strip()
        check("a source that does not compile fails the step",
              r.returncode != 0 and "reziigs exited" in msg and not (cwd / "Bad.rsrc").exists(), msg[-200:])

    if failures:
        print(f"\nFAILED {len(failures)}: " + "; ".join(failures))
        return 1
    print("\nAll RezIIGS make checks passed.")
    return 0


if __name__ == "__main__":
    sys.exit(main())
