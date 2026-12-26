#!/usr/bin/env python3
"""Opus 5.6 audit (v3.0.1) diskiigs / libdisk regressions.

 2  an in-place edit of a multi-partition image keeps every trailing byte
 3  '.2img' (any case) selects the 2IMG container for new images
 4  dos33-convert / dos32-convert / convert write valid ProDOS names and keep
    file contents, types and aux types
10  'make' exits non-zero when an input file is missing
11  'create' accepts K/M size suffixes (800K = 1600 blocks)
12  locked ProDOS files cannot be deleted or renamed

usage: test_opus_disk.py --diskiigs PATH
"""
import argparse
import os
import subprocess
import sys
import tempfile

ap = argparse.ArgumentParser()
ap.add_argument("--diskiigs", required=True)
D = ap.parse_args().diskiigs
fails = 0


def check(label, ok, detail=""):
    global fails
    fails += not ok
    print(("PASS " if ok else "FAIL ") + label + ("" if ok else "  " + str(detail)))


def run(*args):
    r = subprocess.run([D, *args], capture_output=True, text=True, errors="replace")
    return r.returncode, r.stdout + r.stderr


def rd(p):
    return open(p, "rb").read()


def dos_image(sectors_per_track):
    tracks = 35
    img = bytearray(tracks * sectors_per_track * 256)

    def sec(t, s):
        return (t * sectors_per_track + s) * 256

    v = sec(17, 0)
    img[v + 1] = 17
    img[v + 2] = 15 if sectors_per_track == 16 else 12
    img[v + 3] = 3
    c = sec(17, 15 if sectors_per_track == 16 else 12)
    files = [(b"HELLO", 0x04, b"\x00\x08\x05\x00ABCDE", True),
             (b"MY FILE", 0x00, b"HI THERE\r", False),
             (b"1ST", 0x04, b"\x00\x20\x03\x00XYZ", True)]
    for i, (name, typ, data, is_bin) in enumerate(files):
        ts_track, ts_sector = 18, i * 2
        data_sector = i * 2 + 1
        e = c + 11 + i * 35
        img[e] = ts_track
        img[e + 1] = ts_sector
        img[e + 2] = typ
        img[e + 3:e + 33] = bytes(x | 0x80 for x in name.ljust(30, b" "))
        img[e + 33] = 2
        t = sec(ts_track, ts_sector)
        img[t + 12] = ts_track
        img[t + 13] = data_sector
        d = sec(ts_track, data_sector)
        img[d:d + len(data)] = data
    return bytes(img)


def prodos_entries(img):
    """Top-level entries of a ProDOS-order image: name -> (type, aux, key)."""
    out = {}
    blk = 2
    seen = 0
    while blk and seen < 64:
        base = blk * 512
        nxt = int.from_bytes(img[base + 2:base + 4], "little")
        for i in range(13):
            off = base + 4 + i * 0x27
            e = img[off:off + 0x27]
            if e[0] == 0 or (e[0] >> 4) == 0xE or (e[0] >> 4) == 0xF:
                continue
            n = e[0] & 0x0F
            name = e[1:1 + n].decode("ascii", "replace")
            out[name] = (e[0x10], int.from_bytes(e[0x1F:e[0x21] and 0x21:], "little"),
                         int.from_bytes(e[0x11:0x13], "little"), e[0x1E])
        blk = nxt
        seen += 1
    return out


with tempfile.TemporaryDirectory() as td:
    j = lambda *p: os.path.join(td, *p)

    # 2: multi-partition image
    assert run("create", j("p1.po"), "1600", "VOL1")[0] == 0
    assert run("create", j("p2.po"), "800", "VOL2")[0] == 0
    two = rd(j("p1.po")) + rd(j("p2.po"))
    open(j("two.po"), "wb").write(two)
    rc, out = run("mkdir", j("two.po"), "SUB")
    after = rd(j("two.po"))
    check("2 multi-partition image keeps its size after mkdir",
          rc == 0 and len(after) == len(two), (rc, len(after), len(two)))
    check("2 second partition is byte-identical after mkdir",
          after[len(rd(j("p1.po"))):] == two[len(rd(j("p1.po"))):])
    check("2 the new directory is listed in partition 1", "SUB" in run("list", j("two.po"))[1])

    # 3: .2img extension
    for name in ("game.2img", "GAME.2IMG", "Game.2Img"):
        p = j(name)
        rc, out = run("create", p, "280", "GAME")
        check("3 create %s writes a 2IMG container" % name,
              rc == 0 and rd(p)[:4] == b"2IMG", (rc, rd(p)[:4] if os.path.exists(p) else None))
    rc, _ = run("convert", j("p1.po"), j("conv.2img"))
    check("3 convert to conv.2img writes a 2IMG container", rc == 0 and rd(j("conv.2img"))[:4] == b"2IMG")

    # 4: DOS conversion
    open(j("dos33.dsk"), "wb").write(dos_image(16))
    open(j("dos32.dsk"), "wb").write(dos_image(13))
    for cmd, src, dst in (("dos33-convert", "dos33.dsk", "o33.po"),
                          ("dos32-convert", "dos32.dsk", "o32.po"),
                          ("convert", "dos33.dsk", "oc33.po"),
                          ("convert", "dos32.dsk", "oc32.po")):
        rc, out = run(cmd, j(src), j(dst))
        if rc != 0 or not os.path.exists(j(dst)):
            check("4 %s %s succeeds" % (cmd, src), False, (rc, out[-300:]))
            continue
        img = rd(j(dst))
        ents = prodos_entries(img)
        names = sorted(ents)
        valid = all(1 <= len(n) <= 15 and n[0].isalpha() and
                    all(ch.isalnum() or ch == "." for ch in n) for n in names)
        check("4 %s %s produces valid ProDOS names" % (cmd, src),
              valid and "HELLO" in ents and "MY.FILE" in ents and len(names) == 3, names)
        rc2, info = run("info", j(dst))
        check("4 %s %s output is a ProDOS volume" % (cmd, src), "ProDOS: yes" in info, info[:200])
        if "HELLO" in ents:
            check("4 %s %s HELLO is BIN (06) with aux = load address $0800" % (cmd, src),
                  ents["HELLO"][0] == 0x06 and ents["HELLO"][1] == 0x0800, ents["HELLO"])
            run("extract", j(dst), "HELLO", j("hello.bin"))
            check("4 %s %s HELLO contents preserved" % (cmd, src),
                  os.path.exists(j("hello.bin")) and rd(j("hello.bin")) == b"ABCDE",
                  rd(j("hello.bin")) if os.path.exists(j("hello.bin")) else None)
        if "MY.FILE" in ents:
            check("4 %s %s MY FILE is TXT (04)" % (cmd, src), ents["MY.FILE"][0] == 0x04, ents["MY.FILE"])
            run("extract", j(dst), "MY.FILE", j("my.txt"))
            got = rd(j("my.txt")) if os.path.exists(j("my.txt")) else b""
            check("4 %s %s text contents preserved" % (cmd, src), got.startswith(b"HI THERE"), got)

    # 10: make with missing input
    open(j("present.txt"), "w").write("x")
    rc, out = run("make", j("m.po"), j("present.txt"), j("missing.txt"))
    check("10 make with a missing input exits non-zero", rc != 0, (rc, out[-200:]))
    rc, out = run("make", j("m2.po"), j("present.txt"))
    check("10 make with all inputs present still succeeds", rc == 0, out[-200:])

    # 11: size suffixes
    for spec, blocks in (("800K", 1600), ("800k", 1600), ("1M", 2048), ("140K", 280),
                         ("1600", 1600), ("280", 280)):
        p = j("sz.po")
        if os.path.exists(p):
            os.remove(p)
        rc, out = run("create", p, spec)
        size = os.path.getsize(p) if os.path.exists(p) else -1
        check("11 create size %s -> %d blocks" % (spec, blocks),
              rc == 0 and size == blocks * 512, (rc, size, out[-120:]))
    rc, out = run("create", j("bad.po"), "12Q")
    check("11 create rejects an unknown size suffix", rc != 0, (rc, out[-120:]))
    p = j("sz32.po")
    rc, out = run("create", p, "32M")
    size = os.path.getsize(p) if os.path.exists(p) else -1
    # 32M is 65536 blocks; a ProDOS volume holds at most 65535, so the request
    # must not be read as 32 blocks.
    check("11 create 32M is not read as 32 blocks", size != 32 * 512, (rc, size))

    # 12: locked files
    p = j("lk.po")
    assert run("create", p, "280", "LK")[0] == 0
    open(j("d.txt"), "w").write("data")
    assert run("add", p, j("d.txt"))[0] == 0
    img = bytearray(rd(p))
    ents = prodos_entries(img)
    # locate D.TXT entry and clear write/rename/destroy bits
    base = 2 * 512
    patched = False
    for i in range(13):
        off = base + 4 + i * 0x27
        n = img[off] & 0x0F
        if img[off + 1:off + 1 + n] == b"D.TXT":
            img[off + 0x1E] = 0x01
            patched = True
    open(p, "wb").write(img)
    check("12 test setup locked D.TXT", patched)
    before = rd(p)
    rc, out = run("delete", p, "D.TXT")
    check("12 delete of a locked file fails", rc != 0 and "locked" in out.lower(), (rc, out[-200:]))
    check("12 locked file survives the refused delete", rd(p) == before and "D.TXT" in run("list", p)[1])
    rc, out = run("rename", p, "D.TXT", "NEW.TXT")
    check("12 rename of a locked file fails", rc != 0 and "locked" in out.lower(), (rc, out[-200:]))
    check("12 locked file keeps its name", rd(p) == before)

print("failures:", fails)
sys.exit(1 if fails else 0)
