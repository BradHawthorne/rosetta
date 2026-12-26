#!/usr/bin/env python3
"""Listings must describe final emitted bytes once, without layout estimates."""
from pathlib import Path
import re
import subprocess
import sys
import tempfile

SOURCE = """        MACHINE 65816
        LONGA ON
        LONGI ON
Main    START
        BRL Done
Data    DC I1'$7E',I2'$1234'
Pad     DS 3,$5A
Done    NOP
        RTS
        END
"""


def main():
    assembler = Path(sys.argv[1]).resolve()
    failures = []

    def check(name, ok, detail=''):
        print(('PASS ' if ok else 'FAIL ') + name + (': ' + detail if detail else ''))
        if not ok:
            failures.append(name)

    version = subprocess.run([str(assembler), '--version'], capture_output=True,
                             text=True, timeout=20)
    match = re.search(r'\bv(\d+\.\d+\.\d+)\b', version.stdout)
    check('CLI reports a version', version.returncode == 0 and match is not None)
    with tempfile.TemporaryDirectory(prefix='rosetta-listing-') as td:
        folder = Path(td)
        source = folder / 'listing.s'
        source.write_text(SOURCE, encoding='ascii')
        for mode in ('plain', 'cycles'):
            out, listing = folder/(mode+'.bin'), folder/(mode+'.lst')
            command = [str(assembler), str(source), '--format', 'bin', '-o', str(out), '-l', str(listing)]
            if mode == 'cycles':
                command.append('--cycles')
            run = subprocess.run(command, capture_output=True, text=True, timeout=30)
            check(mode+' assembles', run.returncode == 0, run.stderr[:200])
            if run.returncode != 0 or not out.exists() or not listing.exists():
                continue
            # BRL six data bytes, then NOP/RTS: independent machine-byte oracle.
            check(mode+' emitted bytes', out.read_bytes() == bytes.fromhex('82 06 00 7e 34 12 5a 5a 5a ea 60'),
                  out.read_bytes().hex())
            text = listing.read_text(encoding='utf-8')
            headers = re.findall(r'AsmIIgs v([^\s]+)', text)
            check(mode+' listing version matches CLI', bool(headers) and match is not None
                  and all(v == match[1] for v in headers), repr(headers))
            for label, address, data in (('Data', 3, '7E 34 12'), ('Pad', 6, '5A 5A 5A'), ('Done', 9, 'EA')):
                rows = [line for line in text.splitlines()
                        if re.search(r'\b'+label+r'\s+(?:DC|DS|NOP)\b', line)]
                check(mode+' '+label+' listed once', len(rows) == 1, str(len(rows)))
                check(mode+' '+label+' final address and bytes', len(rows) == 1
                      and re.match(r'\s*\d+\s+'+f'{address:06X}'+r'\s+'+re.escape(data)+r'(?:\s|$)', rows[0]) is not None,
                      repr(rows))
            # Also catch duplicate non-emitting directives and provisional code.
            check(mode+' segment declaration listed once', len(re.findall(r'\bMain\s+START\b', text)) == 1)
            check(mode+' branch listed once', len(re.findall(r'\bBRL Done\b', text)) == 1)
    return bool(failures)


if __name__ == '__main__':
    sys.exit(main())
