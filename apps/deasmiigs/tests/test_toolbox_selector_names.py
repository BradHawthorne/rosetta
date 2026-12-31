#!/usr/bin/env python3
"""Toolbox pattern names and numeric selector encodings must match sigdb."""
from pathlib import Path
import argparse
import json
import subprocess
import tempfile


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument('--deasmiigs', required=True)
    parser.add_argument('--sigdb', required=True)
    args = parser.parse_args()
    db = {}
    for line in Path(args.sigdb).read_text(encoding='utf-8').splitlines():
        row = line.split('\t')
        if row[0] == 'TOOL':
            db[int(row[3], 0)] = row[4]
    # Function and tool set are deliberately different except DlgDelete.
    calls = (0x0915, 0x0A15, 0x0B15, 0x0C15, 0x0F15, 0x1515, 0x1715, 0x3215, 0xA504)
    with tempfile.TemporaryDirectory() as tmp:
        d = Path(tmp)
        raw = d / 'selectors.bin'
        # Static input only. The dispatcher is never executed.
        raw.write_bytes(b'\xc2\x30' + b''.join(
            b'\xa2' + code.to_bytes(2, 'little') + b'\x22\x00\x00\xe1'
            for code in calls)
            # PEA pushes a stack parameter. It never sets the selector in X.
            + b'\xa2\x15\x0a\xf4\x15\x15\x22\x00\x00\xe1\x6b')
        report = d / 'calls.json'
        subprocess.run([args.deasmiigs, '--cpu', '65816', '--format', 'binary',
                        '--native', '--longa', '--longi', '--load', '0x2000', '--entry', '0x2000',
                        '--trace', '--annotated', '--export-analysis', str(report),
                        '-o', str(d / 'recovered.s'), str(raw)], check=True, stdout=subprocess.PIPE)
        data = json.loads(report.read_text(encoding='utf-8'))
        patterns = {int(p['start'], 0): p['description'] for p in data['patterns']
                    if p['type'] == 'toolbox_call'}
        sites = {int(p['address'], 0): int(p['toolbox_num'], 0) for p in data['call_sites']
                 if 'toolbox_num' in p}
        errors = []
        for i, code in enumerate(calls):
            addr = 0x2005 + 7 * i
            expected = f'Toolbox: {db[code]} (${code:04X})'
            internal = ((code & 255) << 8) | (code >> 8)
            if patterns.get(addr) != expected or sites.get(addr) != internal:
                errors.append(f'{code:04X} expected {expected} and {internal:04X}, '
                              f'got {patterns.get(addr)} and {sites.get(addr, -1):04X}')
        after_pea = 0x2002 + 7 * len(calls) + 6
        if (sites.get(after_pea) != 0x150A or
                patterns.get(after_pea) not in ('IIgs Toolbox call',
                                               'Toolbox: NewModalDialog ($0A15)')):
            errors.append('PEA must not replace the Toolbox selector loaded in X')
        if errors:
            raise SystemExit('\n'.join(errors))
    print(f'PASS: {len(calls)} Toolbox selectors match sigdb and encoded call sites')


if __name__ == '__main__':
    main()
