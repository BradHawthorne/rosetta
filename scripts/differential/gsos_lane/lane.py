#!/usr/bin/env python3
"""Shared GS/OS disk lane for LOOPX-06.

A spec longer than 511 bytes is refused before any guest is launched.
The fork used to drop that tail and still print ALL PASS (LOOPA-07).
The fork now keeps the tail. This lane still refuses an oversize spec
so a later truncation cannot look like a pass.
"""
from __future__ import annotations

import hashlib
import os
import shutil
import subprocess
from pathlib import Path

SPEC_LIMIT = 511


def sha256_file(path: Path) -> str:
    digest = hashlib.sha256()
    with path.open("rb") as handle:
        for chunk in iter(lambda: handle.read(1 << 16), b""):
            digest.update(chunk)
    return digest.hexdigest()


def clause(addr: int, value: int) -> str:
    return "peek:%06X==$%02X" % (addr, value)


def pack_specs(clauses: list[str], limit: int = SPEC_LIMIT) -> list[str]:
    """Join clauses with ';' into specs that each fit in `limit` bytes."""
    groups: list[str] = []
    current: list[str] = []
    size = 0
    for item in clauses:
        extra = len(item) if not current else len(item) + 1
        if extra > limit:
            raise SystemExit("refused: one assert clause is %d bytes" % len(item))
        if size + extra > limit:
            groups.append(";".join(current))
            current = [item]
            size = len(item)
        else:
            current.append(item)
            size += extra
    if current:
        groups.append(";".join(current))
    return groups


def refuse_oversize(spec: str, limit: int = SPEC_LIMIT) -> None:
    if len(spec) > limit:
        raise SystemExit(
            "refused: assert spec is %d bytes (limit %d); not launched" % (len(spec), limit)
        )


def self_check_oversize() -> None:
    """Negative control (e): an oversize spec is refused with no launch."""
    planted = "peek:E11E00==$00;" * 40
    if len(planted) <= SPEC_LIMIT:
        raise SystemExit("self-check planted a short spec")
    try:
        refuse_oversize(planted)
    except SystemExit as error:
        text = str(error)
        if "not launched" not in text:
            raise
        return
    raise SystemExit("oversize spec was not refused")


def run_tool(argv: list[str], env: dict | None = None) -> None:
    result = subprocess.run([str(a) for a in argv], capture_output=True, text=True, env=env)
    if result.returncode != 0:
        detail = (result.stderr or result.stdout or "").strip()
        raise RuntimeError("%s rc=%s: %s" % (argv[0], result.returncode, detail[-1500:]))


PIN_EPOCH = "1700000000"


def install_start(diskiigs: Path, finder: Path, s16: Path, image: Path,
                  epoch: str = PIN_EPOCH) -> None:
    shutil.copyfile(finder, image)
    env = dict(os.environ)
    env["SOURCE_DATE_EPOCH"] = epoch
    run_tool([diskiigs, "delete", image, "SYSTEM/START"], env)
    run_tool([diskiigs, "add", image, s16, "SYSTEM/START", "B3", "0000"], env)


def copy_emulator(exe: Path, dest: Path) -> Path:
    if dest.exists():
        shutil.rmtree(dest)
    dest.mkdir(parents=True)
    shutil.copy2(exe, dest)
    for dll in exe.parent.glob("*.dll"):
        shutil.copy2(dll, dest)
    resources = exe.parent / "resources"
    if resources.is_dir():
        shutil.copytree(resources, dest / "resources")
    return dest / exe.name


def gsdiag_fields(text: str) -> tuple[str, ...]:
    """hash, cycles, insns, stores and run id from the GSDIAG line, or ()."""
    import re
    line = next((ln for ln in text.splitlines() if "GSDIAG:" in ln), "")
    found = tuple(
        (re.search(r"\b%s=(\S+)" % key, line) or [None, None])[1]
        for key in ("hash", "cycles", "insns", "stores", "run")
    )
    return found if all(found) else ()


def assert_summary(text: str) -> tuple[int, str] | None:
    import re
    match = re.search(r"IIGS ASSERT: (\d+) checks -> (\S+)", text)
    if not match:
        return None
    return int(match.group(1)), match.group(2)
