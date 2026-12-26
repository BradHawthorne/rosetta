#!/usr/bin/env python3
import os
import shutil
import subprocess
import sys
import tempfile


def resolve_tool(arg_path, env_var, name):
    if arg_path and os.path.isfile(arg_path):
        return arg_path
    env = os.getenv(env_var)
    if env and os.path.isfile(env):
        return env
    for cand in (
        os.path.join("build", name, name),
        os.path.join("build", "apps", name, name),
        os.path.join("build", "apps", name, "Release", name + ".exe"),
    ):
        if os.path.isfile(cand):
            return cand
    return None


def run(cmd):
    return subprocess.run(cmd, capture_output=True, text=True)


def main():
    linker = resolve_tool(sys.argv[1] if len(sys.argv) > 1 else None, "LINKIIGS_BIN", "linkiigs")
    if not linker:
        print("ERROR: linkiigs binary not found.")
        return 2
    assembler = resolve_tool(sys.argv[2] if len(sys.argv) > 2 else None, "ASMIIGS_BIN", "asmiigs")
    if not assembler:
        build_apps = os.path.dirname(os.path.dirname(os.path.abspath(linker)))
        for cand in (
            os.path.join(build_apps, "asmiigs", "asmiigs"),
            os.path.join(build_apps, "asmiigs", "Release", "asmiigs.exe"),
            os.path.join(os.path.dirname(os.path.abspath(linker)), "asmiigs"),
            os.path.join(os.path.dirname(os.path.abspath(linker)), "asmiigs.exe"),
        ):
            if os.path.isfile(cand):
                assembler = cand
                break
    if not assembler:
        print("ERROR: asmiigs binary not found.")
        return 2

    temp_dir = tempfile.mkdtemp(prefix="linkiigs_incremental_")
    try:
        src = os.path.join(temp_dir, "main.s")
        obj = os.path.join(temp_dir, "main.omf")
        with open(src, "w", encoding="utf-8") as f:
            f.write("Main START\n    LDA #$42\n    RTL\n    END\n")
        asm_res = run([assembler, "-o", obj, src])
        if asm_res.returncode != 0:
            print("ERROR: assembling temp input failed", asm_res.stderr)
            return 1

        out_file = os.path.join(temp_dir, "out.omf")
        cache_file = os.path.join(temp_dir, "out.linkcache")
        cmd = [linker, "--incremental", "--cache", cache_file, "-v", "-o", out_file, obj]

        first = run(cmd)
        if first.returncode != 0 or not os.path.isfile(out_file) or not os.path.isfile(cache_file):
            print("ERROR: first link failed", first.stdout, first.stderr)
            return 1

        second = run(cmd)
        if second.returncode != 0 or "Incremental: up-to-date" not in second.stdout:
            print("ERROR: incremental skip message not found", second.stdout, second.stderr)
            return 1

        return 0
    finally:
        shutil.rmtree(temp_dir, ignore_errors=True)


if __name__ == "__main__":
    sys.exit(main())
