#!/usr/bin/env python3
"""
archaeology_validate.py - Batch validation runner for archaeology pipeline.

Scans disk image archives, maintains a manifest, and runs bounded batches
through misc/archaeology.py. Defaults to preferring RPG titles first.
"""

import argparse
import json
import os
import sys
import time
from datetime import datetime
from pathlib import Path
import subprocess

DEFAULT_ROOT = "disk_archive"
REPO_ROOT = Path(__file__).resolve().parent.parent
VALIDATION_ROOT = REPO_ROOT / "archaeology" / "_validation"
MANIFEST_PATH = VALIDATION_ROOT / "manifest.json"
REGISTRY_PATH = REPO_ROOT / "archaeology" / "_registry.json"
ARCHAEOLOGY_SCRIPT = REPO_ROOT / "misc" / "archaeology.py"

DISK_EXTS = {".dsk", ".po", ".do", ".2mg", ".2img", ".woz", ".nib", ".img", ".hdv"}


def load_json(path, default):
    try:
        return json.loads(Path(path).read_text())
    except (OSError, json.JSONDecodeError):
        return default


def save_json(path, data):
    Path(path).parent.mkdir(parents=True, exist_ok=True)
    Path(path).write_text(json.dumps(data, indent=2))


def normalize_path(p):
    return str(Path(p).resolve()).lower()


def load_registry_paths():
    reg = load_json(REGISTRY_PATH, {"hashes": {}})
    paths = {}
    for h, entry in reg.get("hashes", {}).items():
        src = entry.get("source_path")
        if src:
            paths[normalize_path(src)] = entry
    return paths


def infer_source(rel_parts):
    return rel_parts[0] if rel_parts else ""


def infer_category_hint(rel_parts):
    # Look for "images/<category...>" pattern (Asimov-style)
    lowered = [p.lower() for p in rel_parts]
    if "images" in lowered:
        idx = lowered.index("images")
        if idx + 1 < len(lowered):
            cat_parts = []
            for p in lowered[idx + 1:]:
                if p.endswith((".dsk", ".po", ".2mg", ".2img", ".woz", ".nib", ".img", ".hdv", ".do")):
                    break
                cat_parts.append(p)
            if cat_parts:
                return "/".join(cat_parts)
    # Fallback: detect "games/<subcat>" in path
    for i, part in enumerate(lowered):
        if part == "games" and i + 1 < len(lowered):
            return f"games/{lowered[i + 1]}"
    return ""


def is_rpg_path(rel_parts):
    for part in rel_parts:
        if part.lower() == "rpg":
            return True
    joined = "/".join(rel_parts).lower()
    return "/rpg/" in f"/{joined}/"


def scan_archive(root, manifest):
    root = Path(root).resolve()
    if not root.exists():
        raise FileNotFoundError(f"Archive root not found: {root}")

    existing = {normalize_path(item["path"]): item for item in manifest.get("disk_images", [])}
    registry_paths = load_registry_paths()

    disk_images = []
    for dirpath, _, filenames in os.walk(root):
        for fname in filenames:
            ext = Path(fname).suffix.lower()
            if ext not in DISK_EXTS:
                continue
            full_path = Path(dirpath) / fname
            rel_path = full_path.relative_to(root)
            rel_parts = list(rel_path.parts)
            key = normalize_path(full_path)

            prev = existing.get(key, {})
            source = infer_source(rel_parts)
            category_hint = infer_category_hint(rel_parts)
            rpg = is_rpg_path(rel_parts)

            info = {
                "path": str(full_path),
                "rel_path": str(rel_path),
                "size": full_path.stat().st_size,
                "ext": ext,
                "source": source,
                "category_hint": category_hint,
                "rpg": rpg,
                "registered": key in registry_paths,
                "last_run": prev.get("last_run"),
                "last_status": prev.get("last_status"),
                "last_error": prev.get("last_error"),
            }
            disk_images.append(info)

    manifest["root"] = str(root)
    manifest["generated"] = datetime.now().strftime("%Y-%m-%d")
    manifest["disk_images"] = disk_images
    return manifest


def select_items(manifest, args):
    items = list(manifest.get("disk_images", []))
    if args.source:
        items = [i for i in items if i.get("source", "").lower() == args.source.lower()]
    if args.rpg_only:
        items = [i for i in items if i.get("rpg")]
    if not args.include_registered:
        items = [i for i in items if not i.get("registered")]

    if args.diverse:
        return select_diverse(items, args)

    if args.prefer_rpg:
        items.sort(key=lambda i: (not i.get("rpg", False), i.get("rel_path", "")))
    else:
        items.sort(key=lambda i: i.get("rel_path", ""))

    if args.limit and args.limit > 0:
        items = items[:args.limit]
    return items


def category_bucket(item):
    hint = (item.get("category_hint") or "").strip("/").lower()
    if not hint:
        return "unknown"
    parts = hint.split("/")
    if parts[0] == "games" and len(parts) >= 2:
        return f"games/{parts[1]}"
    return parts[0]


def select_diverse(items, args):
    # Group by (source, category bucket, extension) for cross-sample coverage
    groups = {}
    for item in items:
        key = (item.get("source", ""), category_bucket(item), item.get("ext", ""))
        groups.setdefault(key, []).append(item)

    # Sort each group deterministically
    for key in groups:
        groups[key].sort(key=lambda i: i.get("rel_path", ""))

    # Order groups; optionally prefer RPG buckets but still include all others
    group_keys = list(groups.keys())
    if args.prefer_rpg:
        group_keys.sort(key=lambda k: ("games/rpg" not in k[1], k))
    else:
        group_keys.sort()

    selected = []
    group_index = 0
    while group_keys:
        key = group_keys[group_index % len(group_keys)]
        if groups[key]:
            selected.append(groups[key].pop(0))
            if args.limit and len(selected) >= args.limit:
                break
        # Drop empty groups
        if not groups[key]:
            group_keys.remove(key)
            if not group_keys:
                break
            group_index = group_index % len(group_keys)
            continue
        group_index += 1

    return selected


def run_batch(items, args, manifest):
    if not ARCHAEOLOGY_SCRIPT.exists():
        raise FileNotFoundError(f"Missing archaeology pipeline: {ARCHAEOLOGY_SCRIPT}")

    run_id = datetime.now().strftime("%Y%m%d_%H%M%S")
    run_dir = VALIDATION_ROOT / "runs" / run_id
    run_dir.mkdir(parents=True, exist_ok=True)
    log_path = run_dir / "run.log"
    summary_path = run_dir / "run.json"

    summary = {
        "run_id": run_id,
        "started": datetime.now().isoformat(timespec="seconds"),
        "root": manifest.get("root"),
        "count": len(items),
        "catalog_only": args.catalog_only,
        "items": [],
    }

    with log_path.open("w", encoding="utf-8") as log_fp:
        for idx, item in enumerate(items, 1):
            disk_path = item["path"]
            cmd = [sys.executable, str(ARCHAEOLOGY_SCRIPT), disk_path]
            if args.catalog_only:
                cmd.append("--catalog")
            if args.force:
                cmd.append("--force")
            if args.skip_disasm:
                cmd.append("--skip-disasm")
            if args.skip_recover:
                cmd.append("--skip-recover")
            if args.skip_postprocess:
                cmd.append("--skip-postprocess")

            log_fp.write(f"{'='*72}\n")
            log_fp.write(f"[{idx}/{len(items)}] {disk_path}\n")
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
                log_fp.write("\n--- STDERR ---\n")
                log_fp.write(result.stderr)
            log_fp.write("\n")
            log_fp.flush()

            item["last_run"] = datetime.now().isoformat(timespec="seconds")
            item["last_status"] = status
            item["last_error"] = err_line

            summary["items"].append({
                "path": disk_path,
                "status": status,
                "seconds": round(duration, 2),
                "error": err_line,
            })

    summary["finished"] = datetime.now().isoformat(timespec="seconds")
    summary["ok_count"] = sum(1 for it in summary["items"] if it.get("status") == "ok")
    summary["fail_count"] = sum(1 for it in summary["items"] if it.get("status") != "ok")
    save_json(summary_path, summary)
    return summary


def main():
    parser = argparse.ArgumentParser(
        description="Batch validation runner for Rosetta archaeology pipeline"
    )
    parser.add_argument("--root", default=DEFAULT_ROOT, help="Archive root to scan")
    parser.add_argument("--scan-only", action="store_true", help="Scan and update manifest only")
    parser.add_argument("--run", action="store_true", help="Run batch validation")
    parser.add_argument("--catalog-only", action="store_true", help="Use --catalog in archaeology.py")
    parser.add_argument("--skip-disasm", action="store_true", help="Skip disassembly in archaeology.py")
    parser.add_argument("--skip-recover", action="store_true", help="Skip recovery scripts")
    parser.add_argument("--skip-postprocess", action="store_true", help="Skip postprocess scripts")
    parser.add_argument("--limit", type=int, default=0, help="Max number of disks to run")
    parser.add_argument("--source", help="Filter by top-level source directory")
    parser.add_argument("--rpg-only", action="store_true", help="Only select RPG titles")
    parser.add_argument("--diverse", action="store_true",
                        help="Select a diverse cross-sample (source/category/format round-robin)")
    parser.add_argument("--prefer-rpg", action="store_true", default=True, help="Prefer RPG titles first")
    parser.add_argument("--no-prefer-rpg", dest="prefer_rpg", action="store_false",
                        help="Disable RPG preference ordering")
    parser.add_argument("--include-registered", action="store_true",
                        help="Include disks already in archaeology/_registry.json")
    parser.add_argument("--force", action="store_true", help="Pass --force to archaeology.py")
    parser.add_argument("--dry-run", action="store_true", help="Print selection only, no execution")

    args = parser.parse_args()

    if not args.scan_only and not args.run:
        args.scan_only = True

    manifest = load_json(MANIFEST_PATH, {
        "root": str(DEFAULT_ROOT),
        "generated": datetime.now().strftime("%Y-%m-%d"),
        "disk_images": [],
    })

    if args.scan_only or args.run:
        manifest = scan_archive(args.root, manifest)
        save_json(MANIFEST_PATH, manifest)

    if args.run:
        items = select_items(manifest, args)
        if args.dry_run:
            for item in items:
                print(item["rel_path"])
            return 0
        summary = run_batch(items, args, manifest)
        save_json(MANIFEST_PATH, manifest)
        fail_count = int(summary.get("fail_count", 0))
        ok_count = int(summary.get("ok_count", 0))
        print(f"Batch summary: {ok_count} ok, {fail_count} failed")
        if fail_count > 0:
            return 1

    return 0


if __name__ == "__main__":
    raise SystemExit(main())
