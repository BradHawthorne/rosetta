#!/usr/bin/env python3
"""value_harness_rt_cache -- the cached runtime object belongs to ONE build.

Ledger LOOPA-15 / LOOPAUDIT A49.  value_harness assembled rt.s once per
process and copied it to tempfile.gettempdir()/vh_rt.o -- one path shared by
every concurrent harness process from every build tree.  Two trees (or two
ctest workers) overwrote it in turn, so one build's value cases could link
another build's runtime, or a half-copied one.  Same class as INT-19: testing
binaries other than the ones just built.

Asserts, cheaply:
  1. the cache path is not the old shared %TEMP%/vh_rt.o;
  2. two build trees (byte-identical assemblers in two directories) get
     DISTINCT cache paths;
  3. a changed runtime source gets a distinct path, an unchanged one the same;
  4. concurrent builders of one key all succeed, and the object they leave is
     byte-identical to a direct assembly (written via a temp file + atomic
     rename, never in place).

Usage: test_value_harness_rt_cache.py --as ASMIIGS
"""
import filecmp
import os
import shutil
import subprocess
import sys
import tempfile
import threading

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import value_harness as vh  # noqa: E402

if "--as" not in sys.argv:
    print("FATAL: --as is required", file=sys.stderr)
    sys.exit(2)
AS = os.path.abspath(sys.argv[sys.argv.index("--as") + 1])

failures = []


def check(cond, label, detail=""):
    print(f"{'PASS' if cond else 'FAIL'} {label}" + (f": {detail}" if detail and not cond else ""))
    if not cond:
        failures.append(label)


def cache_path_for(asm):
    """What _runtime_obj hands back for a given assembler, from a clean memo."""
    vh._RT_CACHE.clear()
    vh.AS = asm
    work = tempfile.mkdtemp(prefix="vhrc_w_")
    try:
        path, err = vh._runtime_obj(work)
    finally:
        shutil.rmtree(work, ignore_errors=True)
    return path, err


def main():
    scratch = tempfile.mkdtemp(prefix="vhrc_")
    saved_tmp = tempfile.tempdir
    try:
        # Keep every cache this test creates inside its own scratch dir.
        tempfile.tempdir = os.path.join(scratch, "tmp")
        os.makedirs(tempfile.tempdir)

        # Two "build trees": the same assembler bytes in two directories.
        trees = []
        for name in ("build-a", "build-b"):
            d = os.path.join(scratch, name, "apps", "asmiigs")
            os.makedirs(d)
            exe = os.path.join(d, os.path.basename(AS))
            shutil.copy2(AS, exe)
            trees.append(exe)

        pa, ea = cache_path_for(trees[0])
        pb, eb = cache_path_for(trees[1])
        check(ea is None and eb is None, "runtime assembles in both trees", f"{ea} / {eb}")
        shared = os.path.join(tempfile.gettempdir(), "vh_rt.o")
        check(pa is not None and os.path.normcase(os.path.abspath(pa)) !=
              os.path.normcase(os.path.abspath(shared)),
              "cache path is not the shared %TEMP%/vh_rt.o", f"got {pa}")
        check(pa != pb, "two build trees get distinct cache paths", f"both {pa}")
        check(pa is not None and os.path.isfile(pa) and pb is not None and os.path.isfile(pb),
              "each cached object exists", f"{pa} / {pb}")

        # Same tree again -> same path (it is a cache, keyed, not random).
        pa2, _ = cache_path_for(trees[0])
        check(pa2 == pa, "same build tree and source -> same path", f"{pa} vs {pa2}")

        # Runtime source change -> different key.  Point the harness at a
        # copy of the runtime directory with one comment line appended.
        if hasattr(vh, "runtime_cache_key"):
            rt_dir = os.path.join(scratch, "runtime")
            shutil.copytree(os.path.dirname(vh.RT_SRC), rt_dir)
            alt = os.path.join(rt_dir, os.path.basename(vh.RT_SRC))
            k1 = vh.runtime_cache_key(trees[0], vh.RT_SRC)
            with open(alt, "a", newline="\n") as f:
                f.write("* value_harness_rt_cache: source change\n")
            k2 = vh.runtime_cache_key(trees[0], alt)
            inc = os.path.join(rt_dir, "rt_core2.s")
            with open(inc, "a", newline="\n") as f:
                f.write("* value_harness_rt_cache: included-file change\n")
            k3 = vh.runtime_cache_key(trees[0], alt)
            check(k1 != k2, "a changed rt.s changes the key")
            check(k2 != k3, "a changed COPY'd file changes the key")
        else:
            check(False, "a changed rt.s changes the key", "no runtime_cache_key()")

        # Concurrency: several builders of one fresh key at once.
        if hasattr(vh, "build_runtime_cached"):
            cache_dir = os.path.join(scratch, "conc")
            results = []

            def worker():
                results.append(vh.build_runtime_cached(trees[0], vh.RT_SRC, cache_dir))

            ts = [threading.Thread(target=worker) for _ in range(6)]
            for t in ts:
                t.start()
            for t in ts:
                t.join()
            paths = {p for (p, e) in results}
            errs = [e for (p, e) in results if e]
            check(not errs and len(paths) == 1, "6 concurrent builders agree on one object",
                  f"paths={paths} errs={errs}")
            direct = os.path.join(scratch, "direct.o")
            r = subprocess.run([trees[0], vh.RT_SRC, "-o", direct], capture_output=True, text=True)
            only = next(iter(paths)) if len(paths) == 1 else None
            check(r.returncode == 0 and only is not None and filecmp.cmp(only, direct, shallow=False),
                  "the cached object is byte-identical to a direct assembly")
            leftovers = [n for n in os.listdir(cache_dir) if not n.endswith(".o")]
            check(not leftovers, "no partial temp files left in the cache dir", f"{leftovers}")
        else:
            check(False, "6 concurrent builders agree on one object", "no build_runtime_cached()")
    finally:
        tempfile.tempdir = saved_tmp
        shutil.rmtree(scratch, ignore_errors=True)

    print(f"\nvalue_harness_rt_cache: {'FAIL' if failures else 'ok'} ({len(failures)} failing)")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
