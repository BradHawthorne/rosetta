#!/usr/bin/env python3
"""Permanent regression & semantic-equivalence suite for Rosetta Toolchain v3.0.2.

Covers GPT Astra (ROS-006..ROS-012) and Opus 5.6 (#1, #2, #4, Small) findings.
"""
from __future__ import annotations

import argparse
import os
import stat
import struct
import subprocess
import sys
import tempfile
from pathlib import Path


def run(cmd: list[str], cwd: Path | None = None) -> subprocess.CompletedProcess[str]:
    return subprocess.run(cmd, cwd=cwd, capture_output=True, text=True, timeout=60)


def check(cond: bool, name: str, detail: str = "") -> None:
    if not cond:
        print(f"FAIL: {name}" + (f" -- {detail}" if detail else ""), file=sys.stderr)
        raise SystemExit(1)
    print(f"PASS: {name}")


def test_asmiigs_ros006_ros007_opus4(asmiigs: str, td: Path) -> None:
    # ROS-006: multiplication '*' must NOT bypass cross-bank check across flat & OMF
    for mnem in ("BRL", "BEQ", "BRA", "BNE", "PER"):
        for expr in ("$010002", "$8001*2", "$10000+2", "65538"):
            for fmt in ("bin", "omf"):
                src = td / f"cb_{mnem}_{fmt}.s"
                out = td / f"cb_{mnem}_{fmt}.{fmt}"
                if out.exists():
                    out.unlink()
                src.write_text(
                    "        MACHINE 65816\n"
                    "Main    PROC\n"
                    "        ORG $002000\n"
                    f"        {mnem} {expr}\n"
                    "        ENDP\n"
                )
                r = run([asmiigs, "--format", fmt, "-o", str(out), str(src)])
                check(r.returncode != 0 and "program bank" in r.stderr, f"ROS-006 reject {mnem} {expr} ({fmt})", r.stderr)

    # ROS-006: EQU and forward/backward ref cross-bank
    for label, body in (
        ("equ", "FAR EQU $8001*2\n        ORG $002000\n        BRL FAR\n"),
        ("fwd", "        ORG $002000\n        BRL FAR\nFAR EQU $010002\n"),
    ):
        src = td / f"cb_{label}.s"
        out = td / f"cb_{label}.bin"
        src.write_text(f"        MACHINE 65816\nMain    PROC\n{body}        ENDP\n")
        r = run([asmiigs, "--format", "bin", "-o", str(out), str(src)])
        check(r.returncode != 0 and "program bank" in r.stderr, f"ROS-006 reject {label} cross-bank", r.stderr)

    # ROS-006: genuine PC-relative *+18 and *-4 still succeed
    for name, body in (
        ("brl_pc_plus", "        ORG $00FFE0\n        BRL *+18\n"),
        ("bra_pc_minus", "        ORG $002010\n        BRA *-4\n"),
    ):
        src = td / f"{name}.s"
        out = td / f"{name}.bin"
        src.write_text(f"        MACHINE 65816\nMain    PROC\n{body}        ENDP\n")
        r = run([asmiigs, "--format", "bin", "-o", str(out), str(src)])
        check(r.returncode == 0 and out.exists(), f"ROS-006 allow {name}", r.stderr)

    # ROS-007: BRAS cross-bank rejected on both BRL and JMP paths
    for label, target in (("brl_path", "$010002"), ("jmp_path", "$022010")):
        src = td / f"bras_{label}.s"
        out = td / f"bras_{label}.bin"
        src.write_text(
            "        MACHINE 65816\n"
            "Main    PROC\n"
            "        ORG $00FFF0\n"
            f"        BRAS {target}\n"
            "        ENDP\n"
        )
        r = run([asmiigs, "--format", "bin", "-o", str(out), str(src)])
        check(r.returncode != 0 and "program bank" in r.stderr, f"ROS-007 reject BRAS {label} ({target})", r.stderr)

    # Opus #4: silent truncations in asmiigs
    bad_cases = [
        ("dc_i1_300", "        DC I1'300'\n"),
        ("dc_i2_70000", "        DC I2'70000'\n"),
        ("dc_h_gg", "        DC H'GG'\n"),
        ("dc_h_odd", "        DC H'A'\n"),
        ("lda_25bit", "        LDA $1000000\n"),
        ("inc_long", "        INC $12345\n"),
        ("bit_long", "        BIT $12345\n"),
        ("dec_long", "        DEC $12345\n"),
        ("asl_long", "        ASL $12345\n"),
    ]
    for name, body in bad_cases:
        src = td / f"opus4_{name}.s"
        out = td / f"opus4_{name}.bin"
        src.write_text(f"        MACHINE 65816\nMain    PROC\n{body}        ENDP\n")
        r = run([asmiigs, "--format", "bin", "-o", str(out), str(src)])
        check(r.returncode != 0 and ("does not fit" in r.stderr or "invalid hex" in r.stderr or "odd number" in r.stderr), f"Opus4 reject {name}", r.stdout + r.stderr)


def test_reziigs_opus4(reziigs: str, td: Path) -> None:
    for kind in ("pstring", "cstring", "string"):
        src = td / f"missing_{kind}.r"
        out = td / f"missing_{kind}.rsrc"
        src.write_text(
            f"#define rTest $8100\n"
            f"type rTest {{ integer; {kind}; }};\n"
            "resource rTest(1) { 42 };\n"
        )
        r = run([reziigs, "-o", str(out), str(src)])
        check(r.returncode != 0 and "missing value" in r.stderr, f"Opus4 reziigs reject missing {kind}", r.stderr)


def test_linkiigs_ros008(asmiigs: str, linkiigs: str, td: Path) -> None:
    src_a = td / "a.s"
    src_b = td / "b.s"
    obj_a = td / "a.omf"
    obj_b = td / "b.omf"
    src_a.write_text("Main START\n    LDA #$11\n    RTL\n    END\n")
    src_b.write_text("Main START\n    LDA #$22\n    RTL\n    END\n")
    check(run([asmiigs, "-o", str(obj_a), str(src_a)]).returncode == 0, "ROS-008 asm A")
    check(run([asmiigs, "-o", str(obj_b), str(src_b)]).returncode == 0, "ROS-008 asm B")

    out = td / "prog.omf"
    map_f = td / "prog.map"
    dbg_f = td / "prog.dbg"
    inc_a = [linkiigs, "--incremental", "--map", str(map_f), "-g", "--debug-file", str(dbg_f), "-o", str(out), str(obj_a)]
    full_b = [linkiigs, "-o", str(out), str(obj_b)]
    clean_a = td / "clean_a.omf"
    check(run([linkiigs, "-o", str(clean_a), str(obj_a)]).returncode == 0, "ROS-008 clean A")
    bytes_a = clean_a.read_bytes()

    # inc A
    check(run(inc_a).returncode == 0, "ROS-008 inc A (1)")
    check(out.read_bytes() == bytes_a, "ROS-008 inc A == clean A")
    # inc A cache hit
    r_hit = run(inc_a + ["-v"])
    check(r_hit.returncode == 0 and "Incremental: up-to-date" in r_hit.stdout, "ROS-008 cache hit")
    # full B overwrites out and invalidates cache
    check(run(full_b).returncode == 0, "ROS-008 full B")
    bytes_b = out.read_bytes()
    check(bytes_b != bytes_a, "ROS-008 B differs from A")
    # inc A MUST rebuild A, never return B!
    check(run(inc_a).returncode == 0, "ROS-008 inc A after full B")
    check(out.read_bytes() == bytes_a, "ROS-008 inc A -> full B -> inc A == A")
    # deleted output rebuilds
    out.unlink()
    check(run(inc_a).returncode == 0 and out.read_bytes() == bytes_a, "ROS-008 deleted output rebuilds")
    # tampered output rebuilds
    out.write_bytes(b"TAMPERED")
    check(run(inc_a).returncode == 0 and out.read_bytes() == bytes_a, "ROS-008 tampered output rebuilds")
    # tampered map sidecar rebuilds
    map_orig = map_f.read_bytes()
    map_f.write_bytes(b"BADMAP")
    check(run(inc_a).returncode == 0 and map_f.read_bytes() == map_orig, "ROS-008 tampered map rebuilds")
    # tampered debug sidecar rebuilds
    dbg_orig = dbg_f.read_bytes()
    dbg_f.write_bytes(b"BADDBG")
    check(run(inc_a).returncode == 0 and dbg_f.read_bytes() == dbg_orig, "ROS-008 tampered dbg rebuilds")


def make_synthetic_dos33_with_basic(path: Path, bas_payload: bytes, int_payload: bytes) -> None:
    """Create a 140K DOS 3.3 image with an Applesoft ('A') and Integer ('I') file."""
    img = bytearray(35 * 16 * 256)

    def sec_off(t: int, s: int) -> int:
        return (t * 16 + s) * 256

    # VTOC at T17 S0
    vtoc = sec_off(17, 0)
    img[vtoc + 1] = 17  # catalog track
    img[vtoc + 2] = 15  # catalog sector
    img[vtoc + 3] = 3   # DOS 3.3 release
    img[vtoc + 6] = 254 # volume #
    img[vtoc + 0x27] = 122  # max T/S pairs
    img[vtoc + 0x34] = 35   # tracks per disk
    img[vtoc + 0x35] = 16   # sectors per track
    img[vtoc + 0x36] = 0x00 # bytes per sector LE = 256
    img[vtoc + 0x37] = 0x01

    # Catalog sector at T17 S15
    cat = sec_off(17, 15)
    # Entry 0: Applesoft 'A' HELLO -> T/S list T18 S0, data T18 S1
    e0 = cat + 0x0B
    img[e0 + 0] = 18
    img[e0 + 1] = 0
    img[e0 + 2] = 0x02  # 'A' Applesoft
    name0 = b"HELLO".ljust(30, b" ")
    img[e0 + 3:e0 + 33] = bytes(b | 0x80 for b in name0)
    img[e0 + 33] = 2
    img[e0 + 34] = 0
    # T/S list for HELLO
    ts0 = sec_off(18, 0)
    img[ts0 + 12] = 18
    img[ts0 + 13] = 1
    d0 = sec_off(18, 1)
    img[d0:d0 + 2] = struct.pack("<H", len(bas_payload))
    img[d0 + 2:d0 + 2 + len(bas_payload)] = bas_payload

    # Entry 1: Integer 'I' INTPROG -> T/S list T19 S0, data T19 S1
    e1 = cat + 0x0B + 35
    img[e1 + 0] = 19
    img[e1 + 1] = 0
    img[e1 + 2] = 0x01  # 'I' Integer
    name1 = b"INTPROG".ljust(30, b" ")
    img[e1 + 3:e1 + 33] = bytes(b | 0x80 for b in name1)
    img[e1 + 33] = 2
    img[e1 + 34] = 0
    ts1 = sec_off(19, 0)
    img[ts1 + 12] = 19
    img[ts1 + 13] = 1
    d1 = sec_off(19, 1)
    img[d1:d1 + 2] = struct.pack("<H", len(int_payload))
    img[d1 + 2:d1 + 2 + len(int_payload)] = int_payload

    path.write_bytes(img)


def test_diskiigs_ros009_012_opus(diskiigs: str, td: Path) -> None:
    # Opus Small: create 32M succeeds (65,535 blocks = 33,553,920 bytes)
    d32 = td / "d32.po"
    r = run([diskiigs, "create", str(d32), "32M", "BIGVOL"])
    check(r.returncode == 0 and d32.stat().st_size == 65535 * 512, "OpusSmall create 32M", r.stderr)

    # Opus Small: invalid volume name rejected
    bad_vol = td / "badvol.po"
    r = run([diskiigs, "create", str(bad_vol), "800K", "9BAD NAME!"])
    check(r.returncode != 0 and not bad_vol.exists(), "OpusSmall reject 9BAD NAME!", r.stderr)

    # Create working image + sample payload
    payload = td / "hello.bin"
    payload.write_bytes(b"HELLO_ROSETTA")
    real_img = td / "real.po"
    check(run([diskiigs, "create", str(real_img), "280", "TESTVOL"]).returncode == 0, "disk create")

    # ROS-010: read-only 0444 file refused even when parent dir is writable
    ro_img = td / "ro.po"
    check(run([diskiigs, "create", str(ro_img), "280", "ROVOL"]).returncode == 0, "create ro.po")
    ro_before = ro_img.read_bytes()
    os.chmod(ro_img, 0o444)
    try:
        r = run([diskiigs, "add", str(ro_img), str(payload), "HELLO"])
        check(r.returncode != 0, "ROS-010 reject write to 0444 image", r.stderr)
        check(ro_img.read_bytes() == ro_before, "ROS-010 0444 bytes untouched")
    finally:
        os.chmod(ro_img, 0o644)

    if os.name == "posix":
        # ROS-009: symlink updated in place while symlink itself is preserved
        sym = td / "link.po"
        os.symlink(real_img, sym)
        r = run([diskiigs, "add", str(sym), str(payload), "SYMFILE"])
        check(r.returncode == 0, "ROS-009 save through symlink", r.stderr)
        check(sym.is_symlink(), "ROS-009 symlink preserved")
        r_ls = run([diskiigs, "list", str(real_img)])
        check("SYMFILE" in r_ls.stdout, "ROS-009 real target updated", r_ls.stdout)

        # ROS-009: dangling symlink refused
        dangling = td / "dangling.po"
        os.symlink(td / "does_not_exist.po", dangling)
        r = run([diskiigs, "add", str(dangling), str(payload), "BAD"])
        check(r.returncode != 0, "ROS-009 dangling symlink refused", r.stderr)

        # Opus #1: non-regular file (FIFO) refused
        fifo = td / "pipe.po"
        os.mkfifo(fifo)
        # Note: libdisk_open won't open a FIFO usefully, so verify save path via symlink target check / stat
        check(stat.S_ISFIFO(os.lstat(fifo).st_mode), "Opus1 fifo exists")
        sub_dir = td / "adir.po"
        sub_dir.mkdir()
        r = run([diskiigs, "add", str(sub_dir), str(payload), "BAD"])
        check(r.returncode != 0, "Opus1 directory refused on save", r.stderr)
        # Note: direct libdisk_save(FIFO) refusal is tested in libdisk_save_targets C test
        # (avoid opening a FIFO for read via diskiigs add, which blocks waiting for a writer).
        # Test diskiigs create over an existing FIFO refuses without replacing the FIFO!
        r = run([diskiigs, "create", str(fifo), "280", "FIFOVOL"])
        check(r.returncode != 0 and stat.S_ISFIFO(os.lstat(fifo).st_mode), "Opus1 create refuses FIFO", r.stderr)

        # Hard-link target refused on save
        hl_src = td / "hl_src.po"
        hl_dst = td / "hl_dst.po"
        check(run([diskiigs, "create", str(hl_src), "280", "HLVOL"]).returncode == 0, "create hl_src")
        os.link(hl_src, hl_dst)
        r = run([diskiigs, "add", str(hl_src), str(payload), "HLFILE"])
        check(r.returncode != 0, "Hard-linked image refused on save", r.stderr)

    # ROS-011: trailing 14 non-block-aligned bytes preserved across load/save
    trail_img = td / "trail.po"
    check(run([diskiigs, "create", str(trail_img), "280", "TRAILVOL"]).returncode == 0, "create trail.po")
    trailer = b"TRAIL14BYTES!!"
    assert len(trailer) == 14
    trail_img.write_bytes(trail_img.read_bytes() + trailer)
    assert trail_img.stat().st_size == 143374
    check(run([diskiigs, "add", str(trail_img), str(payload), "KEEPME"]).returncode == 0, "ROS-011 add on trailing image")
    data_after = trail_img.read_bytes()
    check(len(data_after) == 143374 and data_after[-14:] == trailer, "ROS-011 14 trailing bytes preserved")

    # ROS-012: corrupted subdirectory parent pointer fails rename without mutating either block
    corrupt_img = td / "corrupt_dir.po"
    check(run([diskiigs, "create", str(corrupt_img), "280", "CORRVOL"]).returncode == 0, "create corrupt_dir.po")
    check(run([diskiigs, "mkdir", str(corrupt_img), "SUBA"]).returncode == 0, "mkdir SUBA")
    buf = bytearray(corrupt_img.read_bytes())
    # Find SUBA entry in volume dir block 2 (offset 2*512 = 1024), get its key block, corrupt parent_pointer
    vdir = 2 * 512
    sub_key = None
    for idx in range(1, 13):
        off = vdir + 4 + idx * 39
        if (buf[off] >> 4) == 0x0D:
            sub_key = buf[off + 0x11] | (buf[off + 0x12] << 8)
            break
    check(sub_key is not None, "ROS-012 located SUBA key block")
    # Subdir header parent_pointer is at +0x23 (2 bytes) in key block
    hdr_off = sub_key * 512 + 4
    buf[hdr_off + 0x23] = 0x77
    buf[hdr_off + 0x24] = 0x00
    corrupt_img.write_bytes(buf)
    before_corrupt = bytes(buf)
    r = run([diskiigs, "rename", str(corrupt_img), "SUBA", "SUBB"])
    check(r.returncode != 0, "ROS-012 rename with bad parent link refused", r.stderr)
    check(corrupt_img.read_bytes() == before_corrupt, "ROS-012 image untouched after refused rename")

    # Opus #2: dos33-convert BASIC files strip 2-byte length header, exact EOF, $0801 auxtype for BAS
    dos_img = td / "basic.dsk"
    bas_body = b"\x0C\x08\x0A\x00\xBA\x22HI\x22\x00\x00\x00"  # 12 bytes
    int_body = b"\x05\x00\x01\x02\x03"                        # 5 bytes
    make_synthetic_dos33_with_basic(dos_img, bas_body, int_body)
    conv_po = td / "conv.po"
    r = run([diskiigs, "dos33-convert", str(dos_img), str(conv_po)])
    check(r.returncode == 0, "Opus2 dos33-convert succeeded", r.stderr)
    ext_bas = td / "hello.bas"
    ext_int = td / "intprog.int"
    check(run([diskiigs, "extract", str(conv_po), "HELLO", str(ext_bas)]).returncode == 0, "Opus2 extract HELLO")
    check(run([diskiigs, "extract", str(conv_po), "INTPROG", str(ext_int)]).returncode == 0, "Opus2 extract INTPROG")
    check(ext_bas.read_bytes() == bas_body, f"Opus2 Applesoft exact bytes/len ({len(ext_bas.read_bytes())} vs {len(bas_body)})")
    check(ext_int.read_bytes() == int_body, f"Opus2 Integer exact bytes/len ({len(ext_int.read_bytes())} vs {len(int_body)})")
    r_stat = run([diskiigs, "stat", str(conv_po), "HELLO"])
    check("0801" in r_stat.stdout.upper(), "Opus2 Applesoft auxtype $0801", r_stat.stdout)


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--asmiigs", required=True)
    ap.add_argument("--linkiigs", required=True)
    ap.add_argument("--reziigs", required=True)
    ap.add_argument("--diskiigs", required=True)
    args = ap.parse_args()
    with tempfile.TemporaryDirectory(prefix="rosetta_v302_") as t:
        td = Path(t)
        test_asmiigs_ros006_ros007_opus4(args.asmiigs, td)
        test_reziigs_opus4(args.reziigs, td)
        test_linkiigs_ros008(args.asmiigs, args.linkiigs, td)
        test_diskiigs_ros009_012_opus(args.diskiigs, td)
    print("ALL v3.0.2 audit regression checks passed.")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
