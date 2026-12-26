"""-g must retain C statement locations without changing generated instructions."""
import argparse
from pathlib import Path
import re
import subprocess
import tempfile

def run(compiler):
    with tempfile.TemporaryDirectory(prefix='rosetta-c-source-') as temporary:
        root=Path(temporary);source=root/'source with spaces.c'
        source.write_text('unsigned bump(unsigned value) {\n  return value + 1;\n}\n')
        for opt in ('-O0','-O2'):
            outputs=[]
            for debug in (False,True):
                target=root/f'code-{opt}-{debug}.s'
                result=subprocess.run([str(compiler),'-S',opt,*(['-g'] if debug else []),'-o',str(target),str(source)],capture_output=True,text=True)
                assert result.returncode==0,result.stdout+result.stderr
                outputs.append(target.read_text())
            assert '@rosetta-source-v1' not in outputs[0],'-g metadata leaked into default output'
            markers=re.findall(r';@rosetta-source-v1 line=(\d+) filehex=([0-9a-f]+|-)',outputs[1])
            assert markers,'-g emitted no machine-readable C source locations'
            locations=[(int(line),bytes.fromhex(file).decode('utf-8')) for line,file in markers if file!='-']
            assert any(line==2 and Path(file).resolve()==source.resolve() for line,file in locations),locations
            assert markers[-1]==('0','-'),'C source context did not reset after its function'
            # Assembly comments may change. Labels, operands, directives and
            # instruction order must remain byte-for-byte equal.
            instructions=lambda text:[line.split(';',1)[0].rstrip() for line in text.splitlines() if line.split(';',1)[0].strip()]
            assert instructions(outputs[0])==instructions(outputs[1]),f'debug metadata changed executable assembly at {opt}'
        header=root/'inline source.h';header.write_text('unsigned helper(void) {\n  return 7;\n}\n')
        source.write_text('#include "inline source.h"\nunsigned bump(void) {\n  return helper();\n}\n#line 90 "virtual source.c"\nunsigned virtual_fn(void) {\n  return 9;\n}\n')
        target=root/'included.s'
        result=subprocess.run([str(compiler),'-S','-g','-O0','-o',str(target),str(source)],capture_output=True,text=True)
        assert result.returncode==0,result.stdout+result.stderr
        locations=[]
        for line,file in re.findall(r';@rosetta-source-v1 line=(\d+) filehex=([0-9a-f]+|-)',target.read_text()):
            if file!='-':locations.append((int(line),bytes.fromhex(file).decode('utf-8')))
        assert any(line==2 and Path(file).resolve()==header.resolve() for line,file in locations),locations
        assert (91,'virtual source.c') in locations,locations
    print('C source locations: PASS (-O0/-O2, paths with spaces, opt-out and instruction identity)')

def run_line_map(compiler):
    # LOOPA-10: which instructions sit under which marker, construct by
    # construct at -O0 and -O2.  A separate file so its fixture stays readable;
    # run as a child so this one registration covers both contracts.
    import sys
    script=Path(__file__).resolve().with_name('test_source_line_map.py')
    result=subprocess.run([sys.executable,'-I',str(script),'--cciigs',str(compiler)],capture_output=True,text=True)
    print(result.stdout+result.stderr,end='')
    assert result.returncode==0,'C source line map failed (LOOPA-10)'

if __name__=='__main__':
    parser=argparse.ArgumentParser();parser.add_argument('--cciigs',required=True,type=Path)
    compiler=parser.parse_args().cciigs
    run(compiler)
    run_line_map(compiler)
