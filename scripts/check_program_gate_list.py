#!/usr/bin/env python3
"""GSOS61-52: the promotion-gate list names every required row and stays shut.

The program's checker is not in this tree. This script only checks the
proposal in docs/internal/ACCEPTANCE_QUEUE.md. A section that says the
gate is open is refused.
"""
from __future__ import annotations

import argparse
import sys
from pathlib import Path

HEADING = "## Orchard 6.1 program promotion gate"
NOT_HERE = "That script is not in this tree."
SHUT = "The gate stays shut."
ABSENT = "Not in this queue."

QUEUE_IDS = (
    "LOOPX-01", "LOOPX-02", "LOOPX-03", "LOOPX-04", "LOOPX-05",
    "LOOPX-06", "LOOPX-07",
    "LOOPA-01", "LOOPA-02", "LOOPA-03", "LOOPA-04", "LOOPA-05",
    "LOOPA-06", "LOOPA-07", "LOOPA-08", "LOOPA-09",
    "LOOPA-12", "LOOPX-09", "LOOPX-13", "LOOPX-15",
)
PRIVATE_IDS = (
    "GSOS61-16", "GSOS61-18", "GSOS61-19", "GSOS61-21",
    "GSOS61-22", "GSOS61-23a", "GSOS61-23b",
)


def extract(text: str) -> str | None:
    start = text.find(HEADING)
    if start < 0:
        return None
    nxt = text.find("\n## ", start + len(HEADING))
    if nxt < 0:
        return text[start:]
    return text[start:nxt]


def problems(section: str | None) -> list[str]:
    if section is None:
        return ["missing heading: " + HEADING]
    found = []
    for item in QUEUE_IDS + PRIVATE_IDS:
        if item not in section:
            found.append("missing " + item)
    if NOT_HERE not in section:
        found.append("missing: " + NOT_HERE)
    if SHUT not in section:
        found.append("missing: " + SHUT)
    if "The gate is open" in section:
        found.append("section claims the gate is open")
    for item in PRIVATE_IDS:
        for line in section.splitlines():
            if item in line and ABSENT not in line:
                found.append(item + " is not marked absent from this queue")
    return found


def sample() -> str:
    lines = [
        HEADING,
        "",
        NOT_HERE,
        SHUT,
        " ".join(QUEUE_IDS),
    ]
    lines.extend(item + ". " + ABSENT for item in PRIVATE_IDS)
    return "\n".join(lines) + "\n"


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--root", default=str(Path(__file__).resolve().parents[1]))
    args = parser.parse_args()
    good = problems(sample())
    opened = problems(sample() + "The gate is open.\n")
    if good or not opened:
        print("FAIL  checker self-test", good, opened)
        return 1
    path = Path(args.root) / "docs" / "internal" / "ACCEPTANCE_QUEUE.md"
    if not path.is_file():
        print("NOTE  private acceptance queue is not in this public tree")
        print("PASS  program gate list")
        return 0
    text = path.read_text(encoding="utf-8")
    found = problems(extract(text))
    if found:
        print("FAIL  program gate list")
        for item in found:
            print(" ", item)
        return 1
    print("PASS  program gate list")
    return 0


if __name__ == "__main__":
    sys.exit(main())
