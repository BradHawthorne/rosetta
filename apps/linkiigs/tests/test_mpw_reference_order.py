#!/usr/bin/env python3
"""MPW library order: a reference moves its name to the head of its hash chain.  Ledger LNK-60.

LNK-41 modelled MPW LinkIIGS's undefined-symbol table as 512 chains, each name
inserted at its chain's head when first referenced and the chain walked from
the head.  Apple's MSDOS.FST (GS.OS make.MSDos, MSDos.lib) says more:
  - a segment that references a name already in the table moves it to the
    head: bucket 505 is user_cache, cp_device_flag, num_seq_blks, last
    referenced by read_write_setup, setup_params and read (cp_device_flag was
    first referenced by the main object, before all of them);
  - a segment touches each name once, at its first reference: `read` names
    setup_curr_mark, curr_mark, save_curr_mark in that order (and curr_mark
    again later), and bucket 139 is save_curr_mark, curr_mark, setup_curr_mark;
  - a name moved while its bucket is being walked is still taken in that walk
    (only a name first entered during the walk waits for the next pass);
  - an INTERSEG target (a same-file reference) is entered once, at its first
    sighting: bucket 3 is find_volume (INTERSEG'd by process_path) before
    mount_volume (by name from deferred_flush, then INTERSEG'd by chk_swapped
    and setup_params).

Fixture (buckets: pacz/padx/paev 100, poyz/pozx/ppwz 200, later 244; main 76):
  c.aii   main: jsl ppwz, poyz, pozx, padx, paev, padx, pacz, later
  d1.aii  poyz, pozx (pozx: jsl ppwz), padx, paev, later
  d2.aii  pacz (jsl poyz), ppwz
Each library PROC loads its own constant.  MPW order: main, pacz, paev, padx,
poyz (moved by pacz), pozx, ppwz (moved by pozx during the walk, taken in it),
later.  LNK-41 took pozx before poyz.
"""
from __future__ import annotations

import argparse
import struct
import subprocess
import sys
import tempfile
from pathlib import Path

T = "\t"
KEYS = {"pacz": 0x1101, "padx": 0x1102, "paev": 0x1103, "poyz": 0x1201,
        "pozx": 0x1202, "ppwz": 0x1203, "later": 0x1301}


def proc(name, calls=()):
    lines = [name + T + T + "PROC" + T + "EXPORT"]
    for c in calls:
        lines += [T + T + "import" + T + c, T + T + "jsl" + T + c]
    lines += [T + T + "lda" + T + "#$%04X" % KEYS[name], T + T + "rtl", T + T + "ENDP"]
    return lines


def src(*procs):
    return "\n".join([T + T + "MACHINE" + T + "M65816"] + [ln for p in procs for ln in p]
                     + [T + T + "END", ""])


MAIN = src(["main" + T + T + "PROC" + T + "EXPORT"]
           + [ln for c in ("ppwz", "poyz", "pozx", "padx", "paev", "padx", "pacz", "later")
              for ln in (T + T + "import" + T + c, T + T + "jsl" + T + c)]
           + [T + T + "rtl", T + T + "ENDP"])
D1 = src(proc("poyz"), proc("pozx", ["ppwz"]), proc("padx"), proc("paev"), proc("later"))
D2 = src(proc("pacz", ["poyz"]), proc("ppwz"))
WANT = ["pacz", "paev", "padx", "poyz", "pozx", "ppwz", "later"]

failures: list[str] = []


def check(label: str, ok: bool, detail="") -> None:
    print(f"  {'PASS' if ok else 'FAIL'}  {label}" + (f"   {detail}" if detail else ""))
    if not ok:
        failures.append(label)


def code(data: bytes) -> bytes:
    out, pos = bytearray(), 0
    while pos + 0x2C <= len(data):
        bc = struct.unpack_from("<I", data, pos)[0]
        if bc < 0x2C or bc > len(data) - pos:
            break
        dd = struct.unpack_from("<H", data, pos + 0x2A)[0]
        p = pos + dd
        while p < pos + bc and data[p] != 0:
            op = data[p]
            if op == 0xF2:
                k = struct.unpack_from("<I", data, p + 1)[0]
                out += data[p + 5:p + 5 + k]
                p += 5 + k
            elif op <= 0xDF:
                out += data[p + 1:p + 1 + op]
                p += 1 + op
            else:
                break
        pos += bc
    return bytes(out)


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--asmiigs", type=Path, required=True)
    ap.add_argument("--linkiigs", type=Path, required=True)
    ap.add_argument("--mpwmake", type=Path, required=True)
    a = ap.parse_args()
    with tempfile.TemporaryDirectory(prefix="lnk-mpworder-") as tmp:
        cwd = Path(tmp)
        for n, s in (("c", MAIN), ("d1", D1), ("d2", D2)):
            (cwd / f"{n}.aii").write_text(s, encoding="ascii", newline="\n")
        mk = ("app ƒ c.aii.obj d.lib\n\tlinkIIGS -t $B3 c.aii.obj -lib d.lib -o app\n"
              "c.aii.obj ƒ c.aii\n\tasmIIGS c.aii -o c.aii.obj\n"
              "d1.aii.obj ƒ d1.aii\n\tasmIIGS d1.aii -o d1.aii.obj\n"
              "d2.aii.obj ƒ d2.aii\n\tasmIIGS d2.aii -o d2.aii.obj\n"
              "d.lib ƒ d1.aii.obj d2.aii.obj\n\tmakelibIIGS -l d.lib -r d1.aii.obj d2.aii.obj\n")
        (cwd / "Makefile").write_text(mk, encoding="utf-8", newline="\n")
        r = subprocess.run([sys.executable, str(a.mpwmake.resolve()), "--file", "Makefile",
                            "--target", "app", "--root", str(cwd),
                            "--asmiigs", str(a.asmiigs.resolve()),
                            "--linkiigs", str(a.linkiigs.resolve())],
                           cwd=cwd, capture_output=True, text=True, timeout=120)
        check("app builds", r.returncode == 0, (r.stderr + r.stdout).strip()[-200:])
        c = code((cwd / "app").read_bytes()) if (cwd / "app").is_file() else b""
        at = {n: c.find(b"\xa9" + struct.pack("<H", k)) for n, k in KEYS.items()}
        got = [n for n in sorted(at, key=lambda n: at[n]) if at[n] >= 0]
        check("every library PROC is linked", len(got) == len(KEYS), str(at))
        check("order " + " ".join(WANT), got == WANT, " ".join(got))
    print(f"\n{len(failures)} failure(s)")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
