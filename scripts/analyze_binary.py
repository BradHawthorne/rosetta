#!/usr/bin/env python3
"""Unified analysis pipeline orchestration.

Runs the full analysis + report generation pipeline on a binary:
  1. deasmiigs with --export-analysis + --equates + --clean + --quality-report
  2. extract_sprites.py with --scan (auto-detect shape tables)
  3. extract_sound.py (speaker toggle analysis)
  4. generate_report.py (documentation generation)
  5. Print completeness summary

Usage:
    python scripts/analyze_binary.py binary_file \\
        --load 0x080F --entry 0x080F --cpu 6502 \\
        --project-dir "archaeology/games/action/ABM (Muse 1980)"

    python scripts/analyze_binary.py program.omf \\
        --project-dir "archaeology/games/action/MyGame"
"""

import argparse
import json
import os
import subprocess
import sys
from pathlib import Path


def find_tool(name, build_dir='build'):
    """Find a tool executable in the build directory."""
    candidates = [
        os.path.join(build_dir, name, 'Release', f'{name}.exe'),
        os.path.join(build_dir, name, f'{name}.exe'),
        os.path.join(build_dir, name, name),
        os.path.join(build_dir, f'{name}.exe'),
        os.path.join(build_dir, name),
    ]
    for c in candidates:
        if os.path.isfile(c):
            return c
    return name  # Fall back to PATH


def run_step(step_num, description, cmd, required=True):
    """Run a pipeline step with status reporting."""
    print(f"\n{'='*60}")
    print(f"  Step {step_num}: {description}")
    print(f"{'='*60}")
    print(f"  Command: {' '.join(cmd)}")
    print()

    try:
        result = subprocess.run(cmd, capture_output=True, text=True, timeout=120)
        if result.returncode == 0:
            print(f"  [OK] {description}")
            if result.stdout.strip():
                # Print last few lines of stdout
                out_lines = result.stdout.strip().split('\n')
                for line in out_lines[-5:]:
                    print(f"  > {line}")
            return True
        else:
            print(f"  [FAIL] {description}")
            if result.stderr.strip():
                for line in result.stderr.strip().split('\n')[-5:]:
                    print(f"  ! {line}")
            if not required:
                print(f"  (non-critical, continuing)")
                return False
            return False
    except FileNotFoundError:
        print(f"  [SKIP] {description} - tool not found")
        if required:
            print(f"  ! Required tool missing: {cmd[0]}")
        return False
    except subprocess.TimeoutExpired:
        print(f"  [TIMEOUT] {description}")
        return False


def main():
    parser = argparse.ArgumentParser(
        description='Run the complete analysis + report pipeline')
    parser.add_argument('binary', help='Input binary or OMF file')
    parser.add_argument('--load', default=None, help='Load address (hex, e.g., 0x080F)')
    parser.add_argument('--entry', default=None, help='Entry point (hex, e.g., 0x080F)')
    parser.add_argument('--cpu', default='65816',
                        choices=['6502', '65C02', '65816'],
                        help='Target CPU (default: 65816)')
    parser.add_argument('--format', default=None, choices=['binary', 'omf'],
                        help='Input format (auto-detected if not specified)')
    parser.add_argument('--project-dir', required=True,
                        help='Project directory for outputs')
    parser.add_argument('--build-dir', default='build',
                        help='Build directory containing tools')
    parser.add_argument('--apple2-rom', action='store_true',
                        help='Enable Apple II ROM equates')
    args = parser.parse_args()

    project = Path(args.project_dir)
    scripts = Path(__file__).parent

    # Create project subdirectories
    analysis_dir = project / 'analysis'
    disasm_dir = project / 'disassembly'
    graphics_dir = project / 'graphics'
    for d in [analysis_dir, disasm_dir, graphics_dir]:
        d.mkdir(parents=True, exist_ok=True)

    binary_name = Path(args.binary).stem.split('#')[0]
    analysis_json = analysis_dir / f'{binary_name}_analysis.json'
    output_asm = disasm_dir / f'{binary_name}.s'

    deasmiigs = find_tool('deasmiigs', args.build_dir)

    print(f"Analysis Pipeline")
    print(f"Binary: {args.binary}")
    print(f"Project: {args.project_dir}")
    print(f"CPU: {args.cpu}")
    had_failure = False

    # Step 1: disassembly + analysis export
    cmd = [deasmiigs, args.binary,
           '--cpu', args.cpu,
           '--equates', '--clean', '--quality-report',
           '--export-analysis', str(analysis_json),
           '-o', str(output_asm)]

    if args.format:
        cmd.extend(['--format', args.format])
    elif '#06' in args.binary or args.load:
        cmd.extend(['--format', 'binary'])

    if args.load:
        cmd.extend(['--load', args.load])
    if args.entry:
        cmd.extend(['--entry', args.entry])
    if args.apple2_rom:
        cmd.append('--apple2-rom')

    step1_ok = run_step(1, 'Disassembly + Analysis Export', cmd)
    if not step1_ok:
        print("\nStep 1 failed - cannot continue pipeline.")
        sys.exit(1)

    # Step 2: Shape table extraction (optional)
    extract_sprites = scripts / 'extract_sprites.py'
    if extract_sprites.exists():
        cmd = [sys.executable, str(extract_sprites),
               args.binary, '--scan',
               '--output', str(graphics_dir)]
        run_step(2, 'Shape Table Extraction', cmd, required=False)
    else:
        print(f"\n  [SKIP] Step 2: extract_sprites.py not found")

    # Step 3: Sound analysis (optional)
    extract_sound = scripts / 'extract_sound.py'
    if extract_sound.exists() and analysis_json.exists():
        sound_output = analysis_dir / 'sound_analysis.md'
        cmd = [sys.executable, str(extract_sound),
               str(analysis_json), args.binary,
               '--output', str(sound_output)]
        run_step(3, 'Sound Analysis', cmd, required=False)
    else:
        print(f"\n  [SKIP] Step 3: extract_sound.py not found")

    # Step 4: Report generation
    gen_report = scripts / 'generate_report.py'
    if gen_report.exists() and analysis_json.exists():
        cmd = [sys.executable, str(gen_report),
               str(analysis_json),
               '--output', str(analysis_dir),
               '--project-dir', str(project)]
        step4_ok = run_step(4, 'Report Generation', cmd)
        if not step4_ok:
            had_failure = True
    else:
        print(f"\n  [SKIP] Step 4: generate_report.py not found")

    # Step 5: Round-trip validation (assemble output, compare with original)
    asmiigs = find_tool('asmiigs', args.build_dir)
    rebuilt_omf = disasm_dir / f'{binary_name}_rebuilt.omf'
    rt_valid = None

    if output_asm.exists() and os.path.isfile(asmiigs):
        cmd = [asmiigs, str(output_asm), '-o', str(rebuilt_omf),
               '--cpu', args.cpu]
        step5_ok = run_step(5, 'Round-trip Assembly', cmd, required=False)
        if not step5_ok:
            had_failure = True

        if step5_ok and rebuilt_omf.exists():
            import hashlib
            with open(args.binary, 'rb') as f:
                orig_data = f.read()
            with open(str(rebuilt_omf), 'rb') as f:
                rebuilt_data = f.read()

            # For flat binary inputs, asmiigs wraps in OMF — extract body
            # OMF segment header: first 4 bytes = block count (LE), next bytes = header
            # Simple heuristic: if rebuilt is larger, try to find original data within it
            if len(rebuilt_data) > len(orig_data):
                # Search for original data as substring of OMF body
                idx = rebuilt_data.find(orig_data)
                if idx >= 0:
                    rt_valid = True
                    print(f"  Original: {len(orig_data)} bytes")
                    print(f"  Rebuilt:  {len(rebuilt_data)} bytes (OMF, code at offset {idx})")
                    print(f"  Round-trip: PASS (byte-identical code body)")
                else:
                    rt_valid = False
                    had_failure = True
                    orig_md5 = hashlib.md5(orig_data).hexdigest()
                    rebuilt_md5 = hashlib.md5(rebuilt_data).hexdigest()
                    print(f"  Original: {len(orig_data)} bytes MD5:{orig_md5}")
                    print(f"  Rebuilt:  {len(rebuilt_data)} bytes MD5:{rebuilt_md5}")
                    print(f"  Round-trip: FAIL")
            else:
                orig_md5 = hashlib.md5(orig_data).hexdigest()
                rebuilt_md5 = hashlib.md5(rebuilt_data).hexdigest()
                rt_valid = orig_md5 == rebuilt_md5
                if not rt_valid:
                    had_failure = True
                print(f"  Original MD5: {orig_md5}")
                print(f"  Rebuilt MD5:  {rebuilt_md5}")
                print(f"  Round-trip:   {'PASS' if rt_valid else 'FAIL'}")

            # Patch analysis JSON with round-trip result
            if analysis_json.exists():
                with open(analysis_json, 'r') as f:
                    data = json.load(f)
                if 'meta' not in data:
                    data['meta'] = {}
                data['meta']['round_trip_valid'] = rt_valid
                with open(analysis_json, 'w') as f:
                    json.dump(data, f, indent=2)

                # Re-run report generation to pick up round-trip result
                if gen_report.exists():
                    cmd = [sys.executable, str(gen_report),
                           str(analysis_json),
                           '--output', str(analysis_dir),
                           '--project-dir', str(project)]
                    subprocess.run(cmd, capture_output=True, text=True, timeout=30)
        else:
            print(f"  [SKIP] Round-trip comparison (assembly failed)")
    else:
        print(f"\n  [SKIP] Step 5: asmiigs not found or no assembly output")

    # Summary
    print(f"\n{'='*60}")
    print(f"  Pipeline Complete")
    print(f"{'='*60}")

    if analysis_json.exists():
        with open(analysis_json, 'r') as f:
            data = json.load(f)
        q = data.get('quality', {})
        stars = q.get('stars', 0)
        print(f"  Quality: {'*' * stars}{'.' * (5 - stars)} ({stars}/5)")
        print(f"  Functions: {q.get('function_named', 0)}/{q.get('function_total', 0)} named "
              f"({q.get('function_named_pct', 0)}%)")
        print(f"  Equates: {q.get('equate_count', 0)}")
        print(f"  Strings: {q.get('string_count', 0)}")
        print(f"  Branches: {q.get('branch_annotations', 0)}")
        print()
        print(f"  Outputs:")
        print(f"    Assembly:  {output_asm}")
        print(f"    Analysis:  {analysis_json}")

        for name in ['memory_map.txt', 'function_index.md', 'call_graph.dot',
                      'data_catalog.md', 'completeness.md']:
            path = analysis_dir / name
            if path.exists():
                print(f"    Report:    {path}")

    if had_failure:
        print("\nPipeline status: FAILED")
        return 1
    return 0


if __name__ == '__main__':
    raise SystemExit(main())
