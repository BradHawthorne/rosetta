"""Linker CLI numbers must not clamp, wrap, ignore suffixes or become zero.

Vendor-free wire objects and output metadata/maps provide independent numeric
expectations; no assembler, source corpus or large allocation is needed.
"""
import argparse
import json
from pathlib import Path
import struct
import subprocess
import tempfile


def object_bytes(code=b'\xdb'):
    h=bytearray(59); h[14:16]=b'\x04\x02'
    struct.pack_into('<I',h,0,len(h)+len(code)+2)
    struct.pack_into('<I',h,8,len(code))
    struct.pack_into('<HH',h,40,44,len(h)); h[54:]=b'\x04MAIN'
    return bytes(h)+bytes([len(code)])+code+b'\0'


def main():
    ap=argparse.ArgumentParser(); ap.add_argument('--linkiigs',type=Path,required=True)
    ap.add_argument('--out',type=Path); a=ap.parse_args()
    link=a.linkiigs.resolve()
    if not link.is_file(): raise SystemExit('missing required linker: '+str(link))
    out=(a.out or Path(tempfile.mkdtemp(prefix='link-cli-numbers-'))).resolve()
    out.mkdir(parents=True,exist_ok=True)
    (out/'one.omf').write_bytes(object_bytes()); (out/'two.omf').write_bytes(object_bytes(b'\xea\xdb'))
    checks=[]; runs=[]
    def check(label,ok):
        checks.append(dict(name=label,passed=bool(ok)))
        print(('PASS ' if ok else 'FAIL ')+label)
    def run(label,args):
        cmd=[str(link),*map(str,args)]
        p=subprocess.run(cmd,cwd=out,text=True,capture_output=True,timeout=20)
        (out/(label+'.stdout')).write_text(p.stdout,encoding='utf-8')
        (out/(label+'.stderr')).write_text(p.stderr,encoding='utf-8')
        runs.append(dict(name=label,command=cmd,exit=p.returncode))
        return p
    def flags(option,value):
        return ['-lseg:'+value,'ALL'] if option=='-lseg' else [option,value]
    limits={'--base':0xffffffff,'--filetype':0xffff,'--auxtype':0xffffffff,
            '--tool':255,'--bank-size':0xffffffff,'--rom-size':0xffffffff,
            '--rom-fill':255,'-lseg':0xffff}
    for option,maximum in limits.items():
        invalid=['','-1','garbage','1junk','0x','0x1G','0x100000000',
                 '18446744073709551616', ' '+str(1), str(1)+' ',
                 format(maximum+1,'x') if option=='-lseg' else str(maximum+1)]
        if option=='--tool': invalid += ['0','65537','-65535']
        for i,value in enumerate(invalid):
            label=option.lstrip('-')+'-bad-'+str(i); output=label+'.omf'
            p=run(label,[*flags(option,value),'one.omf','-o',output])
            check(label+' rejects '+repr(value)+' with option diagnostic and no output',
                  p.returncode!=0 and option in p.stderr and not (out/output).exists())
    # A failed parse must preserve an already-existing destination as well.
    (out/'sentinel.omf').write_bytes(b'existing output')
    p=run('preserve-output',['--rom-fill','256','one.omf','-o','sentinel.omf'])
    check('invalid byte leaves existing output intact',p.returncode!=0 and (out/'sentinel.omf').read_bytes()==b'existing output')

    # Decimal, C octal and hexadecimal forms retain the same base address.
    # The highest 65816 address keeps its exact value too (EXT-03, below).
    for i,value in enumerate(['32','040','0x20','0X20','+32','0','0xFFFFFF','16777215']):
        expected=32 if i<5 else [0,0xffffff,0xffffff][i-5]
        label='base-good-'+str(i)
        p=run(label,['--base',value,'--no-auto-bank-advance','-J','-m',label+'.json','one.omf','-o',label+'.omf'])
        data=json.loads((out/(label+'.json')).read_text()) if (out/(label+'.json')).exists() else {}
        check(label+' preserves exact unsigned address '+value,p.returncode==0 and
              int(data.get('base_address','-1'),0)==expected and
              int(data.get('segments',[{}])[0].get('start','-1'),0)==expected)
    # External audit 2026-12-17 (ledger EXT-03): a base past $FFFFFF parses to its
    # exact unsigned value -- no clamp, no wrap -- and is then refused, because
    # the 65816 has no such address.  The diagnostic quotes the exact value.
    for i,(value,shown) in enumerate([('0x1000000','$01000000'),('0x80000000','$80000000'),
                                      ('0xFFFFFFF0','$FFFFFFF0'),('4294967294','$FFFFFFFE')]):
        label='base-high-'+str(i); output=label+'.omf'
        p=run(label,['--base',value,'--no-auto-bank-advance','one.omf','-o',output])
        check(label+' refuses '+value+' as outside the 24-bit space, quoting '+shown,
              p.returncode!=0 and shown in p.stderr and '24-bit' in p.stderr and
              not (out/output).exists())
    for i,value in enumerate(['0x80000000','4294967295']):
        label='bank-high-'+str(i)
        p=run(label,['--base','0xFFFFFE','--bank-size',value,'-J','-m',label+'.json','two.omf','-o',label+'.omf'])
        data=json.loads((out/(label+'.json')).read_text()) if (out/(label+'.json')).exists() else {}
        check(label+' uses the entire unsigned bank size',p.returncode==0 and
              int(data.get('segments',[{}])[0].get('start','-1'),0)==0xfffffe)
    for i,value in enumerate(['0','65536','0x10000']):
        label='bank-default-'+str(i)
        p=run(label,['--bank-size',value,'one.omf','-o',label+'.omf'])
        check(label+' accepts default bank-size spelling',p.returncode==0)

    # Tool output writes numeric file metadata in a sidecar. Explicit filetype
    # keeps the pre-existing tool default policy from replacing aux values.
    for i,aux in enumerate(['0','0x80000000','4294967295']):
        label='metadata-'+str(i); output=label+'.tol'
        p=run(label,['--tool','255','--filetype','65535','--auxtype',aux,'one.omf','-o',output])
        meta=(out/(output+'.meta')).read_text() if (out/(output+'.meta')).exists() else ''
        check(label+' preserves 16-bit type and unsigned32 aux',p.returncode==0 and
              'file_type=0xFFFF' in meta and f'aux_type=0x{int(aux,0):04X}' in meta)

    for i,value in enumerate(['0','32','040','0x20']):
        label='rom-size-'+str(i); output=label+'.bin'; size=1 if i==0 else 32
        p=run(label,['--rom','--format','binary','--rom-size',value,'--rom-fill','0xA5','one.omf','-o',output])
        data=(out/output).read_bytes() if (out/output).exists() else b''
        check(label+' exact sized/fill image',p.returncode==0 and data==b'\xdb'+b'\xa5'*(size-1))
    for i,value in enumerate(['0','255','0377','0xff']):
        label='rom-fill-'+str(i); output=label+'.bin'; fill=0 if i==0 else 255
        p=run(label,['--rom','--format','binary','--rom-size','3','--rom-fill',value,'one.omf','-o',output])
        data=(out/output).read_bytes() if (out/output).exists() else b''
        check(label+' exact byte fill',p.returncode==0 and data==bytes([0xdb,fill,fill]))
    for i,value in enumerate(['0','3000','$3000','0x3000','ffff','$FFFF']):
        label='kind-good-'+str(i); output=label+'.omf'
        p=run(label,[*flags('-lseg',value),'one.omf','-o',output])
        data=(out/output).read_bytes() if (out/output).exists() else b''
        expected=int(value.lstrip('$'),16)
        check(label+' retains hexadecimal KIND',p.returncode==0 and len(data)>=22 and
              struct.unpack_from('<H',data,20)[0]==expected)
    passed=sum(x['passed'] for x in checks)
    (out/'result.json').write_text(json.dumps(dict(checks=checks,runs=runs,passed=passed,failed=len(checks)-passed),indent=2),encoding='utf-8')
    print(f'{passed}/{len(checks)} checks passed; artifacts: {out}')
    return int(passed!=len(checks))

if __name__=='__main__': raise SystemExit(main())
