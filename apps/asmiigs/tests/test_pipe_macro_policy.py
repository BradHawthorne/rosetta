#!/usr/bin/env python3
"""Fail loudly when the selected ORCA pipe reaches the legacy macro evaluator.

ORCA/M FEval.asm425--465 defines a real shift, but Rosetta's macro evaluator
has neither that grammar nor symbol dependency metadata. This is an explicit
restriction, not a claim of ORCA macro-expression compatibility. Exercise the
CLI output contract and ordinary-expression/lexical controls with real bytes.
"""
import argparse, json, os, subprocess, tempfile
from pathlib import Path

ap=argparse.ArgumentParser()
ap.add_argument('--asmiigs',type=Path,required=True)
ap.add_argument('--work',type=Path)
a=ap.parse_args()
temporary=None
if a.work is None:
    temporary=tempfile.TemporaryDirectory(prefix='asmiigs-macro-pipe-')
    a.work=Path(temporary.name)
w=a.work.resolve();w.mkdir(parents=True,exist_ok=True);tool=a.asmiigs.resolve()
env={k:v for k,v in os.environ.items() if not k.startswith(('ROSETTA_','ASM_'))}
rows=[]

def run(name,body,flags=(),updates=None,fmt='bin',expected=None,refuse=False,macro=True):
    d=w/name;d.mkdir(exist_ok=True)
    source=(" MACRO\n&label Probe\n"+body+"\n MEND\nMain PROC\nlocal ANOP\n Probe\n ENDP\n") if macro else body
    (d/'input.s').write_text(source)
    out=d/('output.'+fmt)
    if out.exists():out.unlink()
    q=subprocess.run([str(tool),'input.s','--format',fmt,'-o',out.name,*flags],cwd=d,
                     env={**env,**(updates or {})},capture_output=True,text=True,timeout=30)
    actual=out.read_bytes().hex() if out.exists() else None
    if refuse:
        ok=q.returncode!=0 and actual is None and 'unsupported ORCA pipe shift in macro-time expression' in q.stderr
    else:
        ok=q.returncode==0 and actual==expected
    rows.append(dict(name=name,ok=ok,exit=q.returncode,expected=expected,actual=actual,refuse=refuse,stdout=q.stdout,stderr=q.stderr))

def branch(cond):
    return " AIF "+cond+",.yes\n DC.B 0\n MEXIT\n.yes\n DC.B 1"

cases={
 'aif':(branch('(2|1)=4'),'00'),
 'if':(' IF (2|1)=4 THEN\n DC.B 1\n ELSE\n DC.B 0\n ENDIF','00'),
 'elseif':(' IF 0 THEN\n DC.B 2\n ELSEIF (2|1)=4 THEN\n DC.B 1\n ELSE\n DC.B 0\n ENDIF','00'),
 'while':(' WHILE (2|1)=4 DO\n DC.B 1\n MEXIT\n ENDWHILE\n DC.B 0','00'),
 'seta':("&n SETA 2|1\n DC.B &n",'02'),
 'setb':("&n SETB 2|1\n DC.B &n",'01'),
 'eval':(" DC.B &EVAL(2|1)",'02'),
 'i2s':(" DC.B &I2S(2|1)",'02'),
 'str':(" DC.B &STR(2|1)",'02'),
 'chr':(" DC C'&CHR(65|1)'",'41'),
 'signed':(branch('($80000000|-1)=$C0000000'),'00'),
 'spaces':(branch('( 2 | 1 )=4'),'01'),
 'paren':(branch('((2)|1)=4'),'01'),
 'dependent':(branch('(local|-1)=0'),'00'),
 'hidden_dependent':(branch('((local-local)|-1)=0'),'00'),
 'pc':(branch('(*|-1)=0'),'00'),
 'missing':(branch('(missing|-1)=0'),'00'),
 'and_dead':(branch('0 AND (2|1)=4'),'00'),
 'or_dead':(branch('1 OR (2|1)=4'),'01'),
 'malformed':(branch('(2|)=4'),'00'),
}
modes=[('pipe',['--bind-pipe','orca'],{}),('master',['--dialect-orca'],{}),('env',[],{'ROSETTA_DIALECT_ORCA':'1'})]
for case,(body,expected) in cases.items():
    for mode,flags,updates in modes:
        for fmt in ('bin','omf'):
            run(case+'-'+mode+'-'+fmt,body,flags,updates,fmt,refuse=True)
    # Preserve actual default behavior instead of altering the old MPW parser.
    for mode,flags in [('default',[]),('mpw',['--bind-pipe','mpw']),('master-mpw',['--dialect-orca','--bind-pipe','mpw'])]:
        run(case+'-'+mode,body,flags,expected=expected)
controls={
 'quoted':(branch("'|'='|'"),'01'),
 'quoted_text':(branch("'a|b'='a|b'"),'01'),
 'logical':(branch('1||0'),'01'),
 'unary':(branch('|local'),'01'),
 'unary_paren':(branch('(|local)'),'01'),
 'numeric_no_pipe':(branch('(4)=4'),'01'),
}
for case,(body,expected) in controls.items():
    for mode,flags,updates in [('default',[],{}),*modes]:
        run(case+'-'+mode,body,flags,updates,expected=expected)
plain="Main PROC\n IF (2|1)=4 THEN\n DC.B 1\n ELSE\n DC.B 0\n ENDIF\n ENDP\n"
for mode,flags,updates in modes:
    run('ordinary-if-'+mode,plain,flags,updates,expected='01',macro=False)
q=subprocess.run([str(tool),'--help'],env=env,capture_output=True,text=True,timeout=30)
rows.append(dict(name='help-scope',ok=q.returncode==0 and 'Macro-time pipe shifts are unsupported' in q.stdout,exit=q.returncode,stdout=q.stdout,stderr=q.stderr))
(w/'results.json').write_text(json.dumps(rows,indent=2)+'\n')
failed=[r for r in rows if not r['ok']]
print('checks',len(rows),'failures',len(failed))
for r in failed:print(r['name'],'exit',r['exit'],'expected',r.get('expected'),'actual',r.get('actual'),r.get('stderr','')[:120])
raise SystemExit(bool(failed))
