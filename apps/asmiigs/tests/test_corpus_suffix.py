#!/usr/bin/env python3
"""GSOS61-45: toolbox selection includes .a and .aii, and an external oracle
reports differing bytes by count and offset.

The historical zero-failure gate stays on .asm via --suffixes. This test
uses a fixture tree, so it does not read the Apple corpus.
"""
import argparse
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[3]
CORPUS = Path(__file__).resolve().parent / "gsos_corpus.py"

parser = argparse.ArgumentParser()
parser.add_argument("--asmiigs", required=True)
ASSEMBLER = Path(parser.parse_args().asmiigs).resolve()


def module_text(label):
    return " INCLUDE gsos61keep.equ\n%s START\n DC.B 1\n END\n" % label


def plant_toolbox(root):
    gt = root / "GSToolbox"
    gt.mkdir(parents=True)
    (gt / "gsos61keep.equ").write_text("KEEP EQU 1\n", encoding="ascii")
    (gt / "one.asm").write_text(module_text("One"), encoding="ascii")
    (gt / "two.a").write_text(module_text("Two"), encoding="ascii")
    (gt / "three.aii").write_text(module_text("Three"), encoding="ascii")


def plant_resource(root):
    gt = root / "GSToolbox" / "ResourceMgr"
    gt.mkdir(parents=True)
    (root / "GSToolbox" / "gsos61keep.equ").write_text("KEEP EQU 1\n", encoding="ascii")
    (gt / "Resource.a").write_text(module_text("Resource"), encoding="ascii")
    return gt / "Resource.a"


def run_corpus(root, args, extra_env=None):
    env = os.environ.copy()
    for name in ("GSOS_SRC", "ORCA_AINCLUDE", "ROSETTA_ORCA_MODE",
                 "GSOS_CORPUS_SCOPE", "ROSETTA_GSOS_REFERENCE"):
        env.pop(name, None)
    env["GSOS_SRC"] = str(root)
    env["ASMIIGS"] = str(ASSEMBLER)
    if extra_env:
        env.update(extra_env)
    return subprocess.run(
        [sys.executable, str(CORPUS), *args],
        env=env, capture_output=True, text=True, timeout=60)


def fail(message, result):
    sys.stderr.write(message + "\n")
    sys.stderr.write(result.stdout)
    sys.stderr.write(result.stderr)
    sys.exit(1)


def main():
    tmp = Path(tempfile.mkdtemp(prefix="gsos61-45-"))
    try:
        tree = tmp / "corpus"
        plant_toolbox(tree)
        wide = run_corpus(tree, ["--min-selected", "3", "--max-failures", "0"])
        if wide.returncode != 0:
            fail("default toolbox selection excluded a .a or .aii module", wide)
        if "self-contained files: 3" not in wide.stdout:
            fail("expected 3 self-contained modules", wide)

        pinned = run_corpus(tree, ["--suffixes", ".asm", "--min-selected", "3"])
        if pinned.returncode == 0 or "self-contained files: 1" not in pinned.stdout:
            fail("--suffixes .asm must keep the historical one-module selection", pinned)

        narrower = run_corpus(
            tree, ["--suffixes", ".a,.aii", "--min-selected", "2", "--max-failures", "0"])
        if narrower.returncode != 0 or "self-contained files: 2" not in narrower.stdout:
            fail("--suffixes .a,.aii must select both non-.asm modules", narrower)

        res_tree = tmp / "resource"
        source = plant_resource(res_tree)
        oracle = tmp / "oracle"
        oracle.mkdir()
        assembled = tmp / "resource.omf"
        direct = subprocess.run(
            [str(ASSEMBLER), str(source), "-o", str(assembled),
             "-I", str(source.parent.parent)],
            capture_output=True, text=True, timeout=30)
        if direct.returncode != 0 or assembled.stat().st_size < 8:
            sys.stderr.write(direct.stdout + direct.stderr)
            sys.exit(1)
        reference = oracle / "RESOURCE.MGR"
        shutil.copyfile(assembled, reference)

        same = run_corpus(
            res_tree,
            ["--external-oracle", str(oracle), "--min-selected", "1",
             "--max-failures", "0", "--external-budget", "0"])
        if same.returncode != 0 or "external: RESOURCE.MGR 0 differing bytes" not in same.stdout:
            fail("identical RESOURCE.MGR oracle must report 0 differing bytes", same)

        data = bytearray(reference.read_bytes())
        data[-1] ^= 0x01
        reference.write_bytes(data)
        differ = run_corpus(
            res_tree,
            ["--external-oracle", str(oracle), "--min-selected", "1",
             "--max-failures", "0", "--external-budget", "0"])
        line = next((ln for ln in differ.stdout.splitlines()
                     if ln.startswith("external: RESOURCE.MGR ")), "")
        if differ.returncode == 0 or " 0 differing bytes" in line:
            fail("a flipped RESOURCE.MGR byte must be reported and fail", differ)
        if not line.startswith("external: RESOURCE.MGR ") or " differing bytes at " not in line:
            fail("external report must name RESOURCE.MGR with a count and offsets", differ)
        payload = line.split(" differing bytes", 1)[0].split()[-1]
        if not payload.isdigit() or int(payload) < 1:
            fail("external report count is not a positive integer", differ)
        # Offsets are decimal. A byte value must not be printed beside them.
        if any(token.lower().startswith("0x") or token.startswith("$")
               for token in line.replace(",", " ").split()):
            fail("external report included a byte value", differ)

        skipped = run_corpus(res_tree, ["--require-external-oracle", "--min-selected", "1"])
        if skipped.returncode != 77:
            fail("missing ROSETTA_GSOS_REFERENCE must exit 77", skipped)
        if "ROSETTA_GSOS_REFERENCE" not in skipped.stdout:
            fail("skip message must name ROSETTA_GSOS_REFERENCE", skipped)
        if "assembled (accepted)" in skipped.stdout:
            fail("the absent oracle must skip before the assemble", skipped)
    finally:
        shutil.rmtree(tmp, ignore_errors=True)
    print("PASS: corpus suffix selection and external oracle report")


if __name__ == "__main__":
    main()
