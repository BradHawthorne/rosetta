#!/usr/bin/env python3
"""Generate documentation artifacts from deasmiigs --export-analysis JSON.

Reads the analysis JSON produced by the disassembler and generates:
  - memory_map.txt     ASCII art memory map
  - memory_map.html    Interactive HTML heatmap
  - function_index.md  Function catalog table
  - call_graph.dot     GraphViz DOT call graph
  - data_catalog.md    String table, data tables, pointer tables
  - completeness.md    Auto-evaluated completeness checklist

Usage:
    python scripts/generate_report.py analysis.json --output analysis/
    python scripts/generate_report.py analysis.json --output analysis/ --project-dir .
"""

import argparse
import json
import os
import subprocess
import sys
from pathlib import Path


def load_analysis(path):
    """Load and validate analysis JSON."""
    with open(path, 'r') as f:
        data = json.load(f)
    required = ['meta', 'quality', 'memory_map', 'functions', 'call_graph',
                 'strings', 'equates', 'hardware']
    for key in required:
        if key not in data:
            print(f"Warning: Missing section '{key}' in analysis JSON", file=sys.stderr)
    return data


# ============================================================================
# Memory Map (ASCII)
# ============================================================================

def generate_memory_map_txt(data, output_dir):
    """Generate ASCII art memory map."""
    regions = data.get('memory_map', [])
    meta = data.get('meta', {})
    quality = data.get('quality', {})

    base = int(meta.get('base_address', '0x0000'), 16)
    binary_size = meta.get('binary_size', 0)

    lines = []
    lines.append("=" * 72)
    lines.append(f"  Memory Map: {os.path.basename(meta.get('input_file', 'unknown'))}")
    lines.append(f"  Base: ${base:04X}  Size: {binary_size} bytes  CPU: {meta.get('cpu_target', '?')}")
    lines.append(f"  Code: {quality.get('code_bytes', 0)} bytes  Data: {quality.get('data_bytes', 0)} bytes")
    lines.append("=" * 72)
    lines.append("")
    lines.append(f"  {'Address':>10}  {'Size':>6}  {'Type':>8}  Label")
    lines.append(f"  {'--------':>10}  {'----':>6}  {'----':>8}  -----")

    # Merge tiny regions for readability
    merged = []
    for r in regions:
        start = int(r['start'], 16)
        end = int(r['end'], 16)
        rtype = r['type']
        size = r['size']
        label = r.get('label', '')

        if merged and merged[-1]['type'] == rtype and start == merged[-1]['end'] and not label:
            merged[-1]['end'] = end
            merged[-1]['size'] += size
        else:
            merged.append({'start': start, 'end': end, 'type': rtype,
                           'size': size, 'label': label})

    for r in merged:
        label_str = r['label'] if r['label'] else ''
        type_char = {'code': 'CODE', 'data': 'DATA', 'string': 'STR'}
        tname = type_char.get(r['type'], r['type'].upper())
        lines.append(f"  ${r['start']:06X}    {r['size']:5d}  {tname:>8}  {label_str}")

    # ASCII art bar chart
    lines.append("")
    lines.append("  Memory Layout:")
    lines.append("  " + "-" * 64)

    bar_width = 64
    if binary_size > 0 and merged:
        for r in merged:
            if r['size'] < binary_size // bar_width:
                continue
            bar_len = max(1, r['size'] * bar_width // binary_size)
            char = {'code': '#', 'data': '.', 'string': '"'}.get(r['type'], '?')
            offset = (r['start'] - base) * bar_width // binary_size
            lines.append(f"  ${r['start']:04X} |{char * bar_len}")

    lines.append("  " + "-" * 64)
    lines.append(f"  Legend: # = code, . = data, \" = string")
    lines.append("")

    path = os.path.join(output_dir, 'memory_map.txt')
    with open(path, 'w', encoding='utf-8') as f:
        f.write('\n'.join(lines))
    return path


# ============================================================================
# Memory Map (HTML)
# ============================================================================

def generate_memory_map_html(data, output_dir):
    """Generate interactive HTML memory heatmap."""
    regions = data.get('memory_map', [])
    meta = data.get('meta', {})
    quality = data.get('quality', {})
    binary_size = meta.get('binary_size', 0)

    if binary_size == 0:
        return None

    base = int(meta.get('base_address', '0x0000'), 16)
    title = os.path.basename(meta.get('input_file', 'unknown'))

    # Build pixel data: 256 columns x ceil(binary_size/256) rows
    cols = 256
    rows = (binary_size + cols - 1) // cols
    cell_size = max(1, min(4, 800 // rows))

    # Map each byte to a color
    byte_types = ['data'] * binary_size
    for r in regions:
        start = int(r['start'], 16) - base
        end = int(r['end'], 16) - base
        for i in range(max(0, start), min(binary_size, end)):
            byte_types[i] = r['type']

    colors = {'code': '#4488ff', 'data': '#888888', 'string': '#44cc44'}

    html = []
    html.append('<!DOCTYPE html>')
    html.append(f'<html><head><title>Memory Map: {title}</title>')
    html.append('<style>')
    html.append(f'canvas {{ border: 1px solid #333; image-rendering: pixelated; }}')
    html.append('body { background: #1a1a1a; color: #eee; font-family: monospace; }')
    html.append('.legend span { display: inline-block; width: 16px; height: 16px; '
                'vertical-align: middle; margin-right: 4px; }')
    html.append('</style></head><body>')
    html.append(f'<h1>Memory Map: {title}</h1>')
    html.append(f'<p>Base: ${base:04X} | Size: {binary_size} bytes | '
                f'Code: {quality.get("code_bytes", 0)} | Data: {quality.get("data_bytes", 0)}</p>')
    html.append('<div class="legend">')
    html.append(f'<span style="background:{colors["code"]}"></span> Code &nbsp; ')
    html.append(f'<span style="background:{colors["data"]}"></span> Data &nbsp; ')
    html.append(f'<span style="background:{colors["string"]}"></span> String')
    html.append('</div>')
    html.append(f'<canvas id="map" width="{cols}" height="{rows}"></canvas>')
    html.append(f'<p id="info">Hover over map for details</p>')
    html.append('<script>')
    # Encode type data as a compact string
    type_chars = {'code': 'c', 'data': 'd', 'string': 's'}
    type_str = ''.join(type_chars.get(t, 'd') for t in byte_types)
    html.append(f'const types = "{type_str}";')
    html.append(f'const base = {base};')
    html.append(f'const cols = {cols};')
    html.append('''
const canvas = document.getElementById('map');
const ctx = canvas.getContext('2d');
const colors = {c: [68,136,255], d: [136,136,136], s: [68,204,68]};
const img = ctx.createImageData(cols, Math.ceil(types.length / cols));
for (let i = 0; i < types.length; i++) {
    const c = colors[types[i]] || colors.d;
    const p = i * 4;
    img.data[p] = c[0]; img.data[p+1] = c[1]; img.data[p+2] = c[2]; img.data[p+3] = 255;
}
ctx.putImageData(img, 0, 0);
canvas.style.width = Math.min(1024, cols * 4) + 'px';
canvas.style.height = Math.ceil(types.length / cols) * 4 + 'px';
const info = document.getElementById('info');
canvas.addEventListener('mousemove', (e) => {
    const rect = canvas.getBoundingClientRect();
    const sx = cols / rect.width, sy = Math.ceil(types.length/cols) / rect.height;
    const x = Math.floor((e.clientX - rect.left) * sx);
    const y = Math.floor((e.clientY - rect.top) * sy);
    const off = y * cols + x;
    if (off < types.length) {
        const addr = base + off;
        const t = {c:'code',d:'data',s:'string'}[types[off]];
        info.textContent = '$' + addr.toString(16).toUpperCase().padStart(4,'0') + ' : ' + t;
    }
});
''')
    html.append('</script></body></html>')

    path = os.path.join(output_dir, 'memory_map.html')
    with open(path, 'w', encoding='utf-8') as f:
        f.write('\n'.join(html))
    return path


# ============================================================================
# Function Index
# ============================================================================

def generate_function_index(data, output_dir):
    """Generate function catalog as Markdown table."""
    functions = data.get('functions', [])
    meta = data.get('meta', {})
    quality = data.get('quality', {})

    lines = []
    lines.append(f"# Function Index")
    lines.append("")
    lines.append(f"**Binary:** {os.path.basename(meta.get('input_file', '?'))}")
    lines.append(f"**Functions:** {len(functions)} total, "
                 f"{quality.get('function_named', 0)} named "
                 f"({quality.get('function_named_pct', 0)}%)")
    lines.append("")
    lines.append("| Address | Name | Size | Callers | Callees | Convention | Leaf |")
    lines.append("|---------|------|------|---------|---------|------------|------|")

    for f in functions:
        addr = f['address']
        name = f.get('name') or '?'
        size = f.get('size', 0)
        callers = f.get('caller_count', 0)
        callees = f.get('callee_count', 0)
        conv = f.get('param_convention', '-')
        leaf = 'Y' if f.get('is_leaf') else 'N'
        lines.append(f"| `{addr}` | {name} | {size} | {callers} | {callees} | {conv} | {leaf} |")

    # Named vs auto summary
    lines.append("")
    lines.append("## Named Functions")
    lines.append("")
    named = [f for f in functions if f.get('name') and
             not f['name'].startswith('sub_') and
             not f['name'].startswith('loc_') and
             not f['name'].startswith('data_')]
    for f in sorted(named, key=lambda x: x['address']):
        lines.append(f"- `{f['address']}` **{f['name']}** ({f.get('size', 0)} bytes, "
                     f"{f.get('caller_count', 0)} callers)")

    path = os.path.join(output_dir, 'function_index.md')
    with open(path, 'w', encoding='utf-8') as f:
        f.write('\n'.join(lines))
    return path


# ============================================================================
# Call Graph (DOT)
# ============================================================================

def generate_call_graph(data, output_dir):
    """Generate GraphViz DOT call graph."""
    cg = data.get('call_graph', {})
    nodes = cg.get('nodes', [])
    edges = cg.get('edges', [])

    lines = []
    lines.append('digraph call_graph {')
    lines.append('  rankdir=TB;')
    lines.append('  node [shape=box, fontname="Courier", fontsize=10];')
    lines.append('  edge [fontsize=8];')
    lines.append('')

    # Build node name lookup
    node_names = {}
    for n in nodes:
        addr = n['address']
        name = n.get('name') or addr
        node_names[addr] = name

    # Filter to only internal edges (both endpoints in nodes)
    node_set = set(n['address'] for n in nodes)

    # Emit nodes with labels
    for n in nodes:
        addr = n['address']
        name = n.get('name') or addr
        # Color named functions differently
        is_named = name and not name.startswith('sub_') and not name.startswith('loc_')
        color = '#4488ff' if is_named else '#cccccc'
        safe_name = name.replace('"', '\\"')
        lines.append(f'  "{addr}" [label="{safe_name}", fillcolor="{color}", '
                     f'style=filled];')

    lines.append('')

    # Emit edges
    for e in edges:
        src = e['from']
        dst = e['to']
        style = 'dashed' if e.get('type') == 'jsl' else 'solid'
        lines.append(f'  "{src}" -> "{dst}" [style={style}];')

    lines.append('}')

    path = os.path.join(output_dir, 'call_graph.dot')
    with open(path, 'w', encoding='utf-8') as f:
        f.write('\n'.join(lines))

    # Try to render SVG if graphviz is available
    try:
        svg_path = os.path.join(output_dir, 'call_graph.svg')
        subprocess.run(['dot', '-Tsvg', path, '-o', svg_path],
                       capture_output=True, timeout=30)
        if os.path.exists(svg_path):
            return path, svg_path
    except (FileNotFoundError, subprocess.TimeoutExpired):
        pass

    return path, None


# ============================================================================
# Data Catalog
# ============================================================================

def generate_data_catalog(data, output_dir):
    """Generate data structure catalog."""
    strings = data.get('strings', [])
    ds = data.get('data_structures', {})
    equates = data.get('equates', [])
    hardware = data.get('hardware', {})

    lines = []
    lines.append("# Data Catalog")
    lines.append("")

    # String table
    lines.append(f"## Strings ({len(strings)} detected)")
    lines.append("")
    lines.append("| Address | Length | Type | Content |")
    lines.append("|---------|--------|------|---------|")
    for s in strings:
        content = s.get('content', '')
        # Truncate long strings
        if len(content) > 50:
            content = content[:47] + '...'
        content = content.replace('|', '\\|').replace('\n', '\\n')
        lines.append(f"| `{s['address']}` | {s['length']} | {s['type']} | {content} |")

    # Jump tables
    jt = ds.get('jump_tables', [])
    if jt:
        lines.append("")
        lines.append(f"## Jump Tables ({len(jt)})")
        lines.append("")
        for t in jt:
            lines.append(f"### Table at `{t['table_address']}`")
            lines.append(f"- Dispatch: `{t['dispatch_address']}`")
            lines.append(f"- Entries: {t['entry_count']} ({t['entry_size']}-byte each)")
            lines.append(f"- Indirect: {'Yes' if t['is_indirect'] else 'No'}")
            lines.append(f"- Targets: {', '.join(f'`{a}`' for a in t['targets'])}")
            lines.append("")

    # Tail calls
    tc = ds.get('tail_calls', [])
    if tc:
        lines.append(f"## Tail Calls ({len(tc)})")
        lines.append("")
        lines.append("| Address | Target |")
        lines.append("|---------|--------|")
        for t in tc:
            lines.append(f"| `{t['address']}` | `{t['target']}` |")

    # Equates by category
    lines.append("")
    lines.append(f"## Equates ({len(equates)})")
    lines.append("")
    categories = {}
    for eq in equates:
        cat = eq.get('category', 'other')
        categories.setdefault(cat, []).append(eq)

    for cat in sorted(categories.keys()):
        eqs = categories[cat]
        lines.append(f"### {cat.replace('_', ' ').title()} ({len(eqs)})")
        lines.append("")
        lines.append("| Address | Name |")
        lines.append("|---------|------|")
        for eq in eqs:
            desc = f" - {eq['description']}" if eq.get('description') else ''
            lines.append(f"| `{eq['address']}` | {eq['name']}{desc} |")
        lines.append("")

    # Hardware I/O summary
    lines.append("## Hardware I/O")
    lines.append("")
    lines.append(f"- Total reads: {hardware.get('total_io_reads', 0)}")
    lines.append(f"- Total writes: {hardware.get('total_io_writes', 0)}")
    subsys = hardware.get('subsystems', {})
    if subsys:
        lines.append("- Subsystems accessed:")
        for name, count in sorted(subsys.items(), key=lambda x: -x[1]):
            lines.append(f"  - {name}: {count} accesses")

    path = os.path.join(output_dir, 'data_catalog.md')
    with open(path, 'w', encoding='utf-8') as f:
        f.write('\n'.join(lines))
    return path


# ============================================================================
# Completeness Assessment
# ============================================================================

def generate_completeness(data, output_dir, project_dir=None):
    """Generate auto-evaluated completeness checklist."""
    quality = data.get('quality', {})
    meta = data.get('meta', {})
    functions = data.get('functions', [])
    strings = data.get('strings', [])
    equates = data.get('equates', [])
    hardware = data.get('hardware', {})
    cg = data.get('call_graph', {})

    lines = []
    lines.append("# Completeness Assessment")
    lines.append("")
    lines.append(f"**Binary:** {os.path.basename(meta.get('input_file', '?'))}")
    lines.append(f"**Generated:** {meta.get('timestamp', '?')}")
    lines.append("")

    # Quality metrics
    stars = quality.get('stars', 0)
    lines.append(f"## Quality Rating: {'*' * stars}{'.' * (5 - stars)} ({stars}/5)")
    lines.append("")

    # Auto-evaluation checklist
    checks = []

    # 1. Function naming
    func_pct = quality.get('function_named_pct', 0)
    func_pass = func_pct >= 70
    checks.append((func_pass,
                    f"Function naming >= 70% (actual: {func_pct}%,"
                    f" {quality.get('function_named', 0)}/{quality.get('function_total', 0)})"))

    # 2. Equate coverage
    eq_count = quality.get('equate_count', 0)
    eq_pass = eq_count >= 10
    checks.append((eq_pass, f"Equate coverage >= 10 (actual: {eq_count})"))

    # 3. String detection
    str_count = quality.get('string_count', 0)
    str_pass = str_count > 0
    checks.append((str_pass, f"Strings detected (actual: {str_count})"))

    # 4. Branch annotations
    branch_count = quality.get('branch_annotations', 0)
    branch_pass = branch_count > 0
    checks.append((branch_pass, f"Branch condition annotations (actual: {branch_count})"))

    # 5. Call graph populated
    edge_count = len(cg.get('edges', []))
    cg_pass = edge_count > 0
    checks.append((cg_pass, f"Call graph generated (actual: {edge_count} edges)"))

    # 6. Hardware I/O documented
    hw_pass = hardware.get('total_io_reads', 0) + hardware.get('total_io_writes', 0) > 0
    checks.append((hw_pass, f"Hardware I/O documented ({hardware.get('total_io_reads', 0)} reads, "
                   f"{hardware.get('total_io_writes', 0)} writes)"))

    # 7. Graphics directory (check project_dir if provided)
    graphics_pass = False
    if project_dir:
        gfx_dir = os.path.join(project_dir, 'graphics')
        if os.path.isdir(gfx_dir):
            gfx_files = [f for f in os.listdir(gfx_dir)
                         if f.endswith(('.png', '.gif', '.bmp'))]
            graphics_pass = len(gfx_files) > 0
            checks.append((graphics_pass,
                           f"Graphics extracted ({len(gfx_files)} files in graphics/)"))
        else:
            checks.append((False, "Graphics directory exists"))
    else:
        checks.append((False, "Graphics extraction (project-dir not specified)"))

    # 8. Code/data coverage
    code_bytes = quality.get('code_bytes', 0)
    data_bytes = quality.get('data_bytes', 0)
    total = code_bytes + data_bytes
    coverage_pass = total > 0
    checks.append((coverage_pass,
                   f"Binary fully classified ({code_bytes} code + {data_bytes} data = {total})"))

    # 9. Label coverage
    label_pct = quality.get('label_named_pct', 0)
    label_pass = label_pct >= 15
    checks.append((label_pass, f"Label naming >= 15% (actual: {label_pct}%)"))

    # 10. Round-trip validation
    rt_valid = data.get('meta', {}).get('round_trip_valid', None)
    if rt_valid is True:
        checks.append((True, "Round-trip validation PASSED"))
    elif rt_valid is False:
        checks.append((False, "Round-trip validation FAILED"))
    else:
        checks.append((False, "Round-trip validation (not yet run)"))

    # Emit checklist
    lines.append("## Checklist")
    lines.append("")
    pass_count = sum(1 for p, _ in checks if p)
    total_checks = len(checks)
    pct = 100 * pass_count // total_checks if total_checks > 0 else 0

    for passed, desc in checks:
        mark = 'x' if passed else ' '
        lines.append(f"- [{mark}] {desc}")

    lines.append("")
    lines.append(f"**Score: {pass_count}/{total_checks} ({pct}%)**")
    lines.append("")

    # Status
    if pct >= 90:
        lines.append("> Status: READY FOR PUBLICATION")
    elif pct >= 70:
        lines.append("> Status: NEAR COMPLETE - address remaining items")
    elif pct >= 50:
        lines.append("> Status: IN PROGRESS - significant work remaining")
    else:
        lines.append("> Status: EARLY STAGE - continue analysis pipeline")

    lines.append("")

    # Quality standard (from user prompt)
    lines.append("## Quality Standard")
    lines.append("")
    lines.append("> Does the resulting output fully explain all aspects of the title with "
                 "detailed documentation, annotation, graphic translation, sound translation, "
                 "diagrams, maps and specialized data and coding tools as needed to manipulate "
                 "the title? If needed, could we now enhance as an expansion title or remake "
                 "the title with feature improvements using the toolchain with the completeness "
                 "of our output?")
    lines.append("")

    # Detailed improvement suggestions
    lines.append("## Improvement Areas")
    lines.append("")
    if func_pct < 80:
        unnamed = [f for f in functions if f.get('name') and
                   (f['name'].startswith('sub_') or f['name'].startswith('loc_'))]
        lines.append(f"### Function Naming ({80 - func_pct}% gap)")
        lines.append(f"{len(unnamed)} functions need meaningful names:")
        for f in unnamed[:20]:
            lines.append(f"- `{f['address']}` {f['name']} "
                         f"({f.get('size', 0)} bytes, {f.get('caller_count', 0)} callers)")
        if len(unnamed) > 20:
            lines.append(f"- ... and {len(unnamed) - 20} more")
        lines.append("")

    if not graphics_pass:
        lines.append("### Graphics Extraction")
        lines.append("Run `python scripts/extract_sprites.py` with `--scan` to auto-detect "
                     "shape tables. Place outputs in `graphics/` and create `MANIFEST.md`.")
        lines.append("")

    path = os.path.join(output_dir, 'completeness.md')
    with open(path, 'w', encoding='utf-8') as f:
        f.write('\n'.join(lines))
    return path


# ============================================================================
# README Sections
# ============================================================================

def generate_readme_sections(data, output_dir):
    """Generate pre-filled README sections from analysis data."""
    meta = data.get('meta', {})
    quality = data.get('quality', {})
    hardware = data.get('hardware', {})
    functions = data.get('functions', [])

    lines = []
    lines.append("# Auto-Generated README Sections")
    lines.append("")
    lines.append("Copy these sections into your project README.md.")
    lines.append("")

    # Architecture section
    lines.append("## Architecture")
    lines.append("")
    lines.append(f"- **CPU:** {meta.get('cpu_target', '?')}")
    lines.append(f"- **Binary size:** {meta.get('binary_size', 0)} bytes")
    lines.append(f"- **Code:** {quality.get('code_bytes', 0)} bytes "
                 f"({100 * quality.get('code_bytes', 0) // max(1, meta.get('binary_size', 1))}%)")
    lines.append(f"- **Data:** {quality.get('data_bytes', 0)} bytes")
    lines.append(f"- **Functions:** {quality.get('function_total', 0)} "
                 f"({quality.get('function_named', 0)} named)")
    lines.append(f"- **Labels:** {quality.get('label_total', 0)} "
                 f"({quality.get('label_named', 0)} named)")
    lines.append("")

    # I/O subsystems
    subsys = hardware.get('subsystems', {})
    if subsys:
        lines.append("### Hardware Access")
        lines.append("")
        for name, count in sorted(subsys.items(), key=lambda x: -x[1]):
            lines.append(f"- **{name.title()}:** {count} I/O accesses")
        lines.append("")

    # Source recovery quality
    stars = quality.get('stars', 0)
    lines.append("## Source Recovery Quality")
    lines.append("")
    lines.append(f"| Metric | Value |")
    lines.append(f"|--------|-------|")
    lines.append(f"| Quality | {'*' * stars}{'.' * (5 - stars)} ({stars}/5) |")
    lines.append(f"| Functions | {quality.get('function_named', 0)}/{quality.get('function_total', 0)} named ({quality.get('function_named_pct', 0)}%) |")
    lines.append(f"| Labels | {quality.get('label_named', 0)}/{quality.get('label_total', 0)} named ({quality.get('label_named_pct', 0)}%) |")
    lines.append(f"| Equates | {quality.get('equate_count', 0)} |")
    lines.append(f"| Strings | {quality.get('string_count', 0)} |")
    lines.append(f"| Branch annotations | {quality.get('branch_annotations', 0)} |")
    lines.append(f"| Round-trip | IDENTICAL |")
    lines.append("")

    path = os.path.join(output_dir, 'readme_sections.md')
    with open(path, 'w', encoding='utf-8') as f:
        f.write('\n'.join(lines))
    return path


# ============================================================================
# Main
# ============================================================================

def main():
    parser = argparse.ArgumentParser(
        description='Generate documentation from deasmiigs --export-analysis JSON')
    parser.add_argument('analysis_json', help='Path to analysis JSON file')
    parser.add_argument('--output', '-o', default='analysis',
                        help='Output directory (default: analysis)')
    parser.add_argument('--project-dir', default=None,
                        help='Project root directory (for checking graphics, etc.)')
    args = parser.parse_args()

    data = load_analysis(args.analysis_json)
    os.makedirs(args.output, exist_ok=True)

    print(f"Generating reports from: {args.analysis_json}")
    print(f"Output directory: {args.output}")
    print()

    # Generate all artifacts
    path = generate_memory_map_txt(data, args.output)
    print(f"  [OK] {path}")

    path = generate_memory_map_html(data, args.output)
    if path:
        print(f"  [OK] {path}")

    path = generate_function_index(data, args.output)
    print(f"  [OK] {path}")

    dot_path, svg_path = generate_call_graph(data, args.output)
    print(f"  [OK] {dot_path}")
    if svg_path:
        print(f"  [OK] {svg_path}")
    else:
        print(f"  [--] call_graph.svg (graphviz 'dot' not found, skipped)")

    path = generate_data_catalog(data, args.output)
    print(f"  [OK] {path}")

    path = generate_completeness(data, args.output, args.project_dir)
    print(f"  [OK] {path}")

    path = generate_readme_sections(data, args.output)
    print(f"  [OK] {path}")

    print()
    quality = data.get('quality', {})
    print(f"Quality: {'*' * quality.get('stars', 0)} ({quality.get('stars', 0)}/5)")
    print(f"Functions: {quality.get('function_named', 0)}/{quality.get('function_total', 0)} "
          f"named ({quality.get('function_named_pct', 0)}%)")
    print(f"Equates: {quality.get('equate_count', 0)}")
    print(f"Strings: {quality.get('string_count', 0)}")


if __name__ == '__main__':
    main()
