"""Independent named argument source-byte and expanded-line boundaries."""
from pathlib import Path
import argparse,hashlib,json,os,subprocess,sys,tempfile
H=Path(__file__).resolve().parent
def main():
 ap=argparse.ArgumentParser();ap.add_argument('--asmiigs',type=Path,required=True);ap.add_argument('--work',type=Path);args=ap.parse_args()
 temporary=tempfile.TemporaryDirectory(prefix='asmiigs-macro-limits-') if args.work is None else None
 out=args.work.resolve() if args.work else Path(temporary.name);out.mkdir(parents=True,exist_ok=True);asm=args.asmiigs.resolve();tag='limits'
 env={k:v for k,v in os.environ.items() if not k.startswith(('ROSETTA_','ASM_'))};rows=[]
 def run(name,arg,body,expected=None,diag=None,parameter='value',policy='ORCA',flags=()):
  source=' _MACRO_ARGS '+policy+'\n MACRO\n&label Emit &'+parameter+'\n'+body+'\n MEND\nMain PROC\n Emit '+arg+'\n ENDP\n'
  # before16 supports the same scope surface; all sources identical per tag.
  src=out/(name+'.s');binary=src.with_suffix('.bin');binary.unlink(missing_ok=True);src.write_text(source)
  cmd=[str(asm),str(src),'--format','bin','-o',str(binary),*flags]
  p=subprocess.run(cmd,capture_output=True,text=True,errors='replace',env=env);log=p.stdout+p.stderr;src.with_suffix('.log').write_text(log)
  actual=binary.read_bytes() if binary.exists() else None
  passed=p.returncode==0 and actual==expected if expected is not None else p.returncode!=0 and actual is None and diag in log and ('Error at line ' in log or '.s:' in log)
  row=dict(name=name,command=cmd,rc=p.returncode,expected_length=len(expected) if expected is not None else None,actual_length=len(actual) if actual is not None else None,expected_sha256=hashlib.sha256(expected).hexdigest() if expected is not None else None,actual_sha256=hashlib.sha256(actual).hexdigest() if actual is not None else None,diagnostic=diag,passed=passed)
  rows.append(row);print(tag,name,'PASS' if passed else 'FAIL',row['actual_length'],flush=True)
  if expected is None:
   obj=src.with_suffix('.omf');obj.unlink(missing_ok=True);omfcmd=cmd[:];omfcmd[omfcmd.index('--format')+1]='omf';omfcmd[omfcmd.index('-o')+1]=str(obj)
   p=subprocess.run(omfcmd,capture_output=True,text=True,errors='replace',env=env);log=p.stdout+p.stderr;src.with_suffix('.omf.log').write_text(log)
   passed=p.returncode!=0 and not obj.exists() and diag in log and ('Error at line ' in log or '.s:' in log)
   rows.append(dict(name=name+'_omf_refusal',command=omfcmd,rc=p.returncode,diagnostic=diag,passed=passed));print(tag,name+'_omf_refusal','PASS' if passed else 'FAIL',flush=True)
 for n in (255,508,509,510,511,512,600):
  expected=b'Q'*n if n<=509 else None
  run('quoted_'+str(n),"'"+'Q'*n+"'"," DC C'&value'",expected,'Macro argument exceeds 511 source bytes')
 for n in (510,511,512,600):
  expected=b'Q'*n if n<=511 else None
  run('unquoted_'+str(n),'Q'*n," DC C'&value'",expected,'Macro argument exceeds 511 source bytes')
 for n in (509,510):
  expected=b"'"+b'Q'*n+b"'" if n<=509 else None
  run('sysopr_'+str(n),"'"+'Q'*n+"'",' DC C"&SYSOPR"',expected,'Macro argument exceeds 511 source bytes',parameter='SYSOPR')
 for n in (254,255):
  expected=b"'"*n if n<=254 else None
  run('doubled_'+str(n),"'"+"''"*n+"'"," DC C'&value'",expected,'Macro argument exceeds 511 source bytes')
 for n in (510,511,512):
  # MPW raw tokens obey the same explicit source storage bound.
  run('mpw_'+str(n),'Q'*n," DC C'&value'",b'Q'*n if n<=511 else None,'Macro argument exceeds 511 source bytes',policy='MPW')
 # Prefix-length computation must agree with the actual value at the boundary.
 run('length_509',"'"+'Q'*509+"'"," DC I2'L:&value'",bytes.fromhex('fd01'))
 run('length_511','Q'*511," DC I2'L:&value'",bytes.fromhex('ff01'))
 # 7 source bytes surround the serialized characters in this exact body.
 for n in (508,509):
  run('expanded_'+str(n*2+7),"'"+'Q'*n+"'"," DC C'&value&value'",b'Q'*(n*2) if n==508 else None,'Expanded macro line exceeds 1023 source bytes')
 for repeats in (5,9,10,11):
  run('repeat_200x'+str(repeats),"'"+'Q'*200+"'"," DC C'"+'&value'*repeats+"'",b'Q'*(200*repeats) if repeats==5 else None,'Macro interpolation exceeds 2047 source bytes' if repeats==11 else 'Expanded macro line exceeds 1023 source bytes')
 for n in (254,255):
  run('escaped_expansion_'+str(n),"'"+'"'*n+"'",' DC C"&value&value"',b'"'*(n*2) if n==254 else None,'Expanded macro line exceeds 1023 source bytes')
 (out/'report.json').write_text(json.dumps(dict(assembler_sha256=hashlib.sha256(asm.read_bytes()).hexdigest(),cases=rows,failed=sum(not x['passed'] for x in rows)),indent=2)+'\n')
 print(f"{len(rows)} checks; {sum(not row['passed'] for row in rows)} failed")
 return int(any(not row['passed'] for row in rows))
if __name__=='__main__':sys.exit(main())
