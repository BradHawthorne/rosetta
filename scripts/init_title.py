#!/usr/bin/env python3
"""Initialize a new archaeology title project.

Creates the standard directory structure and populates template files
for a new Apple II software archaeology project.

Usage:
    python scripts/init_title.py "ABM" "Muse Software" 1980 \\
        --category action --platform "Apple II" \\
        --disk-image path/to/abm.dsk

Directory structure created:
    archaeology/games/<category>/<TITLE> (<PUBLISHER> <YEAR>)/
        README.md           (from template, variables substituted)
        notes.md            (from template)
        disk_catalog.txt    (populated if --disk-image provided)
        analysis/
        basic/
        disassembly/
        extracted/
        graphics/
            MANIFEST.md     (empty skeleton)
        tools/
            README.md
"""

import argparse
import hashlib
import json
import os
import subprocess
import sys
from pathlib import Path


# ---------------------------------------------------------------------------
# Constants
# ---------------------------------------------------------------------------

SCRIPT_DIR = Path(__file__).resolve().parent
PROJECT_ROOT = SCRIPT_DIR.parent
TEMPLATE_DIR = PROJECT_ROOT / "templates" / "archaeology"
ARCHAEOLOGY_DIR = PROJECT_ROOT / "archaeology"
REGISTRY_PATH = ARCHAEOLOGY_DIR / "_registry.json"

# Subdirectories to create inside the title folder
SUBDIRS = [
    "analysis",
    "basic",
    "disassembly",
    "extracted",
    "graphics",
    "tools",
]

# cp2 tool (found on PATH by default; override with --cp2)
DEFAULT_CP2 = "cp2.exe"


# ---------------------------------------------------------------------------
# Template handling
# ---------------------------------------------------------------------------

def load_template(name: str) -> str:
    """Load a template file from the templates/archaeology/ directory."""
    path = TEMPLATE_DIR / name
    if not path.exists():
        print(f"ERROR: Template not found: {path}", file=sys.stderr)
        sys.exit(1)
    return path.read_text(encoding="utf-8")


def substitute(template: str, variables: dict) -> str:
    """Replace {{KEY}} placeholders in template with variable values."""
    result = template
    for key, value in variables.items():
        result = result.replace("{{" + key + "}}", str(value))
    return result


# ---------------------------------------------------------------------------
# Disk image handling
# ---------------------------------------------------------------------------

def sha256_file(path: Path) -> str:
    """Compute SHA-256 hash of a file."""
    h = hashlib.sha256()
    with open(path, "rb") as f:
        while True:
            chunk = f.read(65536)
            if not chunk:
                break
            h.update(chunk)
    return h.hexdigest()


def run_cp2_catalog(disk_image: Path, cp2_path: str) -> str:
    """Run cp2 catalog on a disk image and return the output text."""
    cmd = [cp2_path, "catalog", "--wide", str(disk_image)]
    try:
        result = subprocess.run(
            cmd,
            capture_output=True,
            text=True,
            timeout=30,
        )
        if result.returncode != 0:
            stderr = result.stderr.strip()
            if stderr:
                print(f"  Warning: cp2 catalog returned errors: {stderr}")
            # Still return stdout -- cp2 sometimes warns but still outputs
            if result.stdout.strip():
                return result.stdout
            return f"# cp2 catalog failed (exit code {result.returncode})\n# {stderr}\n"
        return result.stdout
    except FileNotFoundError:
        return f"# cp2 not found at: {cp2_path}\n# Install cp2 or specify --cp2 path\n"
    except subprocess.TimeoutExpired:
        return "# cp2 catalog timed out after 30 seconds\n"


def detect_disk_format(catalog_text: str) -> str:
    """Attempt to detect the disk format from cp2 catalog output."""
    lower = catalog_text.lower()
    if "dos 3.3" in lower:
        return "DOS 3.3"
    if "prodos" in lower:
        return "ProDOS"
    if "pascal" in lower:
        return "Pascal"
    if "hfs" in lower:
        return "HFS"
    if "cpm" in lower:
        return "CP/M"
    return "Unknown"


def find_basic_files(extracted_dir: Path) -> list:
    """Find files that look like Applesoft BASIC programs in extracted/."""
    basic_files = []
    if not extracted_dir.exists():
        return basic_files
    for f in extracted_dir.iterdir():
        if not f.is_file():
            continue
        name = f.name
        # ProDOS type codes: fc = Applesoft BASIC, fa = Integer BASIC
        if "#fc" in name.lower() or "#fa" in name.lower():
            basic_files.append(f)
        # Also check common BASIC file extensions and names
        elif name.lower().endswith(".bas"):
            basic_files.append(f)
    return basic_files


def extract_files_cp2(disk_image: Path, extracted_dir: Path, cp2_path: str) -> bool:
    """Extract all files from a disk image using cp2."""
    cmd = [cp2_path, "extract", str(disk_image), str(extracted_dir)]
    try:
        result = subprocess.run(
            cmd,
            capture_output=True,
            text=True,
            timeout=120,
        )
        if result.returncode != 0:
            stderr = result.stderr.strip()
            print(f"  Warning: cp2 extract returned errors: {stderr}")
            return result.returncode == 0
        return True
    except FileNotFoundError:
        print(f"  Warning: cp2 not found at: {cp2_path}")
        return False
    except subprocess.TimeoutExpired:
        print("  Warning: cp2 extract timed out after 120 seconds")
        return False


def detokenize_basic_files(basic_files: list, basic_dir: Path):
    """Attempt to detokenize Applesoft BASIC files."""
    detokenizer = PROJECT_ROOT / "misc" / "genetic_drift_fork" / "detokenize_basic.py"
    if not detokenizer.exists():
        print(f"  Warning: detokenize_basic.py not found at {detokenizer}")
        print(f"  Skipping BASIC detokenization for {len(basic_files)} file(s)")
        return

    python_exe = sys.executable
    for bf in basic_files:
        # Derive output name: strip ProDOS type suffix, add .bas
        stem = bf.name.split("#")[0].rstrip(".")
        if not stem:
            stem = bf.stem
        out_name = stem + ".bas"
        out_path = basic_dir / out_name

        cmd = [python_exe, str(detokenizer), str(bf), "-o", str(out_path)]
        try:
            result = subprocess.run(
                cmd,
                capture_output=True,
                text=True,
                timeout=30,
            )
            if result.returncode == 0:
                print(f"  Detokenized: {bf.name} -> basic/{out_name}")
            else:
                print(f"  Warning: Failed to detokenize {bf.name}: {result.stderr.strip()}")
        except Exception as e:
            print(f"  Warning: Error detokenizing {bf.name}: {e}")


# ---------------------------------------------------------------------------
# Registry management
# ---------------------------------------------------------------------------

def update_registry(title_key: str, entry: dict):
    """Add or update an entry in the archaeology registry."""
    registry = {"disks": {}, "hashes": {}}
    if REGISTRY_PATH.exists():
        try:
            registry = json.loads(REGISTRY_PATH.read_text(encoding="utf-8"))
        except (json.JSONDecodeError, OSError):
            pass

    # Ensure top-level keys exist
    registry.setdefault("disks", {})
    registry.setdefault("hashes", {})

    # Add/update disk entry
    key = title_key.lower()
    registry["disks"][key] = [entry]

    # Add/update hash entry
    if entry.get("hash"):
        registry["hashes"][entry["hash"]] = entry

    REGISTRY_PATH.write_text(
        json.dumps(registry, indent=2) + "\n",
        encoding="utf-8",
    )


# ---------------------------------------------------------------------------
# Graphics MANIFEST.md skeleton
# ---------------------------------------------------------------------------

GRAPHICS_MANIFEST = """\
# Graphics Manifest

## Rendering Details

- **Format:** <!-- TODO: Apple II shape table / HGR bitmap / Double hi-res / etc. -->
- **Palette:** <!-- TODO: Monochrome / 6-color HGR / 16-color DHR -->
- **Scale:** <!-- TODO: Extraction scale factor (e.g., 4x) -->
- **Tool:** <!-- TODO: Extraction tool used -->
- **Source:** <!-- TODO: Location in binary -->

## Assets

| File | Description | Dimensions | Notes |
|------|-------------|-----------|-------|
| <!-- TODO --> | | | |

## Notes

<!-- TODO: Document the graphics system -- drawing method, animation technique,
     color usage, memory layout for display buffers. -->
"""

# ---------------------------------------------------------------------------
# Tools README skeleton
# ---------------------------------------------------------------------------

TOOLS_README = """\
# {title} -- Tools

## Extraction

<!-- TODO: Document tools used for extraction.
     Commands, parameters, and any custom scripts. -->

## Analysis

<!-- TODO: Document analysis tools and their outputs. -->

## Source Recovery

<!-- TODO: Document the annotation/source recovery pipeline if applicable.
     Input files, transformation scripts, output files. -->
"""


# ---------------------------------------------------------------------------
# Main logic
# ---------------------------------------------------------------------------

def create_title_project(args):
    """Create the directory structure and populate template files."""

    title = args.title
    publisher = args.publisher
    year = str(args.year)
    category = args.category
    platform = args.platform

    # Build the folder name: "TITLE (PUBLISHER YEAR)"
    folder_name = f"{title} ({publisher} {year})"
    title_dir = ARCHAEOLOGY_DIR / "games" / category / folder_name

    if title_dir.exists():
        print(f"WARNING: Directory already exists: {title_dir}")
        response = input("Continue and populate missing files? [y/N] ")
        if response.lower() != "y":
            print("Aborted.")
            sys.exit(0)

    # Template variables
    variables = {
        "TITLE": title,
        "PUBLISHER": publisher,
        "YEAR": year,
        "PLATFORM": platform,
        "CATEGORY": category,
    }

    # -----------------------------------------------------------------------
    # Create directories
    # -----------------------------------------------------------------------
    print(f"\nCreating project: {folder_name}")
    print(f"  Path: {title_dir}")
    print()

    os.makedirs(title_dir, exist_ok=True)
    for subdir in SUBDIRS:
        os.makedirs(title_dir / subdir, exist_ok=True)

    created_files = []

    # -----------------------------------------------------------------------
    # README.md (from template)
    # -----------------------------------------------------------------------
    readme_path = title_dir / "README.md"
    if not readme_path.exists():
        template = load_template("README.md.template")
        content = substitute(template, variables)
        readme_path.write_text(content, encoding="utf-8")
        created_files.append("README.md")
    else:
        print(f"  Skipped (exists): README.md")

    # -----------------------------------------------------------------------
    # notes.md (from template)
    # -----------------------------------------------------------------------
    notes_path = title_dir / "notes.md"
    if not notes_path.exists():
        template = load_template("notes.md.template")
        content = substitute(template, variables)
        notes_path.write_text(content, encoding="utf-8")
        created_files.append("notes.md")
    else:
        print(f"  Skipped (exists): notes.md")

    # -----------------------------------------------------------------------
    # graphics/MANIFEST.md
    # -----------------------------------------------------------------------
    manifest_path = title_dir / "graphics" / "MANIFEST.md"
    if not manifest_path.exists():
        manifest_path.write_text(GRAPHICS_MANIFEST, encoding="utf-8")
        created_files.append("graphics/MANIFEST.md")
    else:
        print(f"  Skipped (exists): graphics/MANIFEST.md")

    # -----------------------------------------------------------------------
    # tools/README.md
    # -----------------------------------------------------------------------
    tools_readme_path = title_dir / "tools" / "README.md"
    if not tools_readme_path.exists():
        tools_readme_path.write_text(
            TOOLS_README.format(title=title), encoding="utf-8"
        )
        created_files.append("tools/README.md")
    else:
        print(f"  Skipped (exists): tools/README.md")

    # -----------------------------------------------------------------------
    # Disk image processing (if --disk-image provided)
    # -----------------------------------------------------------------------
    disk_hash = None
    disk_format = "Unknown"

    if args.disk_image:
        disk_path = Path(args.disk_image).resolve()
        if not disk_path.exists():
            print(f"  ERROR: Disk image not found: {disk_path}")
        else:
            cp2_path = args.cp2 or DEFAULT_CP2

            # Compute hash
            print(f"  Computing SHA-256 of {disk_path.name}...")
            disk_hash = sha256_file(disk_path)
            print(f"  SHA-256: {disk_hash}")

            # Run cp2 catalog
            print(f"  Running cp2 catalog...")
            catalog_text = run_cp2_catalog(disk_path, cp2_path)
            disk_format = detect_disk_format(catalog_text)
            print(f"  Detected format: {disk_format}")

            # Write disk_catalog.txt
            catalog_path = title_dir / "disk_catalog.txt"
            header = f"File: {disk_path}\n"
            catalog_path.write_text(header + catalog_text, encoding="utf-8")
            created_files.append("disk_catalog.txt")

            # Extract files
            extracted_dir = title_dir / "extracted"
            print(f"  Extracting files to extracted/...")
            extract_ok = extract_files_cp2(disk_path, extracted_dir, cp2_path)

            if extract_ok:
                # Count extracted files
                extracted_files = [
                    f for f in extracted_dir.iterdir() if f.is_file()
                ]
                print(f"  Extracted {len(extracted_files)} file(s)")

                # Find and detokenize BASIC files
                basic_files = find_basic_files(extracted_dir)
                if basic_files:
                    basic_dir = title_dir / "basic"
                    print(
                        f"  Found {len(basic_files)} BASIC file(s), "
                        f"attempting detokenization..."
                    )
                    detokenize_basic_files(basic_files, basic_dir)
            else:
                print("  File extraction failed or was incomplete")
                print(
                    "  You may need to use a custom extractor "
                    "(e.g., extract_dos33.py for protected disks)"
                )

            # Update registry
            registry_entry = {
                "category": f"games/{category}",
                "name": f"{title} ({publisher} {year})",
                "version": None,
                "source_path": str(disk_path),
                "hash": disk_hash,
            }
            update_registry(f"{title.lower()} ({publisher.lower()} {year})", registry_entry)
            print(f"  Updated _registry.json")

    # -----------------------------------------------------------------------
    # Create empty disk_catalog.txt if not already created
    # -----------------------------------------------------------------------
    catalog_path = title_dir / "disk_catalog.txt"
    if not catalog_path.exists():
        catalog_path.write_text(
            "# Disk catalog not yet populated.\n"
            "# Run: cp2 catalog --wide <disk_image>\n",
            encoding="utf-8",
        )
        created_files.append("disk_catalog.txt")

    # -----------------------------------------------------------------------
    # Summary
    # -----------------------------------------------------------------------
    print()
    print("=" * 60)
    print(f"Project initialized: {folder_name}")
    print(f"  Location: {title_dir}")
    print()
    print("  Created files:")
    for f in created_files:
        print(f"    {f}")
    print()
    print("  Created directories:")
    for d in SUBDIRS:
        print(f"    {d}/")
    print()
    if args.disk_image and disk_hash:
        print(f"  Disk format: {disk_format}")
        print(f"  Disk hash:   {disk_hash}")
        print()
    print("Next steps:")
    print(f"  1. Edit README.md to fill in historical context and technical details")
    print(f"  2. Disassemble binaries: deasmiigs <binary> --cpu 6502 ...")
    print(f"  3. Extract graphics with tools/extract_shapes.py or similar")
    print(f"  4. Document findings in notes.md")
    print()


def main():
    parser = argparse.ArgumentParser(
        description="Initialize a new archaeology title project.",
        epilog=(
            "Example:\n"
            '  python scripts/init_title.py "ABM" "Muse Software" 1980 \\\n'
            "      --category action --platform \"Apple II\" \\\n"
            "      --disk-image path/to/abm.dsk"
        ),
        formatter_class=argparse.RawDescriptionHelpFormatter,
    )

    parser.add_argument(
        "title",
        help="Title of the software (e.g., 'ABM', 'Mystery House')",
    )
    parser.add_argument(
        "publisher",
        help="Publisher name (e.g., 'Muse Software', 'Broderbund')",
    )
    parser.add_argument(
        "year",
        type=int,
        help="Publication year (e.g., 1980)",
    )
    parser.add_argument(
        "--category",
        default="action",
        help="Category subdirectory (default: action). Examples: action, adventure, education, utility",
    )
    parser.add_argument(
        "--platform",
        default="Apple II",
        help="Target platform (default: 'Apple II'). Examples: 'Apple II', 'Apple II+', 'Apple IIe', 'Apple IIgs'",
    )
    parser.add_argument(
        "--disk-image",
        metavar="PATH",
        help="Path to a disk image (.dsk, .po, .woz, .2mg). If provided, runs cp2 catalog, extracts files, and detokenizes BASIC programs.",
    )
    parser.add_argument(
        "--cp2",
        metavar="PATH",
        help=f"Path to cp2 executable (default: {DEFAULT_CP2})",
    )

    args = parser.parse_args()

    # Validate year
    if args.year < 1976 or args.year > 2000:
        print(
            f"WARNING: Year {args.year} is outside the typical Apple II era (1976-2000).",
            file=sys.stderr,
        )
        response = input("Continue anyway? [y/N] ")
        if response.lower() != "y":
            sys.exit(0)

    # Validate template directory exists
    if not TEMPLATE_DIR.exists():
        print(
            f"ERROR: Template directory not found: {TEMPLATE_DIR}",
            file=sys.stderr,
        )
        sys.exit(1)

    create_title_project(args)


if __name__ == "__main__":
    main()
