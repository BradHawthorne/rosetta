#!/usr/bin/env python3
"""Re-entering a SEG continues it.  Ledger ASM-93.

MPW's `SEG 'name'` names the load segment the following modules go into;
naming it again continues that segment.  asmiigs restarted the location
counter at 0 on every re-entry, so the modules after the second `SEG` were
laid over the ones before it.  Apple's GS.OS Loader (Loader.a) opens
`SEG 'Loader'` for `CallTable` and its Globals records, then again before
`INCLUDE 'Functions.a'`: LoaderInit landed at offset 0 over CallTable, the
segment kept 488 of its bytes, and CallTable's `DC.L LoaderInit-1` entries
assembled to $FFFFFFFF.

The resume path (ROSETTA_SEG_RESUME, present since the initial commit and
default OFF) became the default; ledger ASM-184 removed ROSETTA_SEG_RESUME=0,
which restored the restart.

Checks:
  - synthetic: `SEG 'L' / Tab PROC / dc.l Fn-1 / ENDP / [G Record ... EndR] /
    SEG 'L' / Fn PROC ...`, with and without the data record between:
    Fn lands after everything before it, Tab's entry is Fn-1, and the
    segment carries both bodies;
  - ROSETTA_SEG_RESUME=0 changes nothing (Fn in the same place);
  - Apple (when the corpus is present): Loader.a's LoaderInit is at $2B3,
    after CallTable ($8C bytes) and the Globals/dir_page_buffer records.
"""
from __future__ import annotations

import argparse
import os
import re
import subprocess
import sys
import tempfile

HEAD = "\t\tMACHINE\tM65816\n\t\tSEG\t'L'\nTab\t\tPROC\n\t\tdc.l\tFn-1\n\t\tENDP\n"
REC = "G\t\tRecord\nflag\t\tdc.w\t1\n\t\tEndR\n"
TAIL = "\t\tSEG\t'L'\nFn\t\tPROC\n\t\tlda\t#0\n\t\trtl\n\t\tENDP\n\t\tEND\n"
CASES = {"no_record": (HEAD + TAIL, 4), "record": (HEAD + REC + TAIL, 6)}
GLOBAL_RE = re.compile(r"GLOBAL\s+sym=(\S+) .*val=\$([0-9A-F]+)")


def run(cmd, env=None):
    return subprocess.run(cmd, capture_output=True, text=True, timeout=600,
                          errors="replace", env=env)


def globals_of(dumpiigs, path):
    return {m.group(1): int(m.group(2), 16)
            for m in GLOBAL_RE.finditer(run([dumpiigs, path]).stdout or "")}


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--asmiigs", required=True)
    ap.add_argument("--dumpiigs", required=True)
    a = ap.parse_args()
    sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)),
                                    "..", "..", "..", "scripts"))
    import corpus_location  # noqa: E402
    from corpus_roundtrip import segment_code  # noqa: E402

    base_env = {k: v for k, v in os.environ.items() if k != "ROSETTA_SEG_RESUME"}
    off_env = dict(base_env, ROSETTA_SEG_RESUME="0")
    fails = []
    with tempfile.TemporaryDirectory(prefix="asm93_") as td:
        for tag, (src, fn_at) in CASES.items():
            s = os.path.join(td, tag + ".s")
            with open(s, "w", newline="\n") as fh:
                fh.write(src)
            for mode, env, want in (("default", base_env, fn_at), ("=0", off_env, fn_at)):
                o = os.path.join(td, "%s_%s.omf" % (tag, "off" if env is off_env else "on"))
                r = run([a.asmiigs, s, "-o", o], env)
                if r.returncode:
                    fails.append("%s %s: did not assemble: %s" % (tag, mode, (r.stderr or r.stdout)[-300:]))
                    continue
                g = globals_of(a.dumpiigs, o)
                if g.get("Fn") != want:
                    fails.append("%s %s: Fn at %r, want %d" % (tag, mode, g.get("Fn"), want))
                if env is base_env:
                    body = dict(segment_code(o) or []).get("L", b"")
                    if len(body) != fn_at + 4:
                        fails.append("%s: segment L is %d bytes, want %d" % (tag, len(body), fn_at + 4))
                    elif body[0:4] != (fn_at - 1).to_bytes(4, "little"):
                        fails.append("%s: Tab's entry is %s, want Fn-1" % (tag, body[0:4].hex()))
                    elif body[fn_at:fn_at + 4] != bytes.fromhex("a900006b") and \
                            body[fn_at:fn_at + 3] != bytes.fromhex("a9006b"):
                        fails.append("%s: Fn's code is not at %d: %s" % (tag, fn_at, body.hex()))

        src_root = corpus_location.find_corpus()
        orca = corpus_location.find_orca()
        if not src_root or not orca:
            print("  Apple half skipped: " + corpus_location.missing_message())
        else:
            src = os.path.join(src_root, "GS.OS", "Loader", "Loader.a")
            inc = list(corpus_location.orca_utility_argument_flags(orca))
            for d in [os.path.join(orca, "AInclude"), os.path.join(orca, "AppleUtil"),
                      os.path.join(orca, "m2defs"), os.path.join(src_root, "GS.OS", "Common"),
                      src_root, os.path.dirname(src)]:
                if os.path.isdir(d):
                    inc += ["-I", d]
            o = os.path.join(td, "loader.omf")
            r = run([a.asmiigs, src, "-o", o] + inc, base_env)
            if r.returncode:
                fails.append("Loader.a did not assemble: " + (r.stderr or r.stdout)[-400:])
            else:
                g = globals_of(a.dumpiigs, o)
                print("  Loader.a: CallTable $%X, LoaderInit $%X" %
                      (g.get("CallTable", -1), g.get("LoaderInit", -1)))
                if g.get("CallTable") != 0 or g.get("LoaderInit") != 0x2B3:
                    fails.append("Loader.a: CallTable %r LoaderInit %r, want 0 and $2B3"
                                 % (g.get("CallTable"), g.get("LoaderInit")))
    if fails:
        print("FAIL:")
        for f in fails:
            print(" -", f)
        return 1
    print("PASS: re-entering a SEG continues it")
    return 0


if __name__ == "__main__":
    sys.exit(main())
