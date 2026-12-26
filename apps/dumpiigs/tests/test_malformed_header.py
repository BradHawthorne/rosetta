"""dumpiigs reports bytes it could not walk instead of a clean "0 segment(s)".

Ledger HYG-05: a header whose BYTECNT is impossible (0xFFFFFFFF, or smaller
than a segment header) ended the segment walk silently.  dumpiigs printed
"(0 segment(s), aborted=false)" and exited 0, which reads as a valid empty file;
and garbage after a valid segment was ignored the same way.

Asserted: unwalkable non-zero bytes make the run aborted (exit 1) with a message
giving their offset, in text and JSON modes; an all-zero tail (block padding) and
a plain valid object stay clean (exit 0).
"""
import argparse
import json
from pathlib import Path
import struct
import subprocess
import tempfile


def object_bytes(code=b'\xdb'):
    h = bytearray(59); h[14:16] = b'\x04\x02'
    struct.pack_into('<I', h, 0, len(h) + len(code) + 2)
    struct.pack_into('<I', h, 8, len(code))
    struct.pack_into('<HH', h, 40, 44, len(h)); h[54:] = b'\x04MAIN'
    return bytes(h) + bytes([len(code)]) + code + b'\0'


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--dumpiigs', type=Path, required=True)
    a = ap.parse_args()
    dump = a.dumpiigs.resolve()
    out = Path(tempfile.mkdtemp(prefix='dumpiigs-malformed-'))
    bad_header = bytearray(64); struct.pack_into('<I', bad_header, 0, 0xFFFFFFFF); bad_header[15] = 2
    cases = {
        'impossible-bytecnt': (bytes(bad_header), 1),
        'tiny-bytecnt': (struct.pack('<I', 8) + bytes(60), 1),
        'garbage-after-segment': (object_bytes() + b'\x01\x02\x03\x04' * 20, 1),
        'zero-padding-after-segment': (object_bytes() + bytes(512 - len(object_bytes())), 0),
        'valid-object': (object_bytes(), 0),
    }
    checks = []
    for name, (data, want_rc) in cases.items():
        f = out / (name + '.omf'); f.write_bytes(data)
        t = subprocess.run([str(dump), str(f)], capture_output=True, text=True, timeout=20)
        j = subprocess.run([str(dump), '--json', str(f)], capture_output=True, text=True, timeout=20)
        try:
            jab = json.loads(j.stdout)['aborted']
        except Exception:
            jab = None
        if want_rc:
            ok = (t.returncode == 1 and 'aborted=true' in t.stdout and 'offset' in t.stdout.lower()
                  and j.returncode == 1 and jab is True)
        else:
            ok = t.returncode == 0 and 'aborted=false' in t.stdout and j.returncode == 0 and jab is False
        print(('PASS ' if ok else 'FAIL ') + f'{name}: rc={t.returncode}/{j.returncode} json.aborted={jab}'
              + ('' if ok else f'  [{t.stdout.strip()[-140:]}]'))
        checks.append(ok)
    print(f'{sum(checks)}/{len(checks)} checks passed; artifacts: {out}')
    return int(not all(checks))


if __name__ == '__main__':
    raise SystemExit(main())
