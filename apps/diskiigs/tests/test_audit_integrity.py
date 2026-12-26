#!/usr/bin/env python3
"""Disk image data-integrity regressions from the external audit of 2026-12-25.

ROS-001  resolve_directory() truncated the FINAL path component to 15
         characters, so 'delete ABCDEFGHIJKLMNOP -r' removed the directory
         ABCDEFGHIJKLMNO and its contents.  Every lookup now rejects an
         overlength component, as intermediate components already did.
ROS-002  libdisk_save() opened the destination with "wb" (truncating the
         original image first) and ignored fclose().  A failed save must leave
         the original byte-for-byte and exit non-zero, for .po and .2mg.
ROS-004  diskiigs chose the output container with a case-sensitive
         strstr(path, ".2mg") over the whole path: 'disk.2MG' lost its 2IMG
         header and 'archive.2mg/r.po' gained one.  In-place mutations keep the
         loaded container; new images use the basename's final extension,
         case-insensitively.
ROS-005  renaming a subdirectory left the subdirectory header's own name
         unchanged.  Parent entry and header must agree after reopening.

usage: test_audit_integrity.py --diskiigs PATH
"""
from __future__ import annotations

import os
import shutil
import stat
import subprocess
import sys
import tempfile

DISK = None
FAILS = []


def check(label, ok, detail=""):
    print("%s  %s%s" % ("PASS" if ok else "FAIL", label, ("   " + str(detail)) if detail else ""))
    if not ok:
        FAILS.append(label)


def run(*args, preexec=None):
    kw = {}
    if preexec is not None and os.name == "posix":
        kw["preexec_fn"] = preexec
    r = subprocess.run([DISK] + list(args), capture_output=True, text=True, timeout=120, **kw)
    return r.returncode, r.stdout + r.stderr


def read(p):
    with open(p, "rb") as f:
        return f.read()


def listing(img, path=None):
    args = ["list", img] + ([path] if path else [])
    rc, out = run(*args)
    return rc, out


def ros001(td):
    print("\nROS-001: overlength final path component")
    img = os.path.join(td, "r1.po")
    src = os.path.join(td, "keep.bin")
    with open(src, "wb") as f:
        f.write(b"KEEP")
    assert run("create", img, "280", "TEST")[0] == 0
    assert run("mkdir", img, "ABCDEFGHIJKLMNO")[0] == 0
    assert run("add", img, src, "ABCDEFGHIJKLMNO/KEEP")[0] == 0
    before = read(img)
    long = "ABCDEFGHIJKLMNOP"
    for label, args in (
        ("recursive delete", ["delete", img, long, "-r"]),
        ("delete", ["delete", img, long]),
        ("extract", ["extract", img, long, os.path.join(td, "x.bin")]),
        ("stat", ["stat", img, long]),
        ("rename", ["rename", img, long, "ZZZ"]),
        ("list of overlength directory", ["list", img, long]),
        ("nested overlength leaf", ["delete", img, "ABCDEFGHIJKLMNO/" + long]),
    ):
        rc, out = run(*args)
        check("ROS-001 %s of %s fails" % (label, long), rc != 0, "rc=%d" % rc)
        check("ROS-001 %s leaves the image unchanged" % label, read(img) == before)
    rc, out = listing(img, "ABCDEFGHIJKLMNO")
    check("ROS-001 ABCDEFGHIJKLMNO/KEEP still exists", rc == 0 and "KEEP" in out, out.strip()[:200])
    # the 15-character name itself still resolves
    rc, out = run("stat", img, "ABCDEFGHIJKLMNO/KEEP")
    check("ROS-001 the legal 15-character name still resolves", rc == 0, out.strip()[:120])


def _limit_fsize():
    import resource
    import signal
    signal.signal(signal.SIGXFSZ, signal.SIG_IGN)
    resource.setrlimit(resource.RLIMIT_FSIZE, (128 * 1024, 128 * 1024))


def ros002(td):
    print("\nROS-002: failed save preserves the original image")
    src = os.path.join(td, "hi.bin")
    with open(src, "wb") as f:
        f.write(b"hi")
    for ext in ("po", "2mg"):
        img = os.path.join(td, "r2." + ext)
        assert run("create", img, "280", "TEST")[0] == 0
        before = read(img)
        if os.name == "posix":
            rc, out = run("add", img, src, "HI", preexec=_limit_fsize)
            check("ROS-002 .%s write failure (RLIMIT_FSIZE) exits non-zero" % ext, rc != 0, "rc=%d" % rc)
            check("ROS-002 .%s original preserved after write failure" % ext, read(img) == before)
            leftovers = [n for n in os.listdir(td) if n.startswith("r2." + ext + ".rstmp")]
            check("ROS-002 .%s no temporary file left behind" % ext, not leftovers, leftovers)
        # unwritable directory (POSIX permission bits)
        if os.name == "posix" and os.geteuid() != 0:
            d = os.path.join(td, "ro_" + ext)
            os.mkdir(d)
            img2 = os.path.join(d, "r2." + ext)
            shutil.copyfile(img, img2)
            os.chmod(d, 0o555)
            try:
                rc, out = run("mkdir", img2, "SUB")
                check("ROS-002 .%s unwritable directory exits non-zero" % ext, rc != 0, "rc=%d" % rc)
                check("ROS-002 .%s original preserved in unwritable directory" % ext, read(img2) == before)
                check("ROS-002 .%s no temporary file in unwritable directory" % ext,
                      os.listdir(d) == ["r2." + ext], os.listdir(d))
            finally:
                os.chmod(d, 0o755)
        elif os.name == "nt":
            # Windows: a read-only destination cannot be replaced.
            os.chmod(img, stat.S_IREAD)
            try:
                rc, out = run("mkdir", img, "SUB")
                check("ROS-002 .%s read-only destination exits non-zero" % ext, rc != 0, "rc=%d" % rc)
                check("ROS-002 .%s read-only original preserved" % ext, read(img) == before)
                leftovers = [n for n in os.listdir(td) if n.startswith("r2." + ext + ".rstmp")]
                check("ROS-002 .%s no temporary file left behind" % ext, not leftovers, leftovers)
            finally:
                os.chmod(img, stat.S_IREAD | stat.S_IWRITE)
        # missing destination directory
        bad = os.path.join(td, "no_such_dir", "r2." + ext)
        rc, out = run("create", bad, "280", "TEST")
        check("ROS-002 .%s create into a missing directory exits non-zero" % ext, rc != 0, "rc=%d" % rc)
        # a normal save still works and leaves no temp file
        rc, out = run("mkdir", img, "OKDIR")
        check("ROS-002 .%s successful save still works" % ext, rc == 0, out.strip()[:120])
        leftovers = [n for n in os.listdir(td) if ".rstmp" in n]
        check("ROS-002 .%s successful save leaves no temporary file" % ext, not leftovers, leftovers)
        rc, out = listing(img)
        check("ROS-002 .%s saved image reloads with the new directory" % ext, rc == 0 and "OKDIR" in out)


def ros004(td):
    print("\nROS-004: container format follows content / final extension")
    up = os.path.join(td, "disk.2MG")
    assert run("create", up, "280", "TEST")[0] == 0
    check("ROS-004 create disk.2MG writes a 2IMG container", read(up)[:4] == b"2IMG", read(up)[:4])
    rc, out = run("mkdir", up, "SUB")
    check("ROS-004 mkdir disk.2MG succeeds", rc == 0, out.strip()[:120])
    d = read(up)
    check("ROS-004 mkdir disk.2MG keeps the 2IMG header (size 64 + blocks)",
          d[:4] == b"2IMG" and len(d) == 64 + 280 * 512, (d[:4], len(d)))
    rc, out = listing(up)
    check("ROS-004 disk.2MG still lists SUB", rc == 0 and "SUB" in out)

    sub = os.path.join(td, "archive.2mg")
    os.mkdir(sub)
    raw = os.path.join(sub, "r.po")
    assert run("create", raw, "280", "TEST")[0] == 0
    check("ROS-004 create archive.2mg/r.po writes raw ProDOS order", len(read(raw)) == 280 * 512)
    rc, out = run("mkdir", raw, "SUB")
    check("ROS-004 mkdir archive.2mg/r.po succeeds", rc == 0, out.strip()[:120])
    d = read(raw)
    check("ROS-004 archive.2mg/r.po stays raw ProDOS order",
          d[:4] != b"2IMG" and len(d) == 280 * 512, (d[:4], len(d)))

    # a 2IMG image whose name has no .2mg extension keeps its container in place
    odd = os.path.join(td, "image.po")
    shutil.copyfile(up, odd)
    rc, out = run("mkdir", odd, "SUB2")
    d = read(odd)
    check("ROS-004 in-place mkdir keeps a 2IMG container even when named .po",
          rc == 0 and d[:4] == b"2IMG" and len(d) == 64 + 280 * 512, (rc, d[:4], len(d)))
    # explicit conversion follows the output extension, case-insensitively
    po = os.path.join(td, "plain.po")
    assert run("create", po, "280", "TEST")[0] == 0
    out2 = os.path.join(td, "conv.2Mg")
    rc, _ = run("convert", po, out2)
    check("ROS-004 convert to conv.2Mg writes 2IMG", rc == 0 and read(out2)[:4] == b"2IMG")
    out3 = os.path.join(td, "convdir.2mg", "back.PO")
    os.mkdir(os.path.dirname(out3))
    rc, _ = run("convert", up, out3)
    check("ROS-004 convert to convdir.2mg/back.PO writes raw PO",
          rc == 0 and len(read(out3)) == 280 * 512 and read(out3)[:4] != b"2IMG")


def _entries(data, dir_key):
    out = []
    current = dir_key
    it = 0
    while current and it < 1024:
        it += 1
        buf = data[current * 512:(current + 1) * 512]
        off = 43 if current == dir_key else 4
        while off + 39 <= 512:
            e = buf[off:off + 39]
            if e[0] != 0:
                n = e[0] & 0x0F
                out.append((e[0] >> 4, e[1:1 + n].decode("ascii", "replace"),
                            e[0x11] | (e[0x12] << 8)))
            off += 39
        current = buf[2] | (buf[3] << 8)
    return out


def ros005(td):
    print("\nROS-005: directory rename updates the subdirectory header")
    for ext in ("po", "2mg"):
        img = os.path.join(td, "r5." + ext)
        assert run("create", img, "280", "TEST")[0] == 0
        assert run("mkdir", img, "OLD")[0] == 0
        assert run("mkdir", img, "OLD/INNER")[0] == 0
        rc, out = run("rename", img, "OLD", "NEWNAME")
        check("ROS-005 .%s rename OLD NEWNAME succeeds" % ext, rc == 0, out.strip()[:120])
        data = read(img)
        base = 64 if data[:4] == b"2IMG" else 0
        data = data[base:]
        ents = _entries(data, 2)
        names = [n for (s, n, k) in ents]
        check("ROS-005 .%s parent entry renamed" % ext, "NEWNAME" in names and "OLD" not in names, names)
        for (s, n, k) in ents:
            if s == 0x0D and n == "NEWNAME":
                h = data[k * 512:(k + 1) * 512]
                hlen = h[4] & 0x0F
                hname = h[5:5 + hlen].decode("ascii", "replace")
                check("ROS-005 .%s subdirectory header is storage $E" % ext, (h[4] >> 4) == 0x0E, hex(h[4]))
                check("ROS-005 .%s subdirectory header name agrees with parent entry" % ext,
                      hname == "NEWNAME", hname)
                check("ROS-005 .%s subdirectory header name field has no stale tail" % ext,
                      h[5 + hlen:20] == b"\x00" * (15 - hlen), h[5:20])
                inner = [nm for (st, nm, kk) in _entries(data, k)]
                check("ROS-005 .%s INNER still reachable under NEWNAME" % ext, "INNER" in inner, inner)
        rc, out = listing(img, "NEWNAME")
        check("ROS-005 .%s NEWNAME lists" % ext, rc == 0 and "INNER" in out)
        # file rename still works and does not touch anything else
        src = os.path.join(td, "f.bin")
        with open(src, "wb") as f:
            f.write(b"x")
        assert run("add", img, src, "FILE")[0] == 0
        rc, out = run("rename", img, "FILE", "FILE2")
        rc2, out2 = listing(img)
        check("ROS-005 .%s file rename still works" % ext, rc == 0 and "FILE2" in out2)


def main():
    global DISK
    if "--diskiigs" not in sys.argv:
        print("usage: test_audit_integrity.py --diskiigs PATH")
        return 2
    DISK = sys.argv[sys.argv.index("--diskiigs") + 1]
    with tempfile.TemporaryDirectory(prefix="ros_audit_") as td:
        ros001(td)
        ros002(td)
        ros004(td)
        ros005(td)
    print()
    if FAILS:
        print("FAIL (%d): diskiigs_audit_integrity: %s" % (len(FAILS), FAILS))
        return 1
    print("PASS: diskiigs_audit_integrity")
    return 0


if __name__ == "__main__":
    sys.exit(main())
