"""Independent byte/refusal controls for per-definition argument policy.

No golden objects are generated or blessed: expected bytes are direct character
and argument length facts. Files generated here are owned fixtures.
"""
from pathlib import Path
import argparse, hashlib, json, os, subprocess, sys, tempfile
H = Path(__file__).resolve().parent

def definition(name, policy=None, body=' DC I1\'L:&value\',C"&value"', params='&value'):
    return (f' _MACRO_ARGS {policy}\n' if policy else '') + f' MACRO\n&label {name} {params}\n{body}\n MEND\n'

def main():
    parser = argparse.ArgumentParser()
    parser.add_argument('--asmiigs', type=Path, required=True)
    parser.add_argument('--work', type=Path)
    args = parser.parse_args()
    temporary = tempfile.TemporaryDirectory(prefix='asmiigs-macro-args-') if args.work is None else None
    out = args.work.resolve() if args.work else Path(temporary.name)
    out.mkdir(parents=True, exist_ok=True)
    asm = args.asmiigs.resolve()
    env = {k: v for k, v in os.environ.items()
           if not k.startswith(('ROSETTA_', 'ASM_'))}
    rows = []
    def file(name, text):
        p = out / name
        p.parent.mkdir(exist_ok=True, parents=True)
        p.write_text(text, newline='\n')
        return p
    def run(name, definitions, body, expected=None, flags=(), diagnostic=None):
        src = file(name+'.s', ' MACHINE 65816\n'+definitions+'Probe PROC\n'+body+' ENDP\n')
        binary = src.with_suffix('.bin')
        binary.unlink(missing_ok=True)
        cmd = [str(asm),str(src),'--format','bin','--strict-symbols','-o',str(binary),*flags]
        p = subprocess.run(cmd, capture_output=True, text=True, errors='replace', env=env)
        log = p.stdout+p.stderr
        src.with_suffix('.log').write_text(log)
        actual = binary.read_bytes().hex() if binary.exists() else None
        passed = (p.returncode == 0 and actual == expected.hex()) if expected is not None else (p.returncode != 0 and actual is None and diagnostic in log)
        rows.append(dict(name=name, command=cmd, rc=p.returncode, expected=expected.hex() if expected is not None else None, actual=actual, diagnostic=diagnostic, passed=passed))
        print(name, 'PASS' if passed else 'FAIL', expected.hex() if expected is not None else 'REFUSE', actual, flush=True)
        if diagnostic == 'Macro invocation exceeds 16 arguments':
            obj = src.with_suffix('.omf')
            obj.unlink(missing_ok=True)
            omfcmd = cmd[:]
            omfcmd[omfcmd.index('--format')+1] = 'omf'
            omfcmd[omfcmd.index('-o')+1] = str(obj)
            p = subprocess.run(omfcmd, capture_output=True, text=True, errors='replace', env=env)
            log = p.stdout+p.stderr
            src.with_suffix('.omf.log').write_text(log)
            passed = p.returncode != 0 and not obj.exists() and diagnostic in log
            rows.append(dict(name=name+'_omf_refusal', command=omfcmd, rc=p.returncode, diagnostic=diagnostic, passed=passed))
            print(name+'_omf_refusal', 'PASS' if passed else 'FAIL', flush=True)
    def chars(value): return bytes([len(value)])+value.encode()

    # A definition retains its policy through caller declarations, pipe-only
    # options and whole-unit defaults. Explicit MPW also defeats body heuristics.
    defs = definition('OrcaChars','ORCA')+definition('MpwTokens','MPW')
    for label, flags in [('default',[]),('pipe_orca',['--bind-pipe=orca']),('pipe_mpw',['--bind-pipe=mpw']),('whole_orca',['--dialect-orca'])]:
        for caller in ('MPW','ORCA'):
            run(label+'_caller_'+caller,defs,' _MACRO_ARGS '+caller+'\n OrcaChars \'OK\'\n MpwTokens \'OK\'\n',chars('OK')+chars("'OK'"),flags)
    for mode, flags, expected in [('default',[],"'OK'"),('whole_orca',['--dialect-orca'],'OK')]:
        run('legacy_'+mode,definition('Unmarked')," Unmarked 'OK'\n",chars(expected),flags)
        run('reset_'+mode,definition('Unmarked','ORCA')+definition('Reset','DEFAULT')," Reset 'OK'\n",chars(expected),flags)
    # A real MPW STR idiom remains raw despite ORCA callers and defaults.
    raw = definition('MpwStr','MPW',' STRING PASCAL\n DC.B &value\n STRING ASIS')
    run('raw_STR_under_ORCA',raw," _MACRO_ARGS ORCA\n MpwStr '1/tool016'\n",chars('1/tool016'),['--dialect-orca'])
    for policy in ('ORCA','MPW'):
        run('sysopr_'+policy,definition('Raw',policy,params='&SYSOPR',body=' DC I1\'L:&SYSOPR\',C"&SYSOPR"')," Raw 'OK',#3\n",chars("'OK',#3"))
        run('grouping_'+policy,definition('Group',policy,params='&a,&b,&c',body=" DC I1'L:&a,L:&b,L:&c'"),' Group (A,B),C\n',bytes([5,1,0] if policy=='ORCA' else [2,2,1]))
    # Exact escape cases prove interpolation, not merely length conversion.
    for name, arg, value in [('same',"'O''K'","O'K"),('opposite','"O\'K"',"O'K"),('empty',"''",''),('comma',"'A,B'",'A,B'),('quote_semicolon',"'A'';B'","A';B"),('double','\'O"K\'','O"K')]:
        run('chars_'+name,definition('Characters','ORCA',body=" DC I1'L:&value',C'&value'"),' Characters '+arg+'\n',chars(value))
    # Parent resumes with its own variable values and quote-escaping policy.
    for parent,child in [('ORCA','MPW'),('MPW','ORCA')]:
        for mexit in (False,True):
            d = definition('Child',child,body=' DC I1\'L:&value\',C"&value"'+ ('\n MEXIT\n DC I1\'99\'' if mexit else ''))
            d += definition('Parent',parent,body=' DC I1\'L:&value\',C"&value"\n Child \'X\'\n DC I1\'L:&value\',C"&value"')
            pval='Q' if parent=='ORCA' else "'Q'"
            cval='X' if child=='ORCA' else "'X'"
            run('nested_'+parent+'_'+child+('_mexit' if mexit else ''),d," Parent 'Q'\n",chars(pval)+chars(cval)+chars(pval))
    # File policy does not inherit from the includer, and includes restore it.
    child=file('includes/child.inc',definition('ChildUnmarked'))
    parent=file('includes/parent.inc',' _MACRO_ARGS ORCA\n COPY "child.inc"\n'+definition('ParentMarked'))
    run('include_scope',' _MACRO_ARGS MPW\n COPY "'+str(parent)+'"\n'+definition('RootUnmarked')," ParentMarked 'OK'\n ChildUnmarked 'OK'\n RootUnmarked 'OK'\n",chars('OK')+chars("'OK'")*2)
    mapped=file('mapping/orca.inc',definition('MappedFirst')+definition('SourceOverride','MPW')+definition('SeedReset','DEFAULT'))
    mapping='--macro-args=orca:'+str(mapped)
    run('mapped_seed',' COPY "'+str(mapped)+'"\n'," MappedFirst 'OK'\n SourceOverride 'OK'\n SeedReset 'OK'\n",chars('OK')+chars("'OK'")+chars('OK'),[mapping])
    run('mapped_duplicate',' COPY "'+str(mapped)+'"\n'," MappedFirst 'OK'\n",chars('OK'),[mapping,mapping])
    run('mapped_mpw_whole_orca',' COPY "'+str(child)+'"\n'," ChildUnmarked 'OK'\n",chars("'OK'"),['--dialect-orca','--macro-args=mpw:'+str(child)])
    a=file('a/same.inc',definition('A'))
    b=file('b/same.inc',definition('B'))
    run('same_basename',' COPY "'+str(a)+'"\n COPY "'+str(b)+'"\n'," A 'OK'\n B 'OK'\n",chars('OK')+chars("'OK'"),['--macro-args=orca:'+str(a)])
    run('mapping_normalized_path',' COPY "'+str(a)+'"\n'," A 'OK'\n",chars('OK'),['--macro-args=ORCA:'+str(a.parent/'..'/'a'/'same.inc')])
    # One file reached under a second name (a hard link standing in for a
    # case-folded spelling on a case-insensitive mount) keeps the mapping.
    if os.name != 'nt':
        real=file('alias/Real.inc',definition('Aliased'))
        alias=real.parent/'real_alias.inc'
        alias.unlink(missing_ok=True)
        os.link(real,alias)
        run('mapping_same_file_other_name',' COPY "'+str(alias)+'"\n'," Aliased 'OK'\n",chars('OK'),['--macro-args=orca:'+str(real)])
    run('unused_mapping',''," DC I1'7'\n",bytes([7]),[mapping])
    for kind, mode, tail, expected in [('mapped','ORCA','MPW','OK'),('default',None,'ORCA',"'OK'")]:
        repeat = file('repeat/'+kind+'.inc',
            'Visits SETA Visits+1\n IF Visits=1\n'+definition('RepeatedFirst')+
            ' ELSE\n'+definition('RepeatedSecond')+' ENDIF\n _MACRO_ARGS '+tail+'\n')
        repeat_flags = ['--macro-args=orca:'+str(repeat)] if mode else []
        run('repeat_include_'+kind,'Visits SETA 0\n COPY "'+str(repeat)+'"\n COPY "'+str(repeat)+'"\n',
            " RepeatedFirst 'OK'\n RepeatedSecond 'OK'\n",chars(expected)*2,repeat_flags)
    run('source_policy_after_MEXIT',definition('ExitNow','ORCA',body=' MEXIT')+definition('StoredOrca','ORCA'),
        " ExitNow\n _MACRO_ARGS MPW\n StoredOrca 'OK'\n",chars('OK'))
    # The capacity includes prototype label and mnemonic-suffix arguments.
    # Pin the final available source argument, then reject unrepresented tails.
    for kind, implicit_label, suffix in [('plain',False,False),('label',True,False),('suffix',False,True),('label_suffix',True,True)]:
        capacity = 16-int(implicit_label)-int(suffix)
        parameters = ','.join('&p'+str(i) for i in range(1,capacity+1))
        prototype = ('&label ' if implicit_label else ' ')+('Count.&kind' if suffix else 'Count')+' '+parameters
        defs = ' _MACRO_ARGS ORCA\n MACRO\n'+prototype+"\n DC I1'&p"+str(capacity)+"'\n MEND\n"
        call = ('here ' if implicit_label else ' ')+('Count.W' if suffix else 'Count')+' '
        run('count_'+kind+'_boundary',defs,call+','.join(map(str,range(1,capacity+1)))+'\n',bytes([capacity]))
        run('count_'+kind+'_overflow',defs,call+','.join(map(str,range(1,capacity+2)))+'\n',diagnostic='Macro invocation exceeds 16 arguments')
    plain = ' _MACRO_ARGS MPW\n MACRO\n Count '+','.join('&p'+str(i) for i in range(1,17))+"\n DC I1'&p16'\n MEND\n"
    run('count_MPW_boundary',plain,' Count '+','.join(map(str,range(1,17)))+'\n',bytes([16]))
    run('count_MPW_overflow',plain,' Count '+','.join(map(str,range(1,18)))+'\n',diagnostic='Macro invocation exceeds 16 arguments')
    run('count_many_overflow',plain,' Count '+','.join(map(str,range(1,33)))+'\n',diagnostic='Macro invocation exceeds 16 arguments')
    run('count_empty_tail',plain,' Count '+','.join(map(str,range(1,17)))+',,\n',diagnostic='Macro invocation exceeds 16 arguments')
    many = ','.join(map(str,range(1,22)))
    for policy in ('ORCA','MPW'):
        run('count_SYSOPR_'+policy,definition('RawCount',policy,params='&SYSOPR',body=' DC C"&SYSOPR"'),' RawCount '+many+'\n',many.encode())
    run('count_parenthesized',definition('ListCount','ORCA',body=" DC I1'C:&value'"),' ListCount ('+many+')\n',bytes([21]))
    run('count_quoted',definition('QuotedCount','ORCA',body=" DC C'&value'")," QuotedCount '"+many+"'\n",many.encode())
    run('percent-%s-%n',definition('TooLong','ORCA')," TooLong '"+'Q'*510+"'\n",diagnostic='Macro argument exceeds 511 source bytes')
    # Located errors must stop before writing output, even under permissive emit.
    for name,value in [('missing',''),('unknown','QUOTED'),('extra','ORCA MPW'),('comma','ORCA,MPW')]:
        run('bad_directive_'+name,' _MACRO_ARGS '+value+'\n'," DC I1'7'\n",diagnostic='_MACRO_ARGS requires exactly')
    run('labeled_directive','label _MACRO_ARGS ORCA\n'," DC I1'7'\n",diagnostic='_MACRO_ARGS requires exactly')
    run('directive_inside_macro',definition('Bad',body=' _MACRO_ARGS ORCA')," Bad 'OK'\n",diagnostic='_MACRO_ARGS cannot execute inside')
    for name,flags,diag in [('badmode',['--macro-args=default:'+str(a)],'requires orca:'),('empty',['--macro-args=orca:'],'not readable'),('missing',['--macro-args=mpw:'+str(out/'missing.inc')],'not readable'),('conflict',[mapping,'--macro-args=mpw:'+str(mapped)],'Conflicting')]:
        run('bad_mapping_'+name,''," DC I1'7'\n",flags=flags,diagnostic=diag)
    (out/'report.json').write_text(json.dumps(dict(assembler_sha256=hashlib.sha256(asm.read_bytes()).hexdigest(),cases=rows,failed=sum(not row['passed'] for row in rows)),indent=2)+'\n')
    print(f"{len(rows)} checks; {sum(not row['passed'] for row in rows)} failed")
    return sum(not row['passed'] for row in rows)>0
if __name__=='__main__': sys.exit(main())
