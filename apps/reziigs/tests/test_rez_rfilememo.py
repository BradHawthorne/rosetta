#!/usr/bin/env python3
"""reziigs writes rFileMemo from the output name and -t/-c.  Ledger REZ-20.

A GS/OS 6.0.1 resource fork begins with a 140-byte ResHeader: rFileVersion,
rFileToMap, rFileMapSize, then rFileMemo[128] at file offset +12.  The
Resource Manager does not read the memo (REZ-15).  Apple's shipped forks
still fill it with Mac-side catalog information.

Apple's Disk_1 INSTALLER resource fork (17,895 bytes; IDENTICAL-MEMO after
rezzing the Mac Roman Installer.r with SystemSoftware, REZ-17) has a zero
memo through +35, then at memo+36 (file +48):

    09 "Installer" 02 00 00 00
    70 B3 DB 07 70 64 6F 73     // 'p' + type $B3 + aux $DB07 + 'pdos'
    00 x 12
    70 B3 DB 07 70 64 6F 73     // the same type/creator again
    then zeros, then date-like words and the fork length 45 E7 at memo+0x70

The p-string is the final product name `Installer`, not `Installer.Res`.
The type/aux are the ones A.U.G/Installer/MakeFile passes to linkIIGS
(`-t $B3 -at $DB07`), not to rezIIGS.  The rez line is only
`rezIIGS Installer.r -o {Obj}Installer.Res -d SystemSoftware`; the forks
are later joined with `duplicate -y -d` / `-r`.  CDEV makefiles do pass
type/creator to RezIIGS itself (`-t "C7  " -c "pdos"`, GSOS61-63).

Apple MPW 3.0 Reference Volume 2, Chapter 11 (Rez):

    -c[reator] creatorExpr
    Set the output file creator. (The default value is '????'.)

    -t[ype] typeExpr
    Set the type of the output file. The default value is 'APPL'.

mpwmake already accepts IIgs `-t "C7  "`, `-t $70TTAAAA`, and `-c` and
writes them to `.rosetta-meta` (GSOS61-63).  Standalone reziigs.exe has
neither switch (`-t` is "Unknown option") and output.c leaves rFileMemo
zero, which REZ-15 recorded as the remaining IDENTICAL-MEMO gap.  This
test is the gate for filling the memo; it does not change output.c.

The 22-byte length difference seen when rezzing IIGS.601.SRC's
A.U.G/Installer/Installer.r is not a header bug: that tree is a UTF-8/LF
conversion, and rTextForLETextBox2 id 1031 (Easy Update, compiled only
under SystemSoftware) stores typographic quotes as UTF-8 (U+201C / U+201D
/ U+2019) instead of Mac Roman $D2 / $D3 / $D5.  The Mac Roman/CR source
at rosetta_v3/external/GSOS_6.0.1_source/A.U.G/Installer/Installer.r is
IDENTICAL-MEMO (17,895 bytes).  This test does not treat that encoding
difference as a reziigs defect.

Checks (standalone reziigs, `-f resource`, no mpwmake):
  - `-t $70B3DB07 -c pdos` is accepted (not "Unknown option");
  - the 128-byte rFileMemo of `-o Installer` contains the p-string
    `09 "Installer"` at memo+36 and the Finder type/creator
    `70 B3 DB 07 70 64 6F 73` (`p`+$B3+$DB07+`pdos`).  Dates and the
    trailing length word are not required to match a particular golden
    file (they are catalog-side).
  - ROS-2 (2026-12-16), measured on GENERAL, RAM, SLOTS, SYS.RESOURCES,
    CONTROLPANEL and EASYMOUNT in gssquared-fork corpus/gsos601.po: the second
    type/creator is at the fixed memo+70, the fork length is big-endian at
    memo+0x6E (32-bit), and memo+0x66 is a big-endian Mac date, written from
    SOURCE_DATE_EPOCH and zero without it.
"""
from __future__ import annotations

import os
import subprocess
import sys
import tempfile

REZ = os.environ.get("REZIIGS_BIN")

SRC = """\
#define rT $8006
type rT { pstring; };
resource rT (1) { "x"; };
"""

PSTRING = b"\x09Installer"
TYPE_CREATOR = bytes.fromhex("70 B3 DB 07 70 64 6F 73")


def main() -> int:
    if not REZ or not os.path.exists(REZ):
        print("SKIP: REZIIGS_BIN not set or missing")
        return 77
    fails = []
    with tempfile.TemporaryDirectory() as td:
        src = os.path.join(td, "t.r")
        out = os.path.join(td, "Installer")
        with open(src, "w", encoding="ascii", newline="\n") as fh:
            fh.write(SRC)
        r = subprocess.run(
            [os.path.abspath(REZ), "-t", "$70B3DB07", "-c", "pdos",
             "-f", "resource", "t.r", "-o", "Installer"],
            capture_output=True, text=True, timeout=60, cwd=td)
        err = (r.stdout + r.stderr).strip()
        accepted = r.returncode == 0 and "Unknown option" not in err
        print("  %s  -t $70B3DB07 -c pdos is accepted%s" % (
            "PASS" if accepted else "FAIL",
            "" if accepted else "   rc=%d %s" % (r.returncode, err[-200:])))
        if not accepted:
            fails.append("accepted")

        memo = b""
        if os.path.exists(out) and os.path.getsize(out) >= 140:
            memo = open(out, "rb").read()[12:140]
        has_name = len(memo) == 128 and memo[36:46] == PSTRING
        has_type = len(memo) == 128 and TYPE_CREATOR in memo
        print("  %s  rFileMemo p-string 09 'Installer' at memo+36%s" % (
            "PASS" if has_name else "FAIL",
            "" if has_name else "   memo+36=%r" % (memo[36:46] if memo else b"")))
        print("  %s  rFileMemo contains p+$B3+$DB07+pdos%s" % (
            "PASS" if has_type else "FAIL",
            "" if has_type else "   memo=%s" % (memo.hex() if memo else "missing")))
        if not has_name:
            fails.append("p-string")
        if not has_type:
            fails.append("type/creator")

        # ROS-2 (2026-12-16): the layout measured on six more shipped forks
        # (gssquared-fork corpus/gsos601.po, diskiigs extract --rsrc).  GENERAL's
        # memo+32..+79 (file +44..+91), with the CDEV-only word at memo+66 (30 44)
        # zeroed because its meaning is unknown and it is not written:
        general = bytes.fromhex(
            "00000000" "0747656e6572616c" "02000000" "4337202070646f73"
            "0000000000000000000000000000" "4337202070646f73" "0000")
        for name, tc, want_mid in (("General", 'C7  ', general),
                                   ("RAM", 'C7  ', None),
                                   ("Sys.Resources", 'F9  ', None)):
            env = dict(os.environ, SOURCE_DATE_EPOCH="736709717")
            r = subprocess.run([os.path.abspath(REZ), "-t", tc, "-c", "pdos", "-f", "resource",
                                "t.r", "-o", name], capture_output=True, text=True, timeout=60,
                               cwd=td, env=env)
            path = os.path.join(td, name)
            if r.returncode != 0 or not os.path.exists(path):
                print("  FAIL  %s: reziigs rc=%d %s" % (name, r.returncode, (r.stdout + r.stderr)[-200:]))
                fails.append(name)
                continue
            data = open(path, "rb").read()
            memo = data[12:140]
            checks = [
                ("second type/creator at the fixed memo+70",
                 memo[70:78] == tc.encode() + b"pdos"),
                ("fork length big-endian at memo+0x6E",
                 memo[0x6E:0x72] == len(data).to_bytes(4, "big")),
                ("SOURCE_DATE_EPOCH 736709717 is Mac date A8 0E FC D5 at memo+0x66 (SYS.RESOURCES)",
                 memo[0x66:0x6A] == bytes.fromhex("a80efcd5")),
            ]
            if want_mid is not None:
                checks.append(("memo+32..+79 equals the shipped GENERAL fork", memo[32:80] == want_mid))
            for label, ok in checks:
                print("  %s  %s: %s%s" % ("PASS" if ok else "FAIL", name, label,
                                         "" if ok else "   memo=%s" % memo.hex()))
                if not ok:
                    fails.append(name + ": " + label)
        r = subprocess.run([os.path.abspath(REZ), "-t", 'C7  ', "-c", "pdos", "-f", "resource",
                            "t.r", "-o", "NoDate"], capture_output=True, text=True, timeout=60, cwd=td,
                           env={k: v for k, v in os.environ.items() if k != "SOURCE_DATE_EPOCH"})
        nd = open(os.path.join(td, "NoDate"), "rb").read()[12:140] if r.returncode == 0 else b""
        ok = len(nd) == 128 and nd[0x66:0x6A] == b"\0\0\0\0"
        print("  %s  without SOURCE_DATE_EPOCH the date stays zero (reproducible)" % ("PASS" if ok else "FAIL"))
        if not ok:
            fails.append("no date")

    if fails:
        print("%d check(s) failed" % len(fails))
        return 1
    print("all checks passed")
    return 0


if __name__ == "__main__":
    sys.exit(main())
