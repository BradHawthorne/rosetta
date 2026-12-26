#!/usr/bin/env python3
"""value_harness.py -- Tier-1 compile/assemble/link/run/assert-VALUE harness.

Closes the audit's systemic pattern #8: the compiler test suites assert that
generated assembly *contains* an instruction, never that the program *computes
the right answer*. A wrong-but-well-formed program (inverted operand, wrong
constant, misordered code) sails through a substring check and fails only on
hardware. This harness runs the artifact through the lib65816 simulator and
asserts the computed memory, so a wrong answer fails the build.

Three case shapes:
  - lang="asm"           : a standalone .s (self-tests / anti-tests)
  - lang="c"             : a single C translation unit, no runtime
  - lang="c", runtime=1  : C with `void main(void)`, linked with a JSL-main
                           wrapper + the stdlib runtime (rt.s) -- the shape the
                           regression battery uses so it can exercise the 32/64
                           -bit arithmetic and shift routines.

Run directly:
    python tools/value_harness.py            # self-test + regression + xfail
    python tools/value_harness.py -v         # verbose (show logs)
Exit 0 iff every expect_pass case passed AND every xfail case still fails
(an xfail that starts passing is a *good* surprise but must be acknowledged by
flipping it, so it is reported and fails the run until then).

Sandbox note: `export PATH=/c/msys64/ucrt64/bin:$PATH` first, or cc1plus dies
silently (libmpfr-6.dll). Skips gracefully (exit 0) if the toolchain/sim_runner
is not built, so it never blocks a fresh checkout.
"""
import hashlib, os, re, sys, subprocess, tempfile, shutil

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))


def _find(*cands):
    for c in cands:
        p = os.path.join(ROOT, c)
        if os.path.exists(p):
            return p
    return None


def _explicit(flag):
    """Read `--flag PATH` from argv.

    Ledger INT-19.  Tools used to be discovered ONLY by probing `build/` under
    the *source* root, while CMake registered this test with no arguments -- so
    `CMAKE_BINARY_DIR` was ignored entirely and a run from any other build tree
    silently exercised whatever happened to be in `./build/`.  On a machine with
    both, the mismatch was invisible; the harness had been re-testing binaries
    three weeks older than the ones just built.

    An explicitly-passed path that does not exist is a hard error, never a skip:
    the caller stated which toolchain it wanted measured.
    """
    if flag not in sys.argv:
        return None
    i = sys.argv.index(flag)
    if i + 1 >= len(sys.argv):
        print(f"FATAL: {flag} given with no path", file=sys.stderr)
        sys.exit(2)
    p = sys.argv[i + 1]
    if not os.path.exists(p):
        print(f"FATAL: {flag} points at {p!r}, which does not exist. "
              f"Refusing to fall back to a discovered binary -- that would "
              f"measure a different toolchain than the caller asked for.",
              file=sys.stderr)
        sys.exit(2)
    return p


def _explicit_str(flag):
    """Read `--flag VALUE` from argv (no existence check)."""
    if flag in sys.argv:
        i = sys.argv.index(flag)
        if i + 1 < len(sys.argv):
            return sys.argv[i + 1]
    return None


CC  = _explicit("--cc")  or _find("build/apps/cciigs/cciigs.exe",  "build/apps/cciigs/Release/cciigs.exe")
AS  = _explicit("--as")  or _find("build/apps/asmiigs/asmiigs.exe", "build/apps/asmiigs/Release/asmiigs.exe")
LN  = _explicit("--ln")  or _find("build/apps/linkiigs/linkiigs.exe","build/apps/linkiigs/Release/linkiigs.exe")
RUN = _explicit("--sim") or _find("build/sim_runner.exe", "build/sim_runner")
# Ledger TST-06: the Pascal lane. Until this existed there was NO value oracle
# for Pascal at all -- every pciigs test asserted on emitted text, so a program
# that assembled and linked but computed the wrong answer was indistinguishable
# from a correct one. Eight severity-1 Pascal defects (PC-01..PC-08) sat behind
# that gap.
PC   = _explicit("--pc")   or _find("build/apps/pciigs/pciigs.exe",  "build/apps/pciigs/Release/pciigs.exe")
DUMP = _explicit("--dump") or _find("build/apps/dumpiigs/dumpiigs.exe", "build/apps/dumpiigs/Release/dumpiigs.exe",
                                 "build/apps/dumpiigs/dumpiigs", "build/apps/dumpiigs/Debug/dumpiigs.exe")
RT_SRC = os.path.join(ROOT, "stdlib", "runtime", "rt.s")
CRT0_SRC = os.path.join(ROOT, "stdlib", "runtime", "crt0.s")
INCDIR = os.path.join(ROOT, "apps", "cciigs", "include")

# Ledger LOOPX-03.  The result slot.  It was the literal $4000 -- and linked
# images load at $2000 and carry the ~12.7 KB runtime, so $4000 sat inside
# rt's CODE (~LTOF+$3E in one layout, ~FTOI in another).  A case that stored
# its first result there overwrote a routine a later statement called, and a
# wild read of the slot could be satisfied by code bytes.  The slot is now in
# bank $01, which no linked image reaches (an image loads at $00:2000 and is
# one bank), so it is out of the image by construction rather than by layout.
# C sources name it VH_RESULT (a 24-bit constant; cciigs pointers are 4 bytes
# and stores through them are long-indirect), assembly sources name it with a
# GEQU of the same value, and asserts use RES.  run_case refuses any literal
# assert address that falls inside the linked image, so a case that slips back
# to an in-image address fails instead of reading code.
#
# Ledger LOOPX-05: and it must be RAM on the machine.  It was $01:F000, which
# the simulator holds as flat RAM -- but on a IIgs banks $00 and $01 map
# $C000-$FFFF to I/O and the language card, so that address reads ROM unless
# the LC is switched in, and the GSSquared lane's load there "reads back
# wrong -- nothing is backing that address".  $01:B000 is ordinary bank-1
# RAM, clear of the $0400-$0BFF text and $2000-$9FFF SHR shadow ranges.
RESULT_SLOT = 0x01B000
RESULT_WINDOW = 0x100              # $01:B000-$01:B0FF is declared writable
RES = RESULT_SLOT
_C_PRELUDE = f"#define VH_RESULT 0x{RESULT_SLOT:08X}L\n"
_ASM_PRELUDE = f"VH_RESULT gequ ${RESULT_SLOT:06X}\n"

# PHK/PLB: the data bank is the program bank on every backend.  sim_runner
# starts with DBR=$00 anyway; the GSSquared lane (tools/value_dual.py, ledger
# LOOPX-05) starts on a booted machine with DBR=$E1 and its CTRL rail cannot
# set DBR (fork companion F4), so the wrapper states it.
WRAPPER = ("        LONGA ON\n        LONGI ON\n"
           "start   START\n        IMPORT main\n        PHK\n        PLB\n"
           "        JSL main\n        STP\n        END\n")


def _sh(args):
    return subprocess.run(args, capture_output=True, text=True)


# rt.o is identical for every runtime case; assemble it once and cache it.
#
# Ledger LOOPA-15 / LOOPAUDIT A49.  The cache was ONE path,
# tempfile.gettempdir()/vh_rt.o, shared by every concurrent harness process
# from every build tree: two trees (or two ctest workers) overwrote it in turn,
# so one build's value cases could link another build's runtime, or a
# half-copied one -- INT-19's class of defect.  The object is now keyed by the
# build tree (the assembler's directory), the assembler's bytes, and the bytes
# of rt.s and every file it COPYs, and it is written to a private temp file in
# the cache directory and renamed into place atomically, so a reader can only
# ever see a complete object of the right key.
_RT_CACHE = {}
_COPY_RE = re.compile(r"^\s+(?:COPY|INCLUDE|APPEND|MCOPY)\s+'?([^\s']+)'?",
                      re.IGNORECASE | re.MULTILINE)


def _runtime_sources(rt_src):
    """rt.s and every file it COPYs/INCLUDEs, recursively, in first-seen order."""
    seen, order = set(), []

    def walk(p):
        p = os.path.abspath(p)
        if p in seen:
            return
        seen.add(p)
        order.append(p)
        try:
            with open(p, encoding="latin-1") as f:
                text = f.read()
        except OSError:
            return
        for m in _COPY_RE.finditer(text):
            walk(os.path.join(os.path.dirname(p), m.group(1)))

    walk(rt_src)
    return order


def runtime_cache_key(asm, rt_src):
    """Key for the cached runtime object: build tree + assembler + sources."""
    h = hashlib.sha256()
    asm = os.path.realpath(asm)
    h.update(os.path.normcase(os.path.dirname(asm)).encode("utf-8"))
    with open(asm, "rb") as f:
        h.update(hashlib.sha256(f.read()).digest())
    for p in _runtime_sources(rt_src):
        h.update(os.path.normcase(p).encode("utf-8"))
        try:
            with open(p, "rb") as f:
                h.update(hashlib.sha256(f.read()).digest())
        except OSError:
            h.update(b"<missing>")
    return h.hexdigest()[:32]


def build_runtime_cached(asm, rt_src, cache_dir):
    """Return (path, err): the runtime object for this key, built if absent."""
    os.makedirs(cache_dir, exist_ok=True)
    final = os.path.join(cache_dir, f"rt-{runtime_cache_key(asm, rt_src)}.o")
    if os.path.isfile(final):
        return final, None
    fd, part = tempfile.mkstemp(prefix="rt-", suffix=".part", dir=cache_dir)
    os.close(fd)
    try:
        r = _sh([asm, rt_src, "-o", part])
        if r.returncode:
            return None, f"rt.s asm rc={r.returncode} {r.stderr.strip()}"
        try:
            os.replace(part, final)            # atomic within one directory
        except OSError:
            # Windows refuses to replace a file another process has open.  A
            # concurrent builder of the SAME key put it there, and the key
            # covers everything that determines its bytes, so it is ours too.
            if not os.path.isfile(final):
                raise
    finally:
        if os.path.exists(part):
            os.remove(part)
    return final, None


def _runtime_obj(tmp):
    key = (AS, RT_SRC)
    if key not in _RT_CACHE:
        cache_dir = os.path.join(tempfile.gettempdir(), "rosetta_value_harness")
        path, err = build_runtime_cached(AS, RT_SRC, cache_dir)
        if err:
            return None, err
        _RT_CACHE[key] = path
    return _RT_CACHE[key], None


def _crt0_obj(tmp):
    """The real crt0, for `gsos` cases (ledger LOOPA-01): the program is
    entered the way GS/OS enters it, not through the JSL-main wrapper.
    Cached like rt.o (ledger LOOPA-15): keyed by build tree, assembler and
    source bytes, built atomically."""
    key = (AS, CRT0_SRC)
    if key not in _RT_CACHE:
        cache_dir = os.path.join(tempfile.gettempdir(), "rosetta_value_harness")
        path, err = build_runtime_cached(AS, CRT0_SRC, cache_dir)
        if err:
            return None, err.replace("rt.s asm", "crt0.s asm")
        _RT_CACHE[key] = path
    return _RT_CACHE[key], None


def run_case(case, keep=False, opt=None, artifacts=None):
    """Return (ok: bool, log: str). ok reflects the run, not expect_pass.

    `artifacts`, when a dict, keeps the work directory and receives what a
    second backend needs to run the same image (ledger LOOPX-05): tmp, objs
    (entry first), omf, load, asserts (resolved (addr, width, value) rows),
    simstat (the SIMSTAT fields), writes (the sim's NDJSON store log) and
    sim_ok.  The caller removes tmp.

    `opt` is an optimisation flag such as "-O2", or None for the compiler's
    default.  Ledger CG-02 / TST-05: this harness never passed one, so the
    entire optimizer stack was unexercised -- and `-O1`/`-O2` miscompiled every
    program tested, scoring 0 of 48 against 44 of 48 at the default.  A lane
    that only ever runs the default cannot see that.
    """
    for tool, name in ((AS, "asmiigs"), (LN, "linkiigs"), (RUN, "sim_runner")):
        if not tool:
            return None, f"SKIP: missing {name}"
    if case.get("lang") == "c" and not CC:
        return None, "SKIP: missing cciigs"
    if case.get("lang") == "pascal" and not PC:
        return None, "SKIP: missing pciigs"

    tmp = tempfile.mkdtemp(prefix="vh_")
    if artifacts is not None:
        keep = True
        artifacts["tmp"] = tmp
    log, objs = [], []
    unit_objs = []
    try:
        base = case["name"]
        for fn, body in case.get("includes", {}).items():
            open(os.path.join(tmp, fn), "w", newline="\n").write(body)

        if case.get("lang") == "pascal":
            # Ledger PC-05: a case may declare UNITS, compiled first so
            # their .sym files exist when the program's `uses` runs. Each
            # unit is assembled and linked alongside the program, which is
            # what makes a cross-unit CALL observable at all -- the defect
            # was in what the caller pushed, so nothing short of running it
            # distinguishes right from wrong.
            for uname, usrc in case.get("units", {}).items():
                upath = os.path.join(tmp, uname + ".pas")
                open(upath, "w", newline="\n").write(usrc)
                r = _sh([PC, upath, "-o", os.path.join(tmp, uname + ".s")])
                log.append(f"pciigs[{uname}] rc={r.returncode} {r.stderr.strip()}")
                if r.returncode: return False, "\n".join(log)
                uo = os.path.join(tmp, uname + ".o")
                r = _sh([AS, os.path.join(tmp, uname + ".s"), "-o", uo])
                log.append(f"asmiigs[{uname}] rc={r.returncode} {r.stderr.strip()}")
                if r.returncode: return False, "\n".join(log)
                unit_objs.append(uo)
            ppath = os.path.join(tmp, base + ".pas")
            open(ppath, "w", newline="\n").write(case["src"])
            spath = os.path.join(tmp, base + ".s")
            pc_cmd = [PC, ppath, "-o", spath, "-I", tmp]
            if opt: pc_cmd.insert(1, opt)
            r = _sh(pc_cmd)
            log.append(f"pciigs rc={r.returncode} {r.stderr.strip()}")
            if r.returncode: return False, "\n".join(log)
        elif case.get("lang") == "c":
            # Ledger CC-67: a C case may declare UNITS too -- more C files,
            # compiled at the same level and linked after the main one, so a
            # reference from one unit to another's object is observable.
            for uname, usrc in case.get("units", {}).items():
                upath = os.path.join(tmp, uname + ".c")
                open(upath, "w", newline="\n").write(_C_PRELUDE + usrc)
                us = os.path.join(tmp, uname + ".s")
                u_cmd = [CC, "-I", INCDIR] + list(case.get("cflags", [])) + [upath, "-o", us]
                if opt: u_cmd.insert(1, opt)
                r = _sh(u_cmd)
                log.append(f"cciigs[{uname}] rc={r.returncode} {r.stderr.strip()}")
                if r.returncode: return False, "\n".join(log)
                uo = os.path.join(tmp, uname + ".o")
                r = _sh([AS, us, "-o", uo])
                log.append(f"asmiigs[{uname}] rc={r.returncode} {r.stderr.strip()}")
                if r.returncode: return False, "\n".join(log)
                unit_objs.append(uo)
            cpath = os.path.join(tmp, base + ".c")
            # "encoding": "latin-1" writes each code point below 256 as that byte
            open(cpath, "w", newline="\n", encoding=case.get("encoding")).write(_C_PRELUDE + case["src"])
            spath = os.path.join(tmp, base + ".s")
            # a case may carry its own compiler flags (e.g. ["--std=gnu11"] for GNU mode)
            cc_cmd = [CC, "-I", INCDIR] + list(case.get("cflags", [])) + [cpath, "-o", spath]
            if opt: cc_cmd.insert(1, opt)
            r = _sh(cc_cmd)
            log.append(f"cciigs rc={r.returncode} {r.stderr.strip()}")
            if r.returncode: return False, "\n".join(log)
        else:
            spath = os.path.join(tmp, base + ".s")
            open(spath, "w", newline="\n").write(_ASM_PRELUDE + case["src"])

        opath = os.path.join(tmp, base + ".o")
        r = _sh([AS, spath, "-o", opath, "-I", tmp])
        log.append(f"asmiigs rc={r.returncode} {r.stderr.strip()}")
        if r.returncode: return False, "\n".join(log)
        objs.append(opath)

        if case.get("runtime"):
            if case.get("gsos"):
                # Ledger LOOPA-01: link the shipped crt0 as the entry and let
                # sim_runner --gsos enter it as GS/OS does (DBR=$E1, a bank-$00
                # direct page/stack, the program wherever it was loaded).
                wo, err = _crt0_obj(tmp)
                if err: return False, "\n".join(log + [err])
            else:
                wpath = os.path.join(tmp, "wrap.s"); wo = os.path.join(tmp, "wrap.o")
                open(wpath, "w", newline="\n").write(WRAPPER)
                r = _sh([AS, wpath, "-o", wo])
                if r.returncode: return False, "\n".join(log + [f"wrap asm rc={r.returncode} {r.stderr.strip()}"])
            rt_o, err = _runtime_obj(tmp)
            if err: return None, "SKIP: " + err
            objs = [wo, opath] + unit_objs + [rt_o]   # entry, main, units, runtime

        mpath = os.path.join(tmp, base + ".omf")
        r = _sh([LN] + objs + ["-o", mpath])
        log.append(f"linkiigs rc={r.returncode} {r.stderr.strip()}")
        if r.returncode: return False, "\n".join(log)

        # An assert address may be a SYMBOL NAME. pciigs exports every global,
        # so the harness asks the linked image where it landed instead of
        # hard-coding a layout the next codegen change would invalidate.
        # `dumpiigs` is the reader rather than a private OMF parser here: a
        # format bug is invisible to a checker built from the same
        # understanding that produced it (cf. ledger DSM-04).
        symtab = None
        resolved = []
        # `layout_asserts` read what the LINKER placed (alignment, data
        # layout): their value comes from the loaded image by design, so they
        # are exempt from the in-image refusal and from --require-written.
        tagged = [(a, w, v, False) for (a, w, v) in case["asserts"]] + \
                 [(a, w, v, True) for (a, w, v) in case.get("layout_asserts", [])]
        for (a, w, v, layout) in tagged:
            if isinstance(a, str):
                if symtab is None:
                    if not DUMP:
                        return None, "SKIP: missing dumpiigs (symbolic asserts)"
                    dtxt = _sh([DUMP, mpath]).stdout
                    # Ledger L65-04: exports are `$E7` GEQU now; `$E6` GLOBAL has
                    # no value field in the format.  Match either record.
                    symtab = dict(re.findall(
                        r"(?:GLOBAL|GEQU)\s+sym=(\S+).*?val=\$([0-9A-Fa-f]+)", dtxt))
                if a not in symtab:
                    return False, "\n".join(log + [f"symbol {a!r} not in the linked image"])
                addr = case.get("load", 0x2000) + int(symtab[a], 16)
            else:
                addr = a
            # exempt from the in-image refusal: symbolic or layout
            resolved.append((addr, w, v, isinstance(a, str) or layout, layout))
        asserts = [f"{a:X}:{w}={v & ((1<<w)-1):X}" + (",loaded" if layout else "")
                   for (a, w, v, _x, layout) in resolved]
        # Ledger LOOPX-03: the outcome vector, not just the asserted bytes.
        #   --check-sp         SP at the STP must equal SP at entry
        #   --check-writes     no store into executed bytes, and every store
        #                      inside a DECLARED window: the image, the stack/
        #                      DP window, the result slot, each asserted byte
        #                      and the case's own `allow_writes`
        #   --require-written  an asserted byte the run never stored fails,
        #                      so zeroed memory cannot satisfy an expected 0
        # The allowlist is what the case declares, never what a run was seen
        # to write.
        windows = [(RESULT_SLOT, RESULT_SLOT + RESULT_WINDOW - 1)]
        windows += [(a, a + w // 8 - 1) for (a, w, _v, _x, lay) in resolved if not lay]
        windows += list(case.get("allow_writes", []))
        opts = ["--check-sp", "--check-writes", "--require-written"] + \
               [f"--allow-write={lo:X}-{hi:X}" for (lo, hi) in windows]
        if case.get("expect_stop"):
            opts.append("--expect-stop=" + case["expect_stop"])
        if case.get("gsos"):
            opts.append("--gsos")
        if case.get("input") is not None:      # RT-09: console input
            opts.append("--input=" + case["input"])
        if artifacts is not None:
            opts.append("--writes=" + os.path.join(tmp, "sim.ndjson"))
        r = _sh([RUN] + opts + [mpath, format(case.get("load", 0x2000), "X")] + asserts)
        log.append(r.stdout.rstrip())
        if r.stderr.strip(): log.append(r.stderr.strip())
        ok = r.returncode == 0
        # A LITERAL assert address inside the linked image reads code or data
        # the image itself supplied, so it can pass without the program having
        # computed anything.  Refuse it.  Symbolic (Pascal global) asserts
        # resolve into the image by design and are exempt.
        m = re.search(r"image=\$([0-9A-F]+)-\$([0-9A-F]+)", r.stdout)
        if not m:
            log.append("REFUSED: sim_runner reported no image extent (SIMSTAT image=)")
            ok = False
        else:
            lo, hi = int(m.group(1), 16), int(m.group(2), 16)
            for (a, w, _v, exempt, _lay) in resolved:
                if not exempt and a <= hi and a + w // 8 - 1 >= lo:
                    log.append(f"REFUSED: literal assert address ${a:06X} lies inside the "
                               f"linked image ${lo:06X}-${hi:06X}; store results at "
                               f"VH_RESULT/RES (${RESULT_SLOT:06X}) instead")
                    ok = False
        if artifacts is not None:
            m_st = re.search(r"^SIMSTAT (.*)$", r.stdout, re.M)
            artifacts.update({
                "objs": list(objs), "omf": mpath, "load": case.get("load", 0x2000),
                "asserts": [(a, w, v) for (a, w, v, _x, lay) in resolved if not lay],
                "simstat": dict(re.findall(r"(\w+)=(\S+)", m_st.group(1))) if m_st else {},
                "writes": os.path.join(tmp, "sim.ndjson"), "sim_ok": ok})
        return ok, "\n".join(log)
    finally:
        if not keep:
            shutil.rmtree(tmp, ignore_errors=True)


# ---------------------------------------------------------------------------
# Cases. `_c(name, body, [(addr,width,value)...])` builds a runtime C program
# whose `main` stores results, so the regression battery reads like the ad-hoc
# probes that found each bug. Every entry here guards a specific committed fix.
# ---------------------------------------------------------------------------
def _c(name, body, asserts, xfail=False):
    return {"name": name, "lang": "c", "runtime": True, "load": 0x2000,
            "src": "void main(void){ " + body + " }\n", "asserts": asserts,
            "expect_pass": not xfail, "xfail": xfail}

P = lambda a, w, v: (a, w, v)

SELFTEST = [
    {   # correct IIgs value flows through to the computed result
        "name": "wincontent_ok", "lang": "asm", "load": 0x2000,
        "includes": {"win.equ": "wInContent gequ $0013\n"},
        "src": "        LONGA ON\n        LONGI ON\n        INCLUDE 'win.equ'\n"
               "t START\n        LDA #wInContent\n        INC A\n        STA >VH_RESULT\n        STP\n        END\n",
        "asserts": [P(RES, 16, 0x14)], "expect_pass": True,
    },
    {   # anti-test: the Mac-regressed value must FAIL the same assertion
        "name": "wincontent_mac_regression", "lang": "asm", "load": 0x2000,
        "includes": {"win.equ": "wInContent gequ $0003\n"},
        "src": "        LONGA ON\n        LONGI ON\n        INCLUDE 'win.equ'\n"
               "t START\n        LDA #wInContent\n        INC A\n        STA >VH_RESULT\n        STP\n        END\n",
        "asserts": [P(RES, 16, 0x14)], "expect_pass": False,
    },

    # ---- Ledger LOOPX-03: the oracle itself must be able to fail ----------
    # Each of these computes and stores the RIGHT value and then does
    # something the value alone cannot show.  Every one passed before the
    # outcome vector existed.
    {   # writes its result, then leaves a word on the stack: SP imbalance
        "name": "anti_result_then_stack_imbalance", "lang": "asm", "load": 0x2000,
        "src": "        LONGA ON\n        LONGI ON\n"
               "t START\n        LDA #$0014\n        STA >VH_RESULT\n        PHA\n        STP\n        END\n",
        "asserts": [P(RES, 16, 0x14)], "expect_pass": False,
    },
    # writes its result, then zeroes the return address the wrapper's JSL
    # pushed (S was $1FFF, so $1FFD-$1FFF): main returns into $00:0000
    {"name": "anti_result_then_stack_clobber", "lang": "c", "runtime": True, "load": 0x2000,
     "src": "void main(void){ volatile int*p=(int*)VH_RESULT; volatile char*s=(char*)0x1FFDL;"
            " *p=42; s[0]=0; s[1]=0; s[2]=0; }\n",
     "asserts": [P(RES, 16, 42)], "expect_pass": False, "xfail": False},
    # a store into main's own (executed) code bytes
    {"name": "anti_write_into_executed_code", "lang": "c", "runtime": True, "load": 0x2000,
     "src": "void main(void){ volatile int*p=(int*)VH_RESULT; volatile char*q=(char*)main;"
            " *q=*q; *p=42; }\n",
     "asserts": [P(RES, 16, 42)], "expect_pass": False, "xfail": False},
    # a store outside every declared window (here, bank 0 above the image)
    {"name": "anti_write_outside_footprint", "lang": "c", "runtime": True, "load": 0x2000,
     "src": "void main(void){ volatile int*p=(int*)VH_RESULT; volatile int*w=(int*)0xB000L;"
            " *w=1; *p=42; }\n",
     "asserts": [P(RES, 16, 42)], "expect_pass": False, "xfail": False},
    # an expected 0 that is never stored: zeroed memory must not satisfy it
    {"name": "anti_expected_zero_never_written", "lang": "c", "runtime": True, "load": 0x2000,
     "src": "void main(void){ volatile int*p=(int*)VH_RESULT; *p=42; }\n",
     "asserts": [P(RES, 16, 42), P(RES+2, 16, 0)], "expect_pass": False, "xfail": False},
    # a literal assert address inside the linked image is refused outright:
    # $2000 holds the wrapper's first opcode (PHK, $4B), so without the
    # refusal this "passes" by reading code bytes
    {"name": "anti_literal_assert_in_image", "lang": "c", "runtime": True, "load": 0x2000,
     "src": "void main(void){ volatile int*p=(int*)VH_RESULT; *p=42; }\n",
     "asserts": [P(RES, 16, 42), P(0x2000, 8, 0x4B)], "expect_pass": False, "xfail": False},
]

# Each guards a fix committed 2026-07-22. Regressing any one flips it red.
REGRESSION = [
    # -- 32-bit shift ABI (eb76f95) --
    _c("shl32",  "volatile long*p=(long*)VH_RESULT; long a=0x100; *p=a<<4;",       [P(RES,32,0x1000)]),
    _c("shr32",  "volatile long*p=(long*)VH_RESULT; long a=0x10000000; *p=a>>4;",  [P(RES,32,0x01000000)]),
    _c("ashr32", "volatile long*p=(long*)VH_RESULT; long a=-256; *p=a>>4;",        [P(RES,32,-16)]),
    _c("shrv32", "volatile long*p=(long*)VH_RESULT; long a=0x10000000; int n=4; *p=a>>n;", [P(RES,32,0x01000000)]),
    # -- 64-bit shift ABI (6f3d129) --
    _c("shl64",  "volatile long long*p=(long long*)VH_RESULT; long long a=1; *p=a<<40;", [P(RES,32,0), P(RES+4,32,0x100)]),
    # CG-08: zero-extension pushes `LDA #0 / PHA / PHA / PHA / PHX`.  The
    # native peephole folded `LDA #0 / PHA` into `PEA` without asking whether
    # A was still read, so the next two PHAs pushed the source's low word:
    # (unsigned)-2 widened to long long read $0000FFFEFFFEFFFE at -O1/-O2.
    {"name": "cg08_zext_quad", "lang": "c", "runtime": True, "load": 0x2000,
     "src": "int gi = -2; unsigned gu = 0x8001; unsigned char gb = 0xF0;\n"
            "void main(void){ long long c; unsigned long l; long long d, e;\n"
            "  c = (unsigned)gi; d = gu; e = gb; l = (unsigned)gi;\n"
            "  *(volatile long long *)VH_RESULT = c;\n"
            "  *(volatile long long *)(VH_RESULT + 8) = d;\n"
            "  *(volatile long long *)(VH_RESULT + 16) = e;\n"
            "  *(volatile unsigned long *)(VH_RESULT + 24) = l; }\n",
     "asserts": [P(RES, 32, 0x0000FFFE), P(RES+4, 32, 0), P(RES+8, 32, 0x8001),
                 P(RES+12, 32, 0), P(RES+16, 32, 0xF0), P(RES+20, 32, 0),
                 P(RES+24, 32, 0x0000FFFE)],
     "expect_pass": True, "xfail": False},
    # CC-11: a block-scope static had its own copy of the file-scope storage
    # chain without the string-into-char-array and long long arms, so
    # `static char digs[] = "0123456789ABCDEF"` and `static long long q = ...`
    # were each emitted as one word holding the low bits, and every access
    # past byte 1 read or wrote the next object.  `guard` is that object.
    {"name": "cc11_static_local_storage", "lang": "c", "runtime": True, "load": 0x2000,
     "src": "long long R64;\n"
            "char hex(int v) { static char digs[] = \"0123456789ABCDEF\"; return digs[v & 15]; }\n"
            "int pad(void) { static char d[20] = \"ab\"; static int guard = 0x1234;\n"
            "  d[19] = 'z'; return d[1] * 256 + d[2] + d[19] + guard; }\n"
            "int sz(void) { static char s[] = \"hello\"; return sizeof(s) * 256 + s[4]; }\n"
            "void ll(void) { static long long q = 0x123456789ALL; static int g2 = 7;\n"
            "  q = q + g2; R64 = q; }\n"
            "void main(void){ ll(); ll();\n"
            "  *(volatile int *)VH_RESULT = hex(10) * 256 + hex(31);\n"
            "  *(volatile int *)(VH_RESULT + 2) = pad();\n"
            "  *(volatile int *)(VH_RESULT + 4) = sz();\n"
            "  *(volatile long *)(VH_RESULT + 6) = (long)R64;\n"
            "  *(volatile long *)(VH_RESULT + 10) = (long)(R64 >> 32); }\n",
     "asserts": [P(RES, 16, ord('A') * 256 + ord('F')),
                 P(RES+2, 16, 0x6200 + ord('z') + 0x1234),
                 P(RES+4, 16, 6 * 256 + ord('o')),
                 P(RES+6, 32, 0x345678A8), P(RES+10, 32, 0x12)],
     "expect_pass": True, "xfail": False},
    # CC-14: the initializer engine.  Static brace elision (`m` emitted
    # {1,0},{2,0} and dropped 3 and 4), a long long element (four bytes
    # written), bit-field members (both stored at the unit, whole width),
    # a designator chain followed by positional values, the zeroing of an
    # automatic object's uninitialized part (`b[1..3]` were the stack's
    # leftovers -- dirty() leaves 0x5555 there first), a whole struct member
    # from an expression, and a compound literal.
    {"name": "cc14_initializer_engine", "lang": "c", "runtime": True, "load": 0x2000,
     "src": "struct p { int a, b; }; struct q { int a[2]; int b; };\n"
            "struct bf { unsigned a : 3; unsigned b : 5; unsigned c : 8; };\n"
            "struct n { struct p s; int c; };\n"
            "int m[2][2] = { 1, 2, 3, 4 };\n"
            "struct p v[] = { 1, 2, 3, 4 };\n"
            "long long L[2] = { 0x100000002LL, -3 };\n"
            "struct bf B = { 5, 17, 200 };\n"
            "struct n N = { .s.a = 7, 8, 9 };\n"
            "int G[2][3] = { [1][2] = 7, [0][1] = 5, 6 };\n"
            "long long K = -9223372036854775807LL - 1;\n"
            "unsigned long long U[1] = { (1ULL << 40) + 3 };\n"
            "void dirty(void) { volatile int d[16]; int i; for (i = 0; i < 16; i++) d[i] = 0x5555; }\n"
            "int f_auto(int k) { int b[4] = { k }; struct q w = { 1, 2 }; return b[1] + b[2] + b[3] + w.b + b[0]; }\n"
            "int f_bf(int x) { struct bf b = { 1, x, 3 }; return b.a + b.b * 8 + b.c * 256; }\n"
            "int f_chain(void) { struct n z = { .s.b = 4, 5 }; return z.s.a * 100 + z.s.b * 10 + z.c; }\n"
            "int f_whole(void) { struct p s = { 6, 7 }; struct n z = { s, 1 }; return z.s.a * 100 + z.s.b * 10 + z.c; }\n"
            "int f_cl(void) { int *p = (int[4]){ [2] = 9 }; return p[0] + p[1] + p[2] + p[3]; }\n"
            "int f_cs(void) { struct p s; s.a = 1; s = (struct p){ .b = 3 }; return s.a * 10 + s.b; }\n"
            "void main(void){\n"
            "  *(volatile int *)VH_RESULT = m[0][1] * 100 + m[1][0] * 10 + m[1][1];\n"
            "  *(volatile int *)(VH_RESULT + 2) = (int)(sizeof(v) / sizeof(v[0])) * 256 + v[1].b;\n"
            "  *(volatile long *)(VH_RESULT + 4) = (long)(L[0] >> 32) * 1000 + (long)(L[0] & 0xFFFF);\n"
            "  *(volatile long *)(VH_RESULT + 8) = (long)L[1];\n"
            "  *(volatile int *)(VH_RESULT + 12) = (int)(L[1] >> 32);\n"
            "  *(volatile unsigned *)(VH_RESULT + 14) = B.a + B.b * 8 + B.c * 256;\n"
            "  *(volatile int *)(VH_RESULT + 16) = N.s.a * 100 + N.s.b * 10 + N.c;\n"
            "  dirty(); *(volatile int *)(VH_RESULT + 18) = f_auto(5);\n"
            "  dirty(); *(volatile int *)(VH_RESULT + 20) = f_bf(17);\n"
            "  dirty(); *(volatile int *)(VH_RESULT + 22) = f_chain();\n"
            "  dirty(); *(volatile int *)(VH_RESULT + 24) = f_whole();\n"
            "  dirty(); *(volatile int *)(VH_RESULT + 26) = f_cl();\n"
            "  dirty(); *(volatile int *)(VH_RESULT + 28) = f_cs();\n"
            "  *(volatile int *)(VH_RESULT + 30) = G[0][1] * 100 + G[0][2] * 10 + G[1][2];\n"
            "  *(volatile long *)(VH_RESULT + 32) = (long)(K >> 32);\n"
            "  *(volatile long *)(VH_RESULT + 36) = (long)(U[0] >> 32) * 16 + (long)(U[0] & 0xF); }\n",
     "asserts": [P(RES, 16, 234), P(RES+2, 16, 2 * 256 + 4), P(RES+4, 32, 1002),
                 P(RES+8, 32, 0xFFFFFFFD), P(RES+12, 16, 0xFFFF),
                 P(RES+14, 16, 5 + 17 * 8 + 200 * 256), P(RES+16, 16, 789),
                 P(RES+18, 16, 5), P(RES+20, 16, 1 + 17 * 8 + 3 * 256),
                 P(RES+22, 16, 45), P(RES+24, 16, 671), P(RES+26, 16, 9),
                 P(RES+28, 16, 3), P(RES+30, 16, 567), P(RES+32, 32, 0x80000000),
                 P(RES+36, 32, 256 * 16 + 3)],
     "expect_pass": True, "xfail": False},
    # CC-15: bit-field access.  The struct type came from the base node's
    # ->type, which a subscript does not carry, so `v[i].b` was read and
    # stored as the whole unit; compound assignment and ++/-- had no
    # bit-field path through any base.  Each result below was wrong before.
    {"name": "cc15_bitfield_access", "lang": "c", "runtime": True, "load": 0x2000,
     "src": "struct B { short m0; unsigned b2 : 8; unsigned b3 : 6; int s : 4; };\n"
            "struct C { unsigned char lo : 3; unsigned char hi : 5; unsigned char next; };\n"
            "struct B g = { 0, 99, 28, -3 };\n"
            "struct B v[3] = { { 0, 99, 28, -3 }, { 0, 1, 2, 3 }, { 0, 5, 6, 7 } };\n"
            "struct C c[2] = { { 1, 2, 77 }, { 3, 4, 88 } };\n"
            "void main(void){\n"
            "  int i = 1, k = 0; long big = 70001L; struct B *p = &g; int x;\n"
            "  *(volatile int *)VH_RESULT = v[0].b2 * 100 + v[i].b3;\n"
            "  *(volatile int *)(VH_RESULT + 2) = v[0].s;\n"
            "  v[i].b2 = 7;\n"
            "  *(volatile int *)(VH_RESULT + 4) = v[1].b3 * 1000 + v[1].b2 * 10 + v[1].s;\n"
            "  g.b2 += 5; g.b3++;\n"
            "  *(volatile int *)(VH_RESULT + 6) = g.b2 * 100 + g.b3;\n"
            "  p->b3 -= 30;\n"
            "  *(volatile int *)(VH_RESULT + 8) = p->b3 * 1000 + p->b2;\n"
            "  x = g.b2++;\n"
            "  *(volatile int *)(VH_RESULT + 10) = x * 256 + g.b2;\n"
            "  g.s = 7; x = g.s++;\n"
            "  *(volatile int *)(VH_RESULT + 12) = x * 100 + g.s;\n"
            "  v[k++].b3 += 1;\n"
            "  *(volatile int *)(VH_RESULT + 14) = k * 100 + v[0].b3;\n"
            "  x = (v[2].b2 *= 3);\n"
            "  *(volatile int *)(VH_RESULT + 16) = x * 10 + v[2].b3;\n"
            "  c[1].lo += 6; --c[0].hi;\n"
            "  *(volatile int *)(VH_RESULT + 18) = c[1].lo * 1000 + c[1].hi * 100 + c[0].hi;\n"
            "  *(volatile int *)(VH_RESULT + 20) = c[0].next + c[1].next;\n"
            "  g.b2 = 1; g.b2 += big;\n"
            "  *(volatile int *)(VH_RESULT + 22) = g.b2; }\n",
     "asserts": [P(RES, 16, 9902), P(RES+2, 16, 0xFFFD), P(RES+4, 16, 2073),
                 P(RES+6, 16, 10429), P(RES+8, 16, 63104), P(RES+10, 16, 104 * 256 + 105),
                 P(RES+12, 16, (7 * 100 - 8) & 0xFFFF), P(RES+14, 16, 129),
                 P(RES+16, 16, 156), P(RES+18, 16, 1401), P(RES+20, 16, 165),
                 P(RES+22, 16, (70001 + 1) & 0xFF)],
     "expect_pass": True, "xfail": False},
    # CC-16: bit-field layout is ORCA/C's (C 2.2.0 Parser.pas FieldList):
    # packed bit after bit from the byte a run starts, up to 32 bits a run,
    # whatever the declared types, in whole bytes.  It was one storage unit
    # per declared type, widths over 16 were refused, an unnamed bit-field
    # (`int : 5;`) and a constant-expression width (`W + 1`) were syntax
    # errors, and an anonymous union grew its struct by the SUM of its
    # members.  Raw bytes are read back through a union so the layout itself
    # is checked, not only the values.
    {"name": "cc16_bitfield_layout", "lang": "c", "runtime": True, "load": 0x2000,
     "src": "enum { W = 5 };\n"
            "struct A1 { int a : 4; int b : 4; };\n"
            "struct A2 { int a : 12; int b : 12; };\n"
            "struct A3 { unsigned long x : 20; unsigned y : 12; };\n"
            "struct A4 { long a : 20; long b : 20; };\n"
            "struct A5 { char c; int a : 3; int : 0; int b : 3; };\n"
            "struct A6 { int a : 3; int : 5; int b : 3; };\n"
            "union U1 { int a : 3; long b : 20; };\n"
            "struct A7 { int a : 5; struct { int x : 3; int y : 3; }; int c; };\n"
            "struct A8 { char c; union { int i; long l; }; char d; };\n"
            "struct A9 { long s : 20; int t : 4; };\n"
            "struct A10 { unsigned a : W; unsigned b : W + 1; };\n"
            "struct A11 { _Bool f : 1; unsigned g : 7; };\n"
            "struct A12 { int m0; unsigned : 0; long b : 28; signed char c; };\n"
            "struct A13 { long n : 10; unsigned char d; } g13 = { -512, 56 };\n"
            "long read13(struct A13 *p) { return p->n; }\n"
            "struct A6 i6 = { 5, 6 };\n"
            "struct A3 g3; struct A9 g9; long pad9 = -1L;\n"
            "void dirty(void) { volatile int d[16]; int i; for (i = 0; i < 16; i++) d[i] = 0x5555; }\n"
            "unsigned f_auto(void) { struct A6 l6 = { 5, 6 }; return *(unsigned *)&l6; }\n"
            "void main(void){\n"
            "  int k = 1; long x9;\n"
            "  union { struct A6 s; unsigned u; } w;\n"
            "  struct A6 s6, m1 = { 1, 2 }, m2 = { 3, -1 };\n"
            "  struct A7 a7; struct A8 a8; struct A10 a10; struct A11 a11; union U1 u1;\n"
            "  struct A12 a12 = { -1, -134217728L, -3 };\n"
            "  *(volatile int *)VH_RESULT = (int)(sizeof(struct A1) * 1000 + sizeof(struct A2) * 100\n"
            "      + sizeof(struct A3) * 10 + sizeof(struct A4));\n"
            "  *(volatile int *)(VH_RESULT + 2) = (int)(sizeof(struct A5) * 1000 + sizeof(struct A6) * 100\n"
            "      + sizeof(union U1) * 10 + sizeof(struct A7));\n"
            "  *(volatile int *)(VH_RESULT + 4) = (int)(sizeof(struct A8) * 100 + sizeof(struct A10) * 10\n"
            "      + sizeof(struct A11));\n"
            "  *(volatile unsigned *)(VH_RESULT + 6) = *(unsigned *)&i6;\n"
            "  dirty(); *(volatile unsigned *)(VH_RESULT + 8) = f_auto();\n"
            "  w.u = 0xFFFF; w.s.a = 0; w.s.b = 0;\n"
            "  *(volatile unsigned *)(VH_RESULT + 10) = w.u;\n"
            "  g3.x = 0xABCDEL; g3.y = 0x123;\n"
            "  *(volatile unsigned long *)(VH_RESULT + 12) = *(unsigned long *)&g3;\n"
            "  *(volatile unsigned long *)(VH_RESULT + 16) = g3.x;\n"
            "  g3.x += 0x60000L;\n"
            "  *(volatile unsigned long *)(VH_RESULT + 20) = *(unsigned long *)&g3;\n"
            "  g9.s = -5; g9.t = 3;\n"
            "  *(volatile long *)(VH_RESULT + 24) = g9.s;\n"
            "  *(volatile int *)(VH_RESULT + 28) = g9.t * 100 + (g9.s < 0);\n"
            "  *(volatile unsigned long *)(VH_RESULT + 30) = *(unsigned long *)&g9 & 0xFFFFFFL;\n"
            "  x9 = g9.s++;\n"
            "  *(volatile int *)(VH_RESULT + 34) = (int)x9 * 100 + (int)g9.s;\n"
            "  a10.a = 31; a10.b = 40; a10.a++;\n"
            "  *(volatile int *)(VH_RESULT + 36) = a10.a * 100 + a10.b;\n"
            "  a11.f = 2; a11.g = 0x7F;\n"
            "  *(volatile int *)(VH_RESULT + 38) = a11.f * 1000 + a11.g;\n"
            "  s6.a = 0; s6.b = 70006L;\n"
            "  *(volatile int *)(VH_RESULT + 40) = s6.b;\n"
            "  *(volatile int *)(VH_RESULT + 42) = (k ? m1 : m2).b * 10 + (k ? m2 : m1).a;\n"
            "  a7.a = 9; a7.x = 3; a7.y = -2; a7.c = 1000;\n"
            "  *(volatile int *)(VH_RESULT + 44) = a7.x * 100 + a7.y * 10 + a7.a;\n"
            "  a8.l = 0x12345678L; a8.c = 1; a8.d = 7;\n"
            "  *(volatile int *)(VH_RESULT + 46) = (int)((char *)&a8.d - (char *)&a8.c) * 100 + a8.d;\n"
            "  u1.b = 0xFFFFFL; u1.a = 2;\n"
            "  *(volatile long *)(VH_RESULT + 48) = u1.b;\n"
            "  *(volatile long *)(VH_RESULT + 52) = pad9;\n"
            "  *(volatile long *)(VH_RESULT + 56) = a12.b;\n"
            "  *(volatile int *)(VH_RESULT + 60) = a12.c * 100 + (int)sizeof(struct A12);\n"
            "  *(volatile long *)(VH_RESULT + 62) = read13(&g13) + g13.n; }\n",
     "asserts": [P(RES, 16, 1346), P(RES+2, 16, 3234), P(RES+4, 16, 621),
                 P(RES+6, 16, 0x0605), P(RES+8, 16, 0x0605), P(RES+10, 16, 0xF8F8),
                 P(RES+12, 32, 0x123ABCDE), P(RES+16, 32, 0xABCDE),
                 P(RES+20, 32, 0x1230BCDE), P(RES+24, 32, 0xFFFFFFFB),
                 P(RES+28, 16, 301), P(RES+30, 32, 0x3FFFFB),
                 P(RES+34, 16, (-500 - 4) & 0xFFFF), P(RES+36, 16, 40),
                 P(RES+38, 16, 1127), P(RES+40, 16, 0xFFFE), P(RES+42, 16, 23),
                 P(RES+44, 16, 3 * 100 - 2 * 10 + 9), P(RES+46, 16, 507), P(RES+48, 32, 0xFFFFFFFA),
                 P(RES+52, 32, 0xFFFFFFFF), P(RES+56, 32, 0xF8000000),
                 P(RES+60, 16, (-300 + 7) & 0xFFFF), P(RES+62, 32, (-1024) & 0xFFFFFFFF)],
     "expect_pass": True, "xfail": False},
    # CC-17: an integer constant expression was folded by an evaluator that
    # returns 0 for what it cannot fold; offsetof in its classic spelling was
    # one, so `char b[offsetof(R, m)]` had size 0 and `case offsetof(...)`
    # was case 0.  A floating constant cast to int (C 6.6p6) folds too.
    {"name": "cc17_constant_contexts", "lang": "c", "runtime": True, "load": 0x2000,
     "src": "struct R { long l; int i; char m; };\n"
            "enum { OM = (int)&((struct R *)0)->m, OI = (int)&((struct R *)0)->i };\n"
            "char b[(unsigned)&((struct R *)0)->m];\n"
            "char c[(int)2.5 + 1];\n"
            "_Static_assert(OM == 6, \"offsetof\");\n"
            "int t[4] = { [OI - 1] = 7 };\n"
            "int pick(int x) { switch (x) { case 0: return 1;\n"
            "  case (int)&((struct R *)0)->m: return 2; case OI: return 3; } return 4; }\n"
            "void main(void){\n"
            "  *(volatile int *)VH_RESULT = (int)sizeof b * 100 + (int)sizeof c * 10 + t[3];\n"
            "  *(volatile int *)(VH_RESULT + 2) = pick(0) * 1000 + pick(6) * 100 + pick(4) * 10 + pick(5);\n"
            "  *(volatile int *)(VH_RESULT + 4) = OM * 10 + OI; }\n",
     "asserts": [P(RES, 16, 6 * 100 + 3 * 10 + 7), P(RES+2, 16, 1234), P(RES+4, 16, 64)],
     "expect_pass": True, "xfail": False},
    # CC-18: only a switch body's top-level statements were searched for case
    # labels, so a label anywhere else was never dispatched to: the second of
    # `case 1: case 2:`, a `default:` under a case, a case inside a block or
    # an `if`, Duff's device, and a brace-less body.  Cases past 256 were
    # dropped.  A nested switch keeps its own labels.
    {"name": "cc18_switch_labels", "lang": "c", "runtime": True, "load": 0x2000,
     "src": "static char src[20], dst[20];\n"
            "static void duff(char *to, char *from, int count) {\n"
            "  int n = (count + 7) / 8;\n"
            "  switch (count % 8) {\n"
            "  case 0: do { *to++ = *from++;\n"
            "  case 7: *to++ = *from++;\n  case 6: *to++ = *from++;\n"
            "  case 5: *to++ = *from++;\n  case 4: *to++ = *from++;\n"
            "  case 3: *to++ = *from++;\n  case 2: *to++ = *from++;\n"
            "  case 1: *to++ = *from++;\n  } while (--n > 0);\n  }\n}\n"
            "static int st(int x) { switch (x) { case 1: case 2: return 5; case 3: default: return 7; }"
            " return 9; }\n"
            "static int bare(int x) { switch (x) case 4: return 1; return 2; }\n"
            "static int nest(int x) { int r = 0;\n"
            "  switch (x) { case 1: r = 10; if (r) { case 2: r += 20; } break;\n"
            "  default: { case 3: r += 3; } } return r; }\n"
            "static int inner(int x, int y) { switch (x) { case 1:\n"
            "  switch (y) { case 1: return 11; case 2: return 12; } return 10;\n"
            "  case 2: return 20; } return 0; }\n"
            "static int many(int x) { switch (x) {\n"
            + "".join(f"  case {i * 3}: return {i};\n" for i in range(300))
            + "  } return -1; }\n"
            "static int uns(unsigned u) { switch (u) { case 65535u: return 1; case 0: return 2; }"
            " return 3; }\n"
            "void main(void){ int i;\n"
            "  for (i = 0; i < 20; i++) src[i] = (char)(i + 1);\n"
            "  duff(dst, src, 13);\n"
            "  *(volatile int *)VH_RESULT = dst[0] + dst[12] * 256 + dst[13];\n"
            "  *(volatile int *)(VH_RESULT + 2) = st(1) * 1000 + st(2) * 100 + st(3) * 10 + st(8);\n"
            "  *(volatile int *)(VH_RESULT + 4) = bare(4) * 10 + bare(5);\n"
            "  *(volatile int *)(VH_RESULT + 6) = nest(1) * 100 + nest(2);\n"
            "  *(volatile int *)(VH_RESULT + 8) = nest(3) * 10 + nest(7);\n"
            "  *(volatile int *)(VH_RESULT + 10) = inner(1, 2) * 100 + inner(1, 5) + inner(2, 1) * 1000;\n"
            "  *(volatile int *)(VH_RESULT + 12) = many(897) * 10 + (many(898) == -1);\n"
            "  *(volatile int *)(VH_RESULT + 14) = uns(65535u) * 10 + uns(0); }\n",
     "asserts": [P(RES, 16, 1 + 13 * 256), P(RES+2, 16, 5577), P(RES+4, 16, 12),
                 P(RES+6, 16, 30 * 100 + 20), P(RES+8, 16, 33), P(RES+10, 16, 20000 + 1200 + 10),
                 P(RES+12, 16, 2991), P(RES+14, 16, 12)],
     "expect_pass": True, "xfail": False},
    # CC-28: macro replacement worked on text.  MAX(MAX(a,b),c) nested two
    # levels deep compiled to a call of a function MAX; a comma inside a
    # string argument split it; `#if 010` was ten.  Each term is one fix.
    {"name": "cc28_macro_expansion", "lang": "c", "runtime": True, "load": 0x2000,
     "src": "#define MAX(a,b) ((a)>(b)?(a):(b))\n"
            "#define SECOND(a,b) b\n"
            "#define ID(x) x\n"
            "#define CAT(a,b) a##b\n"
            "#define STR(x) #x\n"
            "#define TWICE(x) ((x)*2)\n"
            "#if 010 == 8 && TWICE(3) == 6 && SECOND(0, 1)\n"
            "int pp_ok = 1;\n"
            "#else\n"
            "int pp_ok = 0;\n"
            "#endif\n"
            "void main(void){\n"
            "  int m = MAX(MAX(1, 7), MAX(3, MAX(4, 5)));\n"
            "  int s = SECOND(\"a,b\", 2);\n"
            "  int CAT(v, 1) = ID(ID(ID(3)));\n"
            "  char zs[] = STR(a   +   b);\n"
            "  int z = sizeof zs;\n"
            "  *(volatile int *)VH_RESULT = m * 10000 + s * 1000 + v1 * 100 + z * 10 + pp_ok; }\n",
     "asserts": [P(RES, 16, 72361)],
     "expect_pass": True, "xfail": False},
    # CC-29: a string literal is an array of its bytes and the NUL (C 6.4.5p6),
    # but sizeof took the pointer it decays to: `sizeof "abc"` was 4 by luck
    # and `sizeof "hello"` was 4 too.  Code, a static initializer and an array
    # dimension each fold it on their own path.
    {"name": "cc29_sizeof_string_literal", "lang": "c", "runtime": True, "load": 0x2000,
     "src": "static int k = sizeof \"hello\";\n"
            "char buf[sizeof \"xy\" + 1];\n"
            "void main(void){\n"
            "  volatile int *o = (volatile int *)VH_RESULT;\n"
            "  o[0] = sizeof \"hello\";\n"
            "  o[1] = sizeof(\"\");\n"
            "  o[2] = sizeof \"ab\" \"cde\";\n"
            "  o[3] = sizeof \"\\pOK\";\n"
            "  o[4] = sizeof __func__;\n"
            "  o[5] = k;\n"
            "  o[6] = sizeof buf;\n"
            "  o[7] = sizeof(1 ? \"long string\" : \"x\"); }\n",
     "asserts": [P(RES, 16, 6), P(RES + 2, 16, 1), P(RES + 4, 16, 6), P(RES + 6, 16, 4),
                 P(RES + 8, 16, 5), P(RES + 10, 16, 6), P(RES + 12, 16, 4), P(RES + 14, 16, 4)],
     "expect_pass": True, "xfail": False},
    # CC-44: digraphs are the tokens they stand for, in code as in directives:
    # <: :> <% %> %: %:%: were each two tokens, so none of this compiled
    {"name": "cc44_digraphs", "lang": "c", "runtime": True, "load": 0x2000,
     "src": "%:define CAT(a, b) a %:%: b\n"
            "%:define STR(x) %:x\n"
            "static int t<:3:> = <% 10, 20, 30 %>;\n"
            "struct pt <% int x, y; %> p = <% 4, 5 %>;\n"
            "void main(void) <%\n"
            "  volatile int *o = (volatile int *)VH_RESULT;\n"
            "  int CAT(v, 1) = t<:2:>;\n"
            "  o<:0:> = v1;\n"
            "  o<:1:> = p.x * 10 + p.y;\n"
            "  o<:2:> = sizeof STR(<:);\n"
            "  o<:3:> = STR(%:)<:1:>; %>\n",
     "asserts": [P(RES, 16, 30), P(RES + 2, 16, 45), P(RES + 4, 16, 3), P(RES + 6, 16, ord(':'))],
     "expect_pass": True, "xfail": False},
    # CC-45: trigraphs are replaced in translation phase 1 (C 5.2.1.1), in a
    # string as in code, and ??/ at a line end splices; none of this compiled
    {"name": "cc45_trigraphs", "lang": "c", "runtime": True, "load": 0x2000,
     "src": "??=define TWICE(x) ((x) * 2)\n"
            "static int t??(3??) = ??< 1, 2, 4 ??>;\n"
            "void main(void) ??<\n"
            "  volatile int *o = (volatile int *)VH_RESULT;\n"
            "  o??(0??) = TWICE(t??(2??)) ??! 1;\n"
            "  o??(1??) = ??-0 ??' 0x00FF;\n"
            "  o??(2??) = \"a??/\"b\"??(1??);\n"
            "  o??(3??) = sizeof \"??=??=\";\n"
            "  o??(4??) = 10 + ??/\n"
            "    __LINE__; ??>\n",
     "asserts": [P(RES, 16, 9), P(RES + 2, 16, 0xFF00), P(RES + 4, 16, ord('"')),
                 P(RES + 6, 16, 3), P(RES + 8, 16, 21)],  # line 11: the prelude is line 1
     "expect_pass": True, "xfail": False},
    # CC-46: a floating constant's digits are decimal whatever it starts with
    # (C 6.4.4.2); 00.25, 09e1 and 00.5e1 were octal and an invalid suffix
    {"name": "cc46_zero_led_floats", "lang": "c", "runtime": True, "load": 0x2000,
     "src": "void main(void){\n"
            "  volatile int *o = (volatile int *)VH_RESULT;\n"
            "  double a = 0000.25, b = 09e1, c = 00.5e1, d = 0000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000007.0;\n"
            "  o[0] = (int)(a * 100);\n"
            "  o[1] = (int)b;\n"
            "  o[2] = (int)c;\n"
            "  o[3] = (int)d; }\n",
     "asserts": [P(RES, 16, 25), P(RES + 2, 16, 90), P(RES + 4, 16, 5), P(RES + 6, 16, 7)],
     "expect_pass": True, "xfail": False},
    # CC-46: a constant longer than 127 characters was cut to that before its
    # value was read, so these were 7 and 0, compiled without a diagnostic
    {"name": "cc46_long_constants", "lang": "c", "runtime": True, "load": 0x2000,
     "src": "void main(void){\n"
            "  volatile int *o = (volatile int *)VH_RESULT;\n"
            "  double d = 7.00000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000e2;\n"
            "  long e = 0x00000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000017;\n"
            "  o[0] = (int)d;\n"
            "  o[1] = (int)e; }\n",
     "asserts": [P(RES, 16, 700), P(RES + 2, 16, 0x17)],
     "expect_pass": True, "xfail": False},
    # CC-47: labels have their own name space (C 6.2.3): a label spelt like a
    # typedef in scope was parsed as a declaration and did not compile
    {"name": "cc47_typedef_name_label", "lang": "c", "runtime": True, "load": 0x2000,
     "src": "typedef int T;\n"
            "void main(void){\n"
            "  volatile int *o = (volatile int *)VH_RESULT;\n"
            "  T n = 0;\n"
            "  typedef char U;\n"
            "T:\n"
            "  n++;\n"
            "  if (n < 3) goto T;\n"
            "  goto U;\n"
            "  n = 99;\n"
            "U: o[0] = n;\n"
            "  o[1] = sizeof(T) + sizeof(U); }\n",
     "asserts": [P(RES, 16, 3), P(RES + 2, 16, 3)],
     "expect_pass": True, "xfail": False},
    # CC-48: declarators nest (C 6.7.6). A function returning a function
    # pointer -- signal()'s shape in every libc -- a parenthesised name, and a
    # function returning a pointer to an array did not parse
    {"name": "cc48_nested_declarators", "lang": "c", "runtime": True, "load": 0x2000,
     "src": "static int dbl(int x) { return 2 * x; }\n"
            "static int neg(int x) { return -x; }\n"
            "static int (sq)(int x) { return x * x; }\n"
            "static int (*pick(int k, int (*dflt)(int)))(int) { return k == 1 ? dbl : k == 2 ? neg : dflt; }\n"
            "static int row[2][3] = { { 1, 2, 3 }, { 4, 5, 6 } };\n"
            "static int (*second(void))[3] { return &row[1]; }\n"
            "static int (tbl[2])[3];\n"
            "void main(void){\n"
            "  volatile int *o = (volatile int *)VH_RESULT;\n"
            "  int (*(fs[2]))(int) = { dbl, sq };\n"
            "  int (*(*pp)(int, int (*)(int)))(int) = pick;\n"
            "  o[0] = pick(1, sq)(5);\n"
            "  o[1] = pick(2, sq)(5);\n"
            "  o[2] = pp(3, sq)(5);\n"
            "  o[3] = (*second())[2];\n"
            "  o[4] = sizeof tbl + sizeof(int (*)[3]) * 100;\n"
            "  o[5] = fs[1](fs[0](3));\n"
            "  o[6] = (int)sizeof(*second()); }\n",
     "asserts": [P(RES, 16, 10), P(RES + 2, 16, 0xFFFB), P(RES + 4, 16, 25), P(RES + 6, 16, 6),
                 P(RES + 8, 16, 12 + 400), P(RES + 10, 16, 36), P(RES + 12, 16, 6)],
     "expect_pass": True, "xfail": False},
    # CC-50: a declaration's later declarators are each a function or an
    # object, whatever the first one was.  After an object, `f(void)` became
    # a zero-size data label f, which froze the symbol, so `JSL f` ran the
    # data segment.  After a function, a declarator could take no initializer.
    {"name": "cc50_mixed_declarators", "lang": "c", "runtime": True, "load": 0x2000,
     "src": "int a = 5, f(void);\n"
            "int g(void), (*gp)(void) = g, x = 3;\n"
            "void main(void){\n"
            "  volatile int *o = (volatile int *)VH_RESULT;\n"
            "  int h(int), k = 2;\n"
            "  o[0] = f() + a;\n"
            "  o[1] = gp() + x;\n"
            "  o[2] = h(k); }\n"
            "int f(void) { return 7; }\n"
            "int g(void) { return 40; }\n"
            "int h(int v) { return v * 100; }\n",
     "asserts": [P(RES, 16, 12), P(RES + 2, 16, 43), P(RES + 4, 16, 200)],
     "expect_pass": True, "xfail": False},
    # CC-50: the silent half -- an object, then a function, compiled and
    # assembled with exit 0, and `JSL f` called the zero-size data label
    {"name": "cc50_object_then_function", "lang": "c", "runtime": True, "load": 0x2000,
     "src": "int a = 5, f(void);\n"
            "void main(void){\n"
            "  volatile int *o = (volatile int *)VH_RESULT;\n"
            "  int k = 2, h(int);\n"
            "  o[0] = f() + a;\n"
            "  o[1] = h(k); }\n"
            "int f(void) { return 7; }\n"
            "int h(int v) { return v * 100; }\n",
     "asserts": [P(RES, 16, 12), P(RES + 2, 16, 200)],
     "expect_pass": True, "xfail": False},
    # CC-51: a struct conditional's value is one of its arms (C 6.5.15p4) and
    # a comma's is its right operand: `s = c ? s1 : s2;` was "expression is
    # not an lvalue".  Arms mix a global, a local and a pointer's target.
    {"name": "cc51_struct_conditional", "lang": "c", "runtime": True, "load": 0x2000,
     "src": "struct S { int a, b, c; };\n"
            "struct S g1 = { 1, 2, 3 }, g2 = { 4, 5, 6 };\n"
            "void main(void){\n"
            "  volatile int *o = (volatile int *)VH_RESULT;\n"
            "  struct S l = { 7, 8, 9 }, d, *p = &g2;\n"
            "  int n = 0, k = 1;\n"
            "  d = k ? g1 : l;\n"
            "  o[0] = d.a * 100 + d.b * 10 + d.c;\n"
            "  d = !k ? g1 : l;\n"
            "  o[1] = d.a * 100 + d.b * 10 + d.c;\n"
            "  d = k ? (k > 1 ? g1 : *p) : l;\n"
            "  o[2] = d.a * 100 + d.b * 10 + d.c;\n"
            "  d = (n++, g1);\n"
            "  o[3] = d.c * 10 + n;\n"
            "  { struct S t = n ? l : g2; o[4] = t.a; } }\n",
     "asserts": [P(RES, 16, 123), P(RES + 2, 16, 789), P(RES + 4, 16, 456),
                 P(RES + 6, 16, 31), P(RES + 8, 16, 7)],
     "expect_pass": True, "xfail": False},
    # CC-52: ORCA/C's identifiers take the 73 Mac OS Roman letters its
    # charKinds table classes as letters (C24.0.3); each was "unexpected
    # character".  Globals reach the assembler and linker; A-umlaut ($80) and
    # a-umlaut ($8A) are different names.
    {"name": "cc52_mac_roman_identifiers", "lang": "c", "runtime": True, "load": 0x2000,
     "encoding": "latin-1",
     "src": "int \x80 = 1, \x8a = 20;\n"
            "static int \x8a\x9a\xa7 = 300;\n"
            "int r\x8esum\x8e(int \xb5) { return \xb5 * 2; }\n"
            "struct \xbf { int \xf5; };\n"
            "void main(void){\n"
            "  volatile int *o = (volatile int *)VH_RESULT;\n"
            "  struct \xbf s;\n"
            "  int l\x8a\x9a = 4000;\n"
            "  s.\xf5 = 5;\n"
            "  o[0] = \x80 + \x8a + \x8a\x9a\xa7 + l\x8a\x9a;\n"
            "  o[1] = r\x8esum\x8e(s.\xf5); }\n",
     "asserts": [P(RES, 16, 4321), P(RES + 2, 16, 10)],
     "expect_pass": True, "xfail": False},
    # CC-53: an asm operand naming an automatic variable or a parameter is its
    # direct-page address in the frame, as ORCA/C's Asm.pas resolves it; it
    # was an error.  The block works behind the optimisers' backs, so -O2 must
    # neither forward `i = 5` past it nor drop the reload after it.
    {"name": "cc53_asm_frame_operands", "lang": "c", "runtime": True, "load": 0x2000,
     "src": "int twice(int p) {\n"
            "  asm {\n"
            "        asl p\n"
            "  }\n"
            "  return p; }\n"
            "void main(void){\n"
            "  volatile unsigned short *o = (volatile unsigned short *)VH_RESULT;\n"
            "  int i = 5, arr[3];\n"
            "  long l = 0x12345678L;\n"
            "  arr[0] = arr[1] = arr[2] = 0;\n"
            "  asm {\n"
            "        inc i\n"
            "        lda l+2\n"
            "        sta arr+2\n"
            "  }\n"
            "  o[0] = i;\n"
            "  o[1] = arr[1];\n"
            "  o[2] = arr[0] + arr[2];\n"
            "  o[3] = twice(21); }\n",
     "asserts": [P(RES, 16, 6), P(RES + 2, 16, 0x1234), P(RES + 4, 16, 0), P(RES + 6, 16, 42)],
     "expect_pass": True, "xfail": False},
    # CC-54: ORCA/C reads an asm block as C tokens, so an object-like macro
    # names its replacement in an operand (`#define DP 0x02` / `ADC DP`).  The
    # names reached asmiigs unexpanded and became external symbols, so the
    # program failed to link -- or, had a label of that name existed, linked
    # to it.  A macro may also name a local, which then gets its frame operand.
    {"name": "cc54_asm_macro_operands", "lang": "c", "runtime": True, "load": 0x2000,
     "src": "#define VAL 0x21\n"
            "#define DBL VAL+VAL\n"
            "#define CTR i\n"
            "#define ARR arr\n"
            "void main(void){\n"
            "  volatile unsigned short *o = (volatile unsigned short *)VH_RESULT;\n"
            "  int i = 5, arr[2];\n"
            "  arr[0] = 0;\n"
            "  asm {\n"
            "        lda #DBL\n"
            "        sta ARR\n"
            "        inc CTR\n"
            "  }\n"
            "  o[0] = arr[0];\n"
            "  o[1] = i; }\n",
     "asserts": [P(RES, 16, 0x42), P(RES + 2, 16, 6)],
     "expect_pass": True, "xfail": False},
    # CC-55: reaching the closing brace of a non-void function popped a return
    # value nobody pushed -- the saved direct-page register -- so the epilogue
    # restored the wrong D and RTL returned two bytes off.  C lets the caller
    # ignore such a result (and makes main's 0), so a legal program crashed.
    {"name": "cc55_fall_off_non_void", "lang": "c", "runtime": True, "load": 0x2000,
     "src": "int g;\n"
            "int f(int x) { if (x) return 7; g += 1; }\n"
            "long lf(void) { g += 10; }\n"
            "char *pf(void) { g += 100; }\n"
            "int h(void) { g += 1000; }\n"
            "void main(void){\n"
            "  volatile unsigned short *o = (volatile unsigned short *)VH_RESULT;\n"
            "  int r;\n"
            "  f(0);\n"
            "  r = f(1);\n"
            "  lf();\n"
            "  pf();\n"
            "  h();\n"
            "  o[0] = g;\n"
            "  o[1] = r; }\n",
     "asserts": [P(RES, 16, 1111), P(RES + 2, 16, 7)],
     "expect_pass": True, "xfail": False},
    # CC-56: ORCA/C reads an asm operand as a C expression, so a character
    # constant is its value.  cciigs passed it through as text, and inside
    # `DC I1'..'` asmiigs read the quote as the end of the field: `dcb 'B'`
    # assembled as $00 with exit 0.  Escapes are C's, not asmiigs's.
    {"name": "cc56_asm_char_constants", "lang": "c", "runtime": True, "load": 0x2000,
     "src": "void main(void){\n"
            "  volatile unsigned short *o = (volatile unsigned short *)VH_RESULT;\n"
            "  int va = 0, vb = 0, vc = 0;\n"
            "  asm {\n"
            "        lda #'A'\n"
            "        sta va\n"
            "        bra skip56\n"
            "d56:    dcb 'B'\n"
            "        dcb '\\n'\n"
            "        dcw '\\x43'\n"
            "skip56: lda d56\n"
            "        sta vb\n"
            "        lda d56+2\n"
            "        sta vc\n"
            "  }\n"
            "  o[0] = va;\n"
            "  o[1] = vb;\n"
            "  o[2] = vc; }\n",
     "asserts": [P(RES, 16, 0x41), P(RES + 2, 16, 0x0A42), P(RES + 4, 16, 0x43)],
     "expect_pass": True, "xfail": False},
    # CC-57: every floating argument is pushed as a ten-byte extended (as
    # ORCA/C passes it), but the callee laid its parameters out by declared
    # size, 4 for a float and 8 for a double, so `f(2.0, 40)` read k from
    # inside the extended ($4002) and a double after a float read garbage.
    {"name": "cc57_params_after_floats", "lang": "c", "runtime": True, "load": 0x2000,
     "src": "int f(double d, int k){ return k + (int)d; }\n"
            "int g(float x, int k, double y){ return k + (int)(x * y); }\n"
            "int h(int a, float x, long l){ return a + (int)x + (int)l; }\n"
            "int old(x, k) double x; int k; { return k - (int)x; }\n"
            "void main(void){\n"
            "  volatile int *o = (volatile int *)VH_RESULT;\n"
            "  o[0] = f(2.0, 40);\n"
            "  o[1] = g(1.5f, 100, 4.0);\n"
            "  o[2] = h(1, 20.0f, 300L);\n"
            "  o[3] = old(3.0, 10); }\n",
     "asserts": [P(RES, 16, 42), P(RES + 2, 16, 106), P(RES + 4, 16, 321),
                 P(RES + 6, 16, 7)],
     "expect_pass": True, "xfail": False},
    # CC-58: a floating parameter arrives as an extended (CC-57) and its slot
    # kept it, while everything that reaches it through memory uses the
    # declared format: `*&d` read eight bytes of a ten-byte extended, and an
    # assignment to `x` stored a single that the next load read as ten bytes.
    # The callee now narrows each one on entry, so the slot holds the type.
    {"name": "cc58_floating_param_storage", "lang": "c", "runtime": True, "load": 0x2000,
     "src": "int f(double d){ double *p = &d; return (int)(*p * 2.0); }\n"
            "int g(float x){ float *p = &x; *p = 7.0f; return (int)x; }\n"
            "int h(float x, int k){ x = 2.5f; return (int)(x * 2.0f) + k; }\n"
            "int j(double a, double b){ a += b; return (int)a; }\n"
            "void main(void){\n"
            "  volatile int *o = (volatile int *)VH_RESULT;\n"
            "  o[0] = f(21.0);\n"
            "  o[1] = g(1.0f);\n"
            "  o[2] = h(9.0f, 10);\n"
            "  o[3] = j(30.0, 3.0); }\n",
     "asserts": [P(RES, 16, 42), P(RES + 2, 16, 7), P(RES + 4, 16, 15),
                 P(RES + 6, 16, 33)],
     "expect_pass": True, "xfail": False},
    # CC-59: a prototyped argument is converted to its parameter's type as if
    # by assignment (C99 6.5.2.2p7).  cciigs converted only when the pushed
    # widths differed and neither side was floating: `f(3)` to a double
    # pushed a word where the callee reads an extended (0), `t(2.75)` pushed
    # an extended where it reads a word, and `g(0x1FF)` to an unsigned char
    # arrived as $1FF.
    {"name": "cc59_prototype_arg_conversion", "lang": "c", "runtime": True, "load": 0x2000,
     "src": "long f(double d){ return (long)(d * 10.0); }\n"
            "int g(unsigned char c){ return c; }\n"
            "int h(signed char c){ return c; }\n"
            "int t(int i, int k){ return i * 100 + k; }\n"
            "void main(void){\n"
            "  volatile long *ol = (volatile long *)VH_RESULT;\n"
            "  volatile int *o = (volatile int *)(VH_RESULT + 8);\n"
            "  int i = 3; long l = 70000L;\n"
            "  ol[0] = f(i);\n"
            "  ol[1] = f(l);\n"
            "  o[0] = g(0x1FF);\n"
            "  o[1] = h(0xFF);\n"
            "  o[2] = t(2.75, 5); }\n",
     "asserts": [P(RES, 32, 30), P(RES + 4, 32, 700000), P(RES + 8, 16, 0xFF),
                 P(RES + 10, 16, -1), P(RES + 12, 16, 205)],
     "expect_pass": True, "xfail": False},
    # CC-60: libcg converted between unsigned integers and floating types
    # with the signed routines: (double)40000u was -25536, (double)3e9 as an
    # unsigned long was negative, (unsigned)40000.0 saturated at $8000 and
    # (unsigned long)3e9 at $80000000.
    {"name": "cc60_unsigned_floating", "lang": "c", "runtime": True, "load": 0x2000,
     "src": "void main(void){\n"
            "  volatile unsigned long *ol = (volatile unsigned long *)VH_RESULT;\n"
            "  volatile unsigned *o = (volatile unsigned *)(VH_RESULT + 16);\n"
            "  unsigned u = 40000u; unsigned long ul = 3000000000UL;\n"
            "  double du = u, dl = ul, big = 3000000001.0, mid = 50000.0;\n"
            "  float f = u;\n"
            "  ol[0] = (unsigned long)(du / 10.0);\n"
            "  ol[1] = (unsigned long)(dl / 1000.0);\n"
            "  ol[2] = (unsigned long)big;\n"
            "  ol[3] = (unsigned long)(f + 1.0f);\n"
            "  o[0] = (unsigned)mid;\n"
            "  o[1] = mid > u; }\n",
     "asserts": [P(RES, 32, 4000), P(RES + 4, 32, 3000000), P(RES + 8, 32, 3000000001),
                 P(RES + 12, 32, 40001), P(RES + 16, 16, 50000), P(RES + 18, 16, 1)],
     "expect_pass": True, "xfail": False},
    # CC-61: the left operand of a compound assignment or ++/-- was evaluated
    # two or three times (address, value, reload), so `a[k++] += 5` stepped k
    # twice and stored into the wrong element.  It is evaluated once (C99
    # 6.5.16.2p3).
    {"name": "cc61_lvalue_once", "lang": "c", "runtime": True, "load": 0x2000,
     "src": "int calls; int cell[2];\n"
            "int *pick(void){ calls++; return &cell[1]; }\n"
            "void main(void){\n"
            "  volatile int *o = (volatile int *)VH_RESULT;\n"
            "  int a[4]; int k = 0, r, s; double d[2]; int *p = a;\n"
            "  a[0] = a[1] = a[2] = a[3] = 0; d[0] = 1.5; d[1] = 0.0;\n"
            "  a[k++] += 5;\n"
            "  r = ++a[k++];\n"
            "  s = a[k++]++;\n"
            "  d[k - 3] *= 2.0;\n"
            "  *p++ += 2;\n"
            "  *pick() += 7; (*pick())++;\n"
            "  o[0] = k; o[1] = a[0]; o[2] = a[1]; o[3] = a[2];\n"
            "  o[4] = r; o[5] = s; o[6] = (int)d[0]; o[7] = calls;\n"
            "  o[8] = cell[1]; o[9] = (int)(p - a); }\n",
     "asserts": [P(RES, 16, 3), P(RES + 2, 16, 7), P(RES + 4, 16, 1), P(RES + 6, 16, 1),
                 P(RES + 8, 16, 1), P(RES + 10, 16, 0), P(RES + 12, 16, 3),
                 P(RES + 14, 16, 2), P(RES + 16, 16, 8), P(RES + 18, 16, 1)],
     "expect_pass": True, "xfail": False},
    # CC-62: a compound assignment did its arithmetic in the left operand's
    # type: the right operand was converted to it first, so `i *= 2.5` was
    # i * 2 and `n /= u` divided signed.  C
    # computes `E1 op E2` in the usual arithmetic conversions and converts the
    # result back (C99 6.5.16.2p3).
    {"name": "cc62_compound_conversions", "lang": "c", "runtime": True, "load": 0x2000,
     "src": "void main(void){\n"
            "  volatile int *o = (volatile int *)VH_RESULT;\n"
            "  volatile long *ol = (volatile long *)(VH_RESULT + 16);\n"
            "  int i = 10, j = 7, n = -7; unsigned u = 7; long l = 3; char c = 10;\n"
            "  double d = 1.0; float f = 2.0f; long big = 70000L;\n"
            "  i *= 2.5;\n"
            "  j /= 2.0;\n"
            "  n /= u;\n"
            "  c += 300L;\n"
            "  l <<= 20;\n"
            "  d += i;\n"
            "  f *= 3;\n"
            "  big -= 0.5;\n"
            "  o[0] = i; o[1] = j; o[2] = n; o[3] = c; o[4] = (int)d; o[5] = (int)f;\n"
            "  ol[0] = l; ol[1] = big; }\n",
     "asserts": [P(RES, 16, 25), P(RES + 2, 16, 3), P(RES + 4, 16, 9361), P(RES + 6, 16, 54),
                 P(RES + 8, 16, 26), P(RES + 10, 16, 6),
                 P(RES + 16, 32, 0x300000), P(RES + 20, 32, 69999)],
     "expect_pass": True, "xfail": False},
    # CC-63: conversions between a floating type and a char.  float -> char
    # took the low word of the ten-byte extended and left eight bytes on the
    # stack (`char e = 66.7f` stopped at a BRK); a negative signed char
    # reached ~ITOF zero-extended, so (double)(char)-1 was 255.
    {"name": "cc63_char_floating", "lang": "c", "runtime": True, "load": 0x2000,
     "src": "void main(void){\n"
            "  volatile int *o = (volatile int *)VH_RESULT;\n"
            "  float f = 66.7f; double d = -5.9, big = 200.25;\n"
            "  char e = f; signed char sc = d; unsigned char uc = big; char m = -3;\n"
            "  signed char n = -100; double dm = m; float fn = n;\n"
            "  char c = 10; c += 0.75;\n"
            "  o[0] = e; o[1] = sc; o[2] = uc; o[3] = (int)(dm * 2.0);\n"
            "  o[4] = (int)fn; o[5] = c; o[6] = (int)(double)(unsigned char)250; }\n",
     "asserts": [P(RES, 16, 66), P(RES + 2, 16, -5), P(RES + 4, 16, 200), P(RES + 6, 16, -6),
                 P(RES + 8, 16, -100), P(RES + 10, 16, 10), P(RES + 12, 16, 250)],
     "expect_pass": True, "xfail": False},
    # CC-64: unary -, ~ and + did not promote their operand, so the result
    # kept a char type: `long r = -(unsigned char)1` was 65535 and
    # `sizeof(-c)` was 1.  The operand is promoted to int (C99 6.5.3.3).
    {"name": "cc64_unary_promotion", "lang": "c", "runtime": True, "load": 0x2000,
     "src": "void main(void){\n"
            "  volatile long *ol = (volatile long *)VH_RESULT;\n"
            "  volatile int *o = (volatile int *)(VH_RESULT + 16);\n"
            "  unsigned char u = 1; signed char s = -2; char c = 5;\n"
            "  long r = -u, t = ~u, q = -s;\n"
            "  ol[0] = r; ol[1] = t; ol[2] = q;\n"
            "  o[0] = (int)sizeof(-c); o[1] = (int)sizeof(~u);\n"
            "  o[2] = -u < 0; o[3] = (~u) >> 8; }\n",
     "asserts": [P(RES, 32, -1), P(RES + 4, 32, -2), P(RES + 8, 32, 2),
                 P(RES + 16, 16, 2), P(RES + 18, 16, 2), P(RES + 20, 16, 1),
                 P(RES + 22, 16, -1)],
     "expect_pass": True, "xfail": False},
    # CC-65: ++, -- and compound assignment on a _Bool kept the low byte of
    # the arithmetic instead of comparing it with 0: `b++` from 1 was 2,
    # `c += 2` was 2 and `d *= 256` was 0.  A value stored to a _Bool is 0 or
    # 1 (C99 6.3.1.2).
    {"name": "cc65_bool_update", "lang": "c", "runtime": True, "load": 0x2000,
     "src": "void main(void){\n"
            "  volatile int *o = (volatile int *)VH_RESULT;\n"
            "  _Bool a = 1, b = 1, c = 0, d = 1, e = 0, f = 1, g = 0, h = 1; int r, s;\n"
            "  a++; ++b; c += 2; d *= 256; e--; f -= 1; g += 0.5; r = ++h; s = h--;\n"
            "  o[0] = a; o[1] = b; o[2] = c; o[3] = d; o[4] = e; o[5] = f;\n"
            "  o[6] = g; o[7] = r; o[8] = s; o[9] = h; }\n",
     "asserts": [P(RES, 16, 1), P(RES + 2, 16, 1), P(RES + 4, 16, 1), P(RES + 6, 16, 1),
                 P(RES + 8, 16, 1), P(RES + 10, 16, 0), P(RES + 12, 16, 1),
                 P(RES + 14, 16, 1), P(RES + 16, 16, 1), P(RES + 18, 16, 0)],
     "expect_pass": True, "xfail": False},
    # CC-66: every file-scope declaration of an object was emitted as its own
    # storage, so `int t; int t = 5;` gave two labels `t` and the program read
    # the first (zero).  The declarations of a name are one object (C99
    # 6.9.2): its definition is the initialized one, or one zeroed object.
    {"name": "cc66_tentative_definitions", "lang": "c", "runtime": True, "load": 0x2000,
     "src": "int t;\n"
            "int t = 5;\n"
            "int u = 6;\n"
            "int u;\n"
            "extern int v;\n"
            "int v = 7;\n"
            "int w; int w; int w;\n"
            "static int s; static int s = 8;\n"
            "void bump(void){ w += 100; }\n"
            "void main(void){\n"
            "  volatile int *o = (volatile int *)VH_RESULT;\n"
            "  w = 1; bump();\n"
            "  o[0] = t; o[1] = u; o[2] = v; o[3] = w; o[4] = s; }\n",
     "asserts": [P(RES, 16, 5), P(RES + 2, 16, 6), P(RES + 4, 16, 7), P(RES + 6, 16, 101),
                 P(RES + 8, 16, 8)],
     "expect_pass": True, "xfail": False},
    # CC-67: an initialized global was emitted without EXPORT (a zeroed one
    # had it), so another unit's `extern int g;` failed to link: "Undefined
    # symbol 'g'".  Arrays, a pointer to a string and an address constant
    # (the relocated path) are checked with the scalar.
    {"name": "cc67_initialized_globals_exported", "lang": "c", "runtime": True,
     "load": 0x2000,
     "units": {"cc67data": "int g = 42;\n"
                           "int arr[3] = {7, 8, 9};\n"
                           "char *msg = \"hi\";\n"
                           "int *ap = &arr[2];\n"
                           "long big = 100000L;\n"
                           "int z;\n"},
     "src": "extern int g; extern int arr[3]; extern char *msg; extern int *ap;\n"
            "extern long big; extern int z;\n"
            "void main(void){\n"
            "  volatile int *o = (volatile int *)VH_RESULT;\n"
            "  z = 3;\n"
            "  o[0] = g; o[1] = arr[1]; o[2] = msg[1]; o[3] = *ap;\n"
            "  o[4] = (int)(big / 1000L); o[5] = z; }\n",
     "asserts": [P(RES, 16, 42), P(RES + 2, 16, 8), P(RES + 4, 16, ord('i')),
                 P(RES + 6, 16, 9), P(RES + 8, 16, 100), P(RES + 10, 16, 3)],
     "expect_pass": True, "xfail": False},
    # CC-68: a block-scope `extern int g;` was given a frame slot: reads and
    # writes of g inside the block went to a local, not the file-scope
    # object (C99 6.2.2p4).
    {"name": "cc68_block_scope_extern", "lang": "c", "runtime": True, "load": 0x2000,
     "units": {"cc68data": "int other = 30;\n"},
     "src": "int g = 9;\n"
            "int peek(void){ return g; }\n"
            "void main(void){\n"
            "  volatile int *o = (volatile int *)VH_RESULT;\n"
            "  int g = 1;\n"
            "  { extern int g; o[0] = g; g = 12; }\n"
            "  o[1] = g; o[2] = peek();\n"
            "  { extern int later; o[3] = later; later++; }\n"
            "  { extern int other; o[4] = other; }\n"
            "  { extern int later; o[5] = later; } }\n"
            "int later = 20;\n",
     "asserts": [P(RES, 16, 9), P(RES + 2, 16, 1), P(RES + 4, 16, 12), P(RES + 6, 16, 20),
                 P(RES + 8, 16, 30), P(RES + 10, 16, 21)],
     "expect_pass": True, "xfail": False},
    # CC-69: case values were folded and kept in 32 bits, so in a long long
    # switch `case 0x100000002LL` was "duplicate case value 2" and a label
    # above 2^32 could never match.
    {"name": "cc69_long_long_case_labels", "lang": "c", "runtime": True, "load": 0x2000,
     "src": "int pick(long long v){\n"
            "  switch (v) {\n"
            "  case 2: return 1;\n"
            "  case 0x100000002LL: return 2;\n"
            "  case -1LL: return 3;\n"
            "  case 0x7FFFFFFF00000000LL: return 4;\n"
            "  case 0xFFFFFFFFLL: return 5;\n"
            "  default: return 9; } }\n"
            "int upick(unsigned long long v){\n"
            "  switch (v) { case 0x8000000000000000ULL: return 6; case 0: return 7; }\n"
            "  return 8; }\n"
            "void main(void){\n"
            "  volatile int *o = (volatile int *)VH_RESULT;\n"
            "  long long a = 2, b = 0x100000002LL, c = -1, d = 0x7FFFFFFF00000000LL;\n"
            "  long long e = 0xFFFFFFFFLL, f = 0x200000002LL;\n"
            "  o[0] = pick(a); o[1] = pick(b); o[2] = pick(c); o[3] = pick(d);\n"
            "  o[4] = pick(e); o[5] = pick(f);\n"
            "  o[6] = upick(0x8000000000000000ULL); o[7] = upick(0); o[8] = upick(1);\n"
            "  { volatile double vd; volatile long long vq; double r; long long q;\n"
            "    r = (vd = 2.5); q = (vq = 0x123456789LL);\n"
            "    o[9] = (int)(r * 2.0); o[10] = (int)(q >> 20); o[11] = (int)(vd * 4.0); } }\n",
     "asserts": [P(RES, 16, 1), P(RES + 2, 16, 2), P(RES + 4, 16, 3), P(RES + 6, 16, 4),
                 P(RES + 8, 16, 5), P(RES + 10, 16, 9), P(RES + 12, 16, 6),
                 P(RES + 14, 16, 7), P(RES + 16, 16, 8), P(RES + 18, 16, 5),
                 P(RES + 20, 16, 0x1234), P(RES + 22, 16, 10)],
     "expect_pass": True, "xfail": False},
    # CC-70: <stdarg.h> stepped over each argument by sizeof(type), but a
    # floating argument occupies the ten-byte extended it is pushed as (CC-57)
    # and a char a word: va_arg(ap, double) read eight bytes of an extended
    # and misplaced every argument after it, and va_start after a char or
    # floating last parameter pointed into it.
    {"name": "cc70_va_arg_slots", "lang": "c", "runtime": True, "load": 0x2000,
     "src": "#include <stdarg.h>\n"
            "double dsum(int n, ...){ va_list ap; double s = 0; va_start(ap, n);\n"
            "  while (n--) s += va_arg(ap, double); va_end(ap); return s; }\n"
            "long mixed(int n, ...){ va_list ap; long r; double d; int i; long l; char *p;\n"
            "  va_start(ap, n); i = va_arg(ap, int); d = va_arg(ap, double);\n"
            "  l = va_arg(ap, long); p = va_arg(ap, char *); r = va_arg(ap, int);\n"
            "  va_end(ap); return i * 10000L + (long)(d * 100) + l + p[1] + r * 1000L; }\n"
            "int afterc(char c, ...){ va_list ap; int v; va_start(ap, c); v = va_arg(ap, int);\n"
            "  va_end(ap); return v + c; }\n"
            "int afterd(double d, ...){ va_list ap; int v; va_start(ap, d); v = va_arg(ap, int);\n"
            "  va_end(ap); return v + (int)d; }\n"
            "void main(void){\n"
            "  volatile int *o = (volatile int *)VH_RESULT;\n"
            "  volatile long *ol = (volatile long *)(VH_RESULT + 16);\n"
            "  float f = 0.5f;\n"
            "  o[0] = (int)dsum(3, 1.5, 2.25, 4.0);\n"
            "  o[1] = (int)(dsum(2, f, 10.0) * 10);\n"
            "  o[2] = afterc('A', 7);\n"
            "  o[3] = afterd(3.75, 40);\n"
            "  ol[0] = mixed(5, 3, 1.25, 100000L, \"xy\", 2); }\n",
     "asserts": [P(RES, 16, 7), P(RES + 2, 16, 105), P(RES + 4, 16, 72), P(RES + 6, 16, 43),
                 P(RES + 16, 32, 3 * 10000 + 125 + 100000 + ord('y') + 2000)],
     "expect_pass": True, "xfail": False},
    # CC-71: the constant folder ignored a cast to a narrower integer type:
    # `static int sc = (char)300` stored 300, `(unsigned char)-1` folded to -1
    # and `(_Bool)256` to 256.  A cast converts (C99 6.3.1.3).
    {"name": "cc71_constant_cast_width", "lang": "c", "runtime": True, "load": 0x2000,
     "src": "static int sc = (char)300;\n"
            "static int uc = (unsigned char)-1;\n"
            "static int bo = (_Bool)256;\n"
            "static long sl = (short)70000L;\n"
            "static unsigned us = (unsigned short)-2;\n"
            "char arr[(unsigned char)258];\n"
            "int pick(int x){ switch (x) { case (char)0x141: return 1; } return 0; }\n"
            "void main(void){\n"
            "  volatile int *o = (volatile int *)VH_RESULT;\n"
            "  volatile long *ol = (volatile long *)(VH_RESULT + 16);\n"
            "  o[0] = sc; o[1] = uc; o[2] = bo; o[3] = us; o[4] = (int)sizeof arr;\n"
            "  o[5] = pick(0x41); ol[0] = sl; }\n",
     "asserts": [P(RES, 16, 44), P(RES + 2, 16, 255), P(RES + 4, 16, 1), P(RES + 6, 16, 0xFFFE),
                 P(RES + 8, 16, 2), P(RES + 10, 16, 1), P(RES + 16, 32, 70000 - 65536)],
     "expect_pass": True, "xfail": False},
    # CC-72: a compound literal of unsized array type, `(int[]){1, 2, 3}`,
    # kept size 0: its frame slot was the next local's, and sizeof was 0.  It
    # takes its size from its initializer (C99 6.5.2.5p4).
    {"name": "cc72_unsized_compound_literal", "lang": "c", "runtime": True, "load": 0x2000,
     "src": "int sum(const int *p, int n){ int s = 0; while (n--) s += *p++; return s; }\n"
            "int f(void){ int *p = (int[]){ 1, 2, 3 }; int after = 50; return p[2] + after; }\n"
            "void main(void){\n"
            "  volatile int *o = (volatile int *)VH_RESULT;\n"
            "  int guard = 7;\n"
            "  int *q = (int[]){ 10, 20, [4] = 40 };\n"
            "  int tail = 9;\n"
            "  o[0] = f(); o[1] = q[1] + q[4]; o[2] = (int)sizeof((int[]){ 1, 2, 3 });\n"
            "  o[3] = sum((int[]){ 4, 5, 6, 7 }, 4); o[4] = guard + tail;\n"
            "  o[5] = (int)sizeof((char[]){ \"abc\" }); }\n",
     "asserts": [P(RES, 16, 53), P(RES + 2, 16, 60), P(RES + 4, 16, 6), P(RES + 6, 16, 22),
                 P(RES + 8, 16, 16), P(RES + 10, 16, 4)],
     "expect_pass": True, "xfail": False},
    # CC-73: a compound literal in a file-scope initializer has static
    # storage (C99 6.5.2.5p5), but no object was emitted for it, so
    # `struct q *gp = &(struct q){3, 4};` was a null pointer.
    {"name": "cc73_static_compound_literal", "lang": "c", "runtime": True, "load": 0x2000,
     "src": "struct q { int a, b; };\n"
            "struct q *gp = &(struct q){ 3, 4 };\n"
            "int *ip = (int[]){ 5, 6, 7 };\n"
            "int *mid = (int[]){ 8, 9, 10 } + 1;\n"
            "struct q *arr[2] = { &(struct q){ 11, 12 }, &(struct q){ 13, 14 } };\n"
            "char *s = (char[]){ \"xyz\" };\n"
            "void main(void){\n"
            "  volatile int *o = (volatile int *)VH_RESULT;\n"
            "  o[0] = gp->b; o[1] = ip[2]; o[2] = *mid; o[3] = arr[0]->a + arr[1]->b;\n"
            "  o[4] = s[1]; gp->a = 99; o[5] = gp->a; o[6] = arr[0] != arr[1]; }\n",
     "asserts": [P(RES, 16, 4), P(RES + 2, 16, 7), P(RES + 4, 16, 9), P(RES + 6, 16, 25),
                 P(RES + 8, 16, ord('y')), P(RES + 10, 16, 99), P(RES + 12, 16, 1)],
     "expect_pass": True, "xfail": False},
    # CC-74: a compound literal is a postfix expression (C99 6.5.2), but the
    # parser returned it before the postfix operators: `(int[]){1, 2}[1]` and
    # `(struct q){1, 2}.b` were "expected ';'".
    {"name": "cc74_compound_literal_postfix", "lang": "c", "runtime": True, "load": 0x2000,
     "src": "struct q { int a, b; };\n"
            "int *mid = &(int[]){ 8, 9, 10 }[1];\n"
            "void main(void){\n"
            "  volatile int *o = (volatile int *)VH_RESULT;\n"
            "  int k = 2;\n"
            "  o[0] = (int[]){ 4, 5, 6 }[k];\n"
            "  o[1] = (struct q){ 1, 2 }.b;\n"
            "  o[2] = (&(struct q){ 30, 40 })->a;\n"
            "  o[3] = *mid;\n"
            "  o[4] = ((int[]){ 7, 8 })[0] + (int[]){ 1, 2, 3 }[2]; }\n",
     "asserts": [P(RES, 16, 6), P(RES + 2, 16, 2), P(RES + 4, 16, 30), P(RES + 6, 16, 9),
                 P(RES + 8, 16, 10)],
     "expect_pass": True, "xfail": False},
    # CC-75: the value of a struct assignment is its left operand after the
    # store (C99 6.5.16p3), but a struct assignment as the source of another
    # was "expression is not an lvalue": `x = y = z` did not compile.
    {"name": "cc75_chained_struct_assignment", "lang": "c", "runtime": True, "load": 0x2000,
     "src": "struct w { long a, b, c; };\n"
            "int calls; struct w pool[3];\n"
            "struct w *slot(void){ return &pool[calls++]; }\n"
            "void main(void){\n"
            "  volatile long *o = (volatile long *)VH_RESULT;\n"
            "  struct w x, y, z; z.a = 1; z.b = 2; z.c = 3;\n"
            "  x = y = z;\n"
            "  struct w u; u = (y.c = 30, y);\n"
            "  x = *slot() = y;\n"
            "  o[0] = x.c + y.b * 10; o[1] = u.c; o[2] = pool[0].c; o[3] = calls;\n"
            "  o[4] = pool[1].c; }\n",
     "asserts": [P(RES, 32, 50), P(RES + 4, 32, 30), P(RES + 8, 32, 30), P(RES + 12, 32, 1),
                 P(RES + 16, 32, 0)],
     "expect_pass": True, "xfail": False},
    # CC-76: a local struct initialized from an expression of its type, not
    # a brace list, took the scalar path and stored four bytes: in
    # `struct w u = y;` the rest of u was whatever the frame held.
    {"name": "cc76_struct_init_from_expression", "lang": "c", "runtime": True,
     "load": 0x2000,
     "src": "struct w { long a, b, c; };\n"
            "struct w g = { 7, 8, 9 };\n"
            "void main(void){\n"
            "  volatile long *o = (volatile long *)VH_RESULT;\n"
            "  struct w y; struct w *p = &y; int k = 1;\n"
            "  y.a = 1; y.b = 2; y.c = 3;\n"
            "  struct w u = y;\n"
            "  struct w v = *p;\n"
            "  struct w t = k ? g : y;\n"
            "  struct w c = (y.c = 30, y);\n"
            "  o[0] = u.c; o[1] = v.b + v.c; o[2] = t.c; o[3] = c.c; o[4] = u.a + u.b; }\n",
     "asserts": [P(RES, 32, 3), P(RES + 4, 32, 5), P(RES + 8, 32, 9), P(RES + 12, 32, 30),
                 P(RES + 16, 32, 3)],
     "expect_pass": True, "xfail": False},
    # CC-77: a bit-field assignment used as a value left the field's value on
    # the stack twice, so the outer store took its address from the extra one:
    # `r = (v.a = 9)` wrote to a wild address and r was never set.
    {"name": "cc77_bitfield_assignment_value", "lang": "c", "runtime": True,
     "load": 0x2000,
     "src": "struct s { unsigned a : 3, b : 5; int c : 4; } v;\n"
            "int g(int x){ return x + 100; }\n"
            "void main(void){\n"
            "  volatile int *o = (volatile int *)VH_RESULT;\n"
            "  int r, t; v.b = 17;\n"
            "  r = (v.a = 9);\n"
            "  t = g(v.c = -3);\n"
            "  o[0] = r; o[1] = t; o[2] = v.a; o[3] = v.b;\n"
            "  o[4] = (v.b = 40) + 1; o[5] = v.c; }\n",
     "asserts": [P(RES, 16, 1), P(RES + 2, 16, 97), P(RES + 4, 16, 1), P(RES + 6, 16, 17),
                 P(RES + 8, 16, 9), P(RES + 10, 16, 0xFFFD)],
     "expect_pass": True, "xfail": False},
    # CC-78: a function returning long long was refused ("returning a 64-bit
    # value by value is not supported"), and a call to an extern one took a
    # word.  ORCA/C 2.2's convention now: the caller reserves eight bytes before
    # the arguments and passes their address in X; the callee stores there.
    {"name": "cc78_long_long_return", "lang": "c", "runtime": True, "load": 0x2000,
     "src": "long long big(void){ return 0x123456789ABCDEF0LL; }\n"
            "unsigned long long triple(long long x, int k){ long long t = x * 3; return t + k; }\n"
            "long long neg(long long x){ if (x < 0) return -x; return x - 1; }\n"
            "long long fall(int k){ long long a[2]; a[0] = k; a[1] = -k; return a[k & 1]; }\n"
            "int calls; long long bump(void){ calls++; return 5; }\n"
            "void main(void){\n"
            "  volatile long *o = (volatile long *)VH_RESULT;\n"
            "  long long (*fp)(long long) = neg;\n"
            "  long long v = big();\n"
            "  unsigned long long u = triple(0x100000001LL, 7);\n"
            "  long long w = fp(-40) + neg(neg(-9));\n"
            "  bump(); (void)bump();\n"
            "  o[0] = (long)v; o[1] = (long)(v >> 32);\n"
            "  o[2] = (long)u; o[3] = (long)(u >> 32);\n"
            "  o[4] = (long)w; o[5] = (long)fall(3); o[6] = calls; }\n",
     "asserts": [P(RES, 32, 0x9ABCDEF0), P(RES + 4, 32, 0x12345678),
                 P(RES + 8, 32, 10), P(RES + 12, 32, 3),
                 P(RES + 16, 32, 48), P(RES + 20, 32, 0xFFFFFFFD), P(RES + 24, 32, 2)],
     "expect_pass": True, "xfail": False},
    # CG-14: a constant widened to a longer integer type folds to the wider
    # constant at -O1 and above; the sign is the source type's.
    {"name": "cg14_constant_widen_values", "lang": "c", "runtime": True, "load": 0x2000,
     "src": "long long id(long long x){ return x; }\n"
            "void main(void){\n"
            "  volatile long *o = (volatile long *)VH_RESULT;\n"
            "  long long a = -5; unsigned long long b = 65531u; long c = -7;\n"
            "  unsigned long d = 0xFFFFu; long long e = -2L; unsigned long long f = 0xFFFFFFFEu;\n"
            "  long long g = id(-3) + id(40000u);\n"
            "  o[0] = (long)(a >> 32); o[1] = (long)a; o[2] = (long)(b >> 32); o[3] = (long)b;\n"
            "  o[4] = c; o[5] = (long)d; o[6] = (long)(e >> 32); o[7] = (long)(f >> 32);\n"
            "  o[8] = (long)f; o[9] = (long)g; }\n",
     "asserts": [P(RES, 32, 0xFFFFFFFF), P(RES + 4, 32, 0xFFFFFFFB), P(RES + 8, 32, 0),
                 P(RES + 12, 32, 65531), P(RES + 16, 32, 0xFFFFFFF9), P(RES + 20, 32, 0xFFFF),
                 P(RES + 24, 32, 0xFFFFFFFF), P(RES + 28, 32, 0), P(RES + 32, 32, 0xFFFFFFFE),
                 P(RES + 36, 32, 39997)],
     "expect_pass": True, "xfail": False},
    # CC-25: the null directive -- `#` alone on a line -- read the next line's
    # first token as its name and skipped the rest of that line, so the
    # declaration after it vanished.
    {"name": "cc25_null_directive", "lang": "c", "runtime": True, "load": 0x2000,
     "src": "int a = 1;\n"
            "#\n"
            "int b = 2;\n"
            "#   /* only a comment */\n"
            "int c = 3;\n"
            "void main(void){\n"
            "  *(volatile int *)VH_RESULT = a * 100 + b * 10 + c; }\n",
     "asserts": [P(RES, 16, 123)],
     "expect_pass": True, "xfail": False},
    # CC-24: a macro whose replacement list is empty was never expanded -- its
    # name stayed in the program -- so `#define EMPTY` / `EMPTY int a;` was a
    # parse error and `int b F(x);` with `#define F(x)` too.  An empty
    # replacement is the commonest way to compile a keyword away.
    {"name": "cc24_empty_macros", "lang": "c", "runtime": True, "load": 0x2000,
     "src": "#define EMPTY\n"
            "#define F(x)\n"
            "#define G(x, y) x y\n"
            "EMPTY int a = 1;\n"
            "int b = 2 F(junk);\n"
            "int c = G(3, EMPTY);\n"
            "static EMPTY int d = 4 EMPTY;\n"
            "void main(void){\n"
            "  EMPTY F(1)\n"
            "  *(volatile int *)VH_RESULT = a * 1000 + b * 100 + c * 10 + d; }\n",
     "asserts": [P(RES, 16, 1234)],
     "expect_pass": True, "xfail": False},
    # CC-23: ORCA/C reads six Mac Roman bytes as operators -- $AD !=, $B2 <=,
    # $B3 >=, $C7 <<, $C8 >>, $D6 / -- and BS and $CA as white space, in code
    # and in #if (Table.asm charKinds, charSym); a $06/$07 debugger mark at the
    # start of a line is skipped and a NUL ends the file.  All were "unexpected
    # character".  Stringizing keeps the source byte, as ORCA does: 4 bytes.
    {"name": "cc23_orca_charset", "lang": "c", "runtime": True, "load": 0x2000,
     "encoding": "latin-1",
     "src": "#define LE(x,y) ((x)\xb2(y))\n"
            "#define S(x) #x\n"
            "#if LE(2,3) && (9\xd63\xb23) && 1\xca\xb3\xca" "1 && (1\xc72) == 4 && (8\xc81) \xad 3\n"
            "int pp_ok = 1;\n"
            "#else\n"
            "int pp_ok = 0;\n"
            "#endif\n"
            "\x07int a\xca=\xca" "100, b = 3, c;\x08\n"
            "\x06static const char s[] = S(a\xadb);\n"
            "void main(void){\n"
            "  c = a\xd6" "b;\n"
            "  *(volatile int *)VH_RESULT = c;\n"
            "  *(volatile int *)(VH_RESULT + 2) = (a\xc7" "2) + (a\xc8" "2);\n"
            "  *(volatile int *)(VH_RESULT + 4) = (a\xb2" "b) + 2 * (b\xb3" "a) + 4 * (c\xad" "33)\n"
            "      + 8 * (a\xb2" "a) + 16 * (b\xb3" "b) + 32 * (c\xad" "34) + 64 * LE(b,a) + 128 * pp_ok;\n"
            "  *(volatile int *)(VH_RESULT + 6) = (int)sizeof s * 256 + (unsigned char)s[1]; }\n"
            "\x00 past the end of the file: not compiled\n",
     "asserts": [P(RES, 16, 33), P(RES+2, 16, 425), P(RES+4, 16, 248), P(RES+6, 16, 1197)],
     "expect_pass": True, "xfail": False},
    # CC-21: a character constant of more than one character kept only its
    # first, and skipped the rest up to the next apostrophe anywhere in the
    # file -- so an apostrophe in an `#if 0` group swallowed the `#else`, the
    # `#endif` and everything to the next one.  ORCA/C packs every character,
    # escapes included, as (value << 8) | c and keeps the low word
    # (Scanner.pas CharConstant), and stops at the end of the line.  The `#if`
    # evaluator read only n, t, r, 0 and a few others: '\x41' was 'x'.
    {"name": "cc21_char_constants", "lang": "c", "runtime": True, "load": 0x2000,
     "src": "#if 'ab' == 0x6162 && '\\x41' == 65 && '\\101' == 65 && '\\n\\t' == 0x0A09\n"
            "int pp_ok = 1;\n"
            "#else\n"
            "int pp_ok = 0;\n"
            "#endif\n"
            "#if 0\n"
            "don't stop here, it's \"half\n"
            "#else\n"
            "int sw = 5;\n"
            "#endif\n"
            "int ab = 'ab', esc = '\\n\\t', three = 'abc', m1 = '\\377\\377';\n"
            "unsigned hi = '\\377';\n"
            "void main(void){\n"
            "  *(volatile int *)VH_RESULT = (ab == 0x6162) + (esc == 0x0A09) * 2\n"
            "      + (three == 0x6263) * 4 + (hi == 255) * 8 + (m1 == -1) * 16\n"
            "      + pp_ok * 32 + sw * 100;\n"
            "  *(volatile int *)(VH_RESULT + 2) = ab;\n"
            "  *(volatile int *)(VH_RESULT + 4) = esc;\n"
            "  *(volatile int *)(VH_RESULT + 6) = three; }\n",
     "asserts": [P(RES, 16, 563), P(RES+2, 16, 24930), P(RES+4, 16, 2569), P(RES+6, 16, 25187)],
     "expect_pass": True, "xfail": False},
    # CC-20: a backslash-newline outside a string literal or directive was
    # "unexpected character", and so were vertical tab and form feed.  Line
    # numbers stay physical: the line after the splices, and a token on the
    # continuation line of a string splice.  In the IIgs modes VT and FF end a
    # line as in ORCA/C -- each counts one, a directive ends at one, and a
    # backslash before one splices -- so __LINE__ is 15 and 17 here.
    {"name": "cc20_line_splices", "lang": "c", "runtime": True, "load": 0x2000,
     "src": "int x = 5 *\\\n 3;\n"
            "int lo\\\nng_name = 4;\n"
            "#define TWO(a) \\\n  ((a) + \\\n   (a))\n"
            "int\v y\f= 2;\n"
            "#define K 7\fint kk = 3 +\\\v1;\n"
            "int line = __LINE__;\n"
            "char *sp = \"ab\\\ncd\"; int ls = __LINE__;\n"
            "void main(void){\n"
            "  *(volatile int *)VH_RESULT = x * 100 + long_name * 10 + y;\n"
            "  *(volatile int *)(VH_RESULT + 2) = TWO(line);\n"
            "  *(volatile int *)(VH_RESULT + 4) = ls * 10 + (sp[2] == 'c');\n"
            "  *(volatile int *)(VH_RESULT + 6) = K * 10 + kk; }\n",
     "asserts": [P(RES, 16, 1542), P(RES+2, 16, 30), P(RES+4, 16, 171), P(RES+6, 16, 74)],
     "expect_pass": True, "xfail": False},
    # ...and in GNU mode VT and FF are white space inside the line, as in GCC.
    {"name": "cc20_line_splices_gnu", "lang": "c", "runtime": True, "load": 0x2000,
     "cflags": ["--std=gnu99"],
     "src": "int x = 5 *\\\n 3;\n"
            "int\v y\f= 2;\n"
            "int line = __LINE__;\n"
            "char *sp = \"ab\\\ncd\"; int ls = __LINE__;\n"
            "void main(void){\n"
            "  *(volatile int *)VH_RESULT = x * 10 + y;\n"
            "  *(volatile int *)(VH_RESULT + 2) = line * 100 + ls; }\n",
     "asserts": [P(RES, 16, 152), P(RES+2, 16, 507)],
     "expect_pass": True, "xfail": False},
    # CC-19: __LINE__ and __FILE__ were replaced only where they appear in the
    # source, not in a macro's replacement, so `assert`'s location stayed two
    # identifiers (in C89 mode compiled as ints).  __DATE__ and __TIME__ were
    # the moment cciigs was built.  The harness adds one line: __LINE__ is 5.
    {"name": "cc19_builtin_macros", "lang": "c", "runtime": True, "load": 0x2000,
     "src": "#define HERE __LINE__\n"
            "#define WHERE(v) ((v) * 1000 + __LINE__)\n"
            "#define FNAME __FILE__\n"
            "int here = HERE, where = WHERE(2);\n"
            "static int same(const char *a, const char *b) {\n"
            "  while (*a && *a == *b) { a++; b++; } return *a == *b; }\n"
            "static const char d[] = __DATE__, t[] = __TIME__;\n"
            "void main(void){\n"
            "  *(volatile int *)VH_RESULT = here * 100 + (where - 2000);\n"
            "  *(volatile int *)(VH_RESULT + 2) = same(FNAME, __FILE__) * 10 + (FNAME[0] != 0);\n"
            "  *(volatile int *)(VH_RESULT + 4) = (int)sizeof d * 100 + (int)sizeof t;\n"
            "  *(volatile int *)(VH_RESULT + 6) = (d[3] == ' ' && d[6] == ' ') * 10\n"
            "      + (t[2] == ':' && t[5] == ':'); }\n",
     "asserts": [P(RES, 16, 505), P(RES+2, 16, 11), P(RES+4, 16, 1209), P(RES+6, 16, 11)],
     "expect_pass": True, "xfail": False},
    # CC-13: a designator read only a bare integer literal, so `[K]` and
    # `[N - 1]` were parse errors, and a list stopped at 256 elements.  The
    # table is 600 bytes, indexed at run time from both ends.
    {"name": "cc13_designators_and_long_lists", "lang": "c", "runtime": True, "load": 0x2000,
     "src": "enum { K = 2, N = 6 };\n"
            "int t[N] = { [K] = 7, [1 + 2] = 8, [N - 1] = 9 };\n"
            "struct pt { int x, y; } pts[] = { [K - 1] = { 3, 4 } };\n"
            "static const unsigned char big[] = {"
            + ",".join(str((i * 37 + 11) & 255) for i in range(600)) + "};\n"
            "int pick(int i) { return big[i]; }\n"
            "int loc(int k) { int l[4] = { [K] = 5, [K + 1] = 6 }; return l[k] + l[k + 1] * 16; }\n"
            "void main(void){\n"
            "  *(volatile int *)VH_RESULT = t[2] * 100 + t[3] * 10 + t[5] + t[0] + t[4];\n"
            "  *(volatile int *)(VH_RESULT + 2) = (int)(sizeof(pts) / sizeof(pts[0])) * 256 + pts[1].y;\n"
            "  *(volatile int *)(VH_RESULT + 4) = pick(599) * 256 + pick(256);\n"
            "  *(volatile int *)(VH_RESULT + 6) = (int)sizeof(big);\n"
            "  *(volatile int *)(VH_RESULT + 8) = loc(2); }\n",
     "asserts": [P(RES, 16, 789), P(RES+2, 16, 2 * 256 + 4),
                 P(RES+4, 16, ((599 * 37 + 11) & 255) * 256 + ((256 * 37 + 11) & 255)),
                 P(RES+6, 16, 600), P(RES+8, 16, 5 + 6 * 16)],
     "expect_pass": True, "xfail": False},
    # CG-10: the native peephole's extended redundant-load pass dropped a
    # reload across `INC`/`DEC` of the very location (`LDA x / STA y / INC x /
    # LDA x`), so `y = x; x++; z = x;` stored the old value into z at -O1/-O2.
    # The work is in functions with no volatile access: in a function that has
    # one (CG-05) the pass never runs, which is why a volatile-reporting fuzz
    # could not see it.
    {"name": "cg10_reload_across_rmw", "lang": "c", "runtime": True, "load": 0x2000,
     "src": "int r[8]; int g = 7; unsigned char gb = 200;\n"
            "void fp(int x) { int y, z; y = x; x++; z = x; r[0] = y; r[1] = z; }\n"
            "void fm(int x) { int y, z; y = x; x--; z = x; r[2] = y + z; }\n"
            "void fg(void) { int y, z; y = g; g++; z = g; r[3] = y; r[4] = z; }\n"
            "void fb(void) { unsigned char y, z; y = gb; gb--; z = gb; r[5] = y * 256 + z; }\n"
            "void fl(int x) { int y, z, t; t = x; y = t; t++; z = t; r[6] = y; r[7] = z; }\n"
            "void main(void){ int i; fp(5); fm(10); fg(); fb(); fl(40);\n"
            "  for (i = 0; i < 8; i++) ((volatile int *)VH_RESULT)[i] = r[i]; }\n",
     "asserts": [P(RES, 16, 5), P(RES+2, 16, 6), P(RES+4, 16, 19), P(RES+6, 16, 7),
                 P(RES+8, 16, 8), P(RES+10, 16, 200 * 256 + 199), P(RES+12, 16, 40),
                 P(RES+14, 16, 41)],
     "expect_pass": True, "xfail": False},
    # CG-09: a `pascal` function's caller pushes left to right (ORCA/C
    # reverses the parameter list for the call, Expression.pas 3394), so the
    # LAST parameter is nearest the frame; the callee numbered its slots from
    # the first, as for C, and read pf(10, 3) as 3 - 10.  The same loop gave an
    # unnamed parameter no slot, so a later named one read its neighbour.
    {"name": "cg09_pascal_params", "lang": "c", "runtime": True, "load": 0x2000,
     "src": "pascal int pf(int a, int b) { return a - b; }\n"
            "pascal long pl(int a, long b, char c) { return a * 1000L + b * 10 + c; }\n"
            "pascal char pc(char x, int y) { return (char)(x + y); }\n"
            "pascal void pv(int *dst, int v, long w) { *dst = v - (int)w; }\n"
            "int unnamed(int, int b) { return b * 2; }\n"
            "void main(void){ int r; pascal int (*fp)(int, int) = pf;\n"
            "  *(volatile int *)VH_RESULT = pf(10, 3);\n"
            "  *(volatile long *)(VH_RESULT + 2) = pl(7, 70000L, 5);\n"
            "  *(volatile char *)(VH_RESULT + 6) = pc('A', 2);\n"
            "  pv(&r, 50, 8L); *(volatile int *)(VH_RESULT + 8) = r;\n"
            "  *(volatile int *)(VH_RESULT + 10) = fp(100, 1);\n"
            "  *(volatile int *)(VH_RESULT + 12) = pf(pf(10, 3), 2);\n"
            "  *(volatile int *)(VH_RESULT + 14) = unnamed(1, 21); }\n",
     "asserts": [P(RES, 16, 7), P(RES+2, 32, 707005), P(RES+6, 8, 0x43),
                 P(RES+8, 16, 42), P(RES+10, 16, 99), P(RES+12, 16, 5),
                 P(RES+14, 16, 42)],
     "expect_pass": True, "xfail": False},
    _c("ashr64", "volatile long long*p=(long long*)VH_RESULT; long long a=-256LL; *p=a>>4;", [P(RES,32,-16), P(RES+4,32,-1)]),
    # -- (int)(direct expr) truncation (4df9eea) --
    _c("trunc_sub", "volatile int*p=(int*)VH_RESULT; long a=0x12340005,b=0x11110003; *p=(int)(a-b);", [P(RES,16,2)]),
    _c("trunc_pdiff","volatile int*p=(int*)VH_RESULT; int a[10]; int*q=&a[7],*r=&a[2]; *p=(int)(q-r);", [P(RES,16,5)]),
    # -- word/long/quad -> byte truncation (cbb8a0f) --
    _c("byte_uc",  "volatile int*p=(int*)VH_RESULT; int a=0x1234; *p=(unsigned char)a;", [P(RES,16,0x34)]),
    _c("byte_sc",  "volatile int*p=(int*)VH_RESULT; int a=0x12FF; *p=(signed char)a;",   [P(RES,16,0xFFFF)]),
    _c("byte_l2b", "volatile int*p=(int*)VH_RESULT; long a=0x123456; *p=(unsigned char)a;", [P(RES,16,0x56)]),
    # -- CG-01: signed comparators must not read V after PLA --
    #
    # ~CMP32/~CMP64/~FCMP return {-1,0,+1} on the stack; the result arrives via
    # PLA, which does not define V, so V survives from inside the comparator.
    # gen.c used to apply the inline-SBC overflow correction (BVC/EOR #$8000)
    # to it anyway, and when the comparator's high-word subtract overflowed the
    # sign of every signed <,>,<=,>= flipped.  0x80000000 vs 0x00010000 gives
    # $8000-$0001 = $7FFF with V=1, which is the case that fires it.
    # Unsigned and == were always correct and are included so a future "fix"
    # that breaks them is caught here rather than downstream.
    _c("cmp32_ovf_gt",  "volatile int*p=(int*)VH_RESULT; long a=0x80000000L,b=0x00010000L; *p=(a>b);",  [P(RES,16,0)]),
    _c("cmp32_ovf_lt",  "volatile int*p=(int*)VH_RESULT; long a=0x80000000L,b=0x00010000L; *p=(a<b);",  [P(RES,16,1)]),
    _c("cmp32_ovf_ge",  "volatile int*p=(int*)VH_RESULT; long a=0x80000000L,b=0x00010000L; *p=(a>=b);", [P(RES,16,0)]),
    _c("cmp32_ovf_le",  "volatile int*p=(int*)VH_RESULT; long a=0x80000000L,b=0x00010000L; *p=(a<=b);", [P(RES,16,1)]),
    _c("cmp32_ovf_eq",  "volatile int*p=(int*)VH_RESULT; long a=0x80000000L,b=0x00010000L; *p=(a==b);", [P(RES,16,0)]),
    _c("cmp32u_ovf_gt", "volatile int*p=(int*)VH_RESULT; unsigned long a=0x80000000UL,b=0x00010000UL; *p=(a>b);", [P(RES,16,1)]),
    _c("cmp32u_ovf_lt", "volatile int*p=(int*)VH_RESULT; unsigned long a=0x80000000UL,b=0x00010000UL; *p=(a<b);", [P(RES,16,0)]),
    _c("cmp64_ovf_lt",  "volatile int*p=(int*)VH_RESULT; long long a=0x8000000000000000LL,b=0x0001000000000000LL; *p=(a<b);", [P(RES,16,1)]),
    _c("cmp64_ovf_gt",  "volatile int*p=(int*)VH_RESULT; long long a=0x8000000000000000LL,b=0x0001000000000000LL; *p=(a>b);", [P(RES,16,0)]),
    # -- non-overflowing signed comparisons must still be right --
    _c("cmp32_plain_lt","volatile int*p=(int*)VH_RESULT; long a=5,b=9; *p=(a<b);",  [P(RES,16,1)]),
    _c("cmp32_plain_gt","volatile int*p=(int*)VH_RESULT; long a=9,b=5; *p=(a>b);",  [P(RES,16,1)]),
    _c("cmp32_neg_lt",  "volatile int*p=(int*)VH_RESULT; long a=-5,b=3; *p=(a<b);", [P(RES,16,1)]),

    # -- CC-04: two identifiers of 70 and 74 characters sharing a 69-char
    #    prefix.  asmiigs stores a label in 64 bytes: before ASM-03 they
    #    silently became ONE symbol (a global initialised to 42 read back as
    #    0); after it they were refused outright, so the program could not be
    #    compiled at all.  libcg now mangles to a bounded unique form.
    _c("cc04_long_identifiers", "volatile int*p=(volatile int*)VH_RESULT; int gxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxx=42; int gxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxx_two=43; *p=gxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxx*100+gxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxx_two;", [P(RES,16,4243)]),

    # -- RT-06: a zero divisor used to fill the quotient with ones --
    _c("rt06_div0_16",  "volatile int*p=(int*)VH_RESULT; int a=100,b=0; *p=a/b;",   [P(RES,16,0)]),
    _c("rt06_mod0_16",  "volatile int*p=(int*)VH_RESULT; int a=100,b=0; *p=a%b;",   [P(RES,16,0)]),
    _c("rt06_udiv0_16", "volatile int*p=(int*)VH_RESULT; unsigned a=100,b=0; *p=(int)(a/b);", [P(RES,16,0)]),
    _c("rt06_div0_32",  "volatile long*p=(long*)VH_RESULT; long a=100000,b=0; *p=a/b;", [P(RES,32,0)]),
    _c("rt06_div_ok",   "volatile int*p=(int*)VH_RESULT; int a=100,b=7; *p=a/b;",   [P(RES,16,14)]),

    # -- A4g (gsos61 blocker register): a definition in the translation unit
    # wins over the builtin interception.  Apple's FolderPriv.c defines its own
    # malloc/free; cciigs called the runtime stub instead and only warned.  Each
    # user body returns a value no runtime stub can produce.
    {"name": "a4g_user_malloc_free", "lang": "c", "runtime": True, "load": 0x2000,
     "src": "static int freed;\n"
            "void *malloc(unsigned long n){ return (void*)(0x1200L + (long)n); }\n"
            "void free(void *p){ freed += (int)(long)p; }\n"
            "void main(void){ volatile long *r=(long*)VH_RESULT; void *p=malloc(4);"
            " r[0]=(long)p; free(p); r[1]=freed; }\n",
     "asserts": [P(RES, 32, 0x1204), P(RES + 4, 32, 0x1204)],
     "expect_pass": True, "xfail": False},
    # defined AFTER its first call (a prototype first)
    {"name": "a4g_user_strlen_late", "lang": "c", "runtime": True, "load": 0x2000,
     "src": "unsigned long strlen(const char *s);\n"
            "void main(void){ volatile long *r=(long*)VH_RESULT; r[0]=(long)strlen(\"abc\"); }\n"
            "unsigned long strlen(const char *s){ return 77; }\n",
     "asserts": [P(RES, 32, 77)], "expect_pass": True, "xfail": False},
]

XFAIL_A4G = [
    # A math name defined in the TU is now called (A4g), observed through a
    # side effect -- but ANY C function returning double crashes its caller,
    # result used or not: PC_RET returns one word and the caller's stack is
    # left unbalanced, so main returns into $00:0000 (LIBCG-REAL-RESULT, C
    # side; `double g(void)` under any name does the same).  Passes since
    # CG-11 adopted ORCA/C's convention: the result in ~RealVal, its address
    # in A:X.
    {"name": "a4g_user_sqrt_late", "lang": "c", "runtime": True, "load": 0x2000,
     "src": "double sqrt(double x); static int called;\n"
            "void main(void){ volatile long *r=(long*)VH_RESULT; (void)sqrt(4.0); r[0]=called; }\n"
            "double sqrt(double x){ called = 9; return x; }\n",
     "asserts": [P(RES, 32, 9)], "expect_pass": True, "xfail": False},
]

REGRESSION += [

    # CG-11: the result itself, not only the side effect.  Two results live in
    # one expression must stay distinct (each is copied off ~RealVal at its
    # call), a float result widens like a double one, and an indirect call
    # returns through the same convention.
    {"name": "cg11_c_float_results", "lang": "c", "runtime": True, "load": 0x2000,
     "src": "double d(double x){ return x * 3.0; }\n"
            "float fl(float x){ return x + 0.5f; }\n"
            "double (*fp)(double) = d;\n"
            "void main(void){\n"
            "  volatile unsigned short *o = (volatile unsigned short *)VH_RESULT;\n"
            "  o[0] = (int)(d(2.0) + d(1.0));\n"
            "  o[1] = (int)(fl(2.0f) * 2.0f);\n"
            "  o[2] = (int)fp(4.0);\n"
            "  o[3] = (int)d(d(1.0)); }\n",
     "asserts": [P(RES, 16, 9), P(RES + 2, 16, 5), P(RES + 4, 16, 12), P(RES + 6, 16, 9)],
     "expect_pass": True, "xfail": False},

    # -- broad integer codegen sanity (guards the common paths) --
    _c("arith",  "volatile int*p=(int*)VH_RESULT; int a=10,b=3; *p=a*b+a-b;",       [P(RES,16,37)]),
    # Word subtract used to round-trip b through X. 0-1 must borrow,
    # 5-5 must be zero, and 1-0 must not swap the operands.
    # (0-1)*100 + (5-5)*10 + (1-0) = -99.
    _c("sub16_order", "volatile int*p=(int*)VH_RESULT; volatile int a=0,b=1,d=5; *p=(a-b)*100+(d-d)*10+(b-a);", [P(RES,16,0xFF9D)]),
    # Fresh DP loads become PEI. A store then a reload must stay the
    # value just written. (0x1111+0x2222)^0x1234 = 0x2107, and the
    # low word of the long is 0x5678.
    _c("pei_locals", "volatile int*p=(int*)VH_RESULT; volatile int a=0x1111,b=0x2222,c; volatile long L=0x12345678L; c=0x1234; p[0]=(a+b)^c; p[1]=(int)L;", [P(RES,16,0x2107), P(RES+2,16,0x5678)]),
    # Constants that stay on the stack are PEA. (0x0100-a) and
    # (0x2222+a) bury one; (a-1) leaves one on top of a subtract,
    # which reads the stack instead of popping first. a==1 gives
    # 0x00FF + 0 + 0x2223.
    _c("pea_const", "volatile int*p=(int*)VH_RESULT; volatile int a=1; *p=(0x0100-a)+(a-0x0001)+(0x2222+a);", [P(RES,16,0x2322)]),
    # Constant word shifts are inline. The runtime masks the count
    # to 4 bits, so <<16 keeps the value. Signed >> is arithmetic
    # and unsigned >> is logical. n is variable, so that one still
    # calls ~SHL16. a==-16, n==1:
    # <<1 = -32, >>1 = -8, <<4 = -256, <<16 = -16, u>>1 = 0x4000,
    # a<<n = -32.
    _c("shift16_const", "volatile int*p=(int*)VH_RESULT; volatile int a=-16; volatile int n=1; volatile unsigned u=0x8000u; p[0]=a<<1; p[1]=a>>1; p[2]=a<<4; p[3]=a<<16; p[4]=(int)(u>>1); p[5]=a<<n;", [P(RES,16,0xFFE0), P(RES+2,16,0xFFF8), P(RES+4,16,0xFF00), P(RES+6,16,0xFFF0), P(RES+8,16,0x4000), P(RES+10,16,0xFFE0)]),
    # Constant add, subtract, and bitwise ops use the immediate.
    # a is 0x1234. +0x11 = 0x1245, -0x10 = 0x1224, &0x0FF0 = 0x0230,
    # |0x0F = 0x123F, ^0xFF = 0x12CB. Xor of those is 0x02A5.
    # b-a is 5-0x1234 = 0xEDD1 and stays a stack subtract.
    # 0x02A5 + 0xEDD1 = 0xF076.
    _c("alu16_const", "volatile int*p=(int*)VH_RESULT; volatile int a=0x1234,b=5; *p=((a+0x0011)^(a-0x0010)^(a&0x0FF0)^(a|0x000F)^(a^0x00FF))+(b-a);", [P(RES,16,0xF076)]),
    # Constant negate and complement are the wrapped bits.
    # -1 = 0xFFFF, ~0x0FF0 = 0xF00F, -a = 0xEDCC, ~a = 0xEDCB,
    # -0x8000 stays 0x8000, a-5 = 0x122F, a & ~0x000F = 0x1230,
    # 0x2222 + -1 = 0x2221. The variable ops stay on the stack.
    _c("unary16_const", "volatile int*p=(int*)VH_RESULT; volatile int a=0x1234; volatile int m=(int)0x8000u; p[0]=-1; p[1]=~0x0FF0; p[2]=-a; p[3]=~a; p[4]=-m; p[5]=a+-5; p[6]=a&~0x000F; p[7]=0x2222+-1;", [P(RES,16,0xFFFF), P(RES+2,16,0xF00F), P(RES+4,16,0xEDCC), P(RES+6,16,0xEDCB), P(RES+8,16,0x8000), P(RES+10,16,0x122F), P(RES+12,16,0x1230), P(RES+14,16,0x2221)]),
    # Constant on the right of a word compare. Signed 0x8000-1
    # overflows, so > and >= are false and < and <= are true.
    # Unsigned 0x8000 is greater than 1. A constant on the left
    # (1>c) and two variables (c>d) stay a stack compare.
    # Unsigned >0 and >=0 need the carry, including against zero.
    _c("cmp16_const", "volatile int*p=(int*)VH_RESULT; volatile int a=(int)0x8000u,c=5,d=0; volatile unsigned ua=0x8000u,z=0u; p[0]=a>1; p[1]=a<1; p[2]=a>=1; p[3]=a<=1; p[4]=ua>1u; p[5]=ua<1u; p[6]=c==5; p[7]=c!=5; p[8]=1>c; p[9]=c>d; p[10]=ua>z; p[11]=ua<z; p[12]=ua>=z; p[13]=a>-1; p[14]=c>-1; p[15]=c==0; p[16]=d==0;", [P(RES,16,0), P(RES+2,16,1), P(RES+4,16,0), P(RES+6,16,1), P(RES+8,16,1), P(RES+10,16,0), P(RES+12,16,1), P(RES+14,16,0), P(RES+16,16,0), P(RES+18,16,1), P(RES+20,16,1), P(RES+22,16,0), P(RES+24,16,1), P(RES+26,16,0), P(RES+28,16,1), P(RES+30,16,0), P(RES+32,16,1)]),
    # A constant condition is the branch. !0 is true, !1 and !!0 are
    # false, ~0 is true. 0&& and 1|| must not run the assignment.
    # 1&& and 0|| must. A variable condition still tests the word.
    _c("cond16_const", "volatile int*p=(int*)VH_RESULT; volatile int a=5,z=0,s=0; p[0]=0?1:2; p[1]=1?3:4; p[2]=!0?5:6; p[3]=!1?7:8; p[4]=!!0?9:1; p[5]=!5; p[6]=!z; p[7]=!a; p[8]=a?7:8; p[9]=z?7:8; p[10]=~0?1:2; if(0&&(s=1)); if(1||(s=2)); p[11]=s; if(1&&(s=3)); p[12]=s; if(0||(s=4)); p[13]=s;", [P(RES,16,2), P(RES+2,16,3), P(RES+4,16,5), P(RES+6,16,8), P(RES+8,16,1), P(RES+10,16,0), P(RES+12,16,1), P(RES+14,16,0), P(RES+16,16,7), P(RES+18,16,8), P(RES+20,16,1), P(RES+22,16,0), P(RES+24,16,3), P(RES+26,16,4)]),
    # A constant stored into a local is that word. !5 is 0 and ~0
    # is 0xFFFF. The assignment value is the stored word. A store
    # through a pointer still writes that destination.
    _c("st16_const", "volatile int*p=(int*)VH_RESULT; volatile int a,b,c; volatile int*q; a=0x1234; b=!5; c=~0; p[0]=a; p[1]=b; p[2]=c; p[3]=(a=0x0055); q=&b; *q=7; p[4]=b;", [P(RES,16,0x1234), P(RES+2,16,0), P(RES+4,16,0xFFFF), P(RES+6,16,0x0055), P(RES+8,16,7)]),
    # A one-bit multiplier shifts the other word. *1 leaves it.
    # *3 and a variable multiplier use the multiply routine.
    # 0x8000 is one bit, so the product is the word shifted 15.
    _c("mul16_const", "volatile int*p=(int*)VH_RESULT; volatile int a=-16; volatile int k=8; volatile unsigned u=0xC003u; p[0]=a*8; p[1]=a*4; p[2]=a*1; p[3]=a*k; p[4]=a*3; p[5]=(int)(u*8u); p[6]=(int)(u*3u); p[7]=a*(int)0x8000u;", [P(RES,16,0xFF80), P(RES+2,16,0xFFC0), P(RES+4,16,0xFFF0), P(RES+6,16,0xFF80), P(RES+8,16,0xFFD0), P(RES+10,16,0x0018), P(RES+12,16,0x4009), P(RES+14,16,0)]),
    # Unsigned / and % by one bit are a shift and a mask. /0 stays
    # the call and yields 0. Signed / and % of a negative stay the
    # toward-zero results. 8/u keeps the constant on the left.
    _c("div16_const", "volatile int*p=(int*)VH_RESULT; volatile unsigned u=0xC003u; volatile unsigned k=8u; volatile int a=-5; p[0]=u/8u; p[1]=u/1u; p[2]=u/k; p[3]=u/3u; p[4]=u%8u; p[5]=u%1u; p[6]=u%3u; p[7]=u/0x8000u; p[8]=u%0x8000u; p[9]=a/2; p[10]=a%2; p[11]=u/0u; p[12]=8u/u;", [P(RES,16,0x1800), P(RES+2,16,0xC003), P(RES+4,16,0x1800), P(RES+6,16,0x4001), P(RES+8,16,3), P(RES+10,16,0), P(RES+12,16,0), P(RES+14,16,1), P(RES+16,16,0x4003), P(RES+18,16,0xFFFE), P(RES+20,16,0xFFFF), P(RES+22,16,0), P(RES+24,16,0)]),
    # Signed / by a positive power of two rounds toward zero.
    # -5/2 is -2, not the -3 an arithmetic shift alone produces.
    # /1 leaves the word. /0, a variable, a left constant, the
    # sign-bit divisor, a negative divisor, and % stay the call.
    _c("sdiv16_const", "volatile int*p=(int*)VH_RESULT; volatile int a=-5,b=(int)0x8000u,c=32767,d=-7,e=-8,k=8; p[0]=a/2; p[1]=a/1; p[2]=a/8; p[3]=a/k; p[4]=a/3; p[5]=a/0; p[6]=b/2; p[7]=b/1; p[8]=c/2; p[9]=a/(int)0x8000; p[10]=8/a; p[11]=a%2; p[12]=d/2; p[13]=d/4; p[14]=e/2; p[15]=e/8; p[16]=a/-2; p[17]=c/16384; p[18]=b/16384; p[19]=1/2;", [P(RES,16,0xFFFE), P(RES+2,16,0xFFFB), P(RES+4,16,0), P(RES+6,16,0), P(RES+8,16,0xFFFF), P(RES+10,16,0), P(RES+12,16,0xC000), P(RES+14,16,0x8000), P(RES+16,16,0x3FFF), P(RES+18,16,0), P(RES+20,16,0xFFFF), P(RES+22,16,0xFFFF), P(RES+24,16,0xFFFD), P(RES+26,16,0xFFFF), P(RES+28,16,0xFFFC), P(RES+30,16,0xFFFF), P(RES+32,16,2), P(RES+34,16,1), P(RES+36,16,0xFFFE), P(RES+38,16,0)]),
    # ++ and -- of a direct cell are INC and DEC. The byte at c
    # sits against lo: a 16-bit INC would carry into lo. a++ keeps
    # the old word and ++a keeps the new one. +=1 and *q++ stay
    # their own sequences.
    _c("inc16_cell", "volatile int*p=(int*)VH_RESULT; int hi=0x1111; unsigned char c=255; int lo=0x2222; int a=1,b=-1,n=9; int a0=10,a1=20; int *q=&a0; a++; ++a; int post=a++; int pre=++a; b--; c++; n+=1; int v=*q++; p[0]=a; p[1]=post; p[2]=pre; p[3]=b; p[4]=c; p[5]=hi; p[6]=lo; p[7]=n; p[8]=v; p[9]=*q; p[10]=a0;", [P(RES,16,5), P(RES+2,16,3), P(RES+4,16,5), P(RES+6,16,0xFFFE), P(RES+8,16,0), P(RES+10,16,0x1111), P(RES+12,16,0x2222), P(RES+14,16,10), P(RES+16,16,10), P(RES+18,16,20), P(RES+20,16,10)]),
    # A constant update of a direct cell is that operation in place.
    # +=1 and -=1 are INC and DEC. += -5 wraps. A variable add, a
    # multiply, and a byte add stay their own sequences. The byte
    # sits against lo.
    _c("alu16_cell", "volatile int*p=(int*)VH_RESULT; int a=10,b=3,n=3; unsigned char c=255; int lo=0x2222; a+=5; a-=3; a&=0x0FF0; a|=2; a^=1; int k=(a+=4); a+=1; a-=1; a+=-5; b+=a; c+=1; n<<=1; n*=3; p[0]=a; p[1]=k; p[2]=b; p[3]=c; p[4]=lo; p[5]=n;", [P(RES,16,2), P(RES+2,16,7), P(RES+4,16,5), P(RES+6,16,0), P(RES+8,16,0x2222), P(RES+10,16,18)]),
    {"name": "alu16_param", "lang": "c", "runtime": True, "load": 0x2000,
     "src": "int g=10; int bump(int x){ x+=5; return x; }\n"
            "void main(void){ volatile int*p=(int*)VH_RESULT; g+=3; g-=1; p[0]=g; p[1]=bump(4); }\n",
     "asserts": [P(RES,16,12), P(RES+2,16,9)],
     "expect_pass": True, "xfail": False},
    # A constant shift of a direct word is that shift in place.
    # The count is the low four bits. >> of a signed word keeps
    # the sign. A variable shift and a byte shift stay their own
    # sequences. The byte sits against lo.
    _c("shl16_cell", "volatile int*p=(int*)VH_RESULT; int a=1; unsigned u=0x8001u; int n=3; unsigned char c=0x81; int lo=0x2222; a<<=3; a>>=1; int k=(a<<=2); a<<=0; a<<=16; a<<=19; a=-40; a>>=3; u>>=1; u<<=1; n<<=n; c<<=1; p[0]=a; p[1]=k; p[2]=u; p[3]=n; p[4]=c; p[5]=lo;", [P(RES,16,0xFFFB), P(RES+2,16,16), P(RES+4,16,0x8000), P(RES+6,16,24), P(RES+8,16,2), P(RES+10,16,0x2222)]),
    {"name": "shl16_param", "lang": "c", "runtime": True, "load": 0x2000,
     "src": "int g=6; unsigned ug=0x8000u; int bump(int x){ x<<=2; return x; }\n"
            "int ush(unsigned x){ x>>=1; return (int)x; }\n"
            "void main(void){ volatile int*p=(int*)VH_RESULT; g>>=1; ug<<=1; p[0]=g; p[1]=bump(5); p[2]=ug; p[3]=ush(0x8001u); }\n",
     "asserts": [P(RES,16,3), P(RES+2,16,20), P(RES+4,16,0), P(RES+6,16,0x4000)],
     "expect_pass": True, "xfail": False},
    # A word copied from one direct cell to another is that word.
    # The byte copy sits against lo: a 16-bit copy would change lo.
    _c("cpy16_cell", "volatile int*p=(int*)VH_RESULT; int a=0x1234,b=1,c=2; unsigned char x=0xAB,y=0xCD; int lo=0x2222; b=a; int k=(c=b); a=a; y=x; p[0]=a; p[1]=b; p[2]=c; p[3]=k; p[4]=y; p[5]=x; p[6]=lo;", [P(RES,16,0x1234), P(RES+2,16,0x1234), P(RES+4,16,0x1234), P(RES+6,16,0x1234), P(RES+8,16,0xAB), P(RES+10,16,0xAB), P(RES+12,16,0x2222)]),
    {"name": "cpy16_param", "lang": "c", "runtime": True, "load": 0x2000,
     "src": "int g=0x1111; int pass(int x){ int y; y=x; return y; }\n"
            "int set(int x, int y){ y=x; return y; }\n"
            "void main(void){ volatile int*p=(int*)VH_RESULT; int z; z=g; p[0]=z; p[1]=pass(0x2222); p[2]=set(8,3); g=z; p[3]=g; }\n",
     "asserts": [P(RES,16,0x1111), P(RES+2,16,0x2222), P(RES+4,16,8), P(RES+6,16,0x1111)],
     "expect_pass": True, "xfail": False},
    # A word op of two direct cells is that operation. 5-b keeps the
    # constant on the left. The byte add sits against lo.
    _c("bin16_cell", "volatile int*p=(int*)VH_RESULT; int a=20,b=3,c=1,d=0; unsigned u=0xF0F0u,v=0x0FF0u; unsigned char x=200; int lo=0x2222; unsigned char y=100; a+=b; a-=b; d=a+b; c=a-b; int k=(a+=b); u&=v; u|=v; u^=v; u|=b; a+=a; int s=5-b; x+=y; p[0]=a; p[1]=b; p[2]=c; p[3]=d; p[4]=k; p[5]=u; p[6]=s; p[7]=x; p[8]=lo;", [P(RES,16,46), P(RES+2,16,3), P(RES+4,16,17), P(RES+6,16,23), P(RES+8,16,23), P(RES+10,16,3), P(RES+12,16,2), P(RES+14,16,44), P(RES+16,16,0x2222)]),
    {"name": "bin16_param", "lang": "c", "runtime": True, "load": 0x2000,
     "src": "int g=10,h=3; int add(int x,int y){ x+=y; return x; }\n"
            "int diff(int x,int y){ int c; c=x-y; return c; }\n"
            "void main(void){ volatile int*p=(int*)VH_RESULT; g+=h; p[0]=g; p[1]=h; p[2]=add(4,5); p[3]=diff(9,4); }\n",
     "asserts": [P(RES,16,13), P(RES+2,16,3), P(RES+4,16,9), P(RES+6,16,5)],
     "expect_pass": True, "xfail": False},
    # A direct word combined with a constant on the right. 5-a keeps
    # the constant on the left. The byte add sits against lo.
    _c("kbin16_cell", "volatile int*p=(int*)VH_RESULT; int a=10,b=0,c=0; unsigned char x=255; int lo=0x2222; b=a+5; c=a-3; int k=(b=a&0x00FF); c=a|0x0F00; b=a^1; c=a+-5; int s=5-a; a=a+1; x=x+1; p[0]=a; p[1]=b; p[2]=c; p[3]=k; p[4]=s; p[5]=x; p[6]=lo;", [P(RES,16,11), P(RES+2,16,11), P(RES+4,16,5), P(RES+6,16,10), P(RES+8,16,0xFFFB), P(RES+10,16,0), P(RES+12,16,0x2222)]),
    {"name": "kbin16_param", "lang": "c", "runtime": True, "load": 0x2000,
     "src": "int g=4; int apply(int x){ int y; y=x+3; g=y-1; return y; }\n"
            "void main(void){ volatile int*p=(int*)VH_RESULT; p[0]=apply(4); p[1]=g; g=g+2; p[2]=g; }\n",
     "asserts": [P(RES,16,7), P(RES+2,16,6), P(RES+4,16,8)],
     "expect_pass": True, "xfail": False},
    # A direct word shifted by a constant into another cell. The
    # count is the low four bits. 1<<a keeps the constant on the
    # left. The byte shift sits against lo.
    _c("ksh16_cell", "volatile int*p=(int*)VH_RESULT; int a=3,b=0,c=0; unsigned u=0x8001u; int n=-40; unsigned char x=0x81; int lo=0x2222; b=a<<3; c=a>>1; int k=(b=a<<1); unsigned w=u>>1; c=n>>3; int z=a<<0; int s=1<<a; a=a<<1; x<<=1; p[0]=a; p[1]=b; p[2]=c; p[3]=k; p[4]=w; p[5]=z; p[6]=s; p[7]=x; p[8]=lo;", [P(RES,16,6), P(RES+2,16,6), P(RES+4,16,0xFFFB), P(RES+6,16,6), P(RES+8,16,0x4000), P(RES+10,16,3), P(RES+12,16,8), P(RES+14,16,2), P(RES+16,16,0x2222)]),
    {"name": "ksh16_param", "lang": "c", "runtime": True, "load": 0x2000,
     "src": "int g=6; int apply(int x){ int y; y=x<<2; g=y>>1; return y; }\n"
            "void main(void){ volatile int*p=(int*)VH_RESULT; p[0]=apply(4); p[1]=g; g=g<<1; p[2]=g; }\n",
     "asserts": [P(RES,16,16), P(RES+2,16,8), P(RES+4,16,16)],
     "expect_pass": True, "xfail": False},
    # A direct word scaled by a one-bit constant. 8/a keeps the
    # constant on the left. Signed remainder is not a mask. The
    # byte multiply sits against lo.
    _c("ksc16_cell", "volatile int*p=(int*)VH_RESULT; int a=-5,b=0,c=0; unsigned u=0xC003u; unsigned char x=0x81; int lo=0x2222; b=a*8; c=a*2; int k=(b=a*1); int h=a*(int)0x8000u; unsigned w=u*8u; c=u/8u; int r=u%8u; int q=a/2; int m=a%2; int z=a/1; int e=a/8; int s=8/a; int dz=u/0u; int big=u/0x8000u; a=a*2; x*=2; p[0]=a; p[1]=b; p[2]=c; p[3]=k; p[4]=h; p[5]=w; p[6]=r; p[7]=q; p[8]=m; p[9]=z; p[10]=e; p[11]=s; p[12]=dz; p[13]=big; p[14]=x; p[15]=lo;", [P(RES,16,0xFFF6), P(RES+2,16,0xFFFB), P(RES+4,16,0x1800), P(RES+6,16,0xFFFB), P(RES+8,16,0x8000), P(RES+10,16,0x0018), P(RES+12,16,3), P(RES+14,16,0xFFFE), P(RES+16,16,0xFFFF), P(RES+18,16,0xFFFB), P(RES+20,16,0), P(RES+22,16,0xFFFF), P(RES+24,16,0), P(RES+26,16,1), P(RES+28,16,2), P(RES+30,16,0x2222)]),
    {"name": "ksc16_param", "lang": "c", "runtime": True, "load": 0x2000,
     "src": "int g=6; int apply(int x){ int y; y=x*8; g=y/2; return y; }\n"
            "void main(void){ volatile int*p=(int*)VH_RESULT; unsigned u=0x00FFu; p[0]=apply(4); p[1]=g; g=g*2; p[2]=g; p[3]=(int)(u%8u); }\n",
     "asserts": [P(RES,16,32), P(RES+2,16,16), P(RES+4,16,32), P(RES+6,16,7)],
     "expect_pass": True, "xfail": False},
    # A direct word negated or complemented. Logical not stays
    # 0 or 1. The byte complement sits against lo. Negating
    # 0x8000 stays 0x8000.
    _c("kun16_cell", "volatile int*p=(int*)VH_RESULT; int a=5,b=0,c=0; int h=(int)0x8000u; unsigned char x=0x81; int lo=0x2222; b=-a; c=~a; int k=(c=-c); int n=~(~a); int d=-(-a); int s=~(-a); int t=-(~a); int z=!a; int hn=-h; a=-a; x=(unsigned char)~x; p[0]=a; p[1]=b; p[2]=c; p[3]=k; p[4]=n; p[5]=d; p[6]=s; p[7]=t; p[8]=z; p[9]=hn; p[10]=x; p[11]=lo;", [P(RES,16,0xFFFB), P(RES+2,16,0xFFFB), P(RES+4,16,6), P(RES+6,16,6), P(RES+8,16,5), P(RES+10,16,5), P(RES+12,16,4), P(RES+14,16,6), P(RES+16,16,0), P(RES+18,16,0x8000), P(RES+20,16,0x7E), P(RES+22,16,0x2222)]),
    {"name": "kun16_param", "lang": "c", "runtime": True, "load": 0x2000,
     "src": "int g=5; int apply(int x){ int y; y=-x; g=~y; return y; }\n"
            "void main(void){ volatile int*p=(int*)VH_RESULT; p[0]=apply(4); p[1]=g; g=-g; p[2]=g; }\n",
     "asserts": [P(RES,16,0xFFFC), P(RES+2,16,3), P(RES+4,16,0xFFFD)],
     "expect_pass": True, "xfail": False},
    # Two direct words compared. The branch reads the flags. The
    # stored boolean is 0 or 1. 5>a keeps the constant on the left.
    # A byte store of the boolean sits against lo. Signed INT_MIN
    # compares need the subtraction's overflow flag.
    _c("kcmp16_cell", "volatile int*p=(int*)VH_RESULT; int a=5,b=3,c=0; unsigned u=1u,v=1u; int h=(int)0x8000u,one=1; unsigned char x=0x81; int lo=0x2222; int r=0; if(a>b) r|=1; if(a<b) r|=2; if(a>=b) r|=4; if(a<=b) r|=8; if(a==b) r|=16; if(a!=b) r|=32; if(u>v) r|=64; if(u>=v) r|=128; if(u<v) r|=256; if(u<=v) r|=512; if(h>one) r|=1024; if(h<one) r|=2048; if(h>=one) r|=4096; if(h<=one) r|=8192; c=a>b; int eq=a==b; int ug=u==v; int ue=u>=v; int s=5>a; x=(unsigned char)(a>b); p[0]=r; p[1]=c; p[2]=eq; p[3]=ug; p[4]=ue; p[5]=s; p[6]=(h>one); p[7]=(h<one); p[8]=(h>=one); p[9]=(h<=one); p[10]=(h==one); p[11]=(a>a); p[12]=(a>=a); p[13]=(a!=b); p[14]=x; p[15]=lo;", [P(RES,16,10917), P(RES+2,16,1), P(RES+4,16,0), P(RES+6,16,1), P(RES+8,16,1), P(RES+10,16,0), P(RES+12,16,0), P(RES+14,16,1), P(RES+16,16,0), P(RES+18,16,1), P(RES+20,16,0), P(RES+22,16,0), P(RES+24,16,1), P(RES+26,16,1), P(RES+28,16,1), P(RES+30,16,0x2222)]),
    {"name": "kcmp16_param", "lang": "c", "runtime": True, "load": 0x2000,
     "src": "int g=3; int apply(int x,int y){ int c; if(x>y) c=1; else c=0; g=(x==y); return c; }\n"
            "void main(void){ volatile int*p=(int*)VH_RESULT; p[0]=apply(4,3); p[1]=g; p[2]=apply(2,2); p[3]=g; }\n",
     "asserts": [P(RES,16,1), P(RES+2,16,0), P(RES+4,16,0), P(RES+6,16,1)],
     "expect_pass": True, "xfail": False},
    # A one-bit constant on the left of a multiply is that shift.
    # 8/a and 3*a stay division and a multiply. The byte product
    # sits against lo.
    _c("kml16_cell", "volatile int*p=(int*)VH_RESULT; int a=-5,b=0,c=0; unsigned u=0xC003u; unsigned char x=0x81; int lo=0x2222; b=8*a; c=2*a; int k=(b=1*a); int h=(int)0x8000u*a; unsigned w=8u*u; int m=3*a; int z=0*a; int s=8/a; int d=8u/u; a=2*a; x=(unsigned char)(2*x); p[0]=a; p[1]=b; p[2]=c; p[3]=k; p[4]=h; p[5]=w; p[6]=m; p[7]=z; p[8]=s; p[9]=d; p[10]=x; p[11]=lo;", [P(RES,16,0xFFF6), P(RES+2,16,0xFFFB), P(RES+4,16,0xFFF6), P(RES+6,16,0xFFFB), P(RES+8,16,0x8000), P(RES+10,16,0x0018), P(RES+12,16,0xFFF1), P(RES+14,16,0), P(RES+16,16,0xFFFF), P(RES+18,16,0), P(RES+20,16,2), P(RES+22,16,0x2222)]),
    {"name": "kml16_param", "lang": "c", "runtime": True, "load": 0x2000,
     "src": "int g=3; int apply(int x){ int y; y=8*x; g=2*y; return y; }\n"
            "void main(void){ volatile int*p=(int*)VH_RESULT; p[0]=apply(4); p[1]=g; g=2*g; p[2]=g; }\n",
     "asserts": [P(RES,16,32), P(RES+2,16,64), P(RES+4,16,128)],
     "expect_pass": True, "xfail": False},
    # A constant on the left of add, and, or, or xor is that
    # operation. 5-a keeps the constant on the left of a subtract.
    # The byte add sits against lo.
    _c("klad16_cell", "volatile int*p=(int*)VH_RESULT; int a=0x00F0,b=0,c=0,d=0,e=0,n=0,s=0; unsigned u=0xF00Fu,w=0,o=0; unsigned char x=0x81; int lo=0x2222; b=5+a; c=0x0FF0&a; d=0x0100|a; e=1^a; n=1+a; s=5-a; w=0xFF00u&u; o=0x000Fu|u; a=1+a; a=-1+a; x=(unsigned char)(1+x); p[0]=a; p[1]=b; p[2]=c; p[3]=d; p[4]=e; p[5]=n; p[6]=s; p[7]=w; p[8]=o; p[9]=x; p[10]=lo;", [P(RES,16,0x00F0), P(RES+2,16,0x00F5), P(RES+4,16,0x00F0), P(RES+6,16,0x01F0), P(RES+8,16,0x00F1), P(RES+10,16,0x00F1), P(RES+12,16,0xFF15), P(RES+14,16,0xF000), P(RES+16,16,0xF00F), P(RES+18,16,0x82), P(RES+20,16,0x2222)]),
    {"name": "klad16_param", "lang": "c", "runtime": True, "load": 0x2000,
     "src": "int g=7; int apply(int x){ int y; y=5+x; g=1+g; return y; }\n"
            "void main(void){ volatile int*p=(int*)VH_RESULT; p[0]=apply(4); p[1]=g; g=3^g; p[2]=g; p[3]=5-g; }\n",
     "asserts": [P(RES,16,9), P(RES+2,16,8), P(RES+4,16,11), P(RES+6,16,0xFFFA)],
     "expect_pass": True, "xfail": False},
    # A direct word returned to the caller is that word. 5+x is
    # still the add. The returned cell is not a byte or a long.
    {"name": "kret16_cell", "lang": "c", "runtime": True, "load": 0x2000,
     "src": "int loc(int x){ int y; y=x; return y; }\n"
            "int add(int x){ return 5+x; }\n"
            "void main(void){ volatile int*p=(int*)VH_RESULT; int a=9; unsigned char c=0x81; int lo=0x2222; p[0]=loc(6); p[1]=add(4); p[2]=a; p[3]=c; p[4]=lo; }\n",
     "asserts": [P(RES,16,6), P(RES+2,16,9), P(RES+4,16,9), P(RES+6,16,0x81), P(RES+8,16,0x2222)],
     "expect_pass": True, "xfail": False},
    {"name": "kret16_param", "lang": "c", "runtime": True, "load": 0x2000,
     "src": "int g=9; int id(int x){ return x; }\n"
            "void main(void){ volatile int*p=(int*)VH_RESULT; p[0]=id(4); p[1]=g; }\n",
     "asserts": [P(RES,16,4), P(RES+2,16,9)],
     "expect_pass": True, "xfail": False},
    # A constant on the left of a word compare is that relation.
    # 5>a and a<5 are the same. The byte store sits against lo.
    _c("klc16_cell", "volatile int*p=(int*)VH_RESULT; int a=3; int h=(int)0x8000u; unsigned u=2u; unsigned char x=0x81; int lo=0x2222; int r=0; if(5>a) r|=1; if(5<a) r|=2; if(5>=a) r|=4; if(5<=a) r|=8; if(5==a) r|=16; if(5!=a) r|=32; if(1u>u) r|=64; if(1u<u) r|=128; if(1u>=u) r|=256; if(1u<=u) r|=512; if(5>h) r|=1024; if(5<h) r|=2048; if(5>=h) r|=4096; if(5<=h) r|=8192; int c=5>a; x=(unsigned char)(5>a); p[0]=r; p[1]=c; p[2]=x; p[3]=lo;", [P(RES,16,5797), P(RES+2,16,1), P(RES+4,16,1), P(RES+6,16,0x2222)]),
    {"name": "klc16_param", "lang": "c", "runtime": True, "load": 0x2000,
     "src": "int hi(int x){ if(5>x) return 1; return 0; }\n"
            "void main(void){ volatile int*p=(int*)VH_RESULT; p[0]=hi(4); p[1]=hi(5); p[2]=hi(9); }\n",
     "asserts": [P(RES,16,1), P(RES+2,16,0), P(RES+4,16,0)],
     "expect_pass": True, "xfail": False},
    # 5-a is the negation of a-5. a-3 keeps the constant on the
    # right. The byte difference sits against lo.
    _c("kls16_cell", "volatile int*p=(int*)VH_RESULT; int a=10,b=0,c=0,z=0,k=0; int h=(int)0x8000u; unsigned char x=0x81; int lo=0x2222; b=5-a; c=1-a; z=0-a; int s=5-h; k=a-3; a=5-a; x=(unsigned char)(1-x); p[0]=a; p[1]=b; p[2]=c; p[3]=z; p[4]=s; p[5]=k; p[6]=x; p[7]=lo;", [P(RES,16,0xFFFB), P(RES+2,16,0xFFFB), P(RES+4,16,0xFFF7), P(RES+6,16,0xFFF6), P(RES+8,16,0x8005), P(RES+10,16,7), P(RES+12,16,0x80), P(RES+14,16,0x2222)]),
    {"name": "kls16_param", "lang": "c", "runtime": True, "load": 0x2000,
     "src": "int apply(int x){ int y; y=5-x; return y; }\n"
            "void main(void){ volatile int*p=(int*)VH_RESULT; p[0]=apply(4); p[1]=apply(5); p[2]=apply(8); }\n",
     "asserts": [P(RES,16,1), P(RES+2,16,0), P(RES+4,16,0xFFFD)],
     "expect_pass": True, "xfail": False},
    # *p = k through a direct-page pointer. The pointer carries the
    # bank, so the store reaches bank $01. A byte store and a store
    # of a local stay on their own paths. guard is written last.
    _c("kpk16_cell", "volatile int *p=(volatile int*)VH_RESULT; volatile int *q=(volatile int*)(VH_RESULT+2); volatile int *n=(volatile int*)(VH_RESULT+4); volatile unsigned char *b=(volatile unsigned char*)(VH_RESULT+6); volatile int guard=0x2222; *p=7; *q=(int)0x8000u; *n=-5; *b=0x5A; ((volatile int*)VH_RESULT)[4]=guard;", [P(RES,16,7), P(RES+2,16,0x8000), P(RES+4,16,0xFFFB), P(RES+6,8,0x5A), P(RES+8,16,0x2222)]),
    {"name": "kpk16_param", "lang": "c", "runtime": True, "load": 0x2000,
     "src": "void poke(int *p){ int g; g=0x2222; *p=7; p[1]=g; }\n"
            "void main(void){ volatile int *r=(volatile int*)VH_RESULT; poke(r); }\n",
     "asserts": [P(RES,16,7), P(RES+2,16,0x2222)],
     "expect_pass": True, "xfail": False},
    # *p = a through a direct-page pointer. The bank is the
    # pointer's bank. A byte widened to a word still stores the
    # widened value. guard is a local copied out last.
    _c("kpv16_cell", "volatile int *p=(volatile int*)VH_RESULT; volatile int *q=(volatile int*)(VH_RESULT+2); volatile int *r=(volatile int*)(VH_RESULT+4); int a=7; unsigned char x=0x81; int lo=0x2222; *p=a; *q=x; *r=lo;", [P(RES,16,7), P(RES+2,16,0x81), P(RES+4,16,0x2222)]),
    {"name": "kpv16_param", "lang": "c", "runtime": True, "load": 0x2000,
     "src": "void poke(int *p, int v){ *p=v; }\n"
            "void main(void){ volatile int *r=(volatile int*)VH_RESULT; poke(r, 7); poke((int*)(VH_RESULT+2), 0x2222); }\n",
     "asserts": [P(RES,16,7), P(RES+2,16,0x2222)],
     "expect_pass": True, "xfail": False},
    # *b = k through a direct-page pointer. One byte is written.
    # 0x15A truncates to 0x5A and leaves the surrounding words.
    _c("kpb16_cell", "volatile int *w=(volatile int*)VH_RESULT; volatile int *q=(volatile int*)(VH_RESULT+2); volatile unsigned char *b=(volatile unsigned char*)(VH_RESULT+1); *w=0x1111; *q=0x2222; *b=0x15A;", [P(RES,16,0x5A11), P(RES+2,16,0x2222)]),
    {"name": "kpb16_param", "lang": "c", "runtime": True, "load": 0x2000,
     "src": "void poke(unsigned char *p){ *p=0x15A; }\n"
            "void main(void){ volatile int *w=(volatile int*)VH_RESULT; *w=0x1111; poke((unsigned char*)(VH_RESULT+1)); }\n",
     "asserts": [P(RES,16,0x5A11)],
     "expect_pass": True, "xfail": False},
    # *b = x through a direct-page pointer. One byte is written
    # between two words that must stay intact.
    _c("kpbv16_cell", "volatile int *w=(volatile int*)VH_RESULT; volatile int *q=(volatile int*)(VH_RESULT+2); volatile unsigned char *b=(volatile unsigned char*)(VH_RESULT+1); unsigned char x=0x5A; *w=0x1111; *q=0x2222; *b=x;", [P(RES,16,0x5A11), P(RES+2,16,0x2222)]),
    {"name": "kpbv16_param", "lang": "c", "runtime": True, "load": 0x2000,
     "src": "void poke(unsigned char *p, unsigned char v){ *p=v; }\n"
            "void main(void){ volatile int *w=(volatile int*)VH_RESULT; *w=0x1111; poke((unsigned char*)(VH_RESULT+1), 0x5A); }\n",
     "asserts": [P(RES,16,0x5A11)],
     "expect_pass": True, "xfail": False},
    # *p = k through a direct-page pointer, four bytes. The guard
    # at +4 is written first and must survive the long store.
    _c("kpl16_cell", "volatile long *p=(volatile long*)VH_RESULT; volatile int *g=(volatile int*)(VH_RESULT+4); *g=0x2222; *p=0x12345678L;", [P(RES,32,0x12345678), P(RES+4,16,0x2222)]),
    {"name": "kpl16_param", "lang": "c", "runtime": True, "load": 0x2000,
     "src": "void poke(long *p){ *p=0x12345678L; }\n"
            "void main(void){ volatile int *g=(volatile int*)(VH_RESULT+4); *g=0x2222; poke((long*)VH_RESULT); }\n",
     "asserts": [P(RES,32,0x12345678), P(RES+4,16,0x2222)],
     "expect_pass": True, "xfail": False},
    # *p = a through a direct-page pointer, four bytes. A widened
    # int is not that cell. The guard at +8 is written first.
    _c("kplv16_cell", "volatile long *p=(volatile long*)VH_RESULT; volatile long *q=(volatile long*)(VH_RESULT+4); volatile int *g=(volatile int*)(VH_RESULT+8); long a=0x12345678L; int s=-2; *g=0x2222; *p=a; *q=(long)s;", [P(RES,32,0x12345678), P(RES+4,32,0xFFFFFFFE), P(RES+8,16,0x2222)]),
    {"name": "kplv16_param", "lang": "c", "runtime": True, "load": 0x2000,
     "src": "void poke(long *p, long v){ *p=v; }\n"
            "void main(void){ volatile int *g=(volatile int*)(VH_RESULT+4); *g=0x2222; poke((long*)VH_RESULT, 0x12345678L); }\n",
     "asserts": [P(RES,32,0x12345678), P(RES+4,16,0x2222)],
     "expect_pass": True, "xfail": False},
    # *b = a stores the low byte of a direct word. 0x15A becomes
    # 0x5A and the surrounding words stay.
    _c("kpbw16_cell", "volatile int *w=(volatile int*)VH_RESULT; volatile int *q=(volatile int*)(VH_RESULT+2); volatile unsigned char *b=(volatile unsigned char*)(VH_RESULT+1); int a=0x15A; *w=0x1111; *q=0x2222; *b=a;", [P(RES,16,0x5A11), P(RES+2,16,0x2222)]),
    {"name": "kpbw16_param", "lang": "c", "runtime": True, "load": 0x2000,
     "src": "void poke(unsigned char *p, int v){ *p=v; }\n"
            "void main(void){ volatile int *w=(volatile int*)VH_RESULT; *w=0x1111; poke((unsigned char*)(VH_RESULT+1), 0x15A); }\n",
     "asserts": [P(RES,16,0x5A11)],
     "expect_pass": True, "xfail": False},
    # *p = k through a direct-page pointer, eight bytes. The guard
    # at +8 is written first and must survive the quad store.
    _c("kpq16_cell", "volatile long long *p=(volatile long long*)VH_RESULT; volatile int *g=(volatile int*)(VH_RESULT+8); *g=0x2222; *p=0x123456789ABCDEF0LL;", [P(RES,32,0x9ABCDEF0), P(RES+4,32,0x12345678), P(RES+8,16,0x2222)]),
    {"name": "kpq16_param", "lang": "c", "runtime": True, "load": 0x2000,
     "src": "void poke(long long *p){ *p=0x123456789ABCDEF0LL; }\n"
            "void main(void){ volatile int *g=(volatile int*)(VH_RESULT+8); *g=0x2222; poke((long long*)VH_RESULT); }\n",
     "asserts": [P(RES,32,0x9ABCDEF0), P(RES+4,32,0x12345678), P(RES+8,16,0x2222)],
     "expect_pass": True, "xfail": False},
    # *p = a through a direct-page pointer, eight bytes. The guard
    # at +8 is written first and must survive the quad store.
    _c("kpqv16_cell", "volatile long long *p=(volatile long long*)VH_RESULT; volatile int *g=(volatile int*)(VH_RESULT+8); long long a=0x123456789ABCDEF0LL; *g=0x2222; *p=a;", [P(RES,32,0x9ABCDEF0), P(RES+4,32,0x12345678), P(RES+8,16,0x2222)]),
    {"name": "kpqv16_param", "lang": "c", "runtime": True, "load": 0x2000,
     "src": "void poke(long long *p, long long v){ *p=v; }\n"
            "void main(void){ volatile int *g=(volatile int*)(VH_RESULT+8); *g=0x2222; poke((long long*)VH_RESULT, 0x123456789ABCDEF0LL); }\n",
     "asserts": [P(RES,32,0x9ABCDEF0), P(RES+4,32,0x12345678), P(RES+8,16,0x2222)],
     "expect_pass": True, "xfail": False},
    # *p = k when p points at its own slot. The read uses &p, so a
    # store that overwrites the pointer still has to leave the
    # whole value in that slot. The quad is the same shape: a
    # direct long long pointer, with a trailing local so the eight
    # bytes stay inside the frame. The read is through &p.
    _c("kalias_cell", "volatile long *r=(volatile long*)VH_RESULT; volatile long *p; p=(volatile long*)&p; *p=0x12345678L; r[0]=*(volatile long*)&p;", [P(RES,32,0x12345678)]),
    {"name": "kalias_quad", "lang": "c", "runtime": True, "load": 0x2000,
     "src": "void main(void){ volatile long long *r=(volatile long long*)VH_RESULT; volatile long long *p; volatile long long pad; pad=0; p=(volatile long long*)&p; *p=0x123456789ABCDEF0LL; r[0]=*(volatile long long*)&p; }\n",
     "asserts": [P(RES,32,0x9ABCDEF0), P(RES+4,32,0x12345678)],
     "expect_pass": True, "xfail": False},
    # b = *p through a direct-page pointer, then a store of that
    # cell. The guard is written through its own pointer.
    _c("ldp16_cell", "volatile int *r=(volatile int*)VH_RESULT; volatile int *g=(volatile int*)(VH_RESULT+2); volatile int a=0x1234; volatile int guard=0x2222; volatile int *p=(volatile int*)&a; volatile int b=*p; *g=guard; *r=b;", [P(RES,16,0x1234), P(RES+2,16,0x2222)]),
    {"name": "ldp16_param", "lang": "c", "runtime": True, "load": 0x2000,
     "src": "void poke(int *p){ volatile int *r=(volatile int*)VH_RESULT; volatile int *g=(volatile int*)(VH_RESULT+2); volatile int b=*p; volatile int guard=0x2222; *g=guard; *r=b; }\n"
            "void main(void){ volatile int a=(int)0x8000u; poke((int*)&a); }\n",
     "asserts": [P(RES,16,0x8000), P(RES+2,16,0x2222)],
     "expect_pass": True, "xfail": False},
    # b = *p for an unsigned char. The neighbor after b must stay
    # 0x2222, so the load writes one byte.
    _c("ldb16_cell", "volatile int *r=(volatile int*)VH_RESULT; volatile unsigned char a=0x5A; volatile unsigned char *p=(volatile unsigned char*)&a; volatile unsigned char b=*p; volatile int guard=0x2222; *r=(int)b; r[1]=guard;", [P(RES,16,0x5A), P(RES+2,16,0x2222)]),
    {"name": "ldb16_param", "lang": "c", "runtime": True, "load": 0x2000,
     "src": "void poke(unsigned char *p){ volatile int *r=(volatile int*)VH_RESULT; volatile unsigned char b=*p; volatile int guard=0x2222; *r=(int)b; r[1]=guard; }\n"
            "void main(void){ volatile unsigned char a=0xA5; poke((unsigned char*)&a); }\n",
     "asserts": [P(RES,16,0xA5), P(RES+2,16,0x2222)],
     "expect_pass": True, "xfail": False},
    # return *p through a direct-page pointer. The neighbor is
    # written after the call, so it stays 0x2222.
    {"name": "lret16_cell", "lang": "c", "runtime": True, "load": 0x2000,
     "src": "int pick(void){ volatile int a=0x1234; volatile int *p=(volatile int*)&a; return *p; }\n"
            "void main(void){ volatile int *r=(volatile int*)VH_RESULT; volatile int g=0x2222; *r=pick(); r[1]=g; }\n",
     "asserts": [P(RES,16,0x1234), P(RES+2,16,0x2222)],
     "expect_pass": True, "xfail": False},
    {"name": "lret16_param", "lang": "c", "runtime": True, "load": 0x2000,
     "src": "int pick(int *p){ return *p; }\n"
            "void main(void){ volatile int *r=(volatile int*)VH_RESULT; volatile int a=(int)0x8000u; volatile int g=0x2222; *r=pick((int*)&a); r[1]=g; }\n",
     "asserts": [P(RES,16,0x8000), P(RES+2,16,0x2222)],
     "expect_pass": True, "xfail": False},
    # b = *p for a long. The guard at +4 is written before the
    # store of b and must survive it.
    {"name": "ldl16_cell", "lang": "c", "runtime": True, "load": 0x2000,
     "src": "void main(void){ volatile long *r=(volatile long*)VH_RESULT; volatile int *g=(volatile int*)(VH_RESULT+4); volatile long a=0x12345678L; volatile long *p=(volatile long*)&a; volatile long b=*p; *g=0x2222; *r=b; }\n",
     "asserts": [P(RES,32,0x12345678), P(RES+4,16,0x2222)],
     "expect_pass": True, "xfail": False},
    {"name": "ldl16_param", "lang": "c", "runtime": True, "load": 0x2000,
     "src": "void poke(long *p){ volatile long *r=(volatile long*)VH_RESULT; volatile int *g=(volatile int*)(VH_RESULT+4); volatile long b=*p; *g=0x2222; *r=b; }\n"
            "void main(void){ volatile long a=0x80000000L; poke((long*)&a); }\n",
     "asserts": [P(RES,32,0x80000000), P(RES+4,16,0x2222)],
     "expect_pass": True, "xfail": False},
    {"name": "inc16_param", "lang": "c", "runtime": True, "load": 0x2000,
     "src": "int g=7; int bump(int x){ x++; return x; } int post(int x){ return x++; }\n"
            "void main(void){ volatile int*p=(int*)VH_RESULT; g++; ++g; p[0]=g; p[1]=bump(4); p[2]=post(4); }\n",
     "asserts": [P(RES,16,9), P(RES+2,16,5), P(RES+4,16,4)],
     "expect_pass": True, "xfail": False},
    # A compare in a branch is the flags, not a stored 0 or 1.
    # The value of (a>1) is still 0 or 1. && and || skip the arm
    # that must not run. Unsigned >0 uses the carry.
    _c("br16_const", "volatile int*p=(int*)VH_RESULT; volatile int a=-1,b=1,c=0,s=0; volatile unsigned ua=0x8000u; int r=0; if(a>1) r|=1; if(a<1) r|=2; if(a>=b) r|=4; if(a<=b) r|=8; if(a==b) r|=16; if(a!=b) r|=32; if(ua>1u) r|=64; if(ua<1u) r|=128; if(a>b && b>c) r|=256; if(a<b || c) r|=512; if(ua>0u) r|=1024; if(c>0) r|=2048; if(a>1) r|=4096; else r|=8192; if(b>a) r|=16384; p[0]=r; p[1]=(a>1); p[2]=(a<1); p[3]=(ua>0u); if(a>1 && (s=3)); p[4]=s; if(a<1 || (s=5)); p[5]=s; p[6]=a>1?9:6; p[7]=a<1?9:6;", [P(RES,16,0x666A), P(RES+2,16,0), P(RES+4,16,1), P(RES+6,16,1), P(RES+8,16,0), P(RES+10,16,0), P(RES+12,16,6), P(RES+14,16,9)]),
    _c("l_muldiv","volatile long*p=(long*)VH_RESULT; long a=1000000,b=7; *p=(a/b)*b+(a%b);", [P(RES,32,1000000)]),
    _c("fib",    "volatile int*p=(int*)VH_RESULT; int f0=0,f1=1,i,t; for(i=0;i<10;i++){t=f0+f1;f0=f1;f1=t;} *p=f0;", [P(RES,16,55)]),
    _c("sext",   "volatile int*p=(int*)VH_RESULT; signed char c=-2; int x=c; *p=x;", [P(RES,16,-2)]),
    _c("i2l",    "volatile long*p=(long*)VH_RESULT; int a=-2; *p=(long)a;",         [P(RES,32,-2)]),
    _c("switch", "volatile int*p=(int*)VH_RESULT; int n=2,r; switch(n){case 1:r=11;break;case 2:r=22;break;default:r=9;} *p=r;", [P(RES,16,22)]),
    # -- sizeof(subscript) element type (this commit) --
    _c("sizeof_elem",  "volatile int*p=(int*)VH_RESULT; long a[10]; *p=sizeof(a[0]);", [P(RES,16,4)]),
    _c("sizeof_count", "volatile int*p=(int*)VH_RESULT; long a[5]; *p=sizeof(a)/sizeof(a[0]);", [P(RES,16,5)]),
    # -- compound-assign as an expression value (this commit) --
    _c("cassign_value","volatile int*p=(int*)VH_RESULT; int b=2; int c=(b+=3); *p=c;", [P(RES,16,5)]),
    _c("cassign_chain","volatile int*p=(int*)VH_RESULT; int a=1,b=2; a+=b+=3; *p=a*10+b;", [P(RES,16,65)]),
    # -- local long-array initializer with small (int-typed) values (this commit) --
    _c("longarr_init", "volatile long*p=(long*)VH_RESULT; long a[3]={0x11,0x1000,0x33}; *p=a[0]+a[1]+a[2];", [P(RES,32,0x1044)]),
    _c("longstruct_init","struct s{long a;long b;}; volatile long*p=(long*)VH_RESULT; struct s x={0x11,0x2222}; *p=x.a+x.b;", [P(RES,32,0x2233)]),
    # -- member access on an array-subscript base --
    _c("structarr_mem","struct pt{int x,y;}; volatile int*p=(int*)VH_RESULT; struct pt a[2]={{1,2},{3,4}}; *p=a[0].x*1000+a[0].y*100+a[1].x*10+a[1].y;", [P(RES,16,1234)]),
    # ---- adversarial sweep 2026-07-22 (docs/bugs/cciigs-adversarial-sweep-*) ----
    _c("adv_r1_preinc",  "volatile int*p=(int*)VH_RESULT; int a=5; int b=++a; *p=b;", [P(RES,16,6)]),                # R1
    _c("adv_r1_prelong", "volatile long*p=(long*)VH_RESULT; long a=100000; long b=++a; *p=b;", [P(RES,32,100001)]),   # R1 long
    _c("adv_r1_postlong","volatile long*p=(long*)VH_RESULT; long a=100000; long b=a++; *p=b+a;", [P(RES,32,200001)]),  # R1 long post
    _c("adv_r2_stride",  "volatile long*p=(long*)VH_RESULT; long m[2][3]={{11,22,33},{44,55,66}}; *p=m[1][2];", [P(RES,32,66)]),  # R2
    _c("adv_r3_charmem", "struct E{char t;int v;}; volatile int*p=(int*)VH_RESULT; struct E a[2]; a[0].t=3; a[0].v=0x1234; *p=a[0].t;", [P(RES,16,3)]),  # R3
    _c("adv_r4_bool256", "volatile int*p=(int*)VH_RESULT; int i=256; _Bool b=i; *p=(int)b;", [P(RES,16,1)]),          # R4
    _c("adv_r4_bool5",   "volatile int*p=(int*)VH_RESULT; int i=5; *p=(int)(_Bool)i;", [P(RES,16,1)]),                # R4 cast
    _c("adv_r5_static",  "static int sa[3]={5,6,7}; volatile int*p=(int*)VH_RESULT; *p=sa[0]+sa[1]+sa[2];", [P(RES,16,18)]),  # R5 (file-scope guards flatten)
    _c("adv_r6_strlen",  "int strlen(const char*); volatile int*p=(int*)VH_RESULT; *p=(int)strlen(\"abcdefghij\");", [P(RES,16,10)]),  # R6
    _c("adv_r8_switchc", "volatile int*p=(int*)VH_RESULT; signed char c=-2; int r; switch(c){case -2:r=22;break;default:r=0;} *p=r;", [P(RES,16,22)]),  # R8
    _c("adv_r9_forinit", "volatile int*p=(int*)VH_RESULT; int out=0,i; for(i=0;i<1;i++){int a=1,b=2; out=a+b;} *p=out;", [P(RES,16,3)]),  # R9
    _c("adv_r10_rowdec", "volatile int*p=(int*)VH_RESULT; int m[3][4]={{0},{0},{8,9,10,11}}; int*row=m[2]; *p=row[0]+row[3];", [P(RES,16,19)]),  # R10
    # R12: a real top-level program (the _c wrapper would nest `add`).  The
    # fn-ptr member reached via array-index + member-offset is now loaded at
    # full 4-byte width before the indirect call.
    {"name": "adv_r12_fptr", "lang": "c", "runtime": True, "load": 0x2000,
     "src": "struct E{int(*fn)(int,int);}; int add(int a,int b){return a+b;}\n"
            "void main(void){ volatile int*p=(int*)VH_RESULT; struct E t[1]; t[0].fn=add; *p=t[0].fn(20,22); }\n",
     "asserts": [P(RES,16,42)], "expect_pass": True, "xfail": False},
    _c("adv_r13_ptrdiff","volatile int*p=(int*)VH_RESULT; int a[10]; *p=(int)(&a[7]-&a[2]);", [P(RES,16,5)]),          # R13
    _c("adv_r15_revsub", "volatile int*p=(int*)VH_RESULT; int arr[5]={10,20,30,40,50}; int i=3; *p=i[arr];", [P(RES,16,40)]),  # R15
    _c("adv_r18_global", "long g[3]={0x11111111,0x22222222,0x33333333}; volatile long*p=(long*)VH_RESULT; *p=g[1];", [P(RES,32,0x22222222)]),  # R18
    _c("adv_r16_elision","volatile int*p=(int*)VH_RESULT; int a[2][3]={1,2,3,4,5,6}; int sm=0,i,j; for(i=0;i<2;i++)for(j=0;j<3;j++)sm+=a[i][j]; *p=sm;", [P(RES,16,21)]),  # R16
    _c("adv_r17_strmem", "struct S{char name[4];}; volatile int*p=(int*)VH_RESULT; struct S s={\"XY\"}; *p=s.name[0]*100+s.name[1];", [P(RES,16,8889)]),  # R17
    # These three define real top-level functions, so they can't ride the _c
    # main()-wrapper (that would nest them); spell out the whole program.
    # R7: char params ride word-aligned stack slots; the callee must read them
    # at the same 2-byte stride the caller pushes.  A char before another param
    # used to shift every later param one byte.
    {"name": "adv_r7_charparam", "lang": "c", "runtime": True, "load": 0x2000,
     "src": "int f(char a,int b,char c){return a+b+c;}\n"
            "void main(void){ volatile int*p=(int*)VH_RESULT; *p=f(10,1000,20); }\n",
     "asserts": [P(RES,16,1030)], "expect_pass": True, "xfail": False},
    # R11: selecting a member off a by-value struct-return temporary.  .x is the
    # low word; .y needs the high-word extraction (long shift with a long count).
    {"name": "adv_r11_retmem_x", "lang": "c", "runtime": True, "load": 0x2000,
     "src": "struct P{int x,y;}; struct P mk(int a,int b){struct P r;r.x=a;r.y=b;return r;}\n"
            "void main(void){ volatile int*p=(int*)VH_RESULT; *p=mk(30,12).x; }\n",
     "asserts": [P(RES,16,30)], "expect_pass": True, "xfail": False},
    {"name": "adv_r11_retmem_y", "lang": "c", "runtime": True, "load": 0x2000,
     "src": "struct P{int x,y;}; struct P mk(int a,int b){struct P r;r.x=a;r.y=b;return r;}\n"
            "void main(void){ volatile int*p=(int*)VH_RESULT; *p=mk(30,12).y; }\n",
     "asserts": [P(RES,16,12)], "expect_pass": True, "xfail": False},
    # docs/bugs/cciigs-volatile-rhs-double-eval.md -- FIXED for the statement
    # case (the dominant `vreg = expr;`).  An assignment whose result is unused
    # now stores once and leaves nothing, so a side-effecting RHS runs exactly
    # once.  Here inc() must be called once (calls==1).
    {"name": "volatile_rhs_stmt_once", "lang": "c", "runtime": True, "load": 0x2000,
     "src": "int calls=0; int inc(void){ calls++; return 5; }\n"
            "void main(void){ volatile int *p=(int*)VH_RESULT;\n"
            "  volatile int v; v=inc(); *p=calls; }\n",
     "asserts": [P(RES, 16, 1)], "expect_pass": True, "xfail": False},
    # CC-02: `cc_type_find_member()` returning NULL meant OFFSET 0 at three
    # sites, so a typo'd member silently addressed the FIRST member. Measured:
    # `s.a=11; s.b=22; s.nosuchfield=99;` compiled clean and left `s.a` == 99.
    # The compile must now FAIL, so this is an expect_pass:False case.
    {"name": "cc02_missing_member", "lang": "c", "runtime": True, "load": 0x2000,
     "src": "void main(void){ struct S{int a; int b;} s;\n"
            "  volatile int*p=(int*)VH_RESULT;\n"
            "  s.a=11; s.b=22; s.nosuchfield=99; *p=s.a; }\n",
     "asserts": [P(RES, 16, 11)], "expect_pass": False, "xfail": False},

    # ...and the valid neighbour still compiles and computes, so the guard is
    # not satisfied by rejecting every member access.
    _c("cc02_member_still_works",
       "struct S{int a; int b;} s; volatile int*p=(int*)VH_RESULT;"
       " s.a=11; s.b=22; *p=s.a+s.b;",
       [P(RES, 16, 33)]),

    # A pointer field is LDY plus LDA/STA [dp],Y. The old shape added
    # the offset to the low word of a stack copy and dropped a carry
    # into the bank. The local is not at a bank edge; this pins the
    # value, and the listing pins the instruction.
    _c("field_arrow_word",
       "struct S{int a; int b;} s; struct S *p; volatile int *r=(int*)VH_RESULT;"
       " s.a=11; s.b=22; p=&s; r[0]=p->b; p->b=7; r[1]=s.b;",
       [P(RES, 16, 22), P(RES + 2, 16, 7)]),
    _c("field_arrow_byte",
       "struct B{char a; char b;} s; struct B *p; volatile unsigned char *r=(unsigned char*)VH_RESULT;"
       " s.a=1; s.b=2; p=&s; r[0]=p->b; p->b=7; r[1]=s.b;",
       [P(RES, 8, 2), P(RES + 1, 8, 7)]),
    _c("field_local_word",
       "struct W{int a; int b;} s; volatile int *r=(int*)VH_RESULT;"
       " s.a=11; s.b=22; r[0]=s.b; s.b=7; r[1]=s.b;",
       [P(RES, 16, 22), P(RES + 2, 16, 7)]),
    _c("field_arrow_long",
       "struct L{long a; long b;} s; struct L *p; volatile long *r=(long*)VH_RESULT;"
       " s.a=1; s.b=0x12345678; p=&s; r[0]=p->b; p->b=7; r[1]=s.b;",
       [P(RES, 32, 0x12345678), P(RES + 4, 32, 7)]),
    _c("field_local_long",
       "struct L{long a; long b;} s; volatile long *r=(long*)VH_RESULT;"
       " s.a=1; s.b=0x12345678; r[0]=s.b; s.b=7; r[1]=s.b;",
       [P(RES, 32, 0x12345678), P(RES + 4, 32, 7)]),
    {"name": "global_ptr_index", "lang": "c", "runtime": True, "load": 0x2000,
     "src": "int *gp;\n"
            "void main(void){ int a[4]; volatile int *r=(int*)VH_RESULT;\n"
            "  a[0]=11; a[1]=22; a[2]=33; a[3]=44; gp=a;\n"
            "  r[0]=gp[2]; gp=a+3; r[1]=gp[-1]; gp=a; gp[2]=7; r[2]=a[2]; }\n",
     "asserts": [P(RES, 16, 33), P(RES + 2, 16, 33), P(RES + 4, 16, 7)],
     "expect_pass": True, "xfail": False},
    {"name": "global_ptr_deref", "lang": "c", "runtime": True, "load": 0x2000,
     "src": "int *gp; char *gb; long *gl;\n"
            "void main(void){ int x; char c; long v;\n"
            "  volatile int *r=(int*)VH_RESULT; volatile long *rl=(long*)(VH_RESULT+6);\n"
            "  x=42; gp=&x; r[0]=*gp; *gp=7; r[1]=x;\n"
            "  c=(char)0xA5; gb=&c; ((unsigned char*)r)[4]=(unsigned char)*gb;\n"
            "  v=0x12345678; gl=&v; rl[0]=*gl; }\n",
     "asserts": [P(RES, 16, 42), P(RES + 2, 16, 7), P(RES + 4, 8, 0xA5),
                 P(RES + 6, 32, 0x12345678)],
     "expect_pass": True, "xfail": False},
    {"name": "wide_field_deref", "lang": "c", "runtime": True, "load": 0x2000,
     "src": "struct Big { char pad[300]; int *p; };\n"
            "int getp(struct Big *b){ return *b->p; }\n"
            "void main(void){ struct Big b; int x; volatile int *r=(int*)VH_RESULT;\n"
            "  x=42; b.p=&x; r[0]=*b.p; r[1]=getp(&b); *b.p=7; r[2]=x; }\n",
     "asserts": [P(RES, 16, 42), P(RES + 2, 16, 42), P(RES + 4, 16, 7)],
     "expect_pass": True, "xfail": False},
    {"name": "wide_ptr_deref", "lang": "c", "runtime": True, "load": 0x2000,
     "src": "struct Big { char pad[300]; int *p; };\n"
            "void main(void){ struct Big b; int x; volatile int *r=(int*)VH_RESULT;\n"
            "  x=42; b.p=&x; r[0]=*b.p; *b.p=7; r[1]=x; }\n",
     "asserts": [P(RES, 16, 42), P(RES + 2, 16, 7)],
     "expect_pass": True, "xfail": False},
    {"name": "float_s2d", "lang": "c", "runtime": True, "load": 0x2000,
     "src": "union UF { float f; unsigned long u; };\n"
            "union UD { double d; unsigned long w[2]; };\n"
            "void main(void){ float s; double d; union UF uf; union UD ud;\n"
            "  volatile unsigned long *r=(unsigned long*)VH_RESULT;\n"
            "  s=1.0f; d=s; ud.d=d; r[0]=ud.w[0]; r[1]=ud.w[1];\n"
            "  ud.w[0]=0; ud.w[1]=0x40000000; d=ud.d; s=d; uf.f=s; r[2]=uf.u;\n"
            "  ud.w[0]=0x10000001; ud.w[1]=0x3FF00000; d=ud.d; s=d; uf.f=s; r[3]=uf.u; }\n",
     "asserts": [P(RES, 32, 0), P(RES + 4, 32, 0x3FF00000),
                 P(RES + 8, 32, 0x40000000), P(RES + 12, 32, 0x3F800001)],
     "expect_pass": True, "xfail": False},
    {"name": "float_field_store", "lang": "c", "runtime": True, "load": 0x2000,
     "src": "struct F { int a; float b; }; struct D { int a; double b; };\n"
            "void setf(struct F *p, float v){ p->b = v; }\n"
            "void setd(struct D *p, double v){ p->b = v; }\n"
            "union UF { float f; unsigned long u; };\n"
            "union UD { double d; unsigned long w[2]; };\n"
            "void main(void){ struct F s; struct D ds; union UF uf; union UD ud;\n"
            "  volatile unsigned long *r=(unsigned long*)VH_RESULT;\n"
            "  s.a=1; setf(&s, -2.0f); uf.f=s.b; r[0]=uf.u;\n"
            "  s.b=1.0f; uf.f=s.b; r[1]=uf.u;\n"
            "  ds.a=1; setd(&ds, 1.25); ud.d=ds.b; r[2]=ud.w[0]; r[3]=ud.w[1]; }\n",
     "asserts": [P(RES, 32, 0xC0000000), P(RES + 4, 32, 0x3F800000),
                 P(RES + 8, 32, 0), P(RES + 12, 32, 0x3FF40000)],
     "expect_pass": True, "xfail": False},
    {"name": "float_field_copy", "lang": "c", "runtime": True, "load": 0x2000,
     "src": "struct F { int a; float b; }; struct D { int a; double b; };\n"
            "void copyf(struct F *p, struct F *q){ p->b = q->b; }\n"
            "void copyd(struct D *p, struct D *q){ p->b = q->b; }\n"
            "union UF { float f; unsigned long u; };\n"
            "union UD { double d; unsigned long w[2]; };\n"
            "void main(void){ struct F s, t; struct D ds, dt; union UF uf; union UD ud;\n"
            "  volatile unsigned long *r=(unsigned long*)VH_RESULT;\n"
            "  s.a=1; s.b=-2.0f; t.b=0; copyf(&t, &s); uf.f=t.b; r[0]=uf.u;\n"
            "  ds.a=1; ds.b=1.25; dt.b=0; copyd(&dt, &ds); ud.d=dt.b;\n"
            "  r[1]=ud.w[0]; r[2]=ud.w[1]; }\n",
     "asserts": [P(RES, 32, 0xC0000000), P(RES + 4, 32, 0), P(RES + 8, 32, 0x3FF40000)],
     "expect_pass": True, "xfail": False},
    {"name": "long_to_quad_sign", "lang": "c", "runtime": True, "load": 0x2000,
     "src": "union U { long long q; long w[2]; };\n"
            "void main(void){ union U u; long long x; volatile long *r=(long*)VH_RESULT;\n"
            "  x=0x8000L; u.q=x; r[0]=u.w[0]; r[1]=u.w[1];\n"
            "  x=-65536L; u.q=x; r[2]=u.w[0]; r[3]=u.w[1]; }\n",
     "asserts": [P(RES, 32, 0x8000), P(RES + 4, 32, 0),
                 P(RES + 8, 32, 0xFFFF0000), P(RES + 12, 32, -1)],
     "expect_pass": True, "xfail": False},
    {"name": "long_widen_quad", "lang": "c", "runtime": True, "load": 0x2000,
     "src": "struct Q { int a; long long b; };\n"
            "union U { long long q; long w[2]; };\n"
            "void main(void){ struct Q s; struct Q *p; long v; union U u;\n"
            "  volatile long *r=(long*)VH_RESULT;\n"
            "  s.a=1; p=&s; v=-2;\n"
            "  s.b=0x8000L; u.q=s.b; r[0]=u.w[0]; r[1]=u.w[1];\n"
            "  s.b=-65536L; u.q=s.b; r[2]=u.w[0]; r[3]=u.w[1];\n"
            "  p->b=v; u.q=s.b; r[4]=u.w[0]; r[5]=u.w[1]; }\n",
     "asserts": [P(RES, 32, 0x8000), P(RES + 4, 32, 0),
                 P(RES + 8, 32, 0xFFFF0000), P(RES + 12, 32, -1),
                 P(RES + 16, 32, -2), P(RES + 20, 32, -1)],
     "expect_pass": True, "xfail": False},
    {"name": "global_member", "lang": "c", "runtime": True, "load": 0x2000,
     "src": "struct W { int a; int b; }; struct B { char a; char b; };\n"
            "struct W gw; struct B gb;\n"
            "int getw(void){ return gw.b; }\n"
            "void setw(int v){ gw.b = v; }\n"
            "void main(void){ volatile int *r=(int*)VH_RESULT;\n"
            "  gw.a=11; gw.b=22; r[0]=getw(); setw(7); r[1]=gw.b;\n"
            "  gb.a=1; gb.b=(char)0xA5;\n"
            "  ((unsigned char*)r)[4]=(unsigned char)gb.b; }\n",
     "asserts": [P(RES, 16, 22), P(RES + 2, 16, 7), P(RES + 4, 8, 0xA5)],
     "expect_pass": True, "xfail": False},
    # A global long member assigned from an int, a char or a constant must
    # sign- or zero-extend.  4eb907b copied two words from the source cell
    # whatever the conversion was (LOOPA-03 loopa03_record_field_store and the
    # C forms below read the cell past an int and stored garbage).
    {"name": "global_member_widen", "lang": "c", "runtime": True, "load": 0x2000,
     "src": "struct G{ int a; long l; int w; unsigned u; unsigned char c; signed char sc; }; struct G g;\n"
            "signed char sc; unsigned char uc; int i; long L;\n"
            "void main(void){ volatile long *r=(volatile long*)VH_RESULT;\n"
            "  i=-2; g.l=i; r[0]=g.l; i=7; g.l=i; r[1]=g.l;\n"
            "  sc=(signed char)-3; g.l=sc; r[2]=g.l; g.w=sc; r[3]=g.w;\n"
            "  uc=(unsigned char)0xF0; g.w=uc; r[4]=g.w; g.l=uc; r[5]=g.l;\n"
            "  L=0x12345678L; g.w=(int)L; r[6]=g.w; g.c=(unsigned char)L; r[7]=g.c;\n"
            "  g.c=i; r[8]=g.c; g.u=i; r[9]=g.u; g.sc=sc; r[10]=g.sc; g.w=g.sc; r[11]=g.w;\n"
            "  g.l=5; r[12]=g.l; g.w=5; r[13]=g.w; g.l=-5; r[14]=g.l; g.l=0x8000; r[15]=g.l;\n"
            "  g.l=(long)0x8000u; r[16]=g.l; }\n",
     "asserts": [P(RES + 4*0, 32, 0xFFFFFFFE), P(RES + 4*1, 32, 7), P(RES + 4*2, 32, 0xFFFFFFFD),
                 P(RES + 4*3, 32, 0xFFFFFFFD), P(RES + 4*4, 32, 0xF0), P(RES + 4*5, 32, 0xF0),
                 P(RES + 4*6, 32, 0x5678), P(RES + 4*7, 32, 0x78), P(RES + 4*8, 32, 7),
                 P(RES + 4*9, 32, 7), P(RES + 4*10, 32, 0xFFFFFFFD), P(RES + 4*11, 32, 0xFFFFFFFD),
                 P(RES + 4*12, 32, 5), P(RES + 4*13, 32, 5), P(RES + 4*14, 32, 0xFFFFFFFB),
                 P(RES + 4*15, 32, 0x8000), P(RES + 4*16, 32, 0x8000)],
     "expect_pass": True, "xfail": False},
    {"name": "quad_ptr_load", "lang": "c", "runtime": True, "load": 0x2000,
     "src": "union U { long long q; unsigned long w[2]; };\n"
            "void main(void){ union U x, v; long long *p; unsigned long hi;\n"
            "  volatile unsigned long *r=(unsigned long*)VH_RESULT;\n"
            "  x.q=0x123456789ABCDEF0LL; p=&x.q; v.q=*p;\n"
            "  r[0]=v.w[0]; r[1]=v.w[1];\n"
            "  hi=0; *(long long *)&p=*p;\n"
            "  r[2]=*(unsigned long *)&p; r[3]=hi; }\n",
     "asserts": [P(RES, 32, 0x9ABCDEF0), P(RES + 4, 32, 0x12345678),
                 P(RES + 8, 32, 0x9ABCDEF0), P(RES + 12, 32, 0x12345678)],
     "expect_pass": True, "xfail": False},
    # `(a+5)[k]`: a subscript whose base is an array-typed NON-lvalue (pointer
    # arithmetic on an array).  emit_lvalue() has no AST_BINARY case, so the
    # AST_SUBSCRIPT array branch reported "expression is not an lvalue".
    {"name": "subscript_array_arith", "lang": "c", "runtime": True, "load": 0x2000,
     "src": "int a[12];\n"
            "void main(void){ volatile int *r=(int*)VH_RESULT; int k;\n"
            "  for(k=0;k<12;k++) a[k]=k*3;\n"
            "  k=2; r[0]=(a+5)[k]; (a+5)[1]=99; r[1]=a[6]; (a+5)[k]=77; r[2]=a[7]; r[3]=(a+5)[0]; }\n",
     "asserts": [P(RES, 16, 21), P(RES + 2, 16, 99), P(RES + 4, 16, 77), P(RES + 6, 16, 15)],
     "expect_pass": True, "xfail": False},
    {"name": "long_over_ptr", "lang": "c", "runtime": True, "load": 0x2000,
     "src": "void main(void){ long x; long *p; volatile long *r=(long*)VH_RESULT;\n"
            "  x=0x12345678L; p=&x; r[0]=*p; *(long *)&p=*p; r[1]=*(long *)&p; }\n",
     "asserts": [P(RES, 32, 0x12345678), P(RES + 4, 32, 0x12345678)],
     "expect_pass": True, "xfail": False},
    {"name": "long_index", "lang": "c", "runtime": True, "load": 0x2000,
     "src": "int *gp;\n"
            "int getl(int *p, long i){ return p[i]; }\n"
            "void main(void){ int a[4]; long k; volatile int *r=(int*)VH_RESULT;\n"
            "  a[0]=11; a[1]=22; a[2]=33; a[3]=44;\n"
            "  r[0]=getl(a, 3); r[1]=getl(a+2, -1);\n"
            "  gp=a; k=1; r[2]=gp[k]; gp[k]=7; r[3]=a[1];\n"
            "  gp=a+3; r[4]=gp[-1L]; }\n",
     "asserts": [P(RES, 16, 44), P(RES + 2, 16, 22), P(RES + 4, 16, 22),
                 P(RES + 6, 16, 7), P(RES + 8, 16, 33)],
     "expect_pass": True, "xfail": False},
    {"name": "ptr_sub", "lang": "c", "runtime": True, "load": 0x2000,
     "src": "int *gp;\n"
            "void main(void){ int a[4]; int *p; int k; volatile int *r=(int*)VH_RESULT;\n"
            "  a[0]=11; a[1]=22; a[2]=33; a[3]=44; p=a+2; k=1;\n"
            "  r[0]=*(p-1); r[1]=*(p-k); gp=a+3; r[2]=*(gp-1); r[3]=*(gp-k);\n"
            "  *(p-1)=7; r[4]=a[1]; k=-1; r[5]=*(p-k); }\n",
     "asserts": [P(RES, 16, 22), P(RES + 2, 16, 22), P(RES + 4, 16, 33),
                 P(RES + 6, 16, 33), P(RES + 8, 16, 7), P(RES + 10, 16, 44)],
     "expect_pass": True, "xfail": False},
    {"name": "neg_index", "lang": "c", "runtime": True, "load": 0x2000,
     "src": "int *gp;\n"
            "void main(void){ int a[4]; int *p; int k; volatile int *r=(int*)VH_RESULT;\n"
            "  a[0]=11; a[1]=22; a[2]=33; a[3]=44; p=a+2; k=1;\n"
            "  r[0]=p[-1]; r[1]=p[-k]; gp=a+3; r[2]=gp[-1]; r[3]=gp[-k];\n"
            "  p[-1]=7; r[4]=a[1]; gp[-k]=9; r[5]=a[2];\n"
            "  k=-1; r[6]=p[-k]; }\n",
     "asserts": [P(RES, 16, 22), P(RES + 2, 16, 22), P(RES + 4, 16, 33),
                 P(RES + 6, 16, 33), P(RES + 8, 16, 7), P(RES + 10, 16, 9),
                 P(RES + 12, 16, 44)],
     "expect_pass": True, "xfail": False},
    {"name": "index_ptr", "lang": "c", "runtime": True, "load": 0x2000,
     "src": "int getw(int *p, int i){ return p[i]; }\n"
            "char getb(char *p, unsigned i){ return p[i]; }\n"
            "void main(void){ int a[4]; char s[4]; volatile int *r=(int*)VH_RESULT;\n"
            "  a[0]=11; a[1]=22; a[2]=33; a[3]=44;\n"
            "  r[0]=getw(a+2, -1); r[1]=getw(a, 3);\n"
            "  s[0]=1; s[1]=2; s[2]=(char)0xA5; s[3]=4;\n"
            "  ((unsigned char*)r)[4]=(unsigned char)getb(s, 2); }\n",
     "asserts": [P(RES, 16, 22), P(RES + 2, 16, 44), P(RES + 4, 8, 0xA5)],
     "expect_pass": True, "xfail": False},
    {"name": "ret_ptr_byte", "lang": "c", "runtime": True, "load": 0x2000,
     "src": "char pick(char *p){ return *p; }\n"
            "void main(void){ char b; volatile unsigned char *r=(unsigned char*)VH_RESULT;\n"
            "  b=(char)0xA5; *r=(unsigned char)pick(&b); }\n",
     "asserts": [P(RES, 8, 0xA5)], "expect_pass": True, "xfail": False},
    {"name": "ret_ptr_long", "lang": "c", "runtime": True, "load": 0x2000,
     "src": "long pick(long *p){ return *p; }\n"
            "void main(void){ long v; volatile long *r=(long*)VH_RESULT;\n"
            "  v=0x12345678; *r=pick(&v); }\n",
     "asserts": [P(RES, 32, 0x12345678)], "expect_pass": True, "xfail": False},
    _c("field_widen_quad",
       "struct Q{int a; long long b;} s; struct Q *p; int n; volatile long long *r=(long long*)VH_RESULT;"
       " n=-2; s.a=1; s.b=n; p=&s; r[0]=p->b; p->b=2; r[1]=s.b;",
       [P(RES, 32, 0xFFFFFFFE), P(RES + 4, 32, -1),
        P(RES + 8, 32, 2), P(RES + 12, 32, 0)]),
    _c("field_arrow_quad",
       "struct Q{int a; long long b;} s; struct Q *p; volatile long long *r=(long long*)VH_RESULT;"
       " s.a=1; s.b=0x123456789ABCDEF0LL; p=&s; r[0]=p->b; p->b=7; r[1]=s.b;",
       [P(RES, 32, 0x9ABCDEF0), P(RES + 4, 32, 0x12345678),
        P(RES + 8, 32, 7), P(RES + 12, 32, 0)]),

]

# ---------------------------------------------------------------------------
# FLOATING POINT.  Ledger SIM-10 / RT-01 / CC-03.
#
# Until 2026-08-29 there was no float lane at all, and it was not an oversight
# anyone could fix by writing cases: `sim_runner` never set `trap_bank_e1`, so
# every `JSL $E10000` a linked program made jumped into an empty bank $E1 and
# executed whatever it found.  SANE was not emulated, the toolbox stubs that did
# exist never ran, and the one float case in the battery was an xfail whose
# comment said, correctly, that it "does not measure the runtime".
#
# With the FP816/ELEMS816 model in the simulator these run for real, and the
# first thing they buy is CC-03's own acceptance criterion -- `*p = 2.5f*4.0f`
# produces the correct bytes -- which that entry has carried as UNVERIFIED since
# it was filed, because nothing in this repository could execute a SANE call.
#
# Every expected value below is a bit pattern chosen to be exact in BOTH single
# and extended precision, so the assertions mean the same thing on a host whose
# `long double` is the 80-bit x87 format and on one where it is `double`.
FLOAT = [
    _c("float_const_store", "volatile float*p=(float*)VH_RESULT; *p=1.0f;",
       [P(RES, 32, 0x3F800000)]),

    # CC-03's acceptance criterion, stated in the ledger and unmeasurable until
    # now: two float locals that used to OVERLAP in the frame, multiplied.
    _c("cc03_float_mul", "volatile float*p=(float*)VH_RESULT;"
       " float a=2.5f, b=4.0f; *p=a*b;",
       [P(RES, 32, 0x41200000)]),          # 10.0f

    _c("float_add", "volatile float*p=(float*)VH_RESULT;"
       " float a=2.5f, b=4.0f; *p=a+b;",
       [P(RES, 32, 0x40D00000)]),          # 6.5f
    _c("float_sub", "volatile float*p=(float*)VH_RESULT;"
       " float a=2.5f, b=4.0f; *p=a-b;",
       [P(RES, 32, 0xBFC00000)]),          # -1.5f
    _c("float_div", "volatile float*p=(float*)VH_RESULT;"
       " float a=10.0f, b=4.0f; *p=a/b;",
       [P(RES, 32, 0x40200000)]),          # 2.5f

    # Both locals must survive independently -- the CC-03 frame-overlap defect
    # showed up as the SECOND float clobbering the first.
    _c("cc03_float_locals_distinct", "volatile float*p=(float*)VH_RESULT;"
       " float a=2.5f, b=4.0f; p[0]=a; p[1]=b;",
       [P(RES, 32, 0x40200000), P(RES+4, 32, 0x40800000)]),

    # int -> float -> int through SANE's own conversions (FOZ2X / FOX2Z with
    # the format field RT-01 corrected).
    _c("float_int_roundtrip", "volatile int*p=(int*)VH_RESULT;"
       " int i=7; float f=(float)i; *p=(int)(f*3.0f);",
       [P(RES, 16, 21)]),

    # Comparison drives control flow, so a wrong FCMP is visible as a branch.
    _c("float_compare", "volatile int*p=(int*)VH_RESULT;"
       " float a=2.5f, b=4.0f; *p = (a<b) ? 1 : 0;",
       [P(RES, 16, 1)]),

    # Ledger LOOPX-03, the repro.  When the result slot was the literal $4000
    # it sat INSIDE the linked runtime ($2000-$51B9 for this image; ~LTOF+$3E
    # in that layout), so storing the first result overwrote the long->float
    # conversion the second result needs, and (int)(float)5L came back 0.
    # It passed elsewhere only because of call order.
    _c("loopx03_slot_clear_of_runtime",
       "volatile long*p=(long*)VH_RESULT; *p=0x1000;"
       " volatile long a=5; volatile float f; f=(float)a;"
       " ((volatile int*)VH_RESULT)[2]=(int)f;",
       [P(RES, 32, 0x1000), P(RES+4, 16, 5)]),
]

# Ledger LOOPA-01: the SANE opwords as APPLE decodes them (GSToolbox/SANE/
# sane.asm, elems.asm; ORCA E16.SANE).  The model used to decode rt.s's own
# encoding, so these could not fail.  Each transcendental is at a point where
# its neighbours in the ELEMS816 table differ (the runtime's sin was atan, cos
# was sin, atan was tan), and each conversion names a different format.
FLOAT += [
    {"name": "sane_elems_sin", "lang": "c", "runtime": True, "load": 0x2000,
     "src": "#include <math.h>\nvoid main(void){ volatile int*p=(int*)VH_RESULT;"
            " *p=(int)(sin(0.5)*10000.0); }\n",
     "asserts": [P(RES, 16, 4794)], "expect_pass": True, "xfail": False},
    {"name": "sane_elems_cos", "lang": "c", "runtime": True, "load": 0x2000,
     "src": "#include <math.h>\nvoid main(void){ volatile int*p=(int*)VH_RESULT;"
            " *p=(int)(cos(0.5)*10000.0); }\n",
     "asserts": [P(RES, 16, 8775)], "expect_pass": True, "xfail": False},
    {"name": "sane_elems_atan", "lang": "c", "runtime": True, "load": 0x2000,
     "src": "#include <math.h>\nvoid main(void){ volatile int*p=(int*)VH_RESULT;"
            " *p=(int)(atan(0.5)*10000.0); }\n",
     "asserts": [P(RES, 16, 4636)], "expect_pass": True, "xfail": False},
    # ~LTOF / ~FTOL: FFLNG is 3 in Apple's encoding (the runtime said 5)
    _c("sane_long_roundtrip", "volatile long*p=(long*)VH_RESULT;"
       " long l=100000; double d=(double)l; *p=(long)(d*3.0);",
       [P(RES, 32, 300000)]),
    # ~X2D: an 8-byte double store, 2.5 = $4004000000000000
    _c("sane_double_store", "volatile double*p=(double*)VH_RESULT;"
       " double a=1.25; *p=a*2.0;",
       [P(RES, 32, 0), P(RES + 4, 32, 0x40040000)]),
]

# Ledger CC-09, closed 2026-08-30.  This was the harness's only XFAIL: when a
# volatile assignment's VALUE IS USED (`u = (v = inc())`), the value cannot be
# had by re-reading the lvalue -- that is a second I/O access -- so the compiler
# re-emitted the RHS instead and `inc()` ran TWICE.  C says the value of an
# assignment is the value stored, not a re-evaluation, and holding it in a frame
# slot needs no stack swap at all: duplicate before the store, save the copy,
# reload after.  An ordinary case now, asserted at -O0 and again at -O2.
REGRESSION += [
    {"name": "volatile_rhs_value_used", "lang": "c", "runtime": True, "load": 0x2000,
     "src": "int calls=0; int inc(void){ calls++; return 5; }\n"
            "void main(void){ volatile int *p=(int*)VH_RESULT;\n"
            "  volatile int v; int u=(v=inc()); *p=calls; (void)u; }\n",
     "asserts": [P(RES, 16, 1)], "expect_pass": True, "xfail": False},
]

XFAIL = list(XFAIL_A4G)



# ---------------------------------------------------------------------------
# Pascal cases. Ledger TST-06 (the missing oracle) and PC-01..PC-08 (what it
# found once it existed). `_p(name, src, [(symbol, width, value)...])`; the
# harness resolves each symbol from the linked image, so these read like the
# ledger's own reproductions rather than like assembly.
#
# Every program stores into a GLOBAL, because pciigs exports every global by
# name and a global is the only thing whose address survives to the linked
# image. A `guard` is declared AFTER the variable under test on purpose:
# several of these defects are overruns, and the guard is what makes an overrun
# visible instead of merely latent.
# ---------------------------------------------------------------------------
def _p(name, src, asserts, xfail=False, input=None):
    c = {"name": name, "lang": "pascal", "runtime": True, "load": 0x2000,
         "src": src, "asserts": asserts,
         "expect_pass": not xfail, "xfail": xfail}
    if input is not None:
        c["input"] = input       # RT-09: sim_runner --input (\n is CR)
    return c


# Ledger PC-10 fixtures (see the PASCAL entries below).
# Ledger PC-10a fixture: a 232-byte record return -- the largest size that
# demonstrably WORKS, established by bisecting this same pipeline.  232
# computes 42; 234 and everything above returned 0, and the old 256-byte
# `~RETBUF` cap accepted all of 234..256, so those sizes compiled clean and
# produced garbage.  The buffer is now emitted by the compiler at the size the
# program needs, and the refusal tests the FRAME, which is what is constrained.
PSRC_RR_BIG = """program t;
type Big = record
  pad : array[1..600] of char;
  v   : integer
end;
var n : integer; b : Big;
function mk(x : integer) : Big;
var t : Big;
begin t.v := x; mk := t end;
begin b := mk(42); n := b.v end.
"""

PSRC_RR_SINGLE = """program t;
type Rec = record x, y, z : integer end;
var n : integer; box : Rec;
function mk(v : integer) : Rec;
var t : Rec;
begin t.x := v; t.y := 0; t.z := 0; mk := t end;
begin box := mk(7); n := box.x end.
"""

PSRC_RR_NESTED = """program t;
type Rec = record x, y, z : integer end;
var n : integer;
function mk(v : integer) : Rec;
var t : Rec;
begin t.x := v; t.y := 0; t.z := 0; mk := t end;
function sum2(a, b : Rec) : integer;
begin sum2 := a.x + b.x end;
begin n := sum2(mk(1), mk(2)) end.
"""

PSRC_RR_RECURSIVE = """program t;
type Rec = record x, y, z : integer end;
var n : integer; box : Rec;
function mk(v : integer) : Rec;
var t, u : Rec;
begin
  t.x := v; t.y := 0; t.z := 0;
  if v > 1 then begin u := mk(v - 1); t.x := v + u.x end;
  mk := t
end;
begin box := mk(3); n := box.x end.
"""

PSRC_IN_RANGE = """program t;
var ch: char; b0,b1,b2,b3,b4,b5,b6,b7: boolean;
begin
  ch:='#'; b0 := ch in ['0'..'9'];
  ch:='0'; b1 := ch in ['0'..'9'];
  ch:='5'; b2 := ch in ['0'..'9'];
  ch:='9'; b3 := ch in ['0'..'9'];
  ch:=':'; b4 := ch in ['0'..'9'];
  ch:='a'; b5 := ch in ['a'..'z','0'..'9'];
  ch:='#'; b6 := ch in ['a'..'z','0'..'9'];
  ch:='/'; b7 := ch in ['0'..'9']
end.
"""

PASCAL = [
    # `x in [lo..hi]` branches straight to the false/true labels (no 0/1
    # materialisation).  Below-range, both boundaries, above-range and a
    # two-range set are asserted by VALUE so the pciigs_in_range_below text
    # test is backed by an oracle (audit 2026-10-24).
    _p("in_range_char_set", PSRC_IN_RANGE,
       [("b0", 16, 0), ("b1", 16, 1), ("b2", 16, 1), ("b3", 16, 1),
        ("b4", 16, 0), ("b5", 16, 1), ("b6", 16, 0), ("b7", 16, 0)]),
    # ---------------------------------------------------------------------
    # Record-valued function results.  Ledger PC-10.
    #
    # A record-returning function copies its result into the single global
    # `~RETBUF` and returns that address, so two results LIVE AT THE SAME TIME
    # alias each other.  Measured, that is narrower than the ledger row assumed:
    # a single result is consumed before the next call runs, and recursion
    # copies each result out on the way back -- only an argument list holding
    # two record-returning calls was wrong, and it was wrong by returning
    # mk(2)'s value twice (4 where the source says 3).
    #
    # All three shapes are asserted together, because the two that already
    # worked are what stops a "fix" that stabilises the wrong thing.
    _p("pc10_record_return_single", PSRC_RR_SINGLE, [("n", 16, 7)]),
    _p("pc10_record_return_nested", PSRC_RR_NESTED, [("n", 16, 3)]),
    _p("pc10_record_return_recursive", PSRC_RR_RECURSIVE, [("n", 16, 6)]),
    _p("pc10a_record_return_602b", PSRC_RR_BIG, [("n", 16, 42)]),
    # Ledger PC-10a: 318 bytes, past the old 256-byte cap.

    # ---------------------------------------------------------------------
    # Pascal `real` arithmetic.  Ledger SIM-10 / PC-01.
    #
    # PC-01 closed a defect where `real` was SIZED 8 while `pascal_to_cg_type`
    # mapped it to CG_TYPE_EXTENDED (10), so every real store overran the next
    # variable.  Its regression case asserts the GUARD variable survives -- which
    # proves the overrun is gone but says nothing about the arithmetic.  With the
    # FP816 model these assert the VALUE, through a trunc() back to integer so
    # the result is exact in any precision the host provides.
    _p("pc_real_add", """program t;
var r : real; n : integer;
begin
  r := 2.5;
  r := r + 4.25;
  n := trunc(r * 100.0)
end.
""", [("n", 16, 675)]),
    _p("pc_real_mul", """program t;
var r : real; n : integer;
begin
  r := 2.5;
  r := r * 4.0;
  n := trunc(r)
end.
""", [("n", 16, 10)]),
    _p("pc_real_div", """program t;
var r : real; n : integer;
begin
  r := 10.0;
  r := r / 4.0;
  n := trunc(r * 8.0)
end.
""", [("n", 16, 20)]),
    # A real COMPARISON drives control flow, so a wrong FCMP shows up as a
    # branch taken the wrong way rather than as a wrong number.
    _p("pc_real_compare", """program t;
var a, b : real; n : integer;
begin
  a := 2.5;
  b := 4.0;
  if a < b then n := 1 else n := 0
end.
""", [("n", 16, 1)]),

    # sanity: the lane itself compiles, links, runs and stores
    _p("pas_smoke", """program t;
var n : integer;
begin
  n := 1234
end.
""", [("n", 16, 1234)]),

    # PC-20: a function's locals sit above its result slot, but the nested
    # routines were compiled after a second layout pass that left the slot
    # out, so they reached every outer local two bytes low: `lo := lo + z`
    # was lost and `r.a := r.a + 1` landed on `lo`.  The three-level chain
    # goes through two function frames.
    _p("pc20_nested_in_function", """program t;
type Rec = record a: integer; b: integer end;
var g0, g1, g2, g3, g4, g5, g6 : integer;
function outer(k: integer): integer;
var lo: integer; r: Rec; a: array[1..3] of integer;
  procedure inner(m: integer);
  begin
    lo := lo + m * 2;
    r.a := r.a + 1;
    a[2] := a[2] + m
  end;
begin
  lo := k; r.a := 10; r.b := 20; a[1] := 1; a[2] := 2; a[3] := 3;
  inner(3);
  g0 := lo; g1 := r.a; g2 := r.b; g3 := a[1] * 100 + a[2] * 10 + a[3];
  outer := lo
end;
function f1(x: integer): integer;
var v1: integer;
  function f2(y: integer): integer;
  var v2: integer;
    procedure p3;
    begin
      v1 := v1 + 1000;
      v2 := v2 + 100
    end;
  begin
    v2 := y;
    p3;
    f2 := v2
  end;
begin
  v1 := x;
  g5 := f2(7);
  f1 := v1
end;
begin
  g4 := outer(7);
  g6 := f1(5)
end.
""", [("g0", 16, 13), ("g1", 16, 11), ("g2", 16, 20), ("g3", 16, 153),
      ("g4", 16, 13), ("g5", 16, 107), ("g6", 16, 1005)]),

    # CG-07: a field reached through a pointer, a VAR parameter or WITH was
    # addressed by adding its offset to the low word only, so a record at
    # $01FFFE had its fields read from and written to bank $01 instead of
    # $02.  Memory is seeded and inspected a byte at a time (a single byte
    # needs no carry); the wrong bank's image must stay untouched.  The two
    # windows are the seeded bytes, which the program writes on purpose.
    dict(_p("cg07_field_bank_carry", """program t;
type
  R = record a: char; b: integer; c: longint; d: char; e: integer end;
  PR = ^R;
  PB = ^char;
var p: PR; gc: longint; gd, ge, gd2, w1, w2, w0, w3: integer;
procedure poke(addr: longint; v: integer);
var q: PB;
begin
  q := PB(addr); q^ := chr(v)
end;
function peek(addr: longint): integer;
var q: PB;
begin
  q := PB(addr); peek := ord(q^)
end;
procedure viaVar(var x: R; v: integer);
begin
  x.e := v
end;
begin
  poke($010000, 238); poke($010001, 238); poke($010002, 238);
  poke($010003, 238); poke($010004, 238); poke($010005, 238);
  poke($020001, 161); poke($020002, 162); poke($020003, 163);
  poke($020004, 164); poke($020005, 177); poke($020006, 1); poke($020007, 2);
  p := PR($01FFFE);
  gc := p^.c;
  gd := ord(p^.d);
  ge := p^.e;
  p^.c := 287454020;
  with p^ do d := 'Z';
  viaVar(p^, 4660);
  w1 := peek($020001) + 256 * peek($020004);
  gd2 := peek($020005);
  w2 := peek($020006) + 256 * peek($020007);
  w0 := peek($010002) + peek($010003) + peek($010004) + peek($010005);
  w3 := peek($010000)
end.
""", [("gc", 32, 0xA4A3A2A1), ("gd", 16, 177), ("ge", 16, 0x0201),
      ("w1", 16, 0x1144), ("gd2", 16, 90), ("w2", 16, 4660),
      ("w0", 16, 4 * 238), ("w3", 16, 238)]),
         allow_writes=[(0x010000, 0x010005), (0x020001, 0x020007)]),

    # PC-21: an element reached through a pointer (PC_IXA) added the scaled
    # index to the low word only, so `p^[k]` for p = $01FFFE read bank $01.
    # A named array's elements stay in its frame or segment: `la` checks the
    # no-carry path still indexes right.
    dict(_p("pc21_index_bank_carry", """program t;
type A = array[0..9] of integer; PA = ^A; PB = ^char;
     L = array[1..3] of longint; PL = ^L;
var p: PA; ql: PL; g0, g1, g2, g3, w0, w1, k: integer; g4: longint;
procedure poke(addr: longint; v: integer);
var q: PB;
begin q := PB(addr); q^ := chr(v) end;
function peek(addr: longint): integer;
var q: PB;
begin q := PB(addr); peek := ord(q^) end;
procedure run;
var la: array[2..5] of integer; j: integer;
begin
  for j := 2 to 5 do la[j] := j * 11;
  j := 4;
  g3 := la[j] + la[5]
end;
begin
  poke($010002, 238); poke($010003, 238); poke($010004, 238);
  poke($020002, 52); poke($020003, 18);
  poke($020004, 120); poke($020005, 86);
  poke($020006, 1); poke($020007, 2); poke($020008, 3); poke($020009, 4);
  p := PA($01FFFE);
  k := 2;
  g0 := p^[k];
  g1 := p^[3];
  ql := PL($01FFFE);
  k := 3;
  g4 := ql^[k];
  p^[2] := 4660;
  k := 5;
  p^[k] := 22136;
  w0 := peek($020002) + 256 * peek($020003);
  w1 := peek($010004) + peek($010003);
  g2 := peek($020008) + 256 * peek($020009);
  run
end.
""", [("g0", 16, 0x1234), ("g1", 16, 0x5678), ("g4", 32, 0x04030201),
      ("w0", 16, 4660), ("w1", 16, 2 * 238), ("g2", 16, 22136),
      ("g3", 16, 99)]),
         allow_writes=[(0x010002, 0x010004), (0x020002, 0x020009)]),

    # PC-01: `real` is 8 bytes in types.c and 10 in codegen, so a real store
    # runs two bytes past its variable and into whatever follows it.
    _p("pc01_real_overrun", """program t;
var
  r : real;
  guard : integer;
begin
  guard := 1234;
  r := 7.0
end.
""", [("guard", 16, 1234)]),

    # PC-12: a string assignment was a fixed block move of the DESTINATION's
    # size -- it copied the source's length byte verbatim and never clamped it.
    # `s : string[4] := t` with t = 'hello world' left length(s) = 11 while s
    # has five bytes of storage.  `guard` is declared AFTER s so the over-long
    # length is visible as damage, and `n` records what length() actually sees.
    _p("pc12_string_truncates", """program t;
var
  t : string[80];
  s : string[4];
  guard : integer;
  n : integer;
begin
  guard := 1234;
  t := 'hello world';
  s := t;
  n := length(s)
end.
""", [("n", 16, 4), ("guard", 16, 1234)]),

    # The other direction: a short source into a long destination must not
    # block-move the destination's full size out of the source's storage.
    _p("pc12_string_widens", """program t;
var
  a : string[4];
  b : string[80];
  n : integer;
begin
  a := 'abcd';
  b := a;
  n := length(b)
end.
""", [("n", 16, 4)]),

    # PC-09: a compound value parameter mutated through anything other than a
    # plain assignment used to alias the CALLER's buffer.
    _p("pc09_value_param_copy", """program t;
var
  s : string[20];
  n : integer;

procedure clobber(v : string[20]);
begin
  delete(v, 1, 3)
end;

begin
  s := 'abcdef';
  clobber(s);
  n := length(s)
end.
""", [("n", 16, 6)]),

    # PC-11: ISO 7185 requires the WITH record designator to be evaluated ONCE,
    # at entry.  Field accesses used to re-emit it, so assigning to `i` inside
    # the body moved the record out from under the remaining field accesses.
    # `arr[1].b` must be 100 and `arr[3].b` must stay 0.
    _p("pc11_with_hoists_designator", """program t;
type r = record a, b : integer end;
var
  arr : array[1..4] of r;
  i, n1, n3 : integer;
begin
  arr[1].a := 0; arr[1].b := 0;
  arr[3].a := 0; arr[3].b := 0;
  i := 1;
  with arr[i] do
  begin
    a := 100;
    i := 3;
    b := a
  end;
  n1 := arr[1].b;
  n3 := arr[3].b
end.
""", [("n1", 16, 100), ("n3", 16, 0)]),

    # SANE is not emulated: the simulator stubs bank-$E1, so ANY program that
    # reaches ~FADD / ~FTOL / ~Sqrt stops producing values.  Tracked as an
    # xfail rather than deleted, because it is the reason PC-13 and CC-03 are
    # verified by reading the emitted assembly instead of by running it -- and
    # because the day bank-$E1 is emulated, this case starts passing and says so.
    # Flipped from xfail 2026-08-29 (SIM-10): with the FP816 model and the
    # tool trap actually enabled, this measures the Pascal real path instead of
    # recording that it could not be measured.  The name is kept so the ledger's
    # references still resolve.
    _p("sane_through_sim_stub", """program t;
var
  r, q : real;
  guard : integer;
begin
  guard := 1234;
  r := 3.0;
  q := r + 1.0;
  guard := guard + 1
end.
""", [("guard", 16, 1235)]),

    # RT-06: `100 div 0` returned $FFFF.  It now yields a DEFINED 0 and sets
    # ~IOError to $8001, which Pascal reads back through `ioresult` -- the
    # acceptance line for that entry was "division by zero is detectable from a
    # Pascal program", and `ioresult` is the channel Pascal already has.
    _p("rt06_pascal_div0", """program t;
var a, b, q, e : integer;
begin
  a := 100; b := 0;
  q := a div b;
  e := ioresult
end.
""", [("q", 16, 0), ("e", 16, -32767)]),

    # PC-04: a `for` loop to MAXINT never terminates -- the counter wraps to
    # -32768, which still satisfies `v <= 32767`. The assertion is that the
    # program reaches its store at all; a hang fails on the cycle limit.
    _p("pc04_for_maxint", """program t;
var i, n : integer;
begin
  n := 0;
  for i := 32760 to 32767 do n := n + 1
end.
""", [("n", 16, 8)]),

    _p("pc04_for_downto_minint", """program t;
var i, n : integer;
begin
  n := 0;
  for i := -32761 downto -32768 do n := n + 1
end.
""", [("n", 16, 8)]),

    # A FOR bound whose expression is LONGINT -- `-32768` is the negation of
    # the longint literal 32768 -- was stored into the integer control
    # variable (or its hoisted limit temp) with no conversion, so the store
    # popped 2 of the 4 bytes pushed and the frame was 2 bytes off from then
    # on.  pc04_for_downto_minint computed the right count and then returned
    # through the corrupt frame into bank $03; that only became visible when
    # sim_runner stopped treating a BRK as success (LOOPA-04).  Inside a
    # procedure the wild return skips the caller's next statement, so `done`
    # is what makes it observable here.
    _p("pc_for_long_bound_balanced", """program t;
var n, m, done : integer;

procedure down;
var i : integer;
begin
  for i := -32761 downto -32768 do n := n + 1
end;

procedure up;
var i : integer;
begin
  for i := -32768 to -32761 do m := m + 1
end;

begin
  n := 0; m := 0; done := 0;
  down;
  up;
  done := 1
end.
""", [("n", 16, 8), ("m", 16, 8), ("done", 16, 1)]),

    # PC-06: `exit` inside a function returns whatever is in A -- the
    # early-return epilogue never loads the result slot.
    _p("pc06_exit_in_function", """program t;
var n : integer;

function find : integer;
var i, j : integer;
begin
  i := 2;
  j := 3;
  find := i * 10 + j;
  exit;
  find := 0
end;

begin
  n := find
end.
""", [("n", 16, 23)]),

    # PC-02: an undeclared identifier emits NO p-code, so the expression's
    # operand stack is short by one and the addend comes from the caller's
    # frame. The fix is a compile error, so this case expects the run to FAIL.
    {"name": "pc02_undeclared", "lang": "pascal", "runtime": True,
     "load": 0x2000, "asserts": [("n", 16, 1)],
     "expect_pass": False, "xfail": False, "src": """program t;
var n : integer;
begin
  n := nosuchvar + 1
end.
"""},

    # PC-03: an array value parameter is passed as a truncated word -- the call
    # site pushes 2 bytes and the callee sums whatever lies at that address.
    _p("pc03_array_value_param", """program t;
type arr = array[1..4] of integer;
var
  g : arr;
  n : integer;

function total(v : arr) : integer;
var i, s : integer;
begin
  s := 0;
  for i := 1 to 4 do s := s + v[i];
  total := s
end;

begin
  g[1] := 1; g[2] := 2; g[3] := 3; g[4] := 4;
  n := total(g)
end.
""", [("n", 16, 10)]),

    # ...and a value parameter is a COPY: mutating it must not reach the caller.
    _p("pc03_array_value_is_copy", """program t;
type arr = array[1..4] of integer;
var
  g : arr;
  n : integer;

procedure clobber(v : arr);
begin
  v[1] := 99
end;

begin
  g[1] := 7;
  clobber(g);
  n := g[1]
end.
""", [("n", 16, 7)]),

    # PC-07: a one-character literal assigned to a string block-moves from a
    # 2-byte immediate treated as an address; ~BLKMOV then consumes 10 bytes of
    # arguments where 8 were pushed.
    _p("pc07_char_to_string", """program t;
var
  s : string[20];
  n : integer;
begin
  s := 'A';
  n := length(s)
end.
""", [("n", 16, 1)]),

    _p("pc07_char_string_compare", """program t;
var
  s : string[20];
  n : integer;
begin
  s := 'a';
  if s = 'a' then n := 1 else n := 0
end.
""", [("n", 16, 1)]),

    # PC-05: a cross-unit `.sym` carried no per-parameter type and no var-ness,
    # so `is_var_param` at the call site was always false -- `bump(n)` pushed the
    # VALUE and stored through pointer $0005. Return types were rebuilt from SIZE
    # alone, so an 8-byte return became an integer.
    {"name": "pc05_cross_unit_var_param", "lang": "pascal", "runtime": True,
     "load": 0x2000, "expect_pass": True, "xfail": False,
     "asserts": [("n", 16, 42), ("tw", 16, 84)],
     "units": {"vhhelp": """unit vhhelp;
interface
procedure bump(var x : integer);
function twice(n : integer) : integer;
implementation
procedure bump(var x : integer);
begin
  x := x + 1
end;
function twice(n : integer) : integer;
begin
  twice := n * 2
end;
end.
"""},
     "src": """program t;
uses vhhelp;
var
  n  : integer;
  tw : integer;
begin
  n := 41;
  bump(n);
  tw := twice(42)
end.
"""},

    # ...and a mixed value/var signature must bind var-ness to the right
    # argument, not merely to "some" argument.
    {"name": "pc05_cross_unit_mixed_params", "lang": "pascal", "runtime": True,
     "load": 0x2000, "expect_pass": True, "xfail": False,
     "asserts": [("n", 16, 42)],
     "units": {"vhmix": """unit vhmix;
interface
procedure mix(a : integer; var b : integer);
implementation
procedure mix(a : integer; var b : integer);
begin
  b := a * 2
end;
end.
"""},
     "src": """program t;
uses vhmix;
var n : integer;
begin
  n := 0;
  mix(21, n)
end.
"""},

    # PC-08: a set constructor silently drops any element that is not a
    # compile-time constant, producing an empty set with no diagnostic.
    _p("pc08_set_variable_element", """program t;
var
  c : char;
  s : set of char;
  n : integer;
begin
  c := 'q';
  s := [c];
  if c in s then n := 1 else n := 0
end.
""", [("n", 16, 1)]),

    # ---------------------------------------------------------------------
    # Ledger LOOPA-03 (closed-loop audit A01).  Integer, longint, integer
    # subranges and integer->real were assignment-COMPATIBLE at compile time
    # (PC-14) but only the plain-variable store emitted the width conversion.
    # Every other assignment-shaped site stored or pushed at the SOURCE's
    # width.  Each case below names its site and computes a value that a
    # missing conversion gets wrong; negative operands are used on purpose,
    # because a zero high word in the slot that is read by mistake makes a
    # positive one pass by luck (`p(1, 2)` from the main program does).
    #
    # Value arguments: pushed at the actual's size and counted that way, so the
    # callee read its longint's high word from the caller's frame.
    _p("loopa03_value_arg_widen", """program t;
type small = 0..100;
var g, g2 : longint; h, k : integer; s : small;
procedure p(a : longint; b : integer);
begin g := a; h := b end;
procedure q(a : longint); begin g2 := a end;
begin k := -3; s := 42; p(k, 7); q(s) end.
""", [("g", 32, -3), ("h", 16, 7), ("g2", 32, 42)]),
    # ...the live-loop shape A01 reproduced under GSSquared: the call comes
    # from a NESTED procedure, whose frame leaves a non-zero word where the
    # missing high word is read from ($1FD70001 in the sim).
    _p("loopa03_value_arg_nested_caller", """program t;
var g : longint; h : integer;
procedure p(a : longint; b : integer);
begin g := a; h := b end;
procedure outer;
  procedure inner;
  begin p(1, 2) end;
begin inner end;
begin outer end.
""", [("g", 32, 1), ("h", 16, 2)]),
    # Narrowing at an argument: A01's `p(70000, r mod 256)`.  A longint
    # expression passed to an integer formal pushed four bytes, so every
    # argument before it was read one word off ($11700000 for 70000).
    # Narrowing keeps the low word, as ORCA/Pascal does with range checks off.
    _p("loopa03_value_arg_narrow", """program t;
var g, l : longint; h : integer;
procedure p(a : longint; b : integer);
begin g := a; h := b end;
begin l := 70001; p(70000, l mod 256) end.
""", [("g", 32, 70000), ("h", 16, 70001 % 256)]),
    # Integer and longint to a REAL formal: ~ITOF / ~LTOF at the call.
    _p("loopa03_value_arg_to_real", """program t;
var n, m : integer; l : longint;
procedure p(r : real); begin n := trunc(r * 10.0) end;
procedure q(r : real); begin m := trunc(r / 10.0) end;
begin l := 70000; p(3); q(l) end.
""", [("n", 16, 30), ("m", 16, 7000)]),

    # The function-result store: `f := k` in a longint function stored a word
    # into the four-byte result slot.
    _p("loopa03_function_result", """program t;
var g, g2 : longint; k, n : integer; l : longint;
function f : longint;
begin f := k end;
function f2(x : integer) : longint;
begin f2 := x end;
function fi : integer;
begin fi := l end;
begin k := -9; l := 70000; g := f; g2 := f2(k) + 1; n := fi end.
""", [("g", 32, -9), ("g2", 32, -8), ("n", 16, 70000 & 0xFFFF)]),

    # Record field stores.  The first assignment is A01's rec_global repro
    # verbatim: expect $493EE, got $493E9.  The WITH store already converted
    # (it shares the plain-variable path); it read wrong before the fix only
    # because the unconverted stores ahead of it had unbalanced the stack.
    _p("loopa03_record_field_store", """program t;
type r = record tag : integer; sum : longint end;
     ri = record a, b : integer end;
var x, y, w : r; z : ri; g, gn, gw : longint; k, m, nz : integer; l : longint;
    guard : integer;
begin
  guard := 1234; k := 3;
  x.sum := 5; x.sum := x.sum + longint(k) * 100003; g := x.sum;
  m := -2; y.tag := 77; y.sum := m; gn := y.sum;
  with w do sum := m; gw := w.sum;
  l := 70000; z.b := 99; z.a := l; nz := z.a
end.
""", [("g", 32, 300014), ("gn", 32, -2), ("y", 16, 77), ("gw", 32, -2),
      ("nz", 16, 70000 & 0xFFFF), ("guard", 16, 1234)]),
    _p("loopa03_array_element_store", """program t;
var arr : array[1..3] of longint; ra : array[1..2] of real;
    g : longint; k, n : integer;
begin
  k := -4; arr[1] := 0; arr[3] := 0; arr[2] := k;
  g := arr[2] + arr[1] + arr[3];
  ra[2] := 3; n := trunc(ra[2] * 10.0)
end.
""", [("g", 32, -4), ("n", 16, 30)]),
    _p("loopa03_deref_store", """program t;
type pl = ^longint; pr = ^real;
var p : pl; q : pr; g : longint; k, n : integer;
begin
  k := -5; new(p); p^ := k; g := p^;
  new(q); q^ := 3; n := trunc(q^ * 10.0)
end.
""", [("g", 32, -5), ("n", 16, 30)]),

    # What a value IS.  The parser types a binary expression as its LEFT
    # operand while the emitter widens to the common type, so `k + l` was
    # "integer" and pushed four bytes; a bare parameterless function carried
    # its PROCEDURE type, which maps to a word whatever it returns.
    _p("loopa03_mixed_expression_width", """program t;
var g, g2, g3, l : longint; k : integer;
begin
  k := 2; l := 70000;
  g := k + l; g2 := (k + l) * 2; g3 := -(k + l)
end.
""", [("g", 32, 70002), ("g2", 32, 140004), ("g3", 32, -70002)]),
    _p("loopa03_parameterless_function_width", """program t;
var g, g2, g3 : longint; n : integer;
function getl : longint; begin getl := 70000; getl := getl + 1 end;
function geti : integer; begin geti := -4 end;
procedure p(a : integer); begin n := a end;
begin g := getl; g2 := getl + 1; g3 := geti; p(getl) end.
""", [("g", 32, 70001), ("g2", 32, 70002), ("g3", 32, -4),
      ("n", 16, 70001 & 0xFFFF)]),

    # FOR bounds, CASE labels and inc/dec are assignment-compatibility sites
    # too (ISO 7185 6.8.3.9, 6.8.3.5) and were emitted at the source width.
    _p("loopa03_for_case_inc", """program t;
var l, s : longint; k, n : integer; c : longint;
begin
  s := 0; k := -3; for l := k to -1 do s := s + l;
  c := 3; case c of 1: n := 10; 3: n := 30; 4..9: n := 40 end;
  l := 70000; k := -2; inc(l, k)
end.
""", [("s", 32, -6), ("n", 16, 30), ("l", 32, 69998)]),

    # Found while fixing LOOPA-03, and NOT fixed by it: a REAL function result
    # does not survive the return.  libcg's PC_RET hands back one word in A for
    # any non-long type, and the call site pushes that one word, so the ten-byte
    # extended result is lost in both pciigs and cciigs (`double f(void)`
    # compiles to the same PLA/TAY ... TYA/RTL).  CG-11 took the convention
    # from ORCA/C's source (Gen.pas GenRetRev, SysFloat ~CDoubleRet): the
    # extended result in ~RealVal, its address in A:X.  Before LOOPA-03
    # this exact program computed 30 by accident: `f := 3` stored a word and
    # the caller widened "the word f returns" to real -- two wrongs agreeing.
    _p("loopa03_real_function_result", """program t;
var n : integer;
function f : real; begin f := 3 end;
begin n := trunc(f * 10.0) end.
""", [("n", 16, 30)]),
    # CG-11: `real` and `extended` results return through ~RealVal; two in
    # one expression stay distinct, and one can be the argument of another.
    _p("cg11_pascal_float_results", """program t;
var n, m, k : integer;
function f : real; begin f := 3 end;
function g(x : real) : real; begin g := x * 2.0 end;
function h(x : extended) : extended; begin h := x + 1.0 end;
begin n := trunc(f * 10.0 + f); m := trunc(g(2.5) + g(1.0)); k := trunc(h(h(4.0))) end.
""", [("n", 16, 33), ("m", 16, 7), ("k", 16, 6)]),
    # CG-12: an integer assigned to a `double` was converted to extended and
    # stored as eight of its ten bytes, two left on the stack.
    _p("cg12_pascal_int_to_double", """program t;
var n, m, k, i : integer; l : longint; d, e : double;
begin
  i := 7; l := 100000;
  d := 3; n := trunc(d * 2.0);
  d := i; m := trunc(d + 0.5);
  e := l; k := trunc(e / 1000.0)
end.
""", [("n", 16, 6), ("m", 16, 7), ("k", 16, 100)]),
    # PC-23: `double` is an eight-byte storage format computed as extended,
    # as ORCA/Pascal has it: a value parameter of any floating type travels
    # as an extended (call.pas ParmSize = extSize) and the callee narrows it
    # in place (parser.pas `pc_fix`); a function result is its declared type.
    _p("pc23_pascal_double_trunc_round", """program t;
var n, m, k, guard : integer; d : double;
begin
  guard := 1234; d := 2.75;
  n := trunc(d); m := round(d); k := round(-d)
end.
""", [("n", 16, 2), ("m", 16, 3), ("k", 16, 0xFFFD), ("guard", 16, 1234)]),
    _p("pc23_pascal_double_value_param", """program t;
var n, m, guard : integer; d : double;
function twice(x : double) : real; begin twice := x * 2.0 end;
procedure keep(x : double); var y : double; begin y := x; d := y + 1.0 end;
begin
  guard := 1234; d := 1.5;
  n := trunc(twice(d) * 10.0);
  keep(4); m := trunc(d)
end.
""", [("n", 16, 30), ("m", 16, 5), ("guard", 16, 1234)]),
    _p("pc23_pascal_double_function_result", """program t;
var n, m, k, guard : integer; d : double;
function f : double; begin f := 3.5 end;
function g(x : double) : double; begin g := x * 2.0 end;
begin
  guard := 1234;
  n := trunc(f * 10.0);
  d := g(f); m := trunc(d);
  k := round(g(g(1.25)))
end.
""", [("n", 16, 35), ("m", 16, 7), ("k", 16, 5), ("guard", 16, 1234)]),
    # Every other place a double lives: a record field, an array element, a
    # VAR parameter, a local and an up-level variable, each with a guard
    # behind it so a ten-byte store into eight bytes shows.
    _p("pc23_pascal_double_storage", """program t;
type Rec = record d : double; g : integer end;
var n, m, k, j, guard : integer; r : Rec; a : array[1..2] of double; z : double;
procedure bump(var x : double); begin x := x + 0.5 end;
procedure outer;
var u : double; ug : integer;
  procedure inner; begin u := u * 3.0 end;
begin ug := 99; u := 2; inner; j := trunc(u) + ug end;
begin
  guard := 1234; r.g := 77; a[2] := 9;
  r.d := 1.25; a[1] := r.d * 4.0; z := a[1];
  bump(z); bump(r.d);
  n := trunc(z * 10.0); m := trunc(r.d * 100.0) + r.g; k := trunc(a[2]);
  outer
end.
""", [("n", 16, 55), ("m", 16, 252), ("k", 16, 9), ("j", 16, 105),
      ("guard", 16, 1234)]),
    # PC-25: ORCA/Pascal's `real` is a four-byte IEEE single (pcommon.pas
    # realsize = 4), computed in extended.  2^24+1 is the first integer a
    # single cannot hold, so a stored real must lose it while the same
    # expression kept in extended does not; the record, the array and the
    # guards behind them pin the four-byte layout.
    _p("pc25_pascal_real_is_single", """program t;
type Rec = record r : real; g : integer end;
var sz, rs, guard : integer; lost, kept, back : longint;
    r : real; x : Rec; a : array[1..2] of real; d : double;
function half(v : real) : real; begin half := v / 2.0 end;
begin
  guard := 1234; x.g := 77;
  sz := sizeof(real); rs := sizeof(Rec);
  r := 16777217.0; lost := trunc(r);
  d := 16777217.0; kept := trunc(d);
  a[2] := 3.0; a[1] := 0.25; x.r := a[1] * 4.0;
  back := trunc(half(r) * 2.0) + trunc(x.r) + trunc(a[2]) + x.g
end.
""", [("sz", 16, 4), ("rs", 16, 6), ("lost", 32, 16777216),
      ("kept", 32, 16777217), ("back", 32, 16777216 + 1 + 3 + 77),
      ("guard", 16, 1234)]),
    # Ledger RT-09.  TextTools ReadChar takes an echo-flag word under its
    # result word (Apple's InitSeg.aii, APW TextTool.p); ~InputChar pushed the
    # result word alone, so each console read left the stack two bytes off on
    # the machine.  sim_runner now models ReadChar and serves --input, and
    # --check-sp holds the stack to its entry value.
    _p("rt09_read_char_console", """program t;
var c1, c2 : char; n, guard : integer;
begin
  guard := 1234;
  read(c1); read(c2); readln;
  n := ord(c1) * 256 + ord(c2)
end.
""", [("n", 16, 0x4142), ("guard", 16, 1234)], input="AB\\n"),
    # Ledger PC-24.  read of a floating variable: `real` did not link (no
    # ~ReadReal) and `double`/`extended` went to ~ReadInt, which wrote a
    # 16-bit integer into the first two bytes.  A real is now read as ORCA's
    # ~READREAL does it -- a number into a SANE decimal record, FOD2B to
    # extended -- and stored at the variable's own width.  The character after
    # a number stays unread (c = 'x'), so readln finds the line end.
    _p("pc24_read_real", """program t;
var r, r2 : real; d : double; e, e2 : extended; c : char;
    ri, di, ei, fi, r2i : longint; n, guard : integer;
begin
  guard := 1234;
  read(r, d); readln;
  read(e); read(c); readln;
  read(e2, r2); readln;
  ri := trunc(r); di := trunc(d); ei := trunc(e * 2.0);
  fi := round(e2 * 100.0); r2i := trunc(r2); n := ord(c)
end.
""", [("ri", 32, -125), ("di", 32, 16777217), ("ei", 32, 15), ("fi", 32, 5),
      ("r2i", 32, 16777216), ("n", 16, 120), ("guard", 16, 1234)],
       input="  -12.5e1 16777217\\n7.5x\\n0.05 16777217\\n"),
    # Ledger CG-13.  libcg counts comp as a float type, and its float<->float
    # conversion did nothing for comp: `q := e` stored the ten-byte extended
    # as if it were eight, the store took its address from the wrong slots,
    # and `d := q` read the comp's bits as an extended.  SANE converts to comp
    # with FOX2Z alone, so a fraction ROUNDS (2.7 -> 3; truncation gives 2).
    _p("cg13_comp_conversions", """program t;
var e, e2 : extended; q, q2, q3 : comp; d, d3 : double; r : real;
    di, ri, d3i : longint; guard : integer;
begin
  guard := 1234;
  e := -12345678912.7; e2 := 2.7;
  q := e; q2 := e2;
  d := q; r := q2;
  read(q3); readln; d3 := q3;
  di := trunc(d + 12345678000.0); ri := trunc(r);
  d3i := trunc(d3 + 12345678000.0)
end.
""", [("di", 32, -913), ("ri", 32, 3), ("d3i", 32, -912), ("guard", 16, 1234)],
       input="-12345678912\\n"),
    # Ledger RT-10.  ~ReadInt/~ReadLong read to the end of the line: they
    # skipped every non-digit, honoured a '-' anywhere and ate the CR, so
    # `read(i, j)` on "-123 45" gave i = -12345 and j came from the NEXT line.
    # ISO 7185 6.9.1: skip blanks and line ends, an optional sign, the digits;
    # the character after them stays unread (~UnreadChar, PC-24).
    _p("rt10_read_integers", """program t;
var i, j, k, guard : integer; l : longint; c : char;
begin
  guard := 1234;
  read(i, j); readln;
  read(l); readln;
  read(k); read(c); readln
end.
""", [("i", 16, -123), ("j", 16, 45), ("l", 32, 70000), ("k", 16, 7),
      ("c", 8, ord("x")), ("guard", 16, 1234)],
       input="  -123 45\\n70000\\n  7x\\n"),
]


# ---------------------------------------------------------------------------
# FLOAT OUTSIDE BANK $00.  Ledger LOOPA-01 (closed-loop audit A06).
#
# Every C/Pascal float result computed 0 in a program GS/OS launched, while
# the FLOAT cases above passed.  They pass because they load at $00/2000
# behind a wrapper that never sets DBR, and the runtime pushed `PEA $0000` as
# the bank of every SANE operand pointer: correct only when the program sits
# in bank $00, which the GS/OS loader never promises (it put the audit's
# program in bank $04).  crt0's `PHK / PLB` then makes DBR the program bank,
# so the runtime staged operands at $04:xxxx and handed SANE $00:xxxx.
#
# These run the same programs through the SHIPPED crt0, entered as GS/OS
# enters it (sim_runner --gsos: DBR=$E1, bank-$00 direct page/stack, QuitGS
# exit) with the image at $04/2000.  The integer control proves the lane
# itself works there; the A06 reproduction is asserted in both placements.
# ---------------------------------------------------------------------------
BANK_LOAD = 0x042000


def _at_bank(case, load=BANK_LOAD):
    c = dict(case)
    c["name"] = case["name"] + "_bank04"
    c["load"] = load
    c["gsos"] = True
    return c


A06_SRC = ("#include <math.h>\n"
           "void main(void){ volatile int *p=(int*)VH_RESULT;"
           " volatile long *q=(long*)(VH_RESULT+4); double a=1.5, b=2.25;\n"
           "  *p=(int)(a*b*100.0); *q=(long)(sqrt(2.0)*10000.0); p[4]=0x7E57; }\n")
A06_ASSERTS = [P(RES, 16, 337), P(RES + 4, 32, 14142), P(RES + 8, 16, 0x7E57)]
A06_CASE = {"name": "loopa01_a06_repro", "lang": "c", "runtime": True,
            "load": 0x2000, "src": A06_SRC, "asserts": A06_ASSERTS,
            "expect_pass": True, "xfail": False}

FLOAT += [A06_CASE]

BANK = [
    # control: the 32-bit integer runtime, which is bank-clean, at $04/2000
    _at_bank(_c("loopa01_int_control", "volatile long*p=(long*)VH_RESULT;"
                " long a=100000; long b=7; p[0]=a*b; p[1]=a/b;",
                [P(RES, 32, 700000), P(RES + 4, 32, 14285)])),
    _at_bank(A06_CASE),
] + [_at_bank(c) for c in FLOAT if c is not A06_CASE] + [
    _at_bank(c) for c in PASCAL
    if c["name"] in ("pc_real_add", "pc_real_mul", "pc_real_div",
                     "pc_real_compare", "sane_through_sim_stub")
]


def main():
    verbose = "-v" in sys.argv or "--verbose" in sys.argv
    cases = [("selftest", c) for c in SELFTEST] + \
            [("regress", c) for c in REGRESSION] + \
            [("float",   c) for c in FLOAT] + \
            [("pascal",  c) for c in PASCAL] + \
            [("bank",    c) for c in BANK] + \
            [("xfail", c) for c in XFAIL]
    # Ledger CG-02 acceptance (a): every case runs a second time at -O2.
    # Assembly-source cases have no -O to pass, so only the compiled lanes
    # double.  The Pascal lane was left out until LOOPA-03 -- pciigs shares
    # libcg's optimizer with cciigs, so a Pascal-only -O2 miscompile had no
    # oracle at all.  Every Pascal case passed at -O2 when it was added.
    O2_LANE = [("O2:" + g, c) for g, c in cases
               if c.get("lang") in ("c", "pascal")]
    only = _explicit_str("--only")   # substring filter, for local iteration
    if only:
        cases = [(g, c) for g, c in cases if only in c["name"]]
        O2_LANE = [(g, c) for g, c in O2_LANE if only in c["name"]]

    npass = nfail = nskip = 0
    for group, c in cases + O2_LANE:
        ok, log = run_case(c, opt=("-O2" if group.startswith("O2:") else None))
        want = c["expect_pass"]
        if ok is None:
            nskip += 1
            print(f"[SKIP] {c['name']:<22} {log}")
            continue
        good = (ok == want)
        tag = "OK " if good else "BAD"
        if c.get("xfail"):
            state = "still-fails (tracked)" if not ok else "NOW PASSES -- flip xfail!"
            print(f"[{'OK ' if not ok else 'BAD'}] {c['name']:<22} "
                  f"{'[-O2] ' if group.startswith('O2:') else ''}xfail: {state}")
        else:
            print(f"[{tag}] {c['name']:<22} {group}: "
                  f"{'pass' if ok else 'fail'} (want {'pass' if want else 'fail'})")
        if good and not (c.get('xfail') and ok):
            npass += 1
        else:
            nfail += 1
        if verbose or not good:
            for line in log.splitlines():
                print("      " + line)

    total = npass + nfail
    if nskip and total == 0:
        print(f"\nSKIPPED: toolchain/sim_runner not built ({nskip} cases). Build first.")
        return 0
    print(f"\nvalue harness: {npass}/{total} correct" +
          (f", {nskip} skipped" if nskip else ""))
    # Say which binaries were measured.  INT-19 was invisible for weeks because
    # nothing in the output identified the toolchain under test.
    for label, tool in (("cciigs", CC), ("pciigs", PC), ("asmiigs", AS),
                        ("linkiigs", LN), ("dumpiigs", DUMP),
                        ("sim_runner", RUN)):
        print(f"  {label:<11} {tool or '(not found)'}")
    return 1 if nfail else 0


if __name__ == "__main__":
    sys.exit(main())
