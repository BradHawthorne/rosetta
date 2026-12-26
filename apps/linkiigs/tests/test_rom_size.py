"""A ROM image smaller than its code must fail, not silently drop the code.

Queue follow-through (2026-09-07, link-output-contracts): `--rom --rom-size N`
with more than N bytes of linked code returned 0 and wrote an N-byte image.  The
writer truncated each overflowing segment and said so only under --verbose, and a
segment placed wholly past N vanished.  A ROM that lacks part of its program is
the worst kind of output: it looks finished.

Vendor-free wire objects; expectations are computed independently here.
"""
import argparse
from pathlib import Path
import struct
import subprocess
import tempfile


def object_bytes(code):
    h = bytearray(59); h[14:16] = b'\x04\x02'
    struct.pack_into('<I', h, 0, len(h) + len(code) + 2)
    struct.pack_into('<I', h, 8, len(code))
    struct.pack_into('<HH', h, 40, 44, len(h)); h[54:] = b'\x04MAIN'
    return bytes(h) + bytes([len(code)]) + code + b'\0'


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--linkiigs', type=Path, required=True)
    a = ap.parse_args()
    link = a.linkiigs.resolve()
    if not link.is_file():
        raise SystemExit('missing required linker: ' + str(link))
    out = Path(tempfile.mkdtemp(prefix='link-rom-size-'))
    code = bytes([0xEA, 0xEA, 0xEA, 0xEA, 0x6B])          # NOP x4, RTL: 5 bytes
    (out / 'five.omf').write_bytes(object_bytes(code))
    checks = []

    def check(label, ok, detail=''):
        checks.append(ok)
        print(('PASS ' if ok else 'FAIL ') + label + (f'  [{detail}]' if detail and not ok else ''))

    def run(args, output):
        p = out / output
        if p.exists():
            p.unlink()
        r = subprocess.run([str(link), *args, 'five.omf', '-o', output], cwd=out,
                           text=True, capture_output=True, timeout=20)
        return r, (p.read_bytes() if p.exists() else None)

    # Too small: 5 bytes of code into a 3-byte ROM.
    r, data = run(['--rom', '--format', 'binary', '--rom-size', '3', '--rom-fill', '0xA5'], 'small.bin')
    msg = (r.stderr + r.stdout).lower()
    check('5-byte program into --rom-size 3 is refused',
          r.returncode != 0 and data is None and 'rom-size' in msg and 'main' in msg,
          f'rc={r.returncode} wrote={data is not None} msg={msg.strip()[:160]}')

    # Placed wholly past the end: base 8 into an 8-byte ROM drops everything today.
    r, data = run(['--rom', '--format', 'binary', '--base', '8', '--rom-size', '8'], 'past.bin')
    check('segment placed past --rom-size is refused',
          r.returncode != 0 and data is None,
          f'rc={r.returncode} wrote={data is not None}')

    # Controls: an exact fit and a padded fit are unchanged.
    r, data = run(['--rom', '--format', 'binary', '--rom-size', '5'], 'exact.bin')
    check('exact fit writes the program', r.returncode == 0 and data == code,
          f'rc={r.returncode} data={data!r}')
    r, data = run(['--rom', '--format', 'binary', '--rom-size', '8', '--rom-fill', '0xA5'], 'pad.bin')
    check('padded fit writes program plus fill',
          r.returncode == 0 and data == code + b'\xa5' * 3, f'rc={r.returncode} data={data!r}')
    r, data = run(['--rom', '--format', 'binary'], 'auto.bin')
    check('auto size still sizes from the highest address', r.returncode == 0 and data == code,
          f'rc={r.returncode} data={data!r}')

    passed = sum(checks)
    print(f'{passed}/{len(checks)} checks passed; artifacts: {out}')
    return int(passed != len(checks))


if __name__ == '__main__':
    raise SystemExit(main())
