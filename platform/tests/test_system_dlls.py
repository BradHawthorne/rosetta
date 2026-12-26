#!/usr/bin/env python3
r"""Ledger BLD-05: every Rosetta binary built on Windows imports system DLLs only.

usage: test_system_dlls.py <build>/rosetta_binaries_<config>.txt

The list is written at configure time (top CMakeLists.txt): one line per
executable or shared-library target, "name<TAB>path".  Each file's import and
delay-load tables are read straight from the PE headers (nothing is launched).
A DLL is a system DLL if %SystemRoot%\System32 has it, or if it is an API set
(api-ms-*, ext-ms-*).

Why: deasmiigs once linked MSYS2's libcurl-4.dll.  Wherever ucrt64\bin was not
on PATH it could not start, and each launch put a modal "libcurl-4.dll was not
found" box on the desktop -- 200 in one test run on 17 Nov 2026.  A Rosetta
tool must start on a machine that has only Windows.

Exit 0 pass, 1 fail, 77 skip (not Windows).
"""
import os
import struct
import sys
from pathlib import Path

# Deliberate exceptions, each with its reason.
EXPECTED_NON_SYSTEM = {
    # TST-24 fixture: imports its own DLL so platform_test_launcher can make
    # the loader fail on purpose.
    "rosetta_testlaunch_fixture": {"rosetta_testlaunch_fixture_dll.dll",
                                   "librosetta_testlaunch_fixture_dll.dll"},
}


def pe_imports(path):
    """Names of the DLLs in the import and delay-load tables of a PE file."""
    data = Path(path).read_bytes()
    if data[:2] != b"MZ":
        raise ValueError("not an MZ file")
    pe = struct.unpack_from("<I", data, 0x3C)[0]
    if data[pe:pe + 4] != b"PE\0\0":
        raise ValueError("no PE signature")
    nsect, = struct.unpack_from("<H", data, pe + 6)
    optsize, = struct.unpack_from("<H", data, pe + 20)
    opt = pe + 24
    magic, = struct.unpack_from("<H", data, opt)
    ddir = opt + (112 if magic == 0x20B else 96)
    ndirs, = struct.unpack_from("<I", data, ddir - 4)
    sections = []
    for k in range(nsect):
        off = opt + optsize + 40 * k
        vsize, va, rawsize, rawptr = struct.unpack_from("<IIII", data, off + 8)
        sections.append((va, max(vsize, rawsize), rawptr))

    def at(rva):
        for va, size, raw in sections:
            if va <= rva < va + size:
                return raw + rva - va
        raise ValueError(f"RVA {rva:#x} outside every section")

    def cstr(rva):
        o = at(rva)
        return data[o:data.index(b"\0", o)].decode("ascii", "replace")

    names = []
    for index, entry_size, name_field in ((1, 20, 12), (13, 32, 4)):
        if index >= ndirs:
            continue
        rva, size = struct.unpack_from("<II", data, ddir + 8 * index)
        if not rva or not size:
            continue
        o = at(rva)
        while True:
            entry = data[o:o + entry_size]
            if len(entry) < entry_size or not any(entry):
                break
            name_rva, = struct.unpack_from("<I", entry, name_field)
            if name_rva:
                names.append(cstr(name_rva))
            o += entry_size
    return names


def main():
    if os.name != "nt":
        print("SKIP: Windows only")
        return 77
    if len(sys.argv) != 2:
        print(__doc__)
        return 2
    system32 = Path(os.environ.get("SystemRoot", r"C:\Windows")) / "System32"
    system = {p.name.lower() for p in system32.iterdir() if p.suffix.lower() == ".dll"}
    rows = [line.split("\t", 1) for line in
            Path(sys.argv[1]).read_text(encoding="utf-8").splitlines() if line.strip()]
    checked = missing = 0
    failures = []
    for name, path in rows:
        if not Path(path).is_file():
            missing += 1          # not built (EXCLUDE_FROM_ALL); nothing to load
            continue
        checked += 1
        allowed = EXPECTED_NON_SYSTEM.get(name, set())
        for dll in pe_imports(path):
            low = dll.lower()
            if low in system or low.startswith(("api-ms-", "ext-ms-")) or low in allowed:
                continue
            failures.append(f"{name}: imports {dll} ({path})")
    for f in failures:
        print("FAIL:", f)
    print(f"{checked} binaries checked, {missing} not built, {len(failures)} non-system imports")
    if checked == 0:
        print("FAIL: no binary was checked")
        return 1
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())