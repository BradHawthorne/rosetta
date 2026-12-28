#!/usr/bin/env python3
"""INCBIN must include exactly the requested bytes or fail.

An explicit length that runs past the end of the file used to be shortened
silently. An omitted length still reads to the end of the file.
"""
import os
import subprocess
import sys
import tempfile

ASM = os.environ.get("ASMIIGS_BIN")


def main():
    if not ASM or not os.path.exists(ASM):
        print("FAIL: ASMIIGS_BIN not set or missing")
        return 1

    failures = []
    data = bytes(range(256)) * 17 + b"\x00\xffTAIL"   # more than one 4096-byte read

    with tempfile.TemporaryDirectory() as td:
        blob = os.path.join(td, "blob.bin")
        with open(blob, "wb") as f:
            f.write(b"abcdefgh")
        with open(os.path.join(td, "empty.bin"), "wb"):
            pass
        with open(os.path.join(td, "large.bin"), "wb") as f:
            f.write(data)

        valid = [
            ('"blob.bin"', b"abcdefgh"),
            ('"blob.bin",0', b"abcdefgh"),
            ('"blob.bin",3', b"defgh"),
            ('"blob.bin",0,8', b"abcdefgh"),
            ('"blob.bin",3,5', b"defgh"),
            ('"blob.bin",7,1', b"h"),
            ('"blob.bin",2,0', b""),
            ('"blob.bin",8', b""),
            ('"blob.bin",8,0', b""),
            ('"blob.bin",&MIN(1,2),&MIN(3,2)', b"bc"),
            ("blob.bin,1,2 ; trailing comment", b"bc"),
            ('"empty.bin"', b""),
            ('"empty.bin",0,0', b""),
            ('"large.bin"', data),
            ('"large.bin",1,%d' % (len(data) - 1), data[1:]),
        ]
        invalid = [
            ('"blob.bin",0,9', ["blob.bin", "file size 8", "offset 0", "length 9"]),
            ('"blob.bin",3,6', ["blob.bin", "file size 8", "offset 3", "length 6"]),
            ('"blob.bin",8,1', ["blob.bin", "file size 8", "offset 8", "length 1"]),
            ('"empty.bin",0,1', ["empty.bin", "file size 0", "offset 0", "length 1"]),
            ('"large.bin",1,%d' % len(data),
             ["large.bin", "file size %d" % len(data), "offset 1",
              "length %d" % len(data)]),
            ('"blob.bin",1,2147483647',
             ["blob.bin", "file size 8", "offset 1", "length 2147483647"]),
            ('"blob.bin",9', ["blob.bin", "offset 9", "file size 8"]),
            ('"blob.bin",9,0', ["blob.bin", "offset 9", "file size 8"]),
            ('"blob.bin",2147483647,2147483647',
             ["blob.bin", "offset 2147483647", "file size 8"]),
            ('"blob.bin",-1', ["blob.bin", "negative offset -1"]),
            ('"blob.bin",-1,2', ["blob.bin", "negative offset -1"]),
            ('"blob.bin",0,-1', ["blob.bin", "negative length -1"]),
            ('"blob.bin",$80000000', ["blob.bin", "negative offset"]),
            ('"blob.bin",$100000001', ["blob.bin", "offset expression overflows"]),
            ('"blob.bin",2147483647+2-2147483647,1',
             ["blob.bin", "offset expression overflows"]),
            ('"blob.bin",0,$100000002', ["blob.bin", "length expression overflows"]),
            ('"blob.bin",0,2147483647+2147483647+3',
             ["blob.bin", "length expression overflows"]),
            ('"blob.bin",', ["blob.bin", "missing offset"]),
            ('"blob.bin",,2', ["blob.bin", "missing offset"]),
            ('"blob.bin",2,', ["blob.bin", "missing length"]),
            ('"blob.bin",0,2,3', ["blob.bin", "too many arguments"]),
        ]

        dialects = [
            ("default", []),
            ("orca", ["--dialect-orca"]),
            ("mpw", ["--bind-pipe", "mpw"]),
        ]
        src = os.path.join(td, "t.s")
        out = os.path.join(td, "t.out")

        def assemble(operand, args, fmt):
            if os.path.exists(out):
                os.remove(out)
            if fmt == "bin":
                text = ("\t\tLONGA ON\nprog\tSTART\n\t\tORG $2000\n"
                        "\t\tINCBIN %s\nafter\tNOP\n\t\tDW after\n\t\tEND\n" % operand)
            else:
                text = ("\t\tLONGA ON\nprog\tSTART\n"
                        "\t\tINCBIN %s\nafter\tNOP\n\t\tEND\n" % operand)
            with open(src, "w", encoding="ascii", newline="\n") as f:
                f.write(text)
            r = subprocess.run([ASM, *args, src, "--format", fmt, "-o", out],
                               capture_output=True, text=True, timeout=120)
            result = None
            if os.path.exists(out):
                with open(out, "rb") as f:
                    result = f.read()
            return r, result

        count = 0
        for dialect, args in dialects:
            for operand, expected in valid:
                count += 1
                r, got = assemble(operand, args, "bin")
                addr = 0x2000 + len(expected)
                want = expected + b"\xEA" + bytes([addr & 0xFF, addr >> 8])
                if r.returncode != 0 or got != want:
                    failures.append("%s INCBIN %s: expected %d valid bytes, rc=%d, got %r\n%s"
                                    % (dialect, operand, len(expected), r.returncode,
                                       None if got is None else got[:40],
                                       r.stdout + r.stderr))
            for operand, needles in invalid:
                for fmt in ("bin", "omf"):
                    count += 1
                    r, got = assemble(operand, args, fmt)
                    log = r.stdout + r.stderr
                    missing = [n for n in needles if n not in log]
                    if r.returncode == 0 or got is not None or missing:
                        failures.append(
                            "%s %s INCBIN %s: expected a hard error, rc=%d, output=%s, missing=%r\n%s"
                            % (dialect, fmt, operand, r.returncode,
                               got is not None, missing, log))

    if failures:
        for f in failures:
            print("FAIL: " + f)
        print("FAIL: incbin_bounds - %d of %d checks" % (len(failures), count))
        return 1
    print("PASS: incbin_bounds - %d checks" % count)
    return 0


if __name__ == "__main__":
    sys.exit(main())
