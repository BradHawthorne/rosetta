#!/usr/bin/env python3
"""Execute an installed release away from the source tree and developer PATH."""
from __future__ import annotations

import argparse
import os
from pathlib import Path
import subprocess
import sys
import tempfile

TOOLS = ("asmiigs", "cciigs", "deasmiigs", "diskiigs", "dumpiigs", "fesextract",
         "linkiigs", "lspiigs", "pciigs", "reziigs", "runiigs", "rosetta")


def check(prefix: Path) -> None:
    suffix = ".exe" if os.name == "nt" else ""
    binaries = {name: prefix / "bin" / (name + suffix) for name in TOOLS}
    required = list(binaries.values()) + [prefix / path for path in (
        "README.md", "LICENSE", "NOTICE.md", "PACKAGE.txt", "interfaces",
        "share/rosetta/templates/sys16/main.s", "share/rosetta/stdlib/runtime/rt.s",
        "share/rosetta/stdlib/runtime/rt_core1.s", "share/rosetta/stdlib/runtime/rt_sane.s",
        "share/rosetta/stdlib/runtime/rt_core2.s",
        "share/rosetta/stdlib/runtime/crt0.s", "share/rosetta/stdlib/include/iigs.equ",
        "share/rosetta/rez")]
    missing = [str(path.relative_to(prefix)) for path in required if not path.exists()]
    if missing:
        raise RuntimeError("missing package contents: " + ", ".join(missing))
    env = dict(os.environ)
    for name in ("ROSETTA_HOME", "ROSETTA_ROOT", "ASMIIGS", "LINKIIGS", "C_INCLUDE_PATH",
                 "LD_LIBRARY_PATH", "DYLD_LIBRARY_PATH", "DYLD_FALLBACK_LIBRARY_PATH"):
        env.pop(name, None)
    if os.name == "nt":
        system = Path(env.get("SystemRoot", r"C:\Windows"))
        env["PATH"] = os.pathsep.join(map(str, (prefix / "bin", system / "System32", system)))
    else:
        env["PATH"] = os.pathsep.join((str(prefix / "bin"), "/usr/bin", "/bin"))

    def run(command: list[str | Path], cwd: Path) -> None:
        result = subprocess.run(list(map(str, command)), cwd=cwd, env=env,
                                capture_output=True, text=True, errors="replace", timeout=60)
        if result.returncode:
            raise RuntimeError(f"{' '.join(map(str, command))} exited {result.returncode}:\n"
                               + result.stdout + result.stderr)

    with tempfile.TemporaryDirectory(prefix="rosetta-package-smoke-") as td:
        work = Path(td)
        for binary in binaries.values():
            run([binary, "--help"], work)
        run([binaries["rosetta"], "asm", "--help"], work)
        for template in ("sys16", "cda", "nda", "tool"):
            run([binaries["rosetta"], "new", template, template], work)
            project = work / template
            run([binaries["asmiigs"], "main.s", "-o", "main.omf", "-I",
                 prefix / "share/rosetta"], project)
            run([binaries["linkiigs"], "main.omf", "-o", "program.omf"], project)
            if not (project / "program.omf").stat().st_size:
                raise RuntimeError(f"{template}: linked output is empty")
        for language, compiler, source in (
            ("c", "cciigs", "int main(void) { return 7; }\n"),
            ("p", "pciigs", "program hello; begin end.\n"),
        ):
            (work / f"hello.{language}").write_text(source, encoding="utf-8")
            run([binaries[compiler], f"hello.{language}", "-o", f"hello_{language}.s"], work)
            run([binaries["asmiigs"], f"hello_{language}.s", "-o", f"hello_{language}.omf"], work)
        for runtime in ("rt", "crt0", "rt_fixed"):
            run([binaries["asmiigs"], prefix / f"share/rosetta/stdlib/runtime/{runtime}.s",
                 "-o", f"{runtime}.omf"], work)
        run([binaries["linkiigs"], "crt0.omf", "hello_c.omf", "rt.omf", "-o", "hello.omf"], work)
    # Opus 5.6 audit (v3.0.1): running the packaged rosetta wrapper writes
    # rosetta.cache, holding absolute build-machine tool paths, under the
    # prefix (dist/share/rosetta).  Remove any cache the smoke run created and
    # refuse a package that still carries one, so archives never ship it.
    caches = sorted(p for p in prefix.rglob("*") if p.is_file() and p.name.lower().endswith(".cache"))
    for c in caches:
        c.unlink()
    left = [p for p in prefix.rglob("*") if p.is_file() and p.name.lower().endswith(".cache")]
    if left:
        raise RuntimeError("package contains cache files: " + ", ".join(str(p) for p in left))
    if caches:
        print(f"removed {len(caches)} cache file(s) written by the smoke run")
    print("PASS: all 12 tools launch, four templates build, C/Pascal compile, and packaged runtime links")


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("--prefix", type=Path)
    ap.add_argument("--build-dir", type=Path,
                    help="stage a temporary package first (for CTest)")
    ap.add_argument("--config", default="Release")
    ap.add_argument("--cmake", default="cmake")
    args = ap.parse_args()
    if bool(args.prefix) == bool(args.build_dir):
        ap.error("supply exactly one of --prefix and --build-dir")
    try:
        if args.build_dir:
            from package_release import stage
            with tempfile.TemporaryDirectory(prefix="rosetta-package-") as td:
                prefix = Path(td) / "dist"
                stage(args.build_dir.resolve(), Path(__file__).resolve().parents[1],
                      prefix, args.config, args.cmake)
                check(prefix)
        else:
            check(args.prefix.resolve())
    except (OSError, RuntimeError, subprocess.SubprocessError) as exc:
        print(f"FAIL: {exc}", file=sys.stderr)
        if isinstance(exc, subprocess.CalledProcessError) and exc.stdout:
            print(exc.stdout, file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
