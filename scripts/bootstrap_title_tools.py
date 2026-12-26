#!/usr/bin/env python3
"""
Bootstrap postprocess/deep-dive tools for archaeology titles.

Creates tools/postprocess.py and tools/deep_dive.py when missing or stubbed.
Does not overwrite custom scripts unless they are marked as stubs.
"""

from __future__ import annotations

import argparse
from pathlib import Path


def is_stub(path: Path, marker: str) -> bool:
    try:
        text = path.read_text(encoding="utf-8", errors="replace")
    except OSError:
        return False
    return marker in text


def write_postprocess(path: Path) -> None:
    lines = [
        "#!/usr/bin/env python3",
        '"""Title-specific postprocess runner."""',
        "",
        "from pathlib import Path",
        "import sys",
        "",
        "def main():",
        "    repo_root = Path(__file__).resolve().parents[5]",
        "    sys.path.insert(0, str(repo_root))",
        "    from misc.title_postprocess import run_postprocess",
        "    title_dir = Path(__file__).resolve().parents[1]",
        "    return run_postprocess(title_dir)",
        "",
        "if __name__ == '__main__':",
        "    raise SystemExit(main())",
    ]
    path.write_text("\n".join(lines), encoding="utf-8", errors="replace")


def write_deep_dive(path: Path) -> None:
    lines = [
        "#!/usr/bin/env python3",
        '"""Run deep dive analysis for this title."""',
        "",
        "from pathlib import Path",
        "import sys",
        "",
        "def main():",
        "    repo_root = Path(__file__).resolve().parents[5]",
        "    sys.path.insert(0, str(repo_root))",
        "    from misc.title_deep_dive import run_deep_dive",
        "    title_dir = Path(__file__).resolve().parents[1]",
        "    return run_deep_dive(title_dir)",
        "",
        "if __name__ == '__main__':",
        "    raise SystemExit(main())",
    ]
    path.write_text("\n".join(lines), encoding="utf-8", errors="replace")


def write_module_split(path: Path) -> None:
    lines = [
        "#!/usr/bin/env python3",
        '"""Run module split for this title."""',
        "",
        "from pathlib import Path",
        "import sys",
        "",
        "def main():",
        "    repo_root = Path(__file__).resolve().parents[5]",
        "    sys.path.insert(0, str(repo_root))",
        "    from misc.title_module_split import run_module_split",
        "    title_dir = Path(__file__).resolve().parents[1]",
        "    run_module_split(title_dir)",
        "    return 0",
        "",
        "if __name__ == '__main__':",
        "    raise SystemExit(main())",
    ]
    path.write_text("\n".join(lines), encoding="utf-8", errors="replace")


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--root", default="archaeology/games/rpg", help="Title root to scan")
    args = parser.parse_args()

    root = Path(args.root)
    if not root.exists():
        print(f"Missing root: {root}")
        return 1

    updated = 0
    for title_dir in sorted(p for p in root.iterdir() if p.is_dir()):
        readme = title_dir / "README.md"
        if not readme.exists():
            continue
        tools_dir = title_dir / "tools"
        tools_dir.mkdir(parents=True, exist_ok=True)

        postprocess_path = tools_dir / "postprocess.py"
        if (not postprocess_path.exists()) or is_stub(postprocess_path, "POSTPROCESS_STUB = True"):
            write_postprocess(postprocess_path)
            updated += 1

        deep_path = tools_dir / "deep_dive.py"
        if not deep_path.exists():
            write_deep_dive(deep_path)
            updated += 1

        module_path = tools_dir / "module_split.py"
        if not module_path.exists():
            write_module_split(module_path)
            updated += 1

    print(f"Updated tools in {updated} locations under {root}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
