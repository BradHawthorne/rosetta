#!/usr/bin/env python3
"""deasmiigs --validate frees the DSM-59 suppressed-name list (ROS-3).

A fuzzed rt_fixed.omf (omf_reader_fuzz, seed 20260830, "hdr+13:=2") makes the
self-check suppress a name, and disasm_free never freed that list.  Under
LeakSanitizer the report is written through llvm-symbolizer, which took
12-20 s, so omf_reader_fuzz counted the probe as a HANG (its limit is 20 s)
whenever the machine was busy.  The fixture is that mutation.

The test runs deasmiigs --validate on it and fails if the run reports a leak
or takes longer than the fuzz probe limit.  On a build without sanitizers the
leak is invisible, so the time check is the only one there.
"""
import argparse
import os
import shutil
import subprocess
import sys
import tempfile
import time

HERE = os.path.dirname(os.path.abspath(__file__))
LIMIT = 20.0  # fuzz_omf_readers.py run(timeout=20)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--deasmiigs', required=True)
    a = ap.parse_args()
    src = os.path.join(HERE, 'fixtures', 'suppress_leak_hdr13.omf')
    with tempfile.TemporaryDirectory() as td:
        obj = os.path.join(td, 'case.omf')
        shutil.copy(src, obj)
        t0 = time.monotonic()
        r = subprocess.run([a.deasmiigs, obj, '--validate'], capture_output=True,
                           text=True, errors='replace', timeout=120)
        dt = time.monotonic() - t0
    err = r.stderr or ''
    bad = []
    if 'LeakSanitizer' in err or 'detected memory leaks' in err:
        bad.append('LeakSanitizer reported a leak')
    if 'runtime error:' in err or 'ERROR: AddressSanitizer' in err:
        bad.append('sanitizer report')
    if dt > LIMIT:
        bad.append('took %.1f s, over the %.0f s fuzz probe limit' % (dt, LIMIT))
    if r.returncode is not None and r.returncode < 0:
        bad.append('killed by signal %d' % -r.returncode)
    print('deasmiigs --validate: rc=%s %.2f s' % (r.returncode, dt))
    if bad:
        print('FAIL: ' + '; '.join(bad))
        return 1
    print('OK')
    return 0


if __name__ == '__main__':
    sys.exit(main())
