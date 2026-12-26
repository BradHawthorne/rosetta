#!/usr/bin/env python3
import os
import re
import sys

DOCS_ROOT = os.path.normpath(os.path.join(os.path.dirname(__file__), "..", "docs"))
ORIGINAL_ROOT = os.environ.get(
    "ROSETTA_SOURCE_ROOT", os.path.join(DOCS_ROOT, "source", "original"))
ANNOTATED_ROOT = os.environ.get(
    "ROSETTA_ANNOTATED_ROOT", os.path.join(DOCS_ROOT, "source", "annotated"))
SCAN_ROOTS = [
    os.path.join(DOCS_ROOT, "api"),
    ANNOTATED_ROOT,
    os.path.join(DOCS_ROOT, "rom"),
]

PREFIXES = [
    "A.U.G",
    "BASIC.SYSTEM",
    "Debugger",
    "GS.OS",
    "GSFirmware",
    "GSInfo",
    "GSToolbox",
    "MountImageGS",
    "NuMustang",
    "SD.ODDS.N.Ends",
    "ToolBoxMisc",
]

PATH_RE = re.compile(
    r"(?P<path>(?:"
    + "|".join(re.escape(p) for p in PREFIXES)
    + r")/[A-Za-z0-9._~\\/\\-]+)"
)
SKIP_LINE_PREFIXES = (
    "annotated_601/",
    "annotated_601\\",
    "annotated/",
    "annotated\\",
)


def normalize_token(token: str) -> str:
    token = token.strip("`'\"")
    token = token.rstrip(").,;:]}")
    return token


def strip_wildcards(path: str) -> str:
    wild_positions = [path.find("*"), path.find("?")]
    wild_positions = [p for p in wild_positions if p != -1]
    if not wild_positions:
        return path
    cut = min(wild_positions)
    path = path[:cut]
    return path.rstrip("/\\")


def case_sensitive_exists(root: str, rel_path: str) -> bool:
    rel_path = rel_path.replace("\\", "/")
    parts = [p for p in rel_path.split("/") if p]
    cur = root
    for part in parts:
        try:
            entries = os.listdir(cur)
        except OSError:
            return False
        if part not in entries:
            return False
        cur = os.path.join(cur, part)
    return True


def should_check_path(rel_path: str) -> bool:
    rel_path = rel_path.replace("\\", "/").rstrip("/\\")
    lowered = rel_path.lower()
    if lowered.startswith("annotated_601/") or lowered.startswith("annotated/"):
        return False
    last = rel_path.split("/")[-1] if rel_path else ""
    if not last:
        return False
    _, ext = os.path.splitext(last)
    return bool(ext)


def candidate_roots(rel_path: str):
    rel_path = rel_path.replace("\\", "/").rstrip("/\\")
    last = rel_path.split("/")[-1] if rel_path else ""
    _, ext = os.path.splitext(last)
    if not ext:
        return []
    if ext.lower() == ".md":
        return [ANNOTATED_ROOT]
    return [ORIGINAL_ROOT]


def is_runtime_artifact(rel_path: str) -> bool:
    rel_path = rel_path.replace("\\", "/").rstrip("/")
    if rel_path.startswith("GS.OS/Drivers/") and rel_path.split("/")[-1].lower().endswith(".driver"):
        return True
    if rel_path.startswith("GS.OS/FSTs/") and rel_path.split("/")[-1].lower().endswith(".fst"):
        return True
    return False


def iter_doc_files(root: str):
    if not os.path.isdir(root):
        return
    for dirpath, dirnames, filenames in os.walk(root):
        for name in filenames:
            if name.lower().endswith(".md"):
                yield os.path.join(dirpath, name)


def main() -> int:
    if not os.path.isdir(ORIGINAL_ROOT):
        print(f"ERROR: Source root not found: {ORIGINAL_ROOT}")
        return 2
    if not os.path.isdir(ANNOTATED_ROOT):
        print(f"ERROR: Annotated root not found: {ANNOTATED_ROOT}")
        return 2

    errors = []

    for scan_root in SCAN_ROOTS:
        for path in iter_doc_files(scan_root):
            try:
                with open(path, "r", encoding="utf-8") as f:
                    for idx, line in enumerate(f, start=1):
                        for match in PATH_RE.finditer(line):
                            start = match.start("path")
                            skip = False
                            for prefix in SKIP_LINE_PREFIXES:
                                if start >= len(prefix) and line[start - len(prefix) : start] == prefix:
                                    skip = True
                                    break
                            if skip:
                                continue
                            raw = normalize_token(match.group("path"))
                            rel = strip_wildcards(raw)
                            if not rel:
                                continue
                            if is_runtime_artifact(rel):
                                continue
                            if not should_check_path(rel):
                                continue
                            roots = candidate_roots(rel)
                            if not roots:
                                continue
                            if not any(case_sensitive_exists(root, rel) for root in roots):
                                errors.append((path, idx, raw))
            except OSError:
                continue

    if errors:
        print("Doc path lint failed. Invalid or case-mismatched references:")
        for file_path, line_no, ref in errors:
            rel_path = os.path.relpath(file_path, os.getcwd())
            print(f"  {rel_path}:{line_no}: {ref}")
        return 1

    print("Doc path lint passed.")
    return 0


if __name__ == "__main__":
    sys.exit(main())
