#!/usr/bin/env python3
"""sim_runner frees the OMF and the simulator on its refusal paths (ROS-4).

An OMF with an unresolved external makes lib65816_sim_load_omf place 0 bytes;
sim_runner printed "load_omf placed 0 bytes" and returned without freeing the
OMF file or the simulator context (638 KB).  A bad --patch after a good load
did the same, and so did an unreadable OMF (the OMF... only when read) and an
over-long --input.  Under LeakSanitizer each refusal wrote a leak report
through llvm-symbolizer, 8-13 s a run on the WSL host, and
linkiigs_foreign_equate_expressions (sim_runner calls limited to 60 s) timed
out in the Clang ASan/UBSan suite.

The OMF is the missing_global case of test_foreign_equate_expressions.py,
built with its own record helpers.  Each refusal must still refuse (non-zero
exit, same message) and must not report a leak.  On a build without
sanitizers the leak is invisible; the refusal checks still run.
"""
import argparse
import os
import struct
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
# tools/sim_runner.c copies --input into buf[sizeof(ctx->console_input)].
INPUT_LIMIT = 1024
sys.path.insert(0, os.path.join(os.path.dirname(HERE), 'apps', 'linkiigs', 'tests'))
from test_foreign_positional_exports import segment, symbol  # noqa: E402


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--asmiigs', required=True)
    ap.add_argument('--sim', required=True)
    a = ap.parse_args()
    bad = []
    with tempfile.TemporaryDirectory(prefix='sim-refusal-') as td:
        import_answer = b'\x01\xa9\xeb\x02\x83\x06ANSWER\0\x05\x8f\x00\x40\x00\xdb'
        unresolved = segment('MAIN', 1, 8, import_answer) + \
            segment('LOCAL', 2, 1, b'\x01\xea' + symbol('ANSWER', 0xEF))
        with open(os.path.join(td, 'missing_global.omf'), 'wb') as f:
            f.write(unresolved)
        src = os.path.join(td, 'ok.s')
        with open(src, 'w') as f:
            f.write(' LDA #$12\n STA >$004000\n RTL\n')
        obj = os.path.join(td, 'ok.omf')
        p = subprocess.run([a.asmiigs, src, '-o', obj], capture_output=True, text=True)
        if p.returncode:
            print('FAIL: asmiigs', p.stdout, p.stderr)
            return 1
        cases = [
            ('unresolved external', ['missing_global.omf', '2000', '4000:16=0000'],
             'placed 0 bytes'),
            ('bad --patch', ['ok.omf', '2000', '--patch=3000=1', '4000:16=0012'],
             '--patch'),
            ('unreadable OMF', ['no_such.omf', '2000', '4000:16=0000'],
             'cannot read OMF'),
            # Just past sim_runner's limit (console_input is 1024 bytes), not
            # 100000: a Windows command line is capped at 32,767 characters, so
            # CreateProcess refused the old argv (WinError 206) before
            # sim_runner ran.  1124 bytes still exercises the refusal path.
            ('over-long --input', ['ok.omf', '2000', '--input=' + 'x' * (INPUT_LIMIT + 100),
                                   '4000:16=0012'], '--input longer than'),
        ]
        for name, argv, msg in cases:
            try:
                r = subprocess.run([a.sim, *argv], cwd=td, capture_output=True,
                                   text=True, errors='replace', timeout=50)
            except subprocess.TimeoutExpired:
                bad.append('%s: sim_runner timed out' % name)
                continue
            out = (r.stdout or '') + (r.stderr or '')
            if r.returncode == 0:
                bad.append('%s: exit 0, the refusal is gone' % name)
            if msg not in out:
                bad.append('%s: no %r in the output' % (name, msg))
            if 'LeakSanitizer' in out or 'detected memory leaks' in out:
                bad.append('%s: LeakSanitizer reported a leak' % name)
            if 'runtime error:' in out:
                bad.append('%s: UBSan report' % name)
            print('%s: rc=%d' % (name, r.returncode))
    if bad:
        print('FAIL: ' + '; '.join(bad))
        return 1
    print('OK: sim_runner refusals free what they loaded')
    return 0


if __name__ == '__main__':
    sys.exit(main())
