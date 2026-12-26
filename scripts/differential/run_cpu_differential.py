"""lib65816 vs GSSquared CPU vector differential (LOOP-04).

Builds both sides from libs/lib65816/tests/differential/, compares the
canonical per-vector lines, and exits:
  0  - both sides ran and every difference is on the allowlist
       (fixtures/cpu_differential_allow.json) with exactly the expected
       fields and values
  1  - any STATE or CYCLE divergence not on the allowlist, an allowed vector
       whose difference changed or disappeared, a vector-count, parse or
       line-count mismatch; or an explicitly configured reference
       (ROSETTA_GSSQUARED / GSSQUARED_ROOT / ROSETTA_GSSQUARED_BUILD) that does
       not exist (misconfiguration is never a skip, ledger INT-16)
  77 - reference lane unavailable (no GSSquared build libs / no compiler);
       CTest records a declared SKIP. ROSETTA_REQUIRE_GSSQUARED (parsed by
       emulator.require_gssquared, like every other gssquared gate) makes it
       a hard failure on oracle machines.
  2  - Rosetta side failed to build or run

Until LOOPA-09 this exited 0 whenever both sides ran ("remaining diffs are
recorded, not auto-failed"): a TAX copying A+1 or an inverted Z flag in
lib65816 still passed (audit A22-A24), so the accepted LOOP-04 figure
(103 vectors / 100 identical / 3 state / 0 cycle) was defended by nothing.

``--replay-compare ROS GSQ [--allow FILE]`` evaluates two recorded outputs
against the allowlist without building anything (test hook).

Requires matching GSSquared source headers and prebuilt archives. Set
ROSETTA_GSSQUARED_BUILD for an out-of-tree reference; never rebuilds that tree.
Not covered by these vectors, and out of scope here: the GSSquared side folds
every 65816 bank onto bank 0 (audit A15).
"""
from __future__ import annotations

import os
import re
import subprocess
import sys
import tempfile
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from emulator import REQUIRE_ENV, require_gssquared  # noqa: E402

REPO = Path(__file__).resolve().parents[2]
ALLOWLIST = Path(__file__).resolve().parent / "fixtures" / "cpu_differential_allow.json"
DIFF = REPO / "libs" / "lib65816" / "tests" / "differential"
PLATFORM_INC = REPO / "platform" / "include"
LIB_INC = REPO / "libs" / "lib65816" / "include"
LIB_SRC = REPO / "libs" / "lib65816" / "src"

SOURCES = [
    "lib65816.c", "opcodes.c", "omf.c", "omf_records.c", "symbols.c",
    "util.c", "cpu_state.c", "sim.c", "sim_mem.c",
]

GSQ_LIBS = [
    "libgs2_mmu.a", "libgs2_cpu.a", "libgs2_cpu_new.a", "libgs2_debugger.a",
    "libgs2_video_scanner.a", "libgs2_trace.a", "libgs2_util.a", "libSDL3.dll.a",
]

ABI_INPUTS = {
    'libgs2_cpu.a': ('src/cpu.hpp',),
    'libgs2_cpu_new.a': ('src/cpu.hpp','src/cpus/base_6502.cpp','src/mmus/mmu.hpp','src/NClock.hpp'),
    'libgs2_mmu.a': ('src/mmus/mmu.hpp',),
}

def reference_build(root: Path) -> Path:
    return Path(os.environ.get('ROSETTA_GSSQUARED_BUILD',str(root/'build'))).resolve()

def validate_reference(root: Path,build: Path) -> None:
    cache=build/'CMakeCache.txt'
    if not cache.is_file():raise FileNotFoundError('reference requires a matching CMakeCache.txt')
    home=next((line.split('=',1)[1] for line in cache.read_text(errors='replace').splitlines() if line.startswith('CMAKE_HOME_DIRECTORY:INTERNAL=')),None)
    if home is None or os.path.normcase(str(Path(home).resolve()))!=os.path.normcase(str(root.resolve())):
        raise ValueError('reference build belongs to a different source tree')
    for library,inputs in ABI_INPUTS.items():
        archive=build/'lib'/library
        for name in inputs:
            header=root/name
            if not archive.is_file() or not header.is_file():raise FileNotFoundError('reference missing '+str(archive if not archive.is_file() else header))
            if header.stat().st_mtime_ns>archive.stat().st_mtime_ns:
                raise ValueError('stale GSSquared archive/header pair: '+str(archive)+' predates '+str(header)+'; choose a current ROSETTA_GSSQUARED_BUILD')

def reference_contract_test() -> None:
    # A known-stale pair used to link and crash at runtime. Pin the refusal
    # before invoking a compiler, and prove a matching pair is accepted.
    with tempfile.TemporaryDirectory(prefix='rosetta-reference-contract-') as temporary:
        root=Path(temporary)/'source';build=Path(temporary)/'build';root.mkdir();build.mkdir();(build/'lib').mkdir()
        (build/'CMakeCache.txt').write_text('CMAKE_HOME_DIRECTORY:INTERNAL='+str(root)+'\n')
        for library,inputs in ABI_INPUTS.items():
            archive=build/'lib'/library;archive.write_bytes(b'fixture');os.utime(archive,ns=(2000000000,2000000000))
            for name in inputs:
                path=root/name;path.parent.mkdir(parents=True,exist_ok=True);path.write_text('fixture');os.utime(path,ns=(1000000000,1000000000))
        validate_reference(root,build)
        os.utime(root/'src/cpu.hpp',ns=(3000000000,3000000000))
        try:validate_reference(root,build)
        except ValueError as exc:assert 'stale' in str(exc)
        else:raise AssertionError('stale reference pair accepted')
        (build/'CMakeCache.txt').write_text('CMAKE_HOME_DIRECTORY:INTERNAL='+str(root/'wrong')+'\n')
        try:validate_reference(root,build)
        except ValueError as exc:assert 'different source' in str(exc)
        else:raise AssertionError('wrong source reference accepted')
    print('reference pairing contract: PASS')


def _skip(msg: str) -> int:
    if require_gssquared():
        print(f"FAIL: lib65816_cpu_differential - {msg} "
              f"[{REQUIRE_ENV} is set, so an unavailable reference is a failure]")
        return 1
    print(f"SKIP: lib65816_cpu_differential - {msg} [set {REQUIRE_ENV}=1 to make this a failure]")
    return 77


class ReferenceConfigError(RuntimeError):
    """An explicitly named reference that does not exist (INT-16: not a skip)."""


def _which(name: str) -> str | None:
    from shutil import which
    return which(name)


def _gsq_root() -> Path | None:
    for name in ("ROSETTA_GSSQUARED", "GSSQUARED_ROOT"):
        env = os.environ.get(name)
        if env:
            p = Path(env)
            if not p.is_dir():
                raise ReferenceConfigError(
                    f"{name} is set to {env!r}, which is not a directory; refusing "
                    f"to fall back to another GSSquared tree")
            return p
    build = os.environ.get("ROSETTA_GSSQUARED_BUILD")
    if build and not Path(build).is_dir():
        raise ReferenceConfigError(
            f"ROSETTA_GSSQUARED_BUILD is set to {build!r}, which is not a directory")
    parent = REPO.parent
    for rel in ("gssquared-fork", "gssquared", "../gssquared-fork"):
        p = (parent / rel).resolve()
        if (p / "build" / "lib" / "libgs2_cpu.a").is_file():
            return p
    return None


def _run(cmd, **kw):
    print("+", " ".join(str(c) for c in cmd))
    return subprocess.run(cmd, check=False, **kw)


def build_ros(workdir: Path, gcc: str) -> Path:
    objs = []
    for src in SOURCES:
        obj = workdir / (Path(src).stem + ".o")
        r = _run([gcc, "-O2", "-c", str(LIB_SRC / src), "-o", str(obj),
                  f"-I{LIB_INC}", f"-I{PLATFORM_INC}", f"-I{DIFF}"])
        if r.returncode != 0:
            raise RuntimeError(f"compile {src} failed")
        objs.append(obj)
    archive = workdir / "lib65816_diff.a"
    r = _run(["ar", "rcs", str(archive), *[str(o) for o in objs]])
    if r.returncode != 0:
        raise RuntimeError("ar failed")
    exe = workdir / "ros_side.exe"
    r = _run([gcc, "-O2", f"-I{DIFF}", f"-I{LIB_INC}", f"-I{PLATFORM_INC}",
              str(DIFF / "ros_side.c"), str(archive), "-o", str(exe), "-lm"])
    # -lm last: GNU ld resolves left to right, and sim.c's SANE long-double
    # calls (nearbyintl, truncl, ...) need libm on Linux (CI Ubuntu 2026-11-23).
    if r.returncode != 0:
        raise RuntimeError("link ros_side failed")
    return exe


def build_gsq(workdir: Path, gpp: str, gsq: Path,build: Path) -> Path:
    exe = workdir / "gsq_side.exe"
    validate_reference(gsq,build)
    libs = [build / "lib" / name for name in GSQ_LIBS]
    missing = [str(p) for p in libs if not p.is_file()]
    if missing:
        raise FileNotFoundError("missing gsq libs: " + ", ".join(missing))
    cmd = [gpp, "-O2", "-std=gnu++17",
           f"-I{DIFF}", f"-I{gsq / 'src'}", f"-I{build / 'generated'}",
           f"-I{build / 'cfg'}", f"-I{gsq / 'vendored' / 'SDL' / 'include'}",
           str(DIFF / "gsq_side.cpp"), "-o", str(exe), *[str(p) for p in libs]]
    r = _run(cmd)
    if r.returncode != 0:
        raise RuntimeError("link gsq_side failed")
    return exe


FIELD = re.compile(
    r"^(?P<name>.+?)\s+"
    r"A=(?P<A>[0-9A-Fa-f]+)\s+X=(?P<X>[0-9A-Fa-f]+)\s+Y=(?P<Y>[0-9A-Fa-f]+)\s+"
    r"S=(?P<S>[0-9A-Fa-f]+)\s+D=(?P<D>[0-9A-Fa-f]+)\s+DBR=(?P<DBR>[0-9A-Fa-f]+)\s+"
    r"PBR=(?P<PBR>[0-9A-Fa-f]+)\s+PC=(?P<PC>[0-9A-Fa-f]+)\s+P=(?P<P>[0-9A-Fa-f]+)\s+"
    r"E=(?P<E>\d+)\s+CYC=(?P<CYC>\d+)\s+MEM=(?P<MEM>[0-9A-Fa-f]+)"
)
REGS = ["A", "X", "Y", "S", "D", "DBR", "PBR", "PC", "P", "E"]


def load_allowlist(path: Path) -> dict:
    import json
    allow = json.loads(path.read_text(encoding="utf-8"))
    if allow.get("schema") != "rosetta-cpu-differential-allow-v1":
        raise ValueError(f"{path}: unknown allowlist schema {allow.get('schema')!r}")
    return allow


def evaluate(ros_lines, gsq_lines, allow: dict) -> list[str]:
    """Every problem that makes this run fail; empty means it passes.

    A difference passes only when the allowlist names its vector, its kind,
    exactly its set of differing fields, and exactly the value each side
    reports for every one of them.  An allowance that no longer matches a
    difference fails too, so the list can only be tightened deliberately.
    """
    problems: list[str] = []
    if len(ros_lines) != len(gsq_lines):
        return [f"line count ros={len(ros_lines)} gsq={len(gsq_lines)}"]
    want = allow.get("vectors")
    if want != len(ros_lines):
        problems.append(f"vectors={len(ros_lines)} but the allowlist expects {want}: "
                        f"the vector set changed")
    allowed = {e["vector"]: e for e in allow.get("known_differences", [])}
    seen: set[str] = set()
    for a, b in zip(ros_lines, gsq_lines):
        ma, mb = FIELD.match(a.strip()), FIELD.match(b.strip())
        if not ma or not mb:
            problems.append(f"parse failed: {a.strip()!r} / {b.strip()!r}")
            continue
        pa, pb = ma.groupdict(), mb.groupdict()
        name = pa["name"].rstrip()
        if name != pb["name"].rstrip():
            problems.append(f"name mismatch {name!r} vs {pb['name'].rstrip()!r}")
            continue
        diff = sorted(k for k in REGS + ["MEM", "CYC"] if pa[k].upper() != pb[k].upper())
        if not diff:
            if name in allowed:
                problems.append(f"{name}: allowed difference no longer occurs (both sides "
                                f"agree); remove it from {ALLOWLIST.name}")
            continue
        kind = "CYCLE" if diff == ["CYC"] else "STATE"
        detail = " ".join(f"{k} ros={pa[k]} gsq={pb[k]}" for k in diff)
        entry = allowed.get(name)
        if entry is None:
            problems.append(f"{kind} {name}: unlisted divergence: {detail}")
            continue
        seen.add(name)
        exp_ros = {k: v.upper() for k, v in entry.get("ros", {}).items()}
        exp_gsq = {k: v.upper() for k, v in entry.get("gsq", {}).items()}
        if (entry.get("kind") != kind or sorted(entry.get("fields", [])) != diff
                or any(exp_ros.get(k) != pa[k].upper() or exp_gsq.get(k) != pb[k].upper()
                       for k in diff)):
            problems.append(f"{kind} {name}: difference changed from the allowlisted "
                            f"{entry.get('kind')} {sorted(entry.get('fields', []))} "
                            f"ros={entry.get('ros')} gsq={entry.get('gsq')}; now: {detail}")
    for name in sorted(set(allowed) - seen):
        if not any(p.startswith(name + ":") or f" {name}:" in p for p in problems):
            problems.append(f"{name}: allowlisted vector not found in this run")
    return problems


def compare(ros_lines, gsq_lines, out_path: Path) -> str:
    identical = state_diff = cycle_only = 0
    rows = []
    for a, b in zip(ros_lines, gsq_lines):
        ma, mb = FIELD.match(a.strip()), FIELD.match(b.strip())
        if not ma or not mb:
            continue                     # evaluate() reports it
        pa, pb = ma.groupdict(), mb.groupdict()
        pa["name"], pb["name"] = pa["name"].rstrip(), pb["name"].rstrip()
        if pa["name"] != pb["name"]:
            continue                     # evaluate() reports it
        rd = [k for k in REGS if pa[k].upper() != pb[k].upper()]
        md = pa["MEM"].upper() != pb["MEM"].upper()
        cd = pa["CYC"] != pb["CYC"]
        if not rd and not md and not cd:
            identical += 1
            kind = "IDENT"
        elif not rd and not md and cd:
            cycle_only += 1
            kind = "CYCLE"
        else:
            state_diff += 1
            kind = "STATE"
        rows.append((kind, pa["name"], rd, md, pa["CYC"], pb["CYC"]))
    summary = (
        f"vectors={len(rows)} identical={identical} "
        f"state-diff={state_diff} cycle-only-diff={cycle_only}"
    )
    lines = [summary]
    for kind, name, rd, md, rc, gc in rows:
        if kind == "IDENT":
            continue
        bits = []
        if rd:
            bits.append(",".join(rd))
        if md:
            bits.append("MEM")
        if rc != gc:
            bits.append(f"CYC ros={rc} gsq={gc}")
        lines.append(f"{kind:5} {name:<24} {' '.join(bits)}")
    out_path.write_text("\n".join(lines) + "\n", encoding="utf-8")
    return summary


def _explicit_reference() -> bool:
    return any(os.environ.get(n) for n in
               ("ROSETTA_GSSQUARED", "GSSQUARED_ROOT", "ROSETTA_GSSQUARED_BUILD"))


def reference_identity(gsq: Path, build: Path) -> dict:
    """This lane's oracle identity: the fork tree, its build revision, and the
    archives actually linked (it compiles fork source, so an exe hash would be
    the wrong identity -- LOOPX-01 B)."""
    import hashlib
    ident: dict = {"source": str(gsq), "build": str(build)}
    version = build / "generated" / "version.h"
    try:
        m = re.search(r'GIT_HASH\s+"([^"]+)"', version.read_text(errors="replace"))
        ident["build_git_hash"] = m.group(1) if m else None
    except OSError:
        ident["build_git_hash"] = None
    try:
        rev = subprocess.run(["git", "-C", str(gsq), "rev-parse", "HEAD"],
                             capture_output=True, text=True, timeout=30)
        ident["source_head"] = rev.stdout.strip() if rev.returncode == 0 else None
    except (OSError, subprocess.SubprocessError):
        ident["source_head"] = None
    ident["archives"] = {}
    for name in GSQ_LIBS:
        p = build / "lib" / name
        if p.is_file():
            ident["archives"][name] = hashlib.sha256(p.read_bytes()).hexdigest()
    return ident


def judge(ros_lines, gsq_lines, out_path: Path, allow_path: Path) -> int:
    try:
        allow = load_allowlist(allow_path)
    except (OSError, ValueError) as e:
        print(f"FAIL: lib65816_cpu_differential - cannot read allowlist: {e}")
        return 1
    summary = compare(ros_lines, gsq_lines, out_path)
    problems = evaluate(ros_lines, gsq_lines, allow)
    print(summary)
    print(f"evidence: {out_path}")
    if problems:
        with out_path.open("a", encoding="utf-8") as fh:
            fh.write("\nFAILED against " + str(allow_path) + ":\n")
            fh.writelines(f"  {p}\n" for p in problems)
        print(f"FAIL: lib65816_cpu_differential - {len(problems)} divergence(s) not "
              f"accounted for by {allow_path.name}:")
        for p in problems:
            print(f"  {p}")
        return 1
    print(f"PASS: lib65816_cpu_differential - every difference is allowlisted "
          f"({len(allow.get('known_differences', []))} known, exact fields and values)")
    return 0


def main() -> int:
    import argparse
    ap = argparse.ArgumentParser(description=__doc__,
                                 formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--selftest", action="store_true")
    ap.add_argument("--replay-compare", nargs=2, metavar=("ROS", "GSQ"), type=Path)
    ap.add_argument("--allow", type=Path, default=ALLOWLIST)
    args = ap.parse_args()

    reference_contract_test()
    if args.selftest:
        return 0
    if args.replay_compare:
        ros_path, gsq_path = args.replay_compare
        ros_lines = [ln for ln in ros_path.read_text(encoding="utf-8").splitlines() if ln.strip()]
        gsq_lines = [ln for ln in gsq_path.read_text(encoding="utf-8").splitlines() if ln.strip()]
        return judge(ros_lines, gsq_lines, ros_path.parent / "compare.txt", args.allow)

    selected_workdir=os.environ.get('ROSETTA_CPU_DIFF_WORKDIR')
    workdir=Path(selected_workdir if selected_workdir else tempfile.mkdtemp(prefix='rosetta-cpu-diff-'))
    workdir.mkdir(parents=True, exist_ok=True)

    try:
        gsq = _gsq_root()
    except ReferenceConfigError as e:
        print(f"FAIL: lib65816_cpu_differential - {e}")   # INT-16: never a skip
        return 1

    gcc, gpp = _which("gcc"), _which("g++")
    if not gcc:
        return _skip("gcc not found on PATH")

    try:
        ros_exe = build_ros(workdir, gcc)
    except Exception as e:
        print(f"FAIL: Rosetta side build: {e}")
        return 2

    env = os.environ.copy()
    if gsq is None:
        # Still prove Rosetta side runs alone.
        r = _run([str(ros_exe)], cwd=str(workdir), capture_output=True, text=True)
        (workdir / "ros.txt").write_text(r.stdout or "", encoding="utf-8")
        print(f"Rosetta-only vectors emitted: {len((r.stdout or '').splitlines())}")
        return _skip("GSSquared prebuilt libs not found (set ROSETTA_GSSQUARED)")

    if not gpp:
        return _skip("g++ not found on PATH (needed for gsq_side)")

    # SDL / emulator DLL search path on Windows
    selected_build=reference_build(gsq)
    env["PATH"] = str(selected_build) + os.pathsep + env.get("PATH", "")

    try:
        gsq_exe = build_gsq(workdir, gpp, gsq,selected_build)
    except Exception as e:
        if _explicit_reference():
            print(f"FAIL: lib65816_cpu_differential - the explicitly configured "
                  f"reference is unusable: {e}")
            return 1
        return _skip(f"gsq_side build unavailable: {e}")

    r1 = _run([str(ros_exe)], cwd=str(workdir), capture_output=True, text=True, env=env)
    r2 = _run([str(gsq_exe)], cwd=str(workdir), capture_output=True, text=True, env=env)
    if r1.returncode != 0:
        print("FAIL: ros_side exited", r1.returncode, r1.stderr)
        return 2
    if r2.returncode != 0:
        print("FAIL: gsq_side exited", r2.returncode, r2.stderr)
        return 1
    (workdir / "ros.txt").write_text(r1.stdout, encoding="utf-8")
    (workdir / "gsq.txt").write_text(r2.stdout, encoding="utf-8")
    import json
    identity = reference_identity(gsq, selected_build)
    (workdir / "identity.json").write_text(json.dumps(identity, indent=2) + "\n",
                                           encoding="utf-8")
    print(f"reference: GSSquared source={gsq} (HEAD {identity.get('source_head')}) "
          f"build={selected_build} (GIT_HASH {identity.get('build_git_hash')}); "
          f"identity: {workdir / 'identity.json'}")
    ros_lines = [ln for ln in r1.stdout.splitlines() if ln.strip()]
    gsq_lines = [ln for ln in r2.stdout.splitlines() if ln.strip()]
    return judge(ros_lines, gsq_lines, workdir / "compare.txt", args.allow)


if __name__ == "__main__":
    sys.exit(main())
