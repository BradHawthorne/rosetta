#!/usr/bin/env python3
import os
import shutil
import subprocess
import sys
import tempfile


def resolve_linker_path(arg_path=None):
    if arg_path and os.path.isfile(arg_path):
        return arg_path

    env = os.getenv("LINKIIGS_BIN")
    if env and os.path.isfile(env):
        return env

    candidates = [
        os.path.join("build", "linkiigs", "linkiigs"),
        os.path.join("build", "linkiigs", "Release", "linkiigs.exe"),
        os.path.join("build", "linkiigs", "Debug", "linkiigs.exe"),
        os.path.join("build", "linkiigs", "Release", "linkiigs"),
        os.path.join("build", "linkiigs", "Debug", "linkiigs"),
    ]
    for cand in candidates:
        if os.path.isfile(cand):
            return cand
    return None


def run(cmd, cwd=None):
    return subprocess.run(cmd, cwd=cwd, capture_output=True, text=True)


def main():
    linker = resolve_linker_path(sys.argv[1] if len(sys.argv) > 1 else None)
    if not linker:
        print("ERROR: linkiigs binary not found.")
        return 2

    input_omf = os.path.join("tests", "test_32bit.omf")
    if not os.path.isfile(input_omf):
        print(f"ERROR: input OMF not found: {input_omf}")
        return 2

    temp_dir = tempfile.mkdtemp(prefix="linkiigs_incremental_")
    try:
        out_file = os.path.join(temp_dir, "out.omf")
        cache_file = os.path.join(temp_dir, "out.linkcache")

        cmd = [
            linker,
            "--incremental",
            "--cache",
            cache_file,
            "-v",
            "-o",
            out_file,
            input_omf,
        ]

        first = run(cmd)
        if first.returncode != 0:
            print("ERROR: first link failed")
            print(first.stdout)
            print(first.stderr)
            return 1

        if not os.path.isfile(out_file):
            print("ERROR: output file not created")
            return 1
        if not os.path.isfile(cache_file):
            print("ERROR: cache file not created")
            return 1

        second = run(cmd)
        if second.returncode != 0:
            print("ERROR: second link failed")
            print(second.stdout)
            print(second.stderr)
            return 1

        if "Incremental: up-to-date" not in second.stdout:
            print("ERROR: incremental skip message not found")
            print(second.stdout)
            return 1

        return 0
    finally:
        shutil.rmtree(temp_dir, ignore_errors=True)


if __name__ == "__main__":
    sys.exit(main())
