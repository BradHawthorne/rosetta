"""--verify must reject a partially parsed load file, even after a valid segment."""
import argparse
from pathlib import Path
import struct
import subprocess
import tempfile


def load_file():
    header = bytearray(48)
    struct.pack_into("<I", header, 8, 4)  # LENGTH
    header[14:16] = bytes((4, 2))  # NUMLEN, VERSION
    struct.pack_into("<I", header, 16, 65536)  # BANKSIZE
    struct.pack_into("<H", header, 34, 1)  # SEGNUM
    struct.pack_into("<HH", header, 40, 48, 60)  # DISPNAME, DISPDATA
    result = header + b" " * 10 + b"\x01A" + b"\x04\x01\x02\x03\x04\x00"
    struct.pack_into("<I", result, 0, len(result))
    return result


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--linkiigs", required=True)
    args = parser.parse_args()
    valid = load_file()
    cases = [
        ("valid", valid, True),
        ("trailing_garbage", valid + b"garbage", False),
        ("truncated_next_header", valid + valid[:40], False),
        ("truncated_next_body", valid + valid[:-2], False),
    ]
    failed = 0
    with tempfile.TemporaryDirectory(prefix="link-verify-") as td:
        for name, content, accepted in cases:
            path = Path(td) / (name + ".omf")
            path.write_bytes(content)
            result = subprocess.run([args.linkiigs, "--verify", str(path)],
                                    capture_output=True, text=True, timeout=30)
            output = result.stdout + result.stderr
            ok = ((result.returncode == 0 and "OMFCHECK PASS" in output) if accepted
                  else (result.returncode == 1 and "OMFCHECK FAIL" in output
                        and "OMFCHECK PASS" not in output))
            print(f"{'PASS' if ok else 'FAIL'} {name}")
            if not ok:
                failed += 1
                print(output)
    return 1 if failed else 0


if __name__ == "__main__":
    raise SystemExit(main())
