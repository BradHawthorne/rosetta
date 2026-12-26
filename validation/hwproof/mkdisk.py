#!/usr/bin/env python3
"""Build a diskiigs manifest for the hardware-proof disk.
usage: mkdisk.py DONOR_DIR APP_FILE OUT_MANIFEST [keep-finder|no-finder]

default      SYSTEM/START is the app; the Finder stays so Quit can run it
no-finder    the same without SYSTEM/FINDER (when the Finder does not fit)
keep-finder  the donor system unchanged, the app added as /HWPROOF"""
import json, os, sys
donor, app, out = sys.argv[1], sys.argv[2], sys.argv[3]
mode = sys.argv[4] if len(sys.argv) > 4 else ''
keep_finder = mode == 'keep-finder'
skip = {'BASIC.SYSTEM', 'SYSTEM/P8'}
if mode == 'no-finder':
    skip.add('SYSTEM/FINDER')
files = []
metas = []
for root, _, names in os.walk(donor):
    for n in names:
        if n.endswith('.meta'):
            metas.append(os.path.join(root, n))
entries = []
for m in metas:
    info = dict(l.strip().split('=', 1) for l in open(m) if '=' in l)
    entries.append((info['path'], m, info))
entries.sort(key=lambda e: (e[0] != 'PRODOS', e[0]))
for path, m, info in entries:
    if path in skip:
        continue
    base = m[:-5]
    if path == 'SYSTEM/START' and not keep_finder:
        files.append({"path": path, "data": os.path.abspath(app), "type": "B3", "aux": "DB03"})
        continue
    e = {"path": path, "type": info['file_type'][2:].upper(), "aux": info['aux_type'][2:].upper()}
    size = int(info['size'])
    if os.path.exists(base):
        e["data"] = os.path.abspath(base)
    if 'rsrc_file' in info:
        e["rsrc"] = os.path.abspath(os.path.join(os.path.dirname(base), info['rsrc_file']))
    files.append(e)
if keep_finder:
    files.append({"path": "HWPROOF", "data": os.path.abspath(app), "type": "B3", "aux": "0000"})
json.dump({"volume": "HWPROOF", "blocks": 1600, "bootable": True, "files": files}, open(out, 'w'), indent=1)
print(len(files), "entries ->", out)
