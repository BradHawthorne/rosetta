#!/usr/bin/env python3
"""Explicit runtime coverage maps: independent segment bases and source identity."""
import argparse
import hashlib
import struct
import subprocess
import tempfile
from pathlib import Path


def segment(name, number, code, records=b""):
    name = name.encode("ascii")
    header = bytearray(55 + len(name))
    body = b"\xF2" + struct.pack("<I", len(code)) + code + records + b"\0"
    struct.pack_into("<III", header, 0, len(header) + len(body), 0, len(code))
    header[14:16] = b"\x04\x02"
    struct.pack_into("<I", header, 16, 0x10000)
    struct.pack_into("<H", header, 34, number)
    struct.pack_into("<HH", header, 40, 44, len(header))
    header[44:54] = b"          "
    header[54] = len(name)
    header[55:] = name
    return bytes(header) + body


def read_plan(path):
    data = path.read_bytes()
    assert data[:8] == b"A2MAP1\0\0"
    count, form, size = struct.unpack_from("<IIQ", data, 8)
    records, p = [], 56
    for _ in range(count):
        index, base, length = struct.unpack_from("<III", data, p)
        p += 12
        records.append((index, base, data[p:p + length]))
        p += length
    assert p == len(data)
    return form, size, data[24:56], records


def seal(blob):
    h = 1469598103934665603
    for b in blob:
        h = ((h ^ b) * 1099511628211) & 0xffffffffffffffff
    return blob + struct.pack("<Q", h)


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--deasmiigs", type=Path, required=True)
    args = parser.parse_args()
    exe = args.deasmiigs.resolve()
    with tempfile.TemporaryDirectory(prefix="coverage-map-") as td:
        work = Path(td)

        def run(*command, ok=True, needle=None):
            r = subprocess.run([str(exe), *map(str, command)], cwd=work,
                               capture_output=True, text=True, timeout=30)
            assert (r.returncode == 0) == ok, (command, r.returncode, r.stderr)
            if needle:
                assert needle.lower() in r.stderr.lower(), r.stderr
            return r

        raw = work / "raw.bin"
        raw.write_bytes(b"\xA9\x42\x8D\x00\x04\x60")
        plan = work / "raw.map"
        run(raw, "--format", "binary", "--coverage-plan", plan,
            "--runtime-segments", "0@7E8000")
        form, size, digest, maps = read_plan(plan)
        assert (form, size, digest, maps) == (
            1, 6, hashlib.sha256(raw.read_bytes()).digest(), [(0, 0x7E8000, raw.read_bytes())])
        for length in (1, 55, 56, 63, 64, 65, 119, 120, 4096):
            raw.write_bytes(bytes((i * 31 + 17) & 255 for i in range(length)))
            run(raw, "--format", "binary", "--coverage-plan", plan,
                "--runtime-segments", "0@7E8000")
            assert read_plan(plan)[2] == hashlib.sha256(raw.read_bytes()).digest()

        # The source starts in native M16, which cannot be inferred from an
        # initial REP. Bound observations must control the output walk itself.
        raw.write_bytes(bytes.fromhex("a93412856060"))
        run(raw, "--format", "binary", "--coverage-plan", plan,
            "--runtime-segments", "0@028000")
        observed = (b"A2COV2\0\0" + struct.pack("<IIQQ", plan.stat().st_size, 0, 17, 1) +
                    plan.read_bytes() + b"\x3f" + bytes([0x92, 0, 0, 0x92, 0, 0x92]))
        native_cov = work / "native.cov"
        native_cov.write_bytes(seal(observed))
        run(raw, "--format", "binary", "--coverage", native_cov, "-o", work / "native.s")
        assert "lda  #$1234" in (work / "native.s").read_text().lower()
        assert "LONGA ON" in (work / "native.s").read_text()

        # Independent runtime bases: segment 1 JML's segment 2; segment 2 also
        # embeds its own relative address. Neither has the same runtime delta.
        first = bytes([0x5C, 0, 0, 0, 0x42])
        second = bytes([0xA9, 0x42, 0x8D, 0, 4, 0x60, 0, 0, 0])
        inter = b"\xE3\x03\x00" + struct.pack("<IHHI", 1, 1, 2, 0)
        reloc = b"\xE2\x03\x00" + struct.pack("<II", 6, 0)
        omf = work / "linked.omf"
        omf.write_bytes(segment("FIRST", 1, first, inter) + segment("SECOND", 2, second, reloc))
        plan = work / "linked.map"
        run(omf, "--coverage-plan", plan, "--runtime-segments", "1@028000,2@05A000")
        form, size, digest, maps = read_plan(plan)
        assert form == 2 and size == omf.stat().st_size
        assert digest == hashlib.sha256(omf.read_bytes()).digest()
        assert maps == [(1, 0x028000, bytes.fromhex("5c00a00542")),
                        (2, 0x05A000, bytes.fromhex("a9428d00046000a005"))], maps

        # Full INTERSEG file 1 means the current load file (GS/OS
        # Common_INTERSEG); 0 and 2+ cannot be mapped from this input alone.
        for file_number in (0, 2):
            foreign = work / f"file-{file_number}.omf"
            foreign_inter = b"\xE3\x03\x00" + struct.pack("<IHHI", 1, file_number, 2, 0)
            foreign.write_bytes(segment("FIRST", 1, first, foreign_inter) +
                                segment("SECOND", 2, second, reloc))
            run(foreign, "--coverage-plan", work / "foreign.map", "--runtime-segments",
                "1@028000,2@05A000", ok=False, needle="external file")
            foreign_plan = bytearray(plan.read_bytes())
            foreign_plan[24:56] = hashlib.sha256(foreign.read_bytes()).digest()
            foreign_cov = (b"A2COV2\0\0" + struct.pack("<IIQQ", len(foreign_plan), 0, 17, 1) +
                           foreign_plan + bytes(6 + 11))
            (work / "foreign.cov").write_bytes(seal(foreign_cov))
            run(foreign, "--coverage", work / "foreign.cov", "-o", work / "foreign.s",
                ok=False, needle="external file")

        # SUPER ($F7) expands via rd_super into reloc/interseg; coverage must
        # materialize at independent file/seg bases like uncompressed records.
        # SUPER INTERSEG type $02 (file=1): patch layout [seg_offset:2][seg_num:1].
        first_super = bytes([0x5C, 0x00, 0x00, 0x02, 0x42])
        super_inter = b"\xF7" + struct.pack("<I", 3) + bytes([0x02, 0x01, 0x01])
        # SUPER RELOC3 type $01 at second-seg offset 6 (same sites as RELOC above).
        super_reloc3 = b"\xF7" + struct.pack("<I", 3) + bytes([0x01, 0x01, 0x06])
        super_omf = work / "super-linked.omf"
        super_omf.write_bytes(segment("FIRST", 1, first_super, super_inter) +
                              segment("SECOND", 2, second, super_reloc3))
        super_plan = work / "super-linked.map"
        run(super_omf, "--coverage-plan", super_plan, "--runtime-segments",
            "1@028000,2@05A000")
        s_form, s_size, s_digest, s_maps = read_plan(super_plan)
        assert s_form == 2 and s_size == super_omf.stat().st_size
        assert s_digest == hashlib.sha256(super_omf.read_bytes()).digest()
        assert s_maps == maps, (s_maps, maps)  # SUPER materialize == uncompressed

        # SUPER RELOC2 same-segment at an independent runtime base.
        jmp = bytes([0x4C, 0x00, 0x00, 0x60])
        super_reloc2 = b"\xF7" + struct.pack("<I", 3) + bytes([0x00, 0x01, 0x01])
        reloc2_omf = work / "super-reloc2.omf"
        reloc2_omf.write_bytes(segment("RELOC2", 1, jmp, super_reloc2))
        reloc2_plan = work / "super-reloc2.map"
        run(reloc2_omf, "--coverage-plan", reloc2_plan, "--runtime-segments", "1@028000")
        assert read_plan(reloc2_plan)[3] == [(1, 0x028000, bytes.fromhex("4c008060"))]

        # SUPER type $04 => foreign file 3: still refuse (cannot resolve here).
        foreign_super = work / "super-foreign.omf"
        foreign_super.write_bytes(segment("FOREIGN", 1, bytes([0x5C, 0, 0, 7, 0x42]),
            b"\xF7" + struct.pack("<I", 3) + bytes([0x04, 0x01, 0x01])))
        run(foreign_super, "--coverage-plan", work / "super-foreign.map",
            "--runtime-segments", "1@028000", ok=False, needle="external file")

        # Independent mapping must seed the *static* second segment, whose
        # concatenated offset is 5 even though runtime is $05:A000.
        bound = work / "mapped.cov"
        blob = b"A2COV2\0\0" + struct.pack("<IIQQ", plan.stat().st_size, 0, 17, 1) + plan.read_bytes()
        blob += b"\x0f" + bytes([0x94, 0, 0, 0, 0])
        blob += b"\x3f\x00" + bytes([0x94, 0, 0x94, 0, 0, 0x94, 0, 0, 0])
        bound.write_bytes(seal(blob))
        run(omf, "--coverage", bound, "-o", work / "mapped.s", needle="10 bytes in image")
        assert "lda  #$42" in (work / "mapped.s").read_text()
        run(omf, "--cpu", "65C02", "--coverage", bound, "-o", work / "wrong-cpu.s",
            ok=False, needle="CPU target mismatch")
        changed = work / "changed.omf"
        changed.write_bytes(omf.read_bytes().replace(b"SECOND", b"STALE!"))
        run(changed, "--coverage", bound, "-o", work / "stale.s", ok=False, needle="identity mismatch")
        payload_start = 32 + plan.stat().st_size
        for kind, changed_blob, reason in [
            ("short", blob[:-1], "truncated"),
            ("extra", blob + b"x", "trailing"),
            ("relocated", blob[:100] + bytes([blob[100] ^ 1]) + blob[101:], "mismatch"),
            ("orphan-proof", blob[:payload_start] + b"\x1f" + blob[payload_start + 1:],
             "instruction extent"),
            ("missing-operand", blob[:payload_start] + b"\x07" + blob[payload_start + 1:],
             "instruction extent"),
        ]:
            bad_cov = work / (kind + ".cov")
            bad_cov.write_bytes(seal(changed_blob))
            run(omf, "--coverage", bad_cov, "-o", work / "bad.s", ok=False, needle=reason)

        for spec, reason in [("1@028000,2@028001", "overlap"),
                             ("1@028000,1@05A000", "duplicate"),
                             ("1@028000", "unmapped"),
                             ("1@FFFFFF,2@05A000", "range")]:
            run(omf, "--coverage-plan", work / "bad.map", "--runtime-segments", spec,
                ok=False, needle=reason)

        broken = work / "checksum.cov"
        broken.write_bytes(seal(blob)[:-1] + bytes([seal(blob)[-1] ^ 1]))
        run(omf, "--coverage", broken, "-o", work / "bad.s", ok=False, needle="checksum")

        # A legacy runtime bitmap cannot identify any OMF segment/overlay.
        legacy = work / "legacy.cov"
        legacy.write_bytes(b"A2COV1\0\0" + struct.pack("<II", 0, 15) + b"\xff\xff")
        run(omf, "--coverage", legacy, "-o", work / "bad.s", ok=False,
            needle="coverage-plan")
    print("PASS: explicit coverage plans bind source identity and independent segment relocation")


if __name__ == "__main__":
    main()
