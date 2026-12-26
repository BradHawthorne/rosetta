#!/usr/bin/env python3
"""Stage a release from the install rules, including its runtime dependencies.

Run check_package.py on the result before archiving it.  An existing nonempty
directory is refused so an old package cannot hide missing install outputs.
"""
from __future__ import annotations

import argparse
import os
from pathlib import Path
import shutil
import subprocess
import sys


def stage(build: Path, source: Path, output: Path, config: str, cmake: str) -> None:
    if output.exists() and any(output.iterdir()):
        raise RuntimeError(f"package directory must be empty: {output}")
    output.mkdir(parents=True, exist_ok=True)
    subprocess.run([cmake, "--install", str(build), "--config", config,
                    "--prefix", str(output)], check=True,
                   stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
    for name in ("README.md", "CHANGELOG.md", "LICENSE", "NOTICE.md"):
        shutil.copy2(source / name, output / name)
    shutil.copytree(source / "interfaces", output / "interfaces")
    (output / "PACKAGE.txt").write_text(
        "Rosetta command-line toolchain\n\n"
        "Add this package's bin directory to PATH.\n"
        "Use bin/rosetta new sys16 hello to create a project.\n"
        "To use the generated build scripts, set ROSETTA_HOME to this\n"
        "package's share/rosetta directory. Runtime assembly and equates\n"
        "are in share/rosetta/stdlib; Rez includes are in share/rosetta/rez.\n"
        "Windows packages include non-system runtime DLL dependencies.\n"
        "Linux and macOS packages use their host system runtime libraries.\n"
        "The Python/PySide6 romiigs GUI is distributed separately as source.\n\n"
        "ORCA is a trademark of its owner (Byte Works). Apple, APW, and MPW are\n"
        "trademarks of Apple Inc. Rosetta is an independent implementation compatible\n"
        "with ORCA, MPW IIGS, and APW syntax; it is not affiliated with or endorsed by\n"
        "Byte Works or Apple.\n",
        encoding="utf-8")
    if os.name == "nt":
        cache = (build / "CMakeCache.txt").read_text(encoding="utf-8")
        compiler = next((line.split("=", 1)[1] for line in cache.splitlines()
                         if line.startswith("CMAKE_C_COMPILER:")), "")
        compiler_dir = Path(compiler).parent
        tool = next((compiler_dir / name for name in ("dumpbin.exe", "objdump.exe")
                     if (compiler_dir / name).is_file()), None)
        command = [cmake, f"-DPACKAGE_DIR={output.as_posix()}",
                   f"-DRUNTIME_DIR={compiler_dir.as_posix()}"]
        if tool:
            command += [f"-DCMAKE_GET_RUNTIME_DEPENDENCIES_COMMAND={tool.as_posix()}",
                        f"-DCMAKE_GET_RUNTIME_DEPENDENCIES_TOOL={tool.stem}"]
        subprocess.run(command + ["-P", str(source / "scripts/package_windows_runtime.cmake")],
                       check=True)


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("--build-dir", type=Path, required=True)
    ap.add_argument("--output-dir", type=Path, required=True)
    ap.add_argument("--source-dir", type=Path, default=Path(__file__).resolve().parents[1])
    ap.add_argument("--config", default="Release")
    ap.add_argument("--cmake", default="cmake")
    args = ap.parse_args()
    try:
        stage(args.build_dir.resolve(), args.source_dir.resolve(),
              args.output_dir.resolve(), args.config, args.cmake)
    except (OSError, RuntimeError, subprocess.CalledProcessError) as exc:
        print(f"FAIL: {exc}", file=sys.stderr)
        if isinstance(exc, subprocess.CalledProcessError) and exc.stdout:
            print(exc.stdout, file=sys.stderr)
        return 1
    print(f"Staged release: {args.output_dir.resolve()}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
