#!/usr/bin/env python3
"""
archaeology.py - Apple II Code Archaeology Pipeline

Extracts, disassembles, and organizes Apple II disk images for historical
code review using the Rosetta v2 toolchain.

Usage:
    python archaeology.py DISK_IMAGE [--category CAT] [--name NAME]
    python archaeology.py DISK_IMAGE --catalog
    python archaeology.py DISK_IMAGE --force
    python archaeology.py DISK_IMAGE --skip-disasm --skip-graphics

Requires:
    - cp2 (CiderPress II) for disk image extraction
    - deasmiigs for 6502 binary disassembly
    - detokenize_basic.py for Applesoft/Integer BASIC
"""

import argparse
import hashlib
import json
import os
import re
import shutil
import subprocess
import sys
from pathlib import Path

# ── Configuration ──────────────────────────────────────────────────────────

# Ledger DOC-08.  These were absolute paths on one developer's machine -- one
# of them carrying a user name -- which tell a reader nothing about the CLASS
# of input required and cannot be acted on by anyone else.  Point the
# environment at your own copies; the defaults assume both are on PATH.
#   CP2       -- CiderPress II command line (disk-image extraction)
#   DEASMIIGS -- this toolchain's deasmiigs
CP2 = os.environ.get("CP2", "cp2")
DEASMIIGS = os.environ.get("DEASMIIGS", "deasmiigs")
TOOLS_DIR = Path(__file__).parent / "genetic_drift_fork"
EXTRACT_DOS33_ALL = Path(__file__).parent / "extract_dos33_all.py"
OUTPUT_ROOT = Path(__file__).resolve().parent.parent / "archaeology"

# ProDOS file type code -> classification
PRODOS_TYPES = {
    0x00: "typeless",
    0x01: "data",       # BAD - bad blocks
    0x04: "text",       # TXT
    0x06: "binary",     # BIN
    0x08: "data",       # FOT - graphics
    0x0F: "directory",  # DIR
    0x19: "data",       # ADB - AppleWorks DB
    0x1A: "data",       # AWP - AppleWorks WP
    0x1B: "data",       # ASP - AppleWorks SS
    0xB0: "text",       # SRC - source code
    0xB3: "data",       # S16 - GS/OS app (16-bit)
    0xC0: "data",       # PNT - PaintWorks
    0xC1: "data",       # PIC - packed picture
    0xCA: "data",       # ICN - icon
    0xE0: "data",       # LBR - library
    0xEF: "text",       # PAS - Pascal
    0xF0: "binary",     # CMD - ProDOS command
    0xFA: "int_basic",  # INT - Integer BASIC
    0xFC: "applesoft",  # BAS - Applesoft BASIC
    0xFE: "binary",     # REL - relocatable
    0xFF: "system",     # SYS - ProDOS system
}

# DOS 3.3 file type letter -> classification
DOS33_TYPES = {
    "A": "applesoft",
    "B": "binary",
    "I": "int_basic",
    "T": "text",
    "S": "text",
    "R": "binary",
}

# ProDOS type code -> human-readable name
PRODOS_TYPE_NAMES = {
    0x00: "NON", 0x01: "BAD", 0x04: "TXT", 0x06: "BIN", 0x08: "FOT",
    0x0F: "DIR", 0x19: "ADB", 0x1A: "AWP", 0x1B: "ASP", 0xB0: "SRC",
    0xB3: "S16", 0xC0: "PNT", 0xC1: "PIC", 0xCA: "ICN", 0xE0: "LBR",
    0xEF: "PAS", 0xF0: "CMD", 0xFA: "INT", 0xFC: "BAS", 0xFE: "REL",
    0xFF: "SYS",
}


# ── cp2 Interface ──────────────────────────────────────────────────────────

def cp2_catalog(disk_path):
    """Run cp2 catalog and parse output into structured dict."""
    result = subprocess.run(
        [CP2, "catalog", str(disk_path)],
        capture_output=True, text=True, timeout=30, encoding="utf-8", errors="replace"
    )
    output = (result.stdout or "") + (result.stderr or "")
    lines = output.splitlines()

    info = {
        "filesystem": "Unknown",
        "disk_desc": "",
        "raw_catalog": output,
        "files": [],
        "warnings": [],
    }

    for line in lines:
        # Parse header: "Disk image (Unadorned, order=dos/sect) - 140KB DOS 3.3 Vol 254, 408 sectors free"
        if line.startswith("Disk image") or line.startswith("File:"):
            info["disk_desc"] = line
        m = re.search(r"(DOS 3\.3|ProDOS|Pascal|CP/M|HFS)", line)
        if m:
            info["filesystem"] = m.group(1)
        if "Warning" in line or "warning" in line:
            info["warnings"].append(line.strip())

        # Parse file entries - format: "Type Auxtyp Modified Length Storage Name"
        # Examples:
        #  " A   $0801  [No Date]            394      768 *HELLO"
        #  " B   $080F  [No Date]          16384    16896 *ABM"
        #  "BIN  $080F  1987-01-15 12:00    16384    16896  ABM"
        file_match = re.match(
            r'\s+(\S+)\s+\$([0-9A-Fa-f]+)\s+(.{15,17})\s+(\d+)\s+(\d+)\s+[*?\s](.+)',
            line
        )
        if file_match:
            type_str = file_match.group(1)
            aux_hex = file_match.group(2)
            # modified = file_match.group(3).strip()
            length = int(file_match.group(4))
            storage = int(file_match.group(5))
            name = file_match.group(6).strip()

            # Convert type string to code
            type_code = None
            if len(type_str) == 1 and type_str in DOS33_TYPES:
                # DOS 3.3 single-letter type
                type_code = type_str
            else:
                # ProDOS three-letter type - look up code
                for code, tname in PRODOS_TYPE_NAMES.items():
                    if tname == type_str:
                        type_code = code
                        break

            info["files"].append({
                "name": name,
                "type_str": type_str,
                "type_code": type_code,
                "aux": int(aux_hex, 16),
                "length": length,
                "storage": storage,
            })

    return info


def cp2_extract_all(disk_path, output_dir):
    """Extract all files from disk using cp2 with NAPS metadata preservation."""
    output_dir = Path(output_dir)
    output_dir.mkdir(parents=True, exist_ok=True)

    result = subprocess.run(
        [CP2, "extract", "--preserve=naps", "--overwrite", str(disk_path)],
        capture_output=True, text=True, timeout=60,
        cwd=str(output_dir), encoding="utf-8", errors="replace"
    )

    extracted = []
    for line in (result.stdout + result.stderr).splitlines():
        # "extracting HELLO -> HELLO#fc0801"
        m = re.match(r'extracting .+ -> (.+)', line)
        if m:
            fname = m.group(1).strip()
            fpath = output_dir / fname
            if fpath.exists():
                extracted.append(fpath)

    return extracted


def fallback_extract_dos33(disk_path, output_dir):
    """Fallback DOS 3.3 extraction using raw sector reader."""
    if not EXTRACT_DOS33_ALL.exists():
        return []
    cmd = [sys.executable, str(EXTRACT_DOS33_ALL), str(disk_path), "--output", str(output_dir)]
    try:
        result = subprocess.run(cmd, capture_output=True, text=True, timeout=120)
    except subprocess.TimeoutExpired:
        return []
    if result.returncode != 0:
        return []
    extracted = []
    for line in result.stdout.splitlines():
        line = line.strip()
        if not line or line.startswith("Extracted"):
            continue
        fpath = output_dir / line
        if fpath.exists():
            extracted.append(fpath)
    if not extracted:
        extracted = [p for p in output_dir.iterdir() if p.is_file()]
    return extracted


def parse_naps(filename):
    """Parse NAPS filename suffix: 'NAME#TTAAAA' -> (base_name, prodos_type, aux_type)."""
    m = re.match(r'^(.+)#([0-9a-fA-F]{2})([0-9a-fA-F]{4})$', filename)
    if m:
        base = m.group(1)
        ptype = int(m.group(2), 16)
        aux = int(m.group(3), 16)
        return base, ptype, aux
    return filename, None, None


# ── File Classification ────────────────────────────────────────────────────

def is_likely_data_name(base_name):
    name = base_name.upper()
    if ".DAT" in name or name.endswith("DAT"):
        return True
    if name.startswith("MSG") and any(c.isdigit() for c in name[3:]):
        return True
    data_tokens = [
        "SPLASH", "SPRITE", "SPRITES", "PIC", "PICT", "PICTURE",
        "SCR", "SCREEN", "TILE", "TILES", "MAP", "TABLE", "TBL",
        "FONT", "SOUND", "MUSIC", "MUS", "SND", "VOICE", "VOC",
        "STRING", "STRINGS", "TEXT", "GFX", "GRAPH", "SCENARIO"
    ]
    return any(tok in name for tok in data_tokens)


def looks_like_text(filepath, sample_size=4096):
    try:
        data = Path(filepath).read_bytes()[:sample_size]
    except OSError:
        return False
    if not data:
        return False
    printable = 0
    for b in data:
        if 0x20 <= b <= 0x7E or b in (0x09, 0x0A, 0x0D):
            printable += 1
        elif 0xA0 <= b <= 0xFF:  # high-bit ASCII
            printable += 1
    ratio = printable / max(1, len(data))
    return ratio >= 0.70


def classify_file(filepath, prodos_type, aux_type, catalog_info):
    """Classify an extracted file by type, load address, and content."""
    filepath = Path(filepath)
    size = filepath.stat().st_size if filepath.exists() else 0

    result = {
        "kind": "data",
        "load_addr": None,
        "notes": "",
        "size": size,
    }

    if prodos_type is not None:
        # Use ProDOS type from NAPS suffix
        kind = PRODOS_TYPES.get(prodos_type, "data")
        result["kind"] = kind
        if kind == "binary" or kind == "system":
            result["load_addr"] = aux_type
        result["notes"] = f"ProDOS type ${prodos_type:02X}"
    else:
        # Try to match from catalog info using DOS 3.3 types
        base_name = filepath.stem
        for finfo in catalog_info.get("files", []):
            if finfo["name"] == base_name and isinstance(finfo["type_code"], str):
                kind = DOS33_TYPES.get(finfo["type_code"], "data")
                result["kind"] = kind
                if kind == "binary":
                    result["load_addr"] = finfo["aux"]
                result["notes"] = f"DOS 3.3 type {finfo['type_code']}"
                break

    # Content-based validation for small binaries that might be data
    if result["kind"] == "binary" and size > 0 and size <= 4:
        result["kind"] = "data"
        result["notes"] += " (too small for code)"

    # Heuristic: binary that looks like text -> treat as text
    if result["kind"] in ("binary", "system") and looks_like_text(filepath):
        result["kind"] = "text"
        result["notes"] += " (binary contains text)"

    # Skip directories
    if result["kind"] == "directory" or filepath.is_dir():
        result["kind"] = "directory"

    return result


# ── Processors ─────────────────────────────────────────────────────────────

def process_binary(filepath, load_addr, output_dir, analysis_dir, disk_info,
                   analysis_mode="full"):
    """Disassemble a 6502 binary using deasmiigs."""
    filepath = Path(filepath)
    base_name, _, _ = parse_naps(filepath.name)
    output_dir = Path(output_dir)
    analysis_dir = Path(analysis_dir)

    asm_file = output_dir / f"{base_name}.s"
    symbols_file = analysis_dir / f"{base_name}_symbols.json"
    xref_file = analysis_dir / f"{base_name}_xref.html"

    addr_hex = f"0x{load_addr:04X}" if load_addr is not None else "0x0800"

    # Pick DOS/ProDOS annotation flag
    os_flag = []
    fs = disk_info.get("filesystem", "")
    if "DOS" in fs:
        os_flag = ["--dos33"]
    elif "ProDOS" in fs:
        os_flag = ["--prodos8"]

    full_cmd = [
        DEASMIIGS, str(filepath),
        "--format", "binary",
        "--cpu", "6502",
        "--6502-strict",
        "--detect-data",
        "--apple2-rom",
        "--load", addr_hex,
        "--entry", addr_hex,
        "--trace",
        "--auto-symbols",
        "--annotated",
        "--export-symbols", str(symbols_file),
        "--xref-html", str(xref_file),
        "-o", str(asm_file),
    ] + os_flag

    fast_cmd = [
        DEASMIIGS, str(filepath),
        "--format", "binary",
        "--cpu", "6502",
        "--6502-strict",
        "--load", addr_hex,
        "--entry", addr_hex,
        "--auto-symbols",
        "--clean",
        "--verbosity", "1",
        "--export-symbols", str(symbols_file),
        "--xref-html", str(xref_file),
        "-o", str(asm_file),
    ] + os_flag

    def run_cmd(command, timeout_sec):
        try:
            return subprocess.run(
                command, capture_output=True, text=True, timeout=timeout_sec,
                encoding="utf-8", errors="replace"
            )
        except subprocess.TimeoutExpired as exc:
            return exc

    cmd = fast_cmd if analysis_mode == "fast" else full_cmd
    result = run_cmd(cmd, 120 if analysis_mode != "fast" else 180)
    timed_out = isinstance(result, subprocess.TimeoutExpired)
    fallback_used = False

    if timed_out:
        # Retry with lighter analysis to avoid total failure.
        result = run_cmd(fast_cmd, 180)
        fallback_used = True

    success = asm_file.exists()
    artifacts = []
    if success:
        artifacts.append(asm_file)
    if symbols_file.exists():
        artifacts.append(symbols_file)
    if xref_file.exists():
        artifacts.append(xref_file)

    stderr = ""
    returncode = 0
    if isinstance(result, subprocess.TimeoutExpired):
        stderr = str(result)
        returncode = -1
    else:
        stderr = result.stderr or ""
        returncode = result.returncode

    return {
        "success": success,
        "artifacts": artifacts,
        "asm_file": asm_file if success else None,
        "stderr": stderr,
        "returncode": returncode,
        "timed_out": timed_out,
        "fallback_used": fallback_used,
    }


def process_applesoft(filepath, output_dir):
    """Detokenize Applesoft BASIC using detokenize_basic.py."""
    filepath = Path(filepath)
    base_name, _, _ = parse_naps(filepath.name)
    output_dir = Path(output_dir)

    listing_file = output_dir / f"{base_name}.bas"

    detok = TOOLS_DIR / "detokenize_basic.py"
    cmd = [
        sys.executable, str(detok),
        str(filepath),
        "--xref",
        "-o", str(listing_file),
    ]

    result = subprocess.run(cmd, capture_output=True, text=True, timeout=30)

    success = listing_file.exists()
    listing_text = ""
    if success:
        listing_text = listing_file.read_text(errors="replace")

    return {
        "success": success,
        "listing_file": listing_file if success else None,
        "listing_text": listing_text,
        "line_count": listing_text.count("\n") if success else 0,
        "stderr": result.stderr,
    }


def process_int_basic(filepath, output_dir):
    """Detokenize Integer BASIC."""
    filepath = Path(filepath)
    base_name, _, _ = parse_naps(filepath.name)
    output_dir = Path(output_dir)

    listing_file = output_dir / f"{base_name}.bas"

    detok = TOOLS_DIR / "detokenize_basic.py"
    cmd = [
        sys.executable, str(detok),
        str(filepath),
        "-o", str(listing_file),
    ]

    result = subprocess.run(cmd, capture_output=True, text=True, timeout=30)
    success = listing_file.exists()

    return {
        "success": success,
        "listing_file": listing_file if success else None,
        "stderr": result.stderr,
    }


def process_text(filepath, output_dir):
    """Copy text file, stripping high bits if needed."""
    filepath = Path(filepath)
    base_name, _, _ = parse_naps(filepath.name)
    output_dir = Path(output_dir)

    text_file = output_dir / f"{base_name}.txt"

    try:
        data = filepath.read_bytes()
        # Strip high bit (Apple II text convention)
        cleaned = bytes(b & 0x7F for b in data)
        # Convert CR to LF (Apple II line ending)
        text = cleaned.decode("ascii", errors="replace").replace("\r", "\n")
        text_file.write_text(text, encoding="utf-8", errors="replace")
        return {"success": True, "text_file": text_file}
    except Exception as e:
        return {"success": False, "error": str(e)}


# ── Source Recovery (Title-Specific) ───────────────────────────────────────

def find_recovery_script(output_dir):
    """Find a title-specific recovery script in tools/ (if any)."""
    output_dir = Path(output_dir)
    candidates = [
        output_dir / "tools" / "recover_source.py",
        output_dir / "tools" / "annotate_source.py",
        output_dir / "tools" / "recover.py",
        output_dir / "tools" / "annotate_final.py",
    ]
    for cand in candidates:
        if cand.exists():
            return cand
    return None


def run_recovery(output_dir):
    """Run title-specific recovery script if present."""
    script = find_recovery_script(output_dir)
    if not script:
        return {"status": "missing", "script": None}

    # Skip scaffold stubs to avoid noisy failures
    try:
        text = script.read_text(encoding="utf-8", errors="replace")
        if "RECOVERY_STUB = True" in text:
            return {"status": "stub", "script": script}
    except OSError:
        pass

    cmd = [sys.executable, str(script)]
    result = subprocess.run(cmd, capture_output=True, text=True, timeout=300)
    status = "ok" if result.returncode == 0 else "fail"
    err_line = ""
    if result.returncode != 0:
        err_line = result.stderr.strip().splitlines()[0] if result.stderr.strip() else "unknown error"

    # Write a small recovery log into the title root for provenance
    log_path = Path(output_dir) / "recovery.log"
    with log_path.open("w", encoding="utf-8") as fp:
        fp.write(f"script: {script}\n")
        fp.write(f"status: {status}\n")
        if err_line:
            fp.write(f"error: {err_line}\n")
        if result.stdout:
            fp.write("\n--- stdout ---\n")
            fp.write(result.stdout)
        if result.stderr:
            fp.write("\n--- stderr ---\n")
            fp.write(result.stderr)

    return {"status": status, "script": script, "error": err_line}

def scaffold_recovery(output_dir, disk_path, disk_hash, catalog_info,
                      classifications, boot_seq, results):
    """Create recovery scaffolds (prompt + overlay + stub) if missing."""
    output_dir = Path(output_dir)
    tools_dir = output_dir / "tools"
    tools_dir.mkdir(parents=True, exist_ok=True)

    prompt_path = tools_dir / "RECOVERY_PROMPT.md"
    overlay_path = tools_dir / "recover_overlay.yaml"
    stub_path = tools_dir / "recover_source.py"

    if not prompt_path.exists():
        lines = []
        title = output_dir.name
        lines.append(f"# Recovery Prompt: {title}")
        lines.append("")
        lines.append("Use Genetic Drift as the quality bar: recovered source should read like")
        lines.append("original hand-written assembly with named variables, HOW/WHY comments,")
        lines.append("data table documentation, and zero machine noise.")
        lines.append("")
        lines.append("## Source Disk")
        lines.append("")
        lines.append(f"- **Image:** `{disk_path}`")
        if disk_hash:
            lines.append(f"- **SHA-256:** `{disk_hash}`")
        lines.append(f"- **Filesystem:** {catalog_info.get('filesystem', 'Unknown')}")
        if catalog_info.get("disk_desc"):
            lines.append(f"- **Description:** {catalog_info['disk_desc']}")
        if catalog_info.get("warnings"):
            for w in catalog_info["warnings"]:
                lines.append(f"- **Warning:** {w}")
        lines.append("")
        lines.append("## File Inventory (Binary/System)")
        lines.append("")
        lines.append("| File | Type | Size | Load Addr | Notes |")
        lines.append("|------|------|------|-----------|-------|")
        for cl in classifications:
            if cl["kind"] in ("binary", "system"):
                addr = cl.get("load_addr")
                addr_str = f"${addr:04X}" if addr is not None else "?"
                lines.append(f"| {cl['base_name']} | {cl['kind']} | {cl['size']} | {addr_str} | {cl.get('notes','')} |")
        lines.append("")
        lines.append("## Boot Sequence (Detected)")
        lines.append("")
        if boot_seq:
            for step in boot_seq:
                lines.append(f"- {step['step']}. **{step['program']}**: {step['action']}")
        else:
            lines.append("- (No boot sequence detected from BASIC listings)")
        lines.append("")
        lines.append("## Artifacts (Generated)")
        lines.append("")
        for r in results:
            asm_file = r.get("asm_file")
            if asm_file:
                rel = asm_file.relative_to(output_dir)
                lines.append(f"- `disassembly/{rel.name}`")
        lines.append("")
        lines.append("## Recovery Tasks")
        lines.append("")
        lines.append("1. Identify zero-page variables and replace raw $xx references.")
        lines.append("2. Name functions and add HOW/WHY block comments.")
        lines.append("3. Document data tables (format, purpose, ranges).")
        lines.append("4. Rename auto-generated labels to semantic names.")
        lines.append("5. Replace ROM I/O comments with meaningful descriptions.")
        lines.append("6. Remove all machine noise (liveness, stack, opt hints).")
        lines.append("")
        lines.append("## Recovery Overlay")
        lines.append("")
        lines.append("Populate `recover_overlay.yaml` with known labels, variables, and tables.")
        lines.append("Use Genetic Drift’s overlay structure as the model.")
        lines.append("")
        prompt_path.write_text("\n".join(lines), encoding="utf-8", errors="replace")

    if not overlay_path.exists():
        overlay = []
        overlay.append("# Recovery overlay for title-specific knowledge")
        overlay.append("# Fill in the sections below and re-run recover_source.py")
        overlay.append("")
        overlay.append("zero_page: {}")
        overlay.append("functions: {}")
        overlay.append("data_tables: {}")
        overlay.append("call_labels: {}")
        overlay.append("label_renames: {}")
        overlay.append("branch_labels: {}")
        overlay.append("memory_names: {}")
        overlay.append("soft_switches: {}")
        overlay.append("soft_switch_comments: {}")
        overlay_path.write_text("\n".join(overlay), encoding="utf-8", errors="replace")

    if not stub_path.exists():
        stub = []
        stub.append("#!/usr/bin/env python3")
        stub.append('"""')
        stub.append("Title-specific recovery script.")
        stub.append("Edit this file to apply recover_overlay.yaml and generate recovered source.")
        stub.append('"""')
        stub.append("")
        stub.append("RECOVERY_STUB = True")
        stub.append("")
        stub.append("def main():")
        stub.append("    print(\"Recovery stub: implement title-specific recovery here.\")")
        stub.append("    return 1")
        stub.append("")
        stub.append("if __name__ == '__main__':")
        stub.append("    raise SystemExit(main())")
        stub_path.write_text("\n".join(stub), encoding="utf-8", errors="replace")


# ── Post-Processing (Title-Specific) ───────────────────────────────────────

def find_postprocess_script(output_dir):
    """Find a title-specific postprocess script in tools/ (if any)."""
    output_dir = Path(output_dir)
    candidates = [
        output_dir / "tools" / "postprocess.py",
        output_dir / "tools" / "post_process.py",
        output_dir / "tools" / "postprocess_source.py",
    ]
    for cand in candidates:
        if cand.exists():
            return cand
    return None


def run_postprocess(output_dir):
    """Run title-specific postprocess script if present."""
    script = find_postprocess_script(output_dir)
    if not script:
        return {"status": "missing", "script": None}

    # Skip scaffold stubs to avoid noisy failures
    try:
        text = script.read_text(encoding="utf-8", errors="replace")
        if "POSTPROCESS_STUB = True" in text:
            return {"status": "stub", "script": script}
    except OSError:
        pass

    cmd = [sys.executable, str(script)]
    result = subprocess.run(cmd, capture_output=True, text=True, timeout=300)
    status = "ok" if result.returncode == 0 else "fail"
    err_line = ""
    if result.returncode != 0:
        err_line = result.stderr.strip().splitlines()[0] if result.stderr.strip() else "unknown error"

    # Write a small postprocess log into the title root for provenance
    log_path = Path(output_dir) / "postprocess.log"
    with log_path.open("w", encoding="utf-8") as fp:
        fp.write(f"script: {script}\n")
        fp.write(f"status: {status}\n")
        if err_line:
            fp.write(f"error: {err_line}\n")
        if result.stdout:
            fp.write("\n--- stdout ---\n")
            fp.write(result.stdout)
        if result.stderr:
            fp.write("\n--- stderr ---\n")
            fp.write(result.stderr)

    return {"status": status, "script": script, "error": err_line}


def scaffold_postprocess(output_dir, disk_path, disk_hash, catalog_info,
                         classifications, boot_seq, results):
    """Create postprocess scaffolds (prompt + overlay + stub) if missing."""
    output_dir = Path(output_dir)
    tools_dir = output_dir / "tools"
    tools_dir.mkdir(parents=True, exist_ok=True)

    prompt_path = tools_dir / "POSTPROCESS_PROMPT.md"
    overlay_path = tools_dir / "postprocess_overlay.yaml"
    notes_path = tools_dir / "TITLE_NOTES.md"
    deep_prompt_path = tools_dir / "DEEP_DIVE_PROMPT.md"
    module_prompt_path = tools_dir / "MODULE_SPLIT.md"
    stub_path = tools_dir / "postprocess.py"
    deep_path = tools_dir / "deep_dive.py"
    module_path = tools_dir / "module_split.py"

    if not prompt_path.exists():
        lines = []
        title = output_dir.name
        lines.append(f"# Postprocess Prompt: {title}")
        lines.append("")
        lines.append("Goal: maximize source recovery quality using title-specific cleanup,")
        lines.append("naming, and documentation. Use Genetic Drift as the quality bar.")
        lines.append("")
        lines.append("## Source Disk")
        lines.append("")
        lines.append(f"- **Image:** `{disk_path}`")
        if disk_hash:
            lines.append(f"- **SHA-256:** `{disk_hash}`")
        lines.append(f"- **Filesystem:** {catalog_info.get('filesystem', 'Unknown')}")
        if catalog_info.get("disk_desc"):
            lines.append(f"- **Description:** {catalog_info['disk_desc']}")
        if catalog_info.get("warnings"):
            for w in catalog_info["warnings"]:
                lines.append(f"- **Warning:** {w}")
        lines.append("")
        lines.append("## Focus Areas")
        lines.append("")
        lines.append("- Rename labels/variables/entry points to domain-specific names.")
        lines.append("- Replace noisy auto-comments with HOW/WHY comments.")
        lines.append("- Document data tables, state machines, and binary formats.")
        lines.append("- Split large files into logical sections with headers.")
        lines.append("- Produce a clean, readable source file as output.")
        lines.append("")
        lines.append("## Boot Sequence (Detected)")
        lines.append("")
        if boot_seq:
            for step in boot_seq:
                lines.append(f"- {step['step']}. **{step['program']}**: {step['action']}")
        else:
            lines.append("- (no boot sequence detected)")
        lines.append("")
        lines.append("## File Inventory (Binary/System)")
        lines.append("")
        lines.append("| File | Type | Size | Load Addr | Notes |")
        lines.append("|------|------|------|-----------|-------|")
        for cl in classifications:
            if cl["kind"] in ("binary", "system"):
                addr = cl.get("load_addr")
                addr_str = f"${addr:04X}" if addr is not None else "?"
                lines.append(f"| {cl['base_name']} | {cl['kind']} | {cl['size']} | {addr_str} | {cl.get('notes','')} |")
        lines.append("")
        lines.append("## Inputs/Outputs")
        lines.append("")
        lines.append("- Inputs live under `disassembly/`, `basic/`, and `data/`.")
        lines.append("- Emit final annotated source in the title root (or a `source/` folder).")
        lines.append("- Record title-specific notes in `tools/TITLE_NOTES.md`.")
        lines.append("")
        prompt_path.write_text("\n".join(lines), encoding="utf-8", errors="replace")

    if not deep_prompt_path.exists():
        lines = []
        title = output_dir.name
        lines.append(f"# Deep Dive Prompt: {title}")
        lines.append("")
        lines.append("Goal: build a full understanding of logic, mechanics, systems design,")
        lines.append("and data formats. Use the generated deep dive summaries as a starting point.")
        lines.append("")
        lines.append("## Tasks")
        lines.append("")
        lines.append("- Identify core modules, entry points, and responsibilities.")
        lines.append("- Map state machines and gameplay loops.")
        lines.append("- Document data tables, formats, and asset pipelines.")
        lines.append("- Cross-reference strings and I/O patterns with code paths.")
        lines.append("")
        deep_prompt_path.write_text("\n".join(lines), encoding="utf-8", errors="replace")

    if not module_prompt_path.exists():
        lines = []
        title = output_dir.name
        lines.append(f"# Module Split: {title}")
        lines.append("")
        lines.append("Use this tool to split disassembly into thematic modules.")
        lines.append("Edit the generated module folders to annotate logic and data by system.")
        lines.append("")
        lines.append("Default output path: `source/modules/`")
        lines.append("")
        module_prompt_path.write_text("\n".join(lines), encoding="utf-8", errors="replace")

    if not overlay_path.exists():
        overlay = []
        overlay.append(f"# Postprocess overlay for {output_dir.name}")
        overlay.append("# Provide structured knobs for renames and documentation.")
        overlay.append("")
        overlay.append("rename_map: {}")
        overlay.append("comment_inserts: []")
        overlay.append("data_tables: []")
        overlay.append("state_machines: []")
        overlay.append("notes:")
        overlay.append("  - Fill in any title-specific parsing or formatting rules.")
        overlay_path.write_text("\n".join(overlay), encoding="utf-8", errors="replace")

    if not notes_path.exists():
        notes = []
        notes.append(f"# Title Notes: {output_dir.name}")
        notes.append("")
        notes.append("## Sources")
        notes.append("- Manual/scan references:")
        notes.append("- Known version identifiers:")
        notes.append("")
        notes.append("## Observations")
        notes.append("- Boot/load sequence:")
        notes.append("- Memory map or overlays:")
        notes.append("- Key data tables:")
        notes.append("")
        notes.append("## TODO")
        notes.append("-")
        notes_path.write_text("\n".join(notes), encoding="utf-8", errors="replace")

    if not stub_path.exists():
        stub = []
        stub.append("#!/usr/bin/env python3")
        stub.append('"""')
        stub.append("Title-specific postprocess script.")
        stub.append("")
        stub.append("Run after recovery to polish naming/comments/data tables and emit")
        stub.append("final annotated source output.")
        stub.append('"""')
        stub.append("")
        stub.append("from pathlib import Path")
        stub.append("import sys")
        stub.append("")
        stub.append("def main():")
        stub.append("    repo_root = Path(__file__).resolve().parents[5]")
        stub.append("    sys.path.insert(0, str(repo_root))")
        stub.append("    from misc.title_postprocess import run_postprocess")
        stub.append("    title_dir = Path(__file__).resolve().parents[1]")
        stub.append("    return run_postprocess(title_dir)")
        stub.append("")
        stub.append("if __name__ == '__main__':")
        stub.append("    raise SystemExit(main())")
        stub_path.write_text("\n".join(stub), encoding="utf-8", errors="replace")

    if not deep_path.exists():
        deep = []
        deep.append("#!/usr/bin/env python3")
        deep.append('"""Run deep dive analysis for this title."""')
        deep.append("")
        deep.append("from pathlib import Path")
        deep.append("import sys")
        deep.append("")
        deep.append("def main():")
        deep.append("    repo_root = Path(__file__).resolve().parents[5]")
        deep.append("    sys.path.insert(0, str(repo_root))")
        deep.append("    from misc.title_deep_dive import run_deep_dive")
        deep.append("    title_dir = Path(__file__).resolve().parents[1]")
        deep.append("    return run_deep_dive(title_dir)")
        deep.append("")
        deep.append("if __name__ == '__main__':")
        deep.append("    raise SystemExit(main())")
        deep_path.write_text("\n".join(deep), encoding="utf-8", errors="replace")

    if not module_path.exists():
        mod = []
        mod.append("#!/usr/bin/env python3")
        mod.append('"""Run module split for this title."""')
        mod.append("")
        mod.append("from pathlib import Path")
        mod.append("import sys")
        mod.append("")
        mod.append("def main():")
        mod.append("    repo_root = Path(__file__).resolve().parents[5]")
        mod.append("    sys.path.insert(0, str(repo_root))")
        mod.append("    from misc.title_module_split import run_module_split")
        mod.append("    title_dir = Path(__file__).resolve().parents[1]")
        mod.append("    run_module_split(title_dir)")
        mod.append("    return 0")
        mod.append("")
        mod.append("if __name__ == '__main__':")
        mod.append("    raise SystemExit(main())")
        module_path.write_text("\n".join(mod), encoding="utf-8", errors="replace")


# ── Boot Sequence Detection ────────────────────────────────────────────────

def _scan_basic_commands(program_name, listing_text, steps, seen_commands):
    """Scan a BASIC listing for DOS commands, CALLs, and RUN chains.
    Appends to steps list. Returns list of chained program names (from RUN)."""
    step_num = steps[-1]["step"] if steps else 0
    chained = []

    for line in listing_text.splitlines():
        # BLOAD NAME[,A$ADDR]  — match in strings, at EOL, or before colon
        for m in re.finditer(r'BLOAD\s*([A-Za-z0-9_. ]+?)(?:\s*,\s*A\s*\$([0-9A-Fa-f]+))?\s*(?:[":;\n]|$)', line, re.IGNORECASE):
            name = m.group(1).strip()
            if not name:
                continue
            addr = int(m.group(2), 16) if m.group(2) else None
            cmd_key = f"BLOAD_{name}"
            if cmd_key not in seen_commands:
                seen_commands.add(cmd_key)
                step_num += 1
                steps.append({
                    "step": step_num, "program": program_name,
                    "action": f"BLOAD {name}" + (f",A${addr:04X}" if addr else ""),
                    "address": addr,
                })

        # BRUN NAME[,A$ADDR]
        for m in re.finditer(r'BRUN\s*([A-Za-z0-9_. ]+?)(?:\s*,\s*A\s*\$([0-9A-Fa-f]+))?\s*(?:[":;\n]|$)', line, re.IGNORECASE):
            name = m.group(1).strip()
            if not name:
                continue
            addr = int(m.group(2), 16) if m.group(2) else None
            cmd_key = f"BRUN_{name}"
            if cmd_key not in seen_commands:
                seen_commands.add(cmd_key)
                step_num += 1
                steps.append({
                    "step": step_num, "program": program_name,
                    "action": f"BRUN {name}" + (f",A${addr:04X}" if addr else ""),
                    "address": addr,
                })

        # RUN PROGRAM (chain to another BASIC program)
        for m in re.finditer(r'(?:^|\s|"|;)RUN\s+([A-Za-z0-9_. ]+?)(?:\s*[":;\n]|$)', line, re.IGNORECASE):
            name = m.group(1).strip()
            if not name or name.isdigit():
                continue
            cmd_key = f"RUN_{name}"
            if cmd_key not in seen_commands:
                seen_commands.add(cmd_key)
                step_num += 1
                steps.append({
                    "step": step_num, "program": program_name,
                    "action": f"RUN {name}",
                    "address": None,
                })
                chained.append(name)

        # CALL <expression> — handles CALL 4096-3, CALL -936, CALL 768
        for m in re.finditer(r'CALL\s+(\-?\d+(?:\s*[\+\-\*]\s*\d+)*)', line, re.IGNORECASE):
            expr = m.group(1).strip()
            try:
                addr = eval(expr)  # safe: only digits and +-*
            except Exception:
                continue
            if addr < 0:
                addr = addr + 65536
            # Skip well-known ROM routines that aren't game entry points
            if addr in (0xFC58, 0xFB2F, 0xFE84, 0xFE93, 0xFBE4, 0xFDED):
                continue
            cmd_key = f"CALL_{addr}"
            if cmd_key not in seen_commands:
                seen_commands.add(cmd_key)
                step_num += 1
                steps.append({
                    "step": step_num, "program": program_name,
                    "action": f"CALL {expr} (${addr:04X})",
                    "address": addr,
                })

    return chained


def detect_boot_sequence(catalog_info, basic_results):
    """Reconstruct boot/load sequence from BASIC listings.
    Follows RUN chains across programs (HELLO -> MYSTERY.HELLO -> etc)."""
    steps = []
    seen_commands = set()

    # Find the boot program
    BOOT_NAMES = {"HELLO", "STARTUP", "BOOT", "MENU", "INIT", "START"}
    boot_program = None
    first_basic = None
    for f in catalog_info.get("files", []):
        name_upper = f["name"].upper()
        if name_upper in BOOT_NAMES:
            boot_program = f["name"]
            break
        if isinstance(f.get("type_code"), str) and f["type_code"] == "A":
            if first_basic is None:
                first_basic = f["name"]
    if boot_program is None:
        boot_program = first_basic
    if boot_program is None:
        for f in catalog_info.get("files", []):
            if f.get("type_code") == 0xFF:
                boot_program = f["name"]
                break
    if boot_program is None:
        return steps

    # Build lookup of BASIC listings by name
    listings_by_name = {}
    for br in basic_results:
        bname = br.get("base_name", "")
        if bname:
            listings_by_name[bname.upper()] = br.get("listing_text", "")

    # Process boot program and follow RUN chains (max depth 5)
    programs_to_scan = [boot_program]
    scanned = set()

    for program in programs_to_scan:
        if program.upper() in scanned:
            continue
        scanned.add(program.upper())

        listing = listings_by_name.get(program.upper(), "")
        if not listing and program == boot_program:
            steps.append({"step": 1, "program": program,
                          "action": "boots (listing not available)", "address": None})
            continue

        if not steps:
            steps.append({"step": 1, "program": program,
                          "action": "DOS loads and runs", "address": None})
        else:
            # This is a chained program
            pass

        if listing:
            chained = _scan_basic_commands(program, listing, steps, seen_commands)
            for c in chained:
                if c.upper() not in scanned and len(programs_to_scan) < 10:
                    programs_to_scan.append(c)

    return steps

    return steps


# ── Report Generation ──────────────────────────────────────────────────────

def generate_readme(disk_path, catalog_info, classifications, results, boot_seq, output_dir,
                    disk_hash=None, version=None):
    """Generate README.md summary report."""
    output_dir = Path(output_dir)
    readme_path = output_dir / "README.md"

    lines = []
    title = output_dir.name
    lines.append(f"# {title}")
    lines.append("")

    # Source info
    lines.append("## Source")
    lines.append("")
    lines.append(f"- **Disk image:** `{disk_path}`")
    if disk_hash:
        lines.append(f"- **SHA-256:** `{disk_hash}`")
    if version:
        lines.append(f"- **Version:** {version}")
    lines.append(f"- **Filesystem:** {catalog_info.get('filesystem', 'Unknown')}")
    if catalog_info.get("disk_desc"):
        lines.append(f"- **Description:** {catalog_info['disk_desc']}")
    if catalog_info.get("warnings"):
        for w in catalog_info["warnings"]:
            lines.append(f"- **Warning:** {w}")
    lines.append("")

    # File inventory
    lines.append("## File Inventory")
    lines.append("")
    lines.append("| File | Type | Size | Load Addr | Artifacts |")
    lines.append("|------|------|------|-----------|-----------|")

    for cl in classifications:
        name = cl["base_name"]
        kind = cl["kind"]
        size = cl["size"]

        addr_str = ""
        if cl.get("load_addr") is not None:
            addr_str = f"${cl['load_addr']:04X}"

        # Find artifacts for this file
        artifact_links = []
        for r in results:
            if r.get("base_name") == name:
                if r.get("asm_file"):
                    rel = os.path.relpath(r["asm_file"], output_dir).replace("\\", "/")
                    artifact_links.append(f"[disasm]({rel})")
                if r.get("listing_file"):
                    rel = os.path.relpath(r["listing_file"], output_dir).replace("\\", "/")
                    artifact_links.append(f"[listing]({rel})")
                if r.get("text_file"):
                    rel = os.path.relpath(r["text_file"], output_dir).replace("\\", "/")
                    artifact_links.append(f"[text]({rel})")

        size_str = f"{size:,}" if size else "-"
        artifacts_str = ", ".join(artifact_links) if artifact_links else "-"
        lines.append(f"| {name} | {kind} | {size_str} | {addr_str} | {artifacts_str} |")

    lines.append("")

    # Boot sequence
    if boot_seq:
        lines.append("## Boot Sequence")
        lines.append("")
        for step in boot_seq:
            addr = ""
            if step.get("address") is not None:
                addr = f" -> ${step['address']:04X}"
            lines.append(f"{step['step']}. **{step['program']}**: {step['action']}{addr}")
        lines.append("")

    # Title-specific tools and logs
    tools_dir = output_dir / "tools"
    tool_links = []
    if (tools_dir / "RECOVERY_PROMPT.md").exists():
        rel = os.path.relpath(tools_dir / "RECOVERY_PROMPT.md", output_dir).replace("\\", "/")
        tool_links.append(f"[Recovery prompt]({rel})")
    if (tools_dir / "POSTPROCESS_PROMPT.md").exists():
        rel = os.path.relpath(tools_dir / "POSTPROCESS_PROMPT.md", output_dir).replace("\\", "/")
        tool_links.append(f"[Postprocess prompt]({rel})")
    if (tools_dir / "DEEP_DIVE_PROMPT.md").exists():
        rel = os.path.relpath(tools_dir / "DEEP_DIVE_PROMPT.md", output_dir).replace("\\", "/")
        tool_links.append(f"[Deep dive prompt]({rel})")
    if (tools_dir / "MODULE_SPLIT.md").exists():
        rel = os.path.relpath(tools_dir / "MODULE_SPLIT.md", output_dir).replace("\\", "/")
        tool_links.append(f"[Module split prompt]({rel})")
    if (tools_dir / "TITLE_NOTES.md").exists():
        rel = os.path.relpath(tools_dir / "TITLE_NOTES.md", output_dir).replace("\\", "/")
        tool_links.append(f"[Title notes]({rel})")
    if (output_dir / "recovery.log").exists():
        rel = os.path.relpath(output_dir / "recovery.log", output_dir).replace("\\", "/")
        tool_links.append(f"[Recovery log]({rel})")
    if (output_dir / "postprocess.log").exists():
        rel = os.path.relpath(output_dir / "postprocess.log", output_dir).replace("\\", "/")
        tool_links.append(f"[Postprocess log]({rel})")
    if (output_dir / "analysis" / "deep_dive" / "summary.md").exists():
        rel = os.path.relpath(output_dir / "analysis" / "deep_dive" / "summary.md", output_dir).replace("\\", "/")
        tool_links.append(f"[Deep dive summary]({rel})")
    if (output_dir / "analysis" / "diskio" / "summary.md").exists():
        rel = os.path.relpath(output_dir / "analysis" / "diskio" / "summary.md", output_dir).replace("\\", "/")
        tool_links.append(f"[Disk I/O summary]({rel})")
    if (output_dir / "analysis" / "docscan" / "summary.md").exists():
        rel = os.path.relpath(output_dir / "analysis" / "docscan" / "summary.md", output_dir).replace("\\", "/")
        tool_links.append(f"[Doc scan summary]({rel})")

    if tool_links:
        lines.append("## Title-Specific Tools")
        lines.append("")
        for link in tool_links:
            lines.append(f"- {link}")
        lines.append("")

    # Processing notes
    error_files = [r for r in results if not r.get("success", True)]
    if error_files:
        lines.append("## Processing Notes")
        lines.append("")
        for ef in error_files:
            lines.append(f"- **{ef.get('base_name', '?')}**: {ef.get('stderr', 'unknown error')[:200]}")
        lines.append("")

    # Footer
    lines.append("---")
    lines.append(f"*Generated by archaeology.py (Rosetta v2 toolchain)*")
    lines.append("")

    readme_path.write_text("\n".join(lines), encoding="utf-8", errors="replace")
    return readme_path


# ── Main Pipeline ──────────────────────────────────────────────────────────

# ── Universal Taxonomy ─────────────────────────────────────────────────────
#
# Platform-agnostic classification for Apple II software, designed to work
# across all sources (Asimov, 4am, TOSEC, various mirrors, private collections).
# Based on WHAT the software does, not WHERE it came from.
#
# archaeology/
# ├── games/
# │   ├── action/          ← reflex, shooting, fighting, platformers
# │   ├── adventure/       ← text adventure, graphic adventure, interactive fiction
# │   ├── arcade/          ← classic arcade ports and clones
# │   ├── board/           ← chess, checkers, card games, board game adaptations
# │   ├── educational/     ← edutainment, learning games
# │   ├── puzzle/          ← logic, maze, matching
# │   ├── rpg/             ← role-playing, dungeon crawl, Ultima-type
# │   ├── simulation/      ← flight sim, life sim, god games
# │   ├── sports/          ← football, baseball, racing, olympics
# │   └── strategy/        ← war games, turn-based, real-time
# │
# ├── productivity/
# │   ├── business/        ← accounting, invoicing, POS, inventory
# │   ├── database/        ← filing, records, flat-file DB
# │   ├── desktop_pub/     ← layout, printing, typesetting
# │   ├── graphics/        ← paint, draw, CAD, animation
# │   ├── spreadsheet/     ← VisiCalc, AppleWorks SS
# │   └── word_proc/       ← word processing, text editing
# │
# ├── education/
# │   ├── math/            ← arithmetic, algebra, geometry
# │   ├── reading/         ← phonics, spelling, vocabulary, typing
# │   ├── science/         ← biology, chemistry, physics, astronomy
# │   ├── social_studies/  ← history, geography, civics
# │   └── general/         ← multi-subject, test prep, reference
# │
# ├── development/
# │   ├── assembler/       ← assemblers, linkers, monitors
# │   ├── basic/           ← BASIC enhancements, compilers, tools
# │   ├── languages/       ← C, Pascal, Forth, Logo, Lisp, etc.
# │   ├── tools/           ← debuggers, profilers, hex editors
# │   └── libraries/       ← reusable code libraries, toolkits
# │
# ├── system/
# │   ├── dos/             ← DOS 3.2, 3.3, custom DOS variants
# │   ├── prodos/          ← ProDOS, ProDOS 8, utilities
# │   ├── gsos/            ← GS/OS, system tools, Finder
# │   ├── firmware/        ← ROM images, firmware tools, diagnostics
# │   └── drivers/         ← device drivers, printer drivers, card firmware
# │
# ├── utility/
# │   ├── disk/            ← copy, format, catalog, sector editors
# │   ├── file/            ← file managers, converters, archivers
# │   ├── network/         ← modem, BBS, terminal, telecom
# │   └── misc/            ← clocks, calculators, misc tools
# │
# ├── creative/
# │   ├── music/           ← composition, playback, synthesis
# │   ├── sound/           ← sound effects, speech, audio tools
# │   └── multimedia/      ← presentations, slideshows, HyperCard-like
# │
# ├── demo/                ← demo scene, crack intros, visual demos
# │
# └── unknown/             ← unclassified, pending review

# Map source-archive category paths to our universal taxonomy
CATEGORY_MAP = {
    # Asimov / 4am game subcategories
    "games/action":     "games/action",
    "games/adventure":  "games/adventure",
    "games/board":      "games/board",
    "games/collections": "games/action",  # default; will override per-title
    "games/driving":    "games/sports",
    "games/file_based": "games/adventure",
    "games/misc":       "games/puzzle",
    "games/rpg":        "games/rpg",
    "games/simulation": "games/simulation",
    "games/sports":     "games/sports",
    "games/strategy":   "games/strategy",
    # Asimov top-level
    "educational":      "education/general",
    "productivity":     "productivity/word_proc",  # default; refine per-title
    "programming":      "development/tools",
    "demos":            "demo",
    "disk_utils":       "utility/disk",
    "communications":   "utility/network",
    "sound":            "creative/music",
    "magazines":        "unknown",
    "masters":          "system/dos",
    "misc":             "unknown",
    "hardware":         "system/drivers",
    "pd_collections":   "unknown",
    "non-english":      "unknown",
    # Asimov productivity subcategories
    "productivity/astronomy":      "education/science",
    "productivity/circuit_design": "productivity/graphics",
    "productivity/cooking":        "productivity/business",
    "productivity/database":       "productivity/database",
    "productivity/finance":        "productivity/business",
    "productivity/genealogy":      "productivity/database",
    "productivity/graphics":       "productivity/graphics",
    "productivity/integrated":     "productivity/word_proc",
    "productivity/misc":           "utility/misc",
    "productivity/spreadsheet":    "productivity/spreadsheet",
    "productivity/word_processing": "productivity/word_proc",
    # Asimov programming subcategories
    "programming/assembler":  "development/assembler",
    "programming/basic":      "development/basic",
    "programming/c":          "development/languages",
    "programming/editors":    "development/tools",
    "programming/forth":      "development/languages",
    "programming/fortran":    "development/languages",
    "programming/java":       "development/languages",
    "programming/lisp":       "development/languages",
    "programming/logo":       "development/languages",
    "programming/misc":       "development/tools",
    "programming/modula_2":   "development/languages",
    "programming/pascal":     "development/languages",
    "programming/plasma":     "development/languages",
    # GS-specific
    "gs":               "system/gsos",
}


# ── Duplicate Detection & Version Registry ─────────────────────────────────

def hash_disk(disk_path):
    """Compute SHA-256 hash of disk image for deduplication."""
    h = hashlib.sha256()
    with open(disk_path, "rb") as f:
        while True:
            chunk = f.read(65536)
            if not chunk:
                break
            h.update(chunk)
    return h.hexdigest()


def load_registry(output_root):
    """Load the disk hash registry from archaeology/_registry.json."""
    reg_path = Path(output_root) / "_registry.json"
    if reg_path.exists():
        try:
            return json.loads(reg_path.read_text())
        except (json.JSONDecodeError, OSError):
            pass
    return {"disks": {}, "hashes": {}}


def save_registry(output_root, registry):
    """Save the disk hash registry."""
    reg_path = Path(output_root) / "_registry.json"
    reg_path.parent.mkdir(parents=True, exist_ok=True)
    reg_path.write_text(json.dumps(registry, indent=2), encoding="utf-8", errors="replace")


def check_duplicate(registry, disk_hash, disk_path):
    """Check if this disk hash has been processed before.
    Returns (is_dup, existing_entry) where existing_entry has
    {category, name, version, source_path} if a duplicate exists.
    """
    if disk_hash in registry.get("hashes", {}):
        existing = registry["hashes"][disk_hash]
        return True, existing
    return False, None


def register_disk(registry, disk_hash, disk_path, category, name, version=None):
    """Record a processed disk in the registry."""
    entry = {
        "category": category,
        "name": name,
        "version": version,
        "source_path": str(disk_path),
        "hash": disk_hash,
    }
    registry.setdefault("hashes", {})[disk_hash] = entry
    # Also index by name for version tracking
    registry.setdefault("disks", {}).setdefault(name.lower(), []).append(entry)
    return entry


def infer_category(disk_path):
    """Auto-detect category and name from any archive path structure.

    Works with Asimov, 4am, TOSEC, and arbitrary directory structures.
    Maps source-specific categories to our universal taxonomy.
    """
    disk_path = Path(disk_path).resolve()
    parts = [p.lower() for p in disk_path.parts]
    original_parts = disk_path.parts

    # Strategy 1: Look for 'images' anchor (Asimov, 4am)
    source_cat = None
    for i, part in enumerate(parts):
        if part == "images" and i + 1 < len(parts):
            cat_parts = []
            for j in range(i + 1, len(original_parts) - 1):
                p = original_parts[j]
                # Stop if this part looks like a title directory or has an extension
                if "." in p and j == len(original_parts) - 2:
                    break
                cat_parts.append(p.lower())
            if cat_parts:
                source_cat = "/".join(cat_parts)
            break

    # Strategy 2: Keyword matching in path (for non-standard archives)
    if source_cat is None:
        path_lower = "/".join(parts)
        keyword_map = [
            (r'\bgames?\b', "games/action"),
            (r'\beducation\w*\b', "education/general"),
            (r'\bproductiv\w*\b', "productivity/word_proc"),
            (r'\butili\w*\b', "utility/misc"),
            (r'\bprogram\w*\b', "development/tools"),
            (r'\bdemos?\b', "demo"),
            (r'\bsystem\b', "system/dos"),
        ]
        for pattern, cat in keyword_map:
            if re.search(pattern, path_lower):
                source_cat = cat
                break

    # Map to universal taxonomy
    category = None
    if source_cat:
        # Try progressively shorter paths: "games/action" then "games"
        test = source_cat
        while test:
            if test in CATEGORY_MAP:
                category = CATEGORY_MAP[test]
                break
            # Strip last segment
            if "/" in test:
                test = test.rsplit("/", 1)[0]
            else:
                break
        if category is None:
            category = source_cat  # Use as-is if no mapping

    # Derive name from filename
    name = disk_path.stem
    # Clean up common suffixes from various archives
    cleanup_patterns = [
        r'\s*\(4am crack\)$',
        r'\s*\(clean crack\)$',
        r'\s*\(4am\)$',
        r'\s*\(crack\w*\)$',
        r'\s*\(pirated\)$',
        r'\s*crack\w*$',
        r'\s*\[cr\s+\w+\]$',
        r'\s*side [AB]$',
        r'\s*disk \d+ of \d+$',
    ]
    for pattern in cleanup_patterns:
        name = re.sub(pattern, '', name, flags=re.IGNORECASE)
    name = name.strip()

    return category, name


def process_disk(disk_path, category=None, name=None, version=None, force=False,
                 skip_disasm=False, catalog_only=False, skip_recover=False,
                 skip_postprocess=False):
    """Full archaeology pipeline for one disk image."""
    disk_path = Path(disk_path).resolve()

    if not disk_path.exists():
        print(f"Error: disk image not found: {disk_path}")
        return False

    # Auto-detect category and name if not provided
    if category is None or name is None:
        auto_cat, auto_name = infer_category(disk_path)
        if category is None:
            category = auto_cat or "unknown"
        if name is None:
            name = auto_name or disk_path.stem

    print(f"{'='*60}")
    print(f"  Apple II Code Archaeology Pipeline")
    print(f"  Rosetta v2 Toolchain")
    print(f"{'='*60}")
    print()
    print(f"  Disk:     {disk_path.name}")
    print(f"  Category: {category}")
    print(f"  Name:     {name}")
    if version:
        print(f"  Version:  {version}")
    print()

    # Duplicate detection
    print("[0/9] Checking for duplicates...")
    disk_hash = hash_disk(disk_path)
    print(f"      SHA-256: {disk_hash[:16]}...")
    registry = load_registry(OUTPUT_ROOT)
    is_dup, existing = check_duplicate(registry, disk_hash, disk_path)

    if is_dup and not force:
        print(f"\n  DUPLICATE: This disk was already processed as:")
        print(f"    Category: {existing['category']}")
        print(f"    Name:     {existing['name']}")
        if existing.get('version'):
            print(f"    Version:  {existing['version']}")
        print(f"    Source:   {existing['source_path']}")
        print(f"\n  Use --force to re-process, or --version TAG for a different version.")
        return True

    if is_dup and force:
        print(f"      (duplicate of {existing['name']}, re-processing with --force)")

    # Step 1: Catalog
    print("[1/9] Cataloging disk image...")
    catalog_info = cp2_catalog(disk_path)
    print(f"      Filesystem: {catalog_info['filesystem']}")
    print(f"      Files: {len(catalog_info['files'])}")

    if catalog_only:
        print()
        print(catalog_info["raw_catalog"])
        return True

    # Step 2: Setup output directory
    if version:
        output_dir = OUTPUT_ROOT / category / name / version
    else:
        output_dir = OUTPUT_ROOT / category / name
    extracted_dir = output_dir / "extracted"
    disasm_dir = output_dir / "disassembly"
    basic_dir = output_dir / "basic"
    graphics_dir = output_dir / "graphics"
    analysis_dir = output_dir / "analysis"

    if output_dir.exists() and not force:
        # Check if already processed
        if (output_dir / "README.md").exists():
            print(f"\n  Already processed: {output_dir}")
            print(f"  Use --force to re-process")
            return True

    # Preserve notes.md if it exists
    notes_backup = None
    notes_path = output_dir / "notes.md"
    if notes_path.exists():
        notes_backup = notes_path.read_text()

    # Create directory structure
    for d in [output_dir, extracted_dir, disasm_dir, basic_dir, graphics_dir, analysis_dir]:
        d.mkdir(parents=True, exist_ok=True)

    # Save catalog
    catalog_file = output_dir / "disk_catalog.txt"
    catalog_file.write_text(catalog_info["raw_catalog"], encoding="utf-8", errors="replace")

    # Restore notes.md
    if notes_backup is not None:
        notes_path.write_text(notes_backup, encoding="utf-8", errors="replace")
    elif not notes_path.exists():
        notes_path.write_text(f"# Notes: {name}\n\nAdd your observations here.\n",
                              encoding="utf-8", errors="replace")

    # Step 3: Extract files
    print("[2/9] Extracting files...")
    extracted_files = cp2_extract_all(disk_path, extracted_dir)
    if not extracted_files and disk_path.suffix.lower() == ".dsk":
        # Fallback for DOS 3.3 disks where cp2 cannot parse the filesystem
        print("      cp2 extract returned 0 files; trying DOS 3.3 fallback...")
        extracted_files = fallback_extract_dos33(disk_path, extracted_dir)
    print(f"      Extracted: {len(extracted_files)} files")

    # Step 4: Classify files
    print("[3/9] Classifying files...")
    classifications = []
    for fpath in extracted_files:
        base_name, ptype, aux = parse_naps(fpath.name)
        cl = classify_file(fpath, ptype, aux, catalog_info)
        cl["filepath"] = fpath
        cl["base_name"] = base_name
        cl["likely_data_name"] = is_likely_data_name(base_name)
        classifications.append(cl)
        kind_str = cl["kind"]
        addr_str = f" @ ${cl['load_addr']:04X}" if cl.get("load_addr") is not None else ""
        print(f"      {base_name:20s} -> {kind_str}{addr_str}")

    # Step 5: Process each file
    print("[4/9] Processing files...")
    all_results = []
    basic_results = []

    for cl in classifications:
        fpath = cl["filepath"]
        base_name = cl["base_name"]
        kind = cl["kind"]

        if kind == "directory":
            continue

        result = {"base_name": base_name, "kind": kind, "success": True}

        if kind == "binary" or kind == "system":
            if skip_disasm:
                print(f"      {base_name}: skipped (--skip-disasm)")
                result["success"] = True
            else:
                analysis_mode = "fast" if cl["likely_data_name"] or cl["size"] > 32768 else "full"
                mode_note = "fast" if analysis_mode == "fast" else "full"
                print(f"      {base_name}: disassembling at ${cl['load_addr']:04X} [{mode_note}]...", end="", flush=True)
                r = process_binary(fpath, cl["load_addr"], disasm_dir, analysis_dir,
                                   catalog_info, analysis_mode=analysis_mode)
                result.update(r)
                if r["success"]:
                    print(" OK")
                else:
                    print(f" FAILED (rc={r['returncode']})")
                    if r.get("stderr"):
                        # Show first line of error
                        err_line = r["stderr"].strip().splitlines()[0] if r["stderr"].strip() else ""
                        print(f"        {err_line[:100]}")

        elif kind == "applesoft":
            print(f"      {base_name}: detokenizing Applesoft BASIC...", end="", flush=True)
            r = process_applesoft(fpath, basic_dir)
            result.update(r)
            r["base_name"] = base_name
            r["listing_text"] = r.get("listing_text", "")
            basic_results.append(r)
            if r["success"]:
                print(f" OK ({r['line_count']} lines)")
            else:
                print(" FAILED")

        elif kind == "int_basic":
            print(f"      {base_name}: detokenizing Integer BASIC...", end="", flush=True)
            r = process_int_basic(fpath, basic_dir)
            result.update(r)
            if r["success"]:
                print(" OK")
            else:
                print(" FAILED")

        elif kind == "text":
            print(f"      {base_name}: copying text...", end="", flush=True)
            r = process_text(fpath, basic_dir)  # text goes in basic/ for now
            result.update(r)
            print(" OK" if r["success"] else " FAILED")

        elif kind == "data":
            print(f"      {base_name}: data file (skipped)")

        all_results.append(result)

    # Step 6: Boot sequence detection
    print("[5/9] Detecting boot sequence...")
    boot_seq = detect_boot_sequence(catalog_info, basic_results)
    if boot_seq:
        for step in boot_seq:
            print(f"      {step['step']}. {step['program']}: {step['action']}")
    else:
        print("      (no boot sequence detected)")

    # Step 7: Recovery scaffolds + optional source recovery
    if not skip_recover:
        print("[6/9] Recovery scaffolds + source recovery...")
        scaffold_recovery(output_dir, disk_path, disk_hash, catalog_info,
                          classifications, boot_seq, all_results)
        rec = run_recovery(output_dir)
        if rec["status"] == "ok":
            print(f"      Recovery: OK ({rec['script'].name})")
        elif rec["status"] == "missing":
            print("      Recovery: no script found (skipped)")
        elif rec["status"] == "stub":
            print("      Recovery: scaffold stub present (not executed)")
        else:
            print(f"      Recovery: FAILED ({rec.get('error', 'unknown error')})")
    else:
        print("[6/9] Recovery scaffolds + source recovery skipped (--skip-recover)")

    # Step 8: Postprocess scaffolds + optional postprocess
    if not skip_postprocess:
        print("[7/9] Postprocess scaffolds + postprocess...")
        scaffold_postprocess(output_dir, disk_path, disk_hash, catalog_info,
                             classifications, boot_seq, all_results)
        post = run_postprocess(output_dir)
        if post["status"] == "ok":
            print(f"      Postprocess: OK ({post['script'].name})")
        elif post["status"] == "missing":
            print("      Postprocess: no script found (skipped)")
        elif post["status"] == "stub":
            print("      Postprocess: scaffold stub present (not executed)")
        else:
            print(f"      Postprocess: FAILED ({post.get('error', 'unknown error')})")
    else:
        print("[7/9] Postprocess scaffolds + postprocess skipped (--skip-postprocess)")

    # Step 9: Generate report
    print("[8/9] Generating report...")
    readme = generate_readme(disk_path, catalog_info, classifications, all_results, boot_seq, output_dir,
                             disk_hash=disk_hash, version=version)
    print(f"      {readme}")

    # Register in duplicate-detection registry
    register_disk(registry, disk_hash, disk_path, category, name, version)
    save_registry(OUTPUT_ROOT, registry)

    # Summary
    print()
    print(f"{'='*60}")
    print(f"  Done! Output: {output_dir}")
    print()
    total = len(classifications)
    skipped_kinds = {"data", "directory"}
    skipped = sum(1 for cl in classifications if cl["kind"] in skipped_kinds)
    ok = sum(1 for r in all_results
             if r.get("success", False) and r.get("kind") not in skipped_kinds)
    failed = sum(1 for r in all_results
                 if r.get("kind") not in skipped_kinds and not r.get("success", False))
    processed = total - skipped
    print(f"  Files: {total} total, {processed} processed, {skipped} skipped, {failed} failed")
    print(f"{'='*60}")

    return True


# ── CLI ────────────────────────────────────────────────────────────────────

def main():
    # Ensure Unicode-safe console output on Windows
    try:
        sys.stdout.reconfigure(encoding="utf-8", errors="replace")
        sys.stderr.reconfigure(encoding="utf-8", errors="replace")
    except Exception:
        pass
    parser = argparse.ArgumentParser(
        description="Apple II Code Archaeology Pipeline (Rosetta v2)",
        formatter_class=argparse.RawDescriptionHelpFormatter,
        epilog="""
Examples:
  %(prog)s game.dsk
  %(prog)s game.dsk --category games/action --name "ABM (Muse 1982)"
  %(prog)s game.dsk --catalog
  %(prog)s game.dsk --force --skip-disasm
        """
    )
    parser.add_argument("disk", help="Path to disk image (.dsk, .po, .2mg, .nib, .woz)")
    parser.add_argument("--category", "-c", help="Category path (e.g., games/action)")
    parser.add_argument("--name", "-n", help="Title name (e.g., 'ABM (Muse 1982)')")
    parser.add_argument("--version", "-v",
                        help="Version tag for different editions (e.g., '4am crack', 'original', 'v2.0')")
    parser.add_argument("--catalog", dest="catalog_only", action="store_true",
                        help="Show disk catalog only, don't process")
    parser.add_argument("--force", "-f", action="store_true",
                        help="Re-process even if already done (also overrides duplicate check)")
    parser.add_argument("--skip-disasm", action="store_true",
                        help="Skip binary disassembly step")
    parser.add_argument("--skip-recover", action="store_true",
                        help="Skip title-specific source recovery (tools/recover_source.py)")
    parser.add_argument("--skip-postprocess", action="store_true",
                        help="Skip title-specific postprocess (tools/postprocess.py)")
    parser.add_argument("--skip-graphics", action="store_true",
                        help="Skip graphics extraction step (future)")
    parser.add_argument("--output", "-o", help="Override output root directory")

    args = parser.parse_args()

    # Check tool availability
    if not Path(CP2).exists():
        print(f"Error: cp2 not found at {CP2}")
        sys.exit(1)
    if not args.catalog_only and not Path(DEASMIIGS).exists():
        print(f"Error: deasmiigs not found at {DEASMIIGS}")
        sys.exit(1)

    global OUTPUT_ROOT
    if args.output:
        OUTPUT_ROOT = Path(args.output).resolve()

    success = process_disk(
        args.disk,
        category=args.category,
        name=args.name,
        version=args.version,
        force=args.force,
        skip_disasm=args.skip_disasm,
        catalog_only=args.catalog_only,
        skip_recover=args.skip_recover,
        skip_postprocess=args.skip_postprocess,
    )

    sys.exit(0 if success else 1)


if __name__ == "__main__":
    main()
