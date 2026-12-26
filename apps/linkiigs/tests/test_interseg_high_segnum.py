"""INTERSEG targets with segment numbers of 256 and above are renumbered too.

Ledger Appendix B LNK-11: renumber_and_remap_intersegs() kept a 256-entry
map, so an INTERSEG naming segment 300 kept its stale number after the link
renumbered segments.  The link then failed with "references unknown segment
300" on a valid object (OMF segment numbers are 16-bit), and in a link with
300 or more segments the stale number would silently name a different segment.

Wire-built object: segment 1 holds `JSL` with an INTERSEG to segment N's
offset 0, and segment N holds `RTL`.  Linked to a flat binary, the JSL operand
must be the address where that RTL landed.  N = 300 is the case under test;
N = 2 is the control.
"""
import argparse
from pathlib import Path
import struct
import subprocess
import tempfile


def seg(num, name, body, length):
    h = bytearray(44 + 10 + 1 + len(name))
    h[14:16] = b'\x04\x02'
    struct.pack_into('<I', h, 8, length)
    struct.pack_into('<H', h, 34, num)
    struct.pack_into('<HH', h, 40, 44, len(h))
    h[54] = len(name); h[55:] = name
    struct.pack_into('<I', h, 0, len(h) + len(body))
    return bytes(h) + body


def fixture(target_num):
    lconst = b'\xF2' + struct.pack('<I', 4) + b'\x22\x00\x00\x00'                  # JSL $000000
    inter = b'\xE3' + bytes([3, 0]) + struct.pack('<IHHI', 1, 1, target_num, 0)     # +1 -> seg N +0
    return seg(1, b'MAIN', lconst + inter + b'\x00', 4) + seg(target_num, b'TARG', b'\x01\x6B\x00', 1)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--linkiigs', type=Path, required=True)
    a = ap.parse_args()
    link = a.linkiigs.resolve()
    out = Path(tempfile.mkdtemp(prefix='link-high-segnum-'))
    base = 0x1000
    checks = []
    for n in (2, 300, 65535):
        obj = out / f'seg{n}.omf'; obj.write_bytes(fixture(n))
        binf = out / f'seg{n}.bin'
        r = subprocess.run([str(link), '--format', 'binary', '--base', hex(base), '-o', str(binf), str(obj)],
                           capture_output=True, text=True, timeout=20)
        data = binf.read_bytes() if binf.exists() else b''
        ok = False
        detail = f'rc={r.returncode} {(r.stderr + r.stdout).strip()[:140]}'
        if r.returncode == 0 and len(data) >= 5 and data[0] == 0x22:
            rtl = data.find(b'\x6B', 4)
            target = int.from_bytes(data[1:4], 'little')
            ok = rtl >= 4 and target == base + rtl
            detail = f'JSL operand ${target:06X}, RTL at ${base + rtl:06X}'
        print(('PASS ' if ok else 'FAIL ') + f'INTERSEG to segment {n}: {detail}')
        checks.append(ok)
    print(f'{sum(checks)}/{len(checks)} checks passed; artifacts: {out}')
    return int(not all(checks))


if __name__ == '__main__':
    raise SystemExit(main())
