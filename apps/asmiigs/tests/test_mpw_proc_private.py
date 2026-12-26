#!/usr/bin/env python3
"""An MPW PROC/FUNC is a private module unless it says EXPORT.  Ledger ASM-77.

MPW AsmIIGS writes `name PROC` as an OMF segment whose KIND carries the
private bit ($4000), and the module name is not linker-public: it becomes
public only through `PROC EXPORT` or an `EXPORT name` directive.  Measured:
Apple's GSFirmware/Applesoft/Applesoft.obj, from `ROMASOFT PROC ORG ROMLOC`,
has KIND $4000 and no public GLOBAL.

GS/OS depends on the file scope.  DirectConnect, MIDI and Namer each have
`main PROC`, and ATalk's three sources each have `disp_table PROC`.  asmiigs
made every PROC name public, so linking any two of those failed with a
duplicate symbol.

asmiigs keeps a GLOBAL for the private module name, with the OMF private flag
set: the name stays visible to the rest of its own file, and linkiigs scopes
it to that file (ledger LNK-26).  Apple's object has no GLOBAL at all there;
the linker resolves Apple's references through the segment name (LNK-23).

Checks:
  - `main PROC` in two files: each object has KIND bit $4000 and a GLOBAL
    `main` with the private flag, no public `main`, and the two link together;
  - `pub PROC EXPORT`: public KIND and a public GLOBAL `pub`, and another
    file's `IMPORT pub` / `JSL pub` links against it;
  - `EXPORT foo` before `foo PROC`, and `EXPORT bar` inside `bar PROC`: public;
  - a private PROC's name is still usable from another PROC of the same file;
  - another file's `IMPORT main` of a private `main` does not link;
  - ORCA `name START` is unchanged: public KIND and a public GLOBAL (control);
  - (GS/OS tree present) asmiigs's object for Apple's Applesoft.aii has
    segment ROMASOFT KIND $4000 and no public GLOBAL, like Apple's object.
"""
from __future__ import annotations

import argparse
import struct
import subprocess
import sys
import tempfile
from pathlib import Path

HERE = Path(__file__).resolve()
sys.path.insert(0, str(HERE.parents[3] / "scripts"))
import corpus_location  # noqa: E402

failures: list[str] = []


def check(label: str, ok: bool, detail="") -> None:
    print(f"  {'PASS' if ok else 'FAIL'}  {label}" + (f"   {detail}" if detail else ""))
    if not ok:
        failures.append(label)


def kinds(path: Path) -> dict[str, int]:
    """Segment name -> KIND word, walking the OMF v2 segments."""
    b = path.read_bytes() if path.exists() else b""
    out: dict[str, int] = {}
    pos = 0
    while pos + 0x2C <= len(b):
        bytecnt = struct.unpack_from("<I", b, pos)[0]
        if bytecnt == 0:
            break
        kind = struct.unpack_from("<H", b, pos + 20)[0]
        dispname = struct.unpack_from("<H", b, pos + 40)[0]
        lablen = b[pos + 13]
        n = pos + dispname + 10
        if lablen == 0:
            name = b[n + 1:n + 1 + b[n]].decode("latin-1")
        else:
            name = b[n:n + lablen].decode("latin-1")
        out[name.strip()] = kind
        pos += bytecnt
    return out


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--asmiigs", required=True)
    ap.add_argument("--linkiigs", required=True)
    ap.add_argument("--dumpiigs", required=True)
    a = ap.parse_args()
    asm, link, dump = (Path(p).resolve() for p in (a.asmiigs, a.linkiigs, a.dumpiigs))

    def run(cmd, cwd):
        return subprocess.run([str(c) for c in cmd], cwd=cwd, capture_output=True,
                              text=True, timeout=180)

    def globals_of(obj: Path) -> dict[str, int]:
        """GLOBAL name -> private flag, from dumpiigs."""
        r = run([dump, obj], obj.parent)
        names: dict[str, int] = {}
        for ln in r.stdout.splitlines():
            if "GLOBAL" in ln and "sym=" in ln and "priv=" in ln:
                nm = ln.split("sym=", 1)[1].split()[0]
                names[nm] = int(ln.split("priv=", 1)[1].split()[0])
        return names

    def public(obj: Path) -> set[str]:
        return {n for n, p in globals_of(obj).items() if p == 0}

    with tempfile.TemporaryDirectory(prefix="mpwproc_") as t:
        tmp = Path(t)

        def assemble(name: str, text: str):
            (tmp / f"{name}.aii").write_text(text)
            r = run([asm, f"{name}.aii", "-o", f"{name}.obj"], tmp)
            return r, tmp / f"{name}.obj"

        def linked(*objs: str):
            r = run([link, *objs, "-o", "out.bin", "--format", "binary"], tmp)
            return r, (tmp / "out.bin").read_bytes() if r.returncode == 0 and (tmp / "out.bin").exists() else b""

        body = ("\t\tMACHINE\tM65816\nmain\t\tPROC\n\t\tLDA\t#{v}\n\t\tJSL\tmain\n"
                "\t\tRTL\n\t\tENDP\n\t\tEND\n")
        ra, oa = assemble("a", body.format(v=1))
        rb, ob = assemble("b", body.format(v=2))
        print("`main PROC` in two files")
        check("both assemble", ra.returncode == 0 and rb.returncode == 0,
              (ra.stdout + ra.stderr + rb.stderr).strip()[-160:])
        ka = kinds(oa).get("main", -1)
        check("the segment KIND has the private bit $4000", ka >= 0 and ka & 0x4000 != 0,
              f"kind=${ka:04X}" if ka >= 0 else "no segment main")
        ga = globals_of(oa)
        check("GLOBAL `main` carries the private flag; no public `main`",
              ga.get("main") == 1, str(ga))
        r, d = linked("a.obj", "b.obj")
        check("a.obj and b.obj link together (no duplicate `main`)", r.returncode == 0,
              (r.stdout + r.stderr).strip()[-200:])
        # Each file's `JSL main` points at its own module.  a at 0: LDA #1
        # (16-bit immediate, 3) JSL (4) RTL (1) = 8 bytes; b at 8.
        check("each file's `JSL main` reaches its own module (A $000000, B $000008)",
              len(d) >= 16 and d[3] == 0x22 and d[4:7] == b"\x00\x00\x00"
              and d[11] == 0x22 and d[12:15] == b"\x08\x00\x00", d[:16].hex())

        print("\nanother file cannot import a private module name")
        rc, oc = assemble("c", "\t\tMACHINE\tM65816\n\t\tIMPORT\tmain\ncaller\t\tPROC\n"
                               "\t\tJSL\tmain\n\t\tRTL\n\t\tENDP\n\t\tEND\n")
        r, _ = linked("c.obj", "a.obj")
        check("`IMPORT main` of a.obj's private `main` is undefined",
              rc.returncode == 0 and r.returncode != 0 and "main" in (r.stdout + r.stderr),
              (rc.stderr + r.stdout + r.stderr).strip()[-200:])

        print("\na private module is visible to the rest of its own file")
        rs, os_ = assemble("s", "\t\tMACHINE\tM65816\nhelper\t\tPROC\n\t\tRTL\n\t\tENDP\n"
                                "user\t\tPROC\n\t\tJSL\thelper\n\t\tRTL\n\t\tENDP\n\t\tEND\n")
        r, d = linked("s.obj")
        check("`JSL helper` from another PROC of the same file links ($000000)",
              rs.returncode == 0 and r.returncode == 0 and d[1:5] == b"\x22\x00\x00\x00",
              f"rc={rs.returncode}/{r.returncode} {d[:6].hex()} {(rs.stderr + r.stderr).strip()[-120:]}")

        print("\n`pub PROC EXPORT`, and an IMPORT of it")
        rp, op = assemble("p", "\t\tMACHINE\tM65816\npub\t\tPROC\tEXPORT\n\t\tRTL\n\t\tENDP\n\t\tEND\n")
        kp = kinds(op).get("pub", -1)
        check("assembles; KIND has no private bit", rp.returncode == 0 and kp >= 0 and kp & 0x4000 == 0,
              f"rc={rp.returncode} kind=${kp:04X} {rp.stderr.strip()[-120:]}")
        check("GLOBAL `pub` is public", "pub" in public(op), str(globals_of(op)))
        rc, oc = assemble("q", "\t\tMACHINE\tM65816\n\t\tIMPORT\tpub\ncaller\t\tPROC\n"
                               "\t\tJSL\tpub\n\t\tRTL\n\t\tENDP\n\t\tEND\n")
        r, _ = linked("q.obj", "p.obj")
        check("`IMPORT pub` / `JSL pub` links against it", rc.returncode == 0 and r.returncode == 0,
              (rc.stderr + r.stdout + r.stderr).strip()[-200:])

        print("\nan EXPORT directive makes the module public")
        rf, of = assemble("f", "\t\tMACHINE\tM65816\n\t\tEXPORT\tfoo\nfoo\t\tPROC\n\t\tRTL\n\t\tENDP\n\t\tEND\n")
        kf = kinds(of).get("foo", -1)
        check("`EXPORT foo` before `foo PROC`: public GLOBAL, no private KIND",
              rf.returncode == 0 and "foo" in public(of) and kf >= 0 and kf & 0x4000 == 0,
              f"rc={rf.returncode} kind=${kf:04X} {globals_of(of)} {rf.stderr.strip()[-120:]}")
        rg, og = assemble("g", "\t\tMACHINE\tM65816\nbar\t\tPROC\n\t\tEXPORT\tbar\n\t\tRTL\n\t\tENDP\n\t\tEND\n")
        kg = kinds(og).get("bar", -1)
        check("`EXPORT bar` inside `bar PROC`: public GLOBAL, no private KIND",
              rg.returncode == 0 and "bar" in public(og) and kg >= 0 and kg & 0x4000 == 0,
              f"rc={rg.returncode} kind=${kg:04X} {globals_of(og)} {rg.stderr.strip()[-120:]}")

        print("\nORCA START is unchanged (control)")
        rs, osb = assemble("st", "\t\tMACHINE\tM65816\nstartmod\tSTART\n\t\tRTL\n\t\tEND\n")
        ks = kinds(osb).get("startmod", -1)
        check("START: public KIND and a public GLOBAL",
              rs.returncode == 0 and ks >= 0 and ks & 0x4000 == 0 and "startmod" in public(osb),
              f"rc={rs.returncode} kind=${ks:04X} {globals_of(osb)}")

        print("\nApple's Applesoft.aii")
        root = corpus_location.find_corpus()
        src = Path(root) / "GSFirmware" / "Applesoft" if root else None
        if not (src and (src / "Applesoft.aii").is_file() and (src / "Applesoft.obj").is_file()):
            print("  SKIP  GS/OS tree not present")
        else:
            apple = kinds(src / "Applesoft.obj")
            r = run([asm, src / "Applesoft.aii", "-o", tmp / "as.obj"], tmp)
            ours = kinds(tmp / "as.obj")
            check("asmiigs assembles Applesoft.aii", r.returncode == 0,
                  (r.stdout + r.stderr).strip()[-200:])
            check("segment ROMASOFT KIND equals Apple's ($4000)",
                  ours.get("ROMASOFT") == apple.get("ROMASOFT") == 0x4000,
                  f"ours={ours.get('ROMASOFT')} apple={apple.get('ROMASOFT')}")
            check("no public GLOBAL, as in Apple's object",
                  not public(tmp / "as.obj"), str(sorted(public(tmp / "as.obj")))[:120])

    print()
    if failures:
        print(f"FAIL: mpw_proc_private - {len(failures)} assertion(s): {failures}")
        return 1
    print("PASS: mpw_proc_private")
    return 0


if __name__ == "__main__":
    sys.exit(main())
