#!/usr/bin/env python3
"""dumpiigs lists every SUPER ($F7) patch site, labelled by subtype (ROS-3).

The 2026-12-16 hardware-proof notes recorded "dumpiigs prints only 9 of the 10
sites of a SUPER INTERSEG record".  Re-checked: dumpiigs printed all 10 (the
note miscounted), and it agreed with an independent walk on 110 SUPER records
of the GS/OS 6.0.1 system files.  What WAS wrong is the label: every subtype
printed as "RELOC" or "INTERSEG", hiding RELOC2/RELOC3 and which INTERSEGn.
This test builds a load file whose SUPER INTERSEG25 record has 12 sites over
four pages (with a skipped page) and checks that the text and JSON dumps list
exactly the sites an independent walker finds, and that each record is
labelled with its OMF 2.1 subtype name.

usage: test_super_sites.py --dumpiigs D --asmiigs A --linkiigs L
"""
import argparse, json, os, re, subprocess, sys, tempfile


def walk(b):
    """[(subtype, [abs offsets])] for every SUPER record, independent of dumpiigs."""
    out, off = [], 0
    while off + 44 <= len(b):
        cnt = int.from_bytes(b[off:off + 4], 'little')
        if not cnt:
            break
        p, end = off + int.from_bytes(b[off + 42:off + 44], 'little'), off + cnt
        while p < end and b[p]:
            op = b[p]
            if op == 0xF7:
                ln = int.from_bytes(b[p + 1:p + 5], 'little')
                body, q, page, sites = b[p + 5:p + 5 + ln], 1, 0, []
                while q < len(body):
                    c = body[q]
                    q += 1
                    if c & 0x80:
                        page += c & 0x7F
                        continue
                    sites += [page * 256 + x for x in body[q:q + c + 1]]
                    q += c + 1
                    page += 1
                out.append((body[0], sites))
                p += 5 + ln
            elif op == 0xF2:
                p += 5 + int.from_bytes(b[p + 1:p + 5], 'little')
            elif op == 0xF1:
                p += 5
            else:
                raise SystemExit('unexpected record $%02X' % op)
        off += cnt
    return out


def label(t):
    return 'RELOC2' if t == 0 else 'RELOC3' if t == 1 else 'INTERSEG%d' % (t - 1)


def main():
    ap = argparse.ArgumentParser()
    for k in ('dumpiigs', 'asmiigs', 'linkiigs'):
        ap.add_argument('--' + k, required=True)
    a = ap.parse_args()
    # 12 bank-byte references (pea ^X: INTERSEG25 sites) spread over pages
    # 0, 1, 3 and 4 of the segment (page 2 has none), plus dc i4 RELOC3 sites.
    src = ['Main    START', '        longa on', '        longi on']
    for i in range(12):
        src.append('        pea ^Tgt')
        if i in (2, 6, 9):
            src.append('        ds %d' % (512 if i == 6 else 200))
    src += ['        dc i4\'Tgt\'', '        dc i4\'Tgt\'', 'Tgt     rtl', '        END']
    fails = []
    with tempfile.TemporaryDirectory() as d:
        s, o, l = (os.path.join(d, n) for n in ('t.s', 't.omf', 'T'))
        open(s, 'w').write('\n'.join(src) + '\n')
        subprocess.run([a.asmiigs, s, '-o', o], check=True, capture_output=True)
        subprocess.run([a.linkiigs, o, '-o', l, '-t', 'S16'], check=True, capture_output=True)
        want = walk(open(l, 'rb').read())
        inter = [x for x in want if x[0] >= 2]
        if not inter or len(inter[0][1]) != 12:
            fails.append('fixture: expected one SUPER INTERSEG record with 12 sites, walker found %r' % want)
        text = subprocess.run([a.dumpiigs, l], check=True, capture_output=True, text=True).stdout
        got, cur = [], None
        for ln in text.splitlines():
            m = re.match(r'\s+super_type=\$([0-9A-F]{2}) \((\w+)\)', ln)
            if m:
                t = int(m.group(1), 16)
                if m.group(2) != label(t):
                    fails.append('subtype $%02X labelled %s, want %s' % (t, m.group(2), label(t)))
                cur = (t, [])
                got.append(cur)
                continue
            m = re.match(r'\s+page=\d+ off=\$[0-9A-F]+ abs=\$([0-9A-F]+)', ln)
            if m and cur:
                cur[1].append(int(m.group(1), 16))
        if got != want:
            fails.append('text dump sites %r != walker %r' % (got, want))
        js = json.loads(subprocess.run([a.dumpiigs, '--json', l], check=True, capture_output=True,
                                       text=True).stdout)
        jgot = []

        def rec(x):
            if isinstance(x, dict):
                if 'super_type' in x:
                    jgot.append((x['super_type'], [p['abs'] for p in x['patches']]))
                for v in x.values():
                    rec(v)
            elif isinstance(x, list):
                for v in x:
                    rec(v)
        rec(js)
        if jgot != want:
            fails.append('JSON dump sites %r != walker %r' % (jgot, want))
    for f in fails:
        print('FAIL: ' + f)
    if fails:
        return 1
    print('test_super_sites: OK (%d SUPER records, %d sites, labels %s)' % (
        len(want), sum(len(x[1]) for x in want), ','.join(label(t) for t, _ in want)))
    return 0


if __name__ == '__main__':
    sys.exit(main())
