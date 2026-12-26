#!/usr/bin/env python3
"""Typed DC strings preserve characters and reject malformed source.

ORCA Asm65816 FSntx.asm SWORD/SWORD2 defines doubled source delimiters
as one character. Expected bytes below are independent of Rosetta's reader.
"""
from pathlib import Path
import argparse
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[3]
sys.path.insert(0, str(ROOT / "scripts"))
from corpus_roundtrip import segment_code

CASES = {
    "single": (b" DC C'O''K'\n", b"O'K"),
    "double": (b' DC C"O""K"\n', b'O"K'),
    "empty_fields": (b" DC C'',S'',I1'$ee'\n", bytes.fromhex("00ee")),
    "comma": (b" DC C'A,B',I1'$ee'\n", b"A,B\xee"),
    "quote_semicolon": (b" DC C'A'';B',I1'$ee'\n", b"A';B\xee"),
    "escaped_closing": (b" DC C'O''',I1'$ee'\n", b"O'\xee"),
    "pascal": (b" DC S'O''K',I1'$ee'\n", b"\x03O'K\xee"),
    "high_ascii": (b" DC C'\x80\xff',S'\x80\xff'\n", bytes.fromhex("80ff0280ff")),
    "raw_backslash": (b" DC C'\\n'\n", bytes.fromhex("5c6e")),
    "C255": (b" DC C'" + b"Q" * 255 + b"',I1'$ee'\n", b"Q" * 255 + b"\xee"),
    "C256": (b" DC C'" + b"Q" * 256 + b"',I1'$ee'\n", b"Q" * 256 + b"\xee"),
    "S255": (b" DC S'" + b"Q" * 255 + b"',I1'$ee'\n", b"\xff" + b"Q" * 255 + b"\xee"),
    "S256_refusal": (b" DC S'" + b"Q" * 256 + b"'\n", None),
    "unterminated_C": (b" DC C'O\n", None),
    "unterminated_S": (b" DC S'O\n", None),
    "unterminated_double": (b' DC C"O\n', None),
    "doubled_without_close": (b" DC C'O''\n", None),
    "bare_string": (b" DC 'O''K',I1'$ee'\n", b"O'K\xee"),
    # ORCA FSntx TYPES/ADDRS: A is SDCAD, an address constant, not a string (ledger ASM-210).
    "A_address": (b" DC A'$1234',I1'$ee'\n", bytes.fromhex("3412ee")),
    "escaped_S255": (b" DC S'" + b"''" * 255 + b"',I1'$ee'\n", b"\xff" + b"'" * 255 + b"\xee"),
}


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--asmiigs", type=Path, required=True)
    args = parser.parse_args()
    failures, checks = [], 0
    with tempfile.TemporaryDirectory(prefix="rosetta-typed-strings-") as td:
        work = Path(td)
        for name, (body, expected) in CASES.items():
            src = work / (name + ".s")
            src.write_bytes(b"Probe PROC\n" + body + b" ENDP\n")
            for fmt in ("bin", "omf"):
                for strict in (False, True):
                    label = f"{name}/{fmt}/strict={strict}"
                    output = work / f"{name}-{strict}.{fmt}"
                    command = [str(args.asmiigs.resolve()), str(src), "--format", fmt,
                               "-o", str(output)]
                    if strict:
                        command.append("--strict-symbols")
                    run = subprocess.run(command, capture_output=True, text=True,
                                         errors="replace", timeout=30)
                    checks += 1
                    if expected is None:
                        diagnostic = "255" if name == "S256_refusal" else "unterminated"
                        passed = (run.returncode != 0 and not output.exists()
                                  and diagnostic in run.stderr.lower())
                        actual = f"exit={run.returncode}, output={output.exists()}"
                    else:
                        data = None
                        if output.exists():
                            if fmt == "bin":
                                data = output.read_bytes()
                            else:
                                segments = segment_code(str(output))
                                if segments is not None:
                                    data = b"".join(chunk for _, chunk in segments)
                        passed = run.returncode == 0 and data == expected
                        actual = data.hex() if data is not None else "missing/unreadable output"
                    if not passed:
                        failures.append(f"{label}: {actual}; {run.stderr.strip()[:250]}")
    for failure in failures:
        print("FAIL", failure)
    print(f"Typed DC strings: {checks - len(failures)}/{checks} pass")
    return bool(failures)


if __name__ == "__main__":
    raise SystemExit(main())
