#!/usr/bin/env python3
"""Check that an OMF load file holds only records the GS/OS System Loader takes.

usage: omf_load_records.py FILE...   (exit 1 if any file has another record)

Walks every segment's records with a parser that does not use liblink, and
accepts only END, DS, LCONST, RELOC, INTERSEG, cRELOC, cINTERSEG and SUPER, the
records Apple's own load files use (SYSTEM/START and SYSTEM/FINDER of GS/OS
6.0.1 hold LCONST, SUPER, RELOC, cINTERSEG and END).  A GLOBAL ($E6) record,
for example, makes GS/OS refuse to launch the file with $110A (ROS-3)."""
import struct, sys
LEGAL = {0x00:'END',0xF1:'DS',0xF2:'LCONST',0xE2:'RELOC',0xE3:'INTERSEG',0xF5:'cRELOC',0xF6:'cINTERSEG',0xF7:'SUPER'}
def segs(data):
    off=0
    while off+44 <= len(data):
        bytecnt, resspc, length = struct.unpack_from('<III', data, off)
        lablen, numlen, version = data[off+13], data[off+14], data[off+15]
        banksize, = struct.unpack_from('<I', data, off+16)
        kind, = struct.unpack_from('<H', data, off+20)
        org, align = struct.unpack_from('<II', data, off+24)
        numsex = data[off+32]
        segnum, entry, dispname, dispdata = struct.unpack_from('<HIHH', data, off+34)
        if bytecnt == 0: break
        yield dict(off=off, bytecnt=bytecnt, resspc=resspc, length=length, lablen=lablen, numlen=numlen,
                   version=version, banksize=banksize, kind=kind, org=org, align=align, numsex=numsex,
                   segnum=segnum, entry=entry, dispname=dispname, dispdata=dispdata,
                   name=data[off+dispname+10: off+dispname+10+ (data[off+dispname+10]+1 if lablen==0 else lablen)] )
        off += bytecnt
def records(data, seg):
    p = seg['off'] + seg['dispdata']; end = seg['off'] + seg['bytecnt']
    out=[]
    while p < end:
        op = data[p]
        if op not in LEGAL:
            out.append((p-seg['off'], op, False)); return out
        out.append((p-seg['off'], op, True))
        if op == 0x00: return out
        if op == 0xF1: p += 5
        elif op == 0xF2: n, = struct.unpack_from('<I', data, p+1); p += 5+n
        elif op == 0xE2: p += 11
        elif op == 0xE3: p += 15
        elif op == 0xF5: p += 7
        elif op == 0xF6: p += 8
        elif op == 0xF7: n, = struct.unpack_from('<I', data, p+1); p += 5+n
    out.append((p-seg['off'], -1, False)); return out
def check(path, verbose=False):
    data=open(path,'rb').read(); bad=[]
    for s in segs(data):
        recs = records(data, s)
        nm = (s['name'][1:] if s['lablen']==0 else s['name']).decode('latin-1').rstrip()
        if verbose:
            from collections import Counter
            c = Counter(LEGAL.get(op, '$%02X' % op) for _, op, _ in recs)
            print('  seg %d %-14s v%d kind=$%04X lablen=%d numlen=%d banksize=$%X org=$%X align=$%X dispname=%d dispdata=%d len=$%X resspc=$%X entry=$%X  records: %s'
                  % (s['segnum'], nm, s['version'], s['kind'], s['lablen'], s['numlen'], s['banksize'], s['org'], s['align'], s['dispname'], s['dispdata'], s['length'], s['resspc'], s['entry'], dict(c)))
        for o, op, ok in recs:
            if not ok: bad.append('seg %d %s +$%X: %s' % (s['segnum'], nm, o, 'record $%02X is not legal in a load file' % op if op >= 0 else 'no END record'))
    return bad
if __name__ == '__main__':
    rc=0
    for f in sys.argv[1:]:
        print(f); b = check(f, True)
        for x in b: print('  ILLEGAL', x)
        rc |= bool(b)
    sys.exit(rc)
