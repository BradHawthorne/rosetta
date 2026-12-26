#!/usr/bin/env python3
"""
Run postprocess tools across archaeology titles.
"""

from __future__ import annotations

import argparse
import json
import subprocess
import time
from datetime import datetime
from pathlib import Path


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--root", default="archaeology/games/rpg", help="Root title directory")
    parser.add_argument("--limit", type=int, default=0, help="Max titles to process")
    parser.add_argument("--filter", default="", help="Substring filter for title name")
    parser.add_argument("--dry-run", action="store_true")
    args = parser.parse_args()

    root = Path(args.root)
    if not root.exists():
        print(f"Missing root: {root}")
        return 1

    run_id = datetime.now().strftime("%Y%m%d_%H%M%S")
    run_dir = Path("archaeology/_validation/postprocess_runs") / run_id
    run_dir.mkdir(parents=True, exist_ok=True)
    log_path = run_dir / "run.log"
    summary_path = run_dir / "run.json"

    titles = [p for p in root.iterdir() if p.is_dir()]
    titles = [t for t in titles if (t / "README.md").exists()]
    if args.filter:
        titles = [t for t in titles if args.filter.lower() in t.name.lower()]
    titles = sorted(titles, key=lambda p: p.name.lower())
    if args.limit:
        titles = titles[: args.limit]

    summary = {
        "run_id": run_id,
        "started": datetime.now().isoformat(timespec="seconds"),
        "root": str(root),
        "count": len(titles),
        "items": [],
    }

    with log_path.open("w", encoding="utf-8") as log_fp:
        for idx, title in enumerate(titles, 1):
            script = title / "tools" / "postprocess.py"
            if not script.exists():
                status = "missing"
                summary["items"].append({"title": title.name, "status": status})
                log_fp.write(f"[{idx}/{len(titles)}] {title.name}: missing postprocess.py\n")
                continue

            cmd = ["python", str(script)]
            if args.dry_run:
                log_fp.write(f"[{idx}/{len(titles)}] {title.name}: {' '.join(cmd)}\n")
                continue

            log_fp.write(f"{'='*72}\n")
            log_fp.write(f"[{idx}/{len(titles)}] {title.name}\n")
            log_fp.write(f"CMD: {' '.join(cmd)}\n")
            log_fp.flush()

            start = time.time()
            result = subprocess.run(cmd, capture_output=True, text=True)
            duration = time.time() - start

            status = "ok" if result.returncode == 0 else "fail"
            err_line = ""
            if result.returncode != 0:
                err_line = result.stderr.strip().splitlines()[0] if result.stderr.strip() else "unknown error"

            log_fp.write(result.stdout)
            if result.stderr:
                log_fp.write("\n--- stderr ---\n")
                log_fp.write(result.stderr)

            summary["items"].append(
                {
                    "title": title.name,
                    "status": status,
                    "seconds": round(duration, 2),
                    "error": err_line,
                }
            )

    summary_path.write_text(json.dumps(summary, indent=2), encoding="utf-8", errors="replace")
    print(f"Postprocess run complete: {summary_path}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
