#!/usr/bin/env python3
"""Reject dependent ORCA pipes before output, while preserving absolute forms.

Current expression metadata cannot represent a general symbolic pipe tree.
Dependencies must remain visible through parentheses, cancellation, functions,
and historical fast paths. Positive controls execute fixed EQUs, existing
SEGREF relocations, and address forcing across two link/load bases.
--work optionally retains every source, executable, and subprocess result.
"""

from pathlib import Path
import argparse, json, subprocess, os, sys

ap = argparse.ArgumentParser()
ap.add_argument('--asmiigs', type=Path, required=True)
ap.add_argument('--work', type=Path)
ap.add_argument('--linkiigs', type=Path, required=True)
ap.add_argument('--sim', type=Path, required=True)
a = ap.parse_args()
_temporary = None
if a.work is None:
    import tempfile
    _temporary = tempfile.TemporaryDirectory(prefix="asmiigs-pipe-")
    a.work = Path(_temporary.name)

tools = {k: getattr(a, k).resolve() for k in ['asmiigs', 'linkiigs', 'sim']}

w = a.work.resolve()

w.mkdir(parents=True, exist_ok=True)

rows = []

env = {k: v for k, v in os.environ.items() if not k.startswith('ROSETTA_') and (not k.startswith('ASM_'))}

forms = ['helper|-16',
 '(helper)|-16',
 '(helper+$123)|-16',
 'local|-8',
 '(local)|-8',
 '(local-local)|-8',
 '(local*0)|-8',
 '(1?1:local)|-8',
 '1|(local-local)',
 '(local|-8)-(local|-8)',
 '*|-8',
 'missing|-8',
 'relative_alias|-8',
 '&ABS(local)|-8',
 '&SEGREF(Other,4)|-8',
 '^&SEGREF(Other,4)|-8',
 '(&SEGREF(Other,4))|-8',
 '&SEGREF(Other,4)+1|-8',
 ' ( local ) | -8 ',
 '|local|-8']

# ASM-178: forms the ORCA binding now assembles, each with the explicit shift it must equal.
SHIFT_EQUIVALENT = {'helper|-16': 'helper>>16', '(helper)|-16': '(helper)>>16', '(helper+$123)|-16': '(helper+$123)>>16',
                    'local|-8': 'local>>8', '(local)|-8': '(local)>>8', '(local-local)|-8': '(local-local)>>8',
                    'missing|-8': 'missing>>8', 'relative_alias|-8': 'relative_alias>>8', ' ( local ) | -8 ': ' ( local ) >> 8 ',
                    '|local|-8': '|local>>8'}
# In an instruction operand the leading `|` is the absolute-addressing prefix, stripped before the expression is
# evaluated, so `PEA #|local|-8` is `local|-8`; in DC data it is a second pipe and the expression stays refused.
SHIFT_REFUSED = {('|local|-8', 'data')}

for i, expr in enumerate(forms):
    for opname, statement in [('data', " DC I2'{}'\n"), ('pea', ' PEA #{}\n'), ('lda', ' LDA #{}\n')]:
        for fmt in ['omf', 'bin']:
            folder = w / f'{i}-{opname}-{fmt}'
            folder.mkdir(exist_ok=True)
            source = ' MACHINE 65816\nMain PROC\n IMPORT helper\nlocal NOP\nrelative_alias EQU local\n' + statement.format(expr) + ' ENDP\nOther PROC\n DS 8\n ENDP\n'
            (folder / 'input.s').write_text(source)
            cmd = [str(tools['asmiigs']), 'input.s', '--bind-pipe=orca', '--format', fmt, '-o', 'output.' + fmt]
            r = subprocess.run(cmd, cwd=folder, capture_output=True, text=True, timeout=30, env=env)
            if expr in SHIFT_EQUIVALENT and (expr, opname) not in SHIFT_REFUSED:
                # ASM-178 (gsos601, 16 Nov 2026): a single top-level `E|-N` (N 8 or 16) whose E is one label, one
                # import or a constant difference is now the ORCA shift E>>N, emitted as a relocation record. It must
                # give exactly what the explicit `>>N` form gives: the exit code and the output bytes.
                out = folder / ('output.' + fmt)
                got = out.read_bytes() if out.exists() else None
                eq_folder = w / f'{i}-{opname}-{fmt}-eq'
                eq_folder.mkdir(exist_ok=True)
                (eq_folder / 'input.s').write_text(source.replace(statement.format(expr), statement.format(SHIFT_EQUIVALENT[expr])))
                er = subprocess.run(cmd, cwd=eq_folder, capture_output=True, text=True, timeout=30, env=env)
                eq_out = eq_folder / ('output.' + fmt)
                want = eq_out.read_bytes() if eq_out.exists() else None
                passed = (r.returncode == er.returncode and got == want
                          and 'unsupported dependent ORCA pipe shift' not in r.stderr
                          and (fmt == 'bin' or r.returncode == 0))
            else:
                passed = r.returncode != 0 and 'unsupported dependent ORCA pipe shift' in r.stderr and (not (folder / ('output.' + fmt)).exists())
            rows.append(dict(name=f'{expr}/{opname}/{fmt}', command=cmd, exit=r.returncode, passed=passed, stdout=r.stdout, stderr=r.stderr))

# Scalar syntax must also be complete before an explicit pipe can be enabled.
# Division/modulo errors retain their own diagnostic, not a dependency label.
malformed_forms = ["2|", "2|+", "2|-", "2|()", "(2|1", "2|1)", "2|1 junk", "2|1?4 5"]
for group, expressions, needle in [
    ("malformed", malformed_forms, "malformed ORCA pipe expression"),
    ("arithmetic", ["2|(1/0)", "2|(1//0)"], "division or modulus by zero"),
]:
    for index, expression in enumerate(expressions):
        for opname, statement in [("data", " DC I2'{}'\n"),
                                  ("pea", " PEA #{}\n"),
                                  ("lda", " LDA #{}\n")]:
            for fmt in ("omf", "bin"):
                folder = w / f"{group}-{index}-{opname}-{fmt}"
                folder.mkdir(exist_ok=True)
                (folder / "input.s").write_text(
                    " MACHINE 65816\nMain PROC\n" + statement.format(expression) + " ENDP\n")
                cmd = [str(tools["asmiigs"]), "input.s", "--bind-pipe=orca",
                       "--format", fmt, "-o", "output." + fmt]
                r = subprocess.run(cmd, cwd=folder, capture_output=True, text=True,
                                   timeout=30, env=env)
                passed = (r.returncode != 0 and needle in r.stderr
                          and "unsupported dependent ORCA pipe shift" not in r.stderr
                          and not (folder / ("output." + fmt)).exists())
                rows.append(dict(name=f"{group}/{expression}/{opname}/{fmt}",
                                 command=cmd, exit=r.returncode, passed=passed,
                                 stdout=r.stdout, stderr=r.stderr))

for label, source, expected in [('forward', "Main PROC\n LONGA ON\n LDA #Later|-16\n DC I2'(Later)|-8'\nLater EQU $12345678\n ENDP\n", 'a934125634'), ('late_absolute', "Main PROC\n DC I2'Alias|-16'\nAlias EQU Later\nLater EQU $12345678\n ENDP\n", '3412')]:
    folder = w / label
    folder.mkdir(exist_ok=True)
    (folder / 'input.s').write_text(source)
    cmd = [str(tools['asmiigs']), 'input.s', '--bind-pipe=orca', '--format', 'bin', '-o', 'output.bin']
    r = subprocess.run(cmd, cwd=folder, capture_output=True, text=True, timeout=30, env=env)
    actual = (folder / 'output.bin').read_bytes().hex() if (folder / 'output.bin').exists() else None
    rows.append(dict(name=label, command=cmd, exit=r.returncode, passed=r.returncode == 0 and actual == expected, expected=expected, actual=actual, stdout=r.stdout, stderr=r.stderr))

for name, body, expected in [('unary_pea', ' PEA |local\n', 'eaf42301'), ('unary_lda', ' LDA |local\n', 'eaad2301'), ('unary_dc', " DC I2'|local'\n", 'ea2301'), ('quoted', " DC.L '|'\n DC.L 'a|b'\n", 'ea7c000000627c6100'), ('logical', ' DC.L local||0\n', 'ea01000000')]:
    for mode, flags in [('default', []), ('orca', ['--bind-pipe=orca'])]:
        folder = w / (name + '-' + mode)
        folder.mkdir(exist_ok=True)
        (folder / 'input.s').write_text('Main PROC\n DS $123\nlocal NOP\n' + body + ' ENDP\n')
        cmd = [str(tools['asmiigs']), 'input.s', '--format', 'bin', '-o', 'output.bin', *flags]
        r = subprocess.run(cmd, cwd=folder, capture_output=True, text=True, timeout=30, env=env)
        actual = (folder / 'output.bin').read_bytes().hex() if (folder / 'output.bin').exists() else None
        wanted = '00' * 291 + expected
        rows.append(dict(name=name + '/' + mode, command=cmd, exit=r.returncode, passed=r.returncode == 0 and actual == wanted, expected=wanted, actual=actual, stdout=r.stdout, stderr=r.stderr))

folder = w / 'absolute-loaded'

folder.mkdir(exist_ok=True)

(folder / 'input.s').write_text(" MACHINE 65816\nMain PROC\n LONGA ON\nABS EQU $12345678\n LDA #ABS|-16\n STA >$004000\n PEA #(ABS)|-8\n PLA\n STA >$004002\n LDA #(Later-$78)|-8\n STA >$004004\n LDA #&SEGREF(Other,4)\n STA >$004006\n LDA #^&SEGREF(Other,4)\n STA >$004008\n PEA |Main\n PLA\n STA >$00400A\n STP\n DC I2'&SEGREF(Other,4)',I2'^&SEGREF(Other,4)'\nLater EQU $12345678\n ENDP\nOther PROC\n DS 8\n ENDP\n")

cmd = [str(tools['asmiigs']), 'input.s', '--dialect-orca', '-o', 'input.omf']

r = subprocess.run(cmd, cwd=folder, capture_output=True, text=True, timeout=30, env=env)

rows.append(dict(name='absolute_assemble', command=cmd, exit=r.returncode, passed=r.returncode == 0, stdout=r.stdout, stderr=r.stderr))

if r.returncode == 0:
    for linkbase in [8192, 2298368]:
        for loadfile in [False, True]:
            cmd = [str(tools['linkiigs']), 'input.omf', '--base', hex(linkbase), '-o', 'linked.omf'] + (['--load-file'] if loadfile else [])
            r = subprocess.run(cmd, cwd=folder, capture_output=True, text=True, timeout=30, env=env)
            rows.append(dict(name=f'link/{linkbase}/{loadfile}', command=cmd, exit=r.returncode, passed=r.returncode == 0, stdout=r.stdout, stderr=r.stderr))
            if r.returncode == 0:
                for loadbase in [18432, 4521984]:
                    cmd = [str(tools['sim']), 'linked.omf', f'{loadbase:X}', '4000:16=1234', '4002:16=3456', '4004:16=3456', f'4006:16={loadbase + 53 & 65535:04X}', f'4008:16={loadbase + 53 >> 16:04X}', f'400A:16={loadbase & 65535:04X}', f'{loadbase + 45:X}:16={loadbase + 53 & 65535:04X}', f'{loadbase + 47:X}:16={loadbase + 53 >> 16:04X}']
                    r = subprocess.run(cmd, cwd=folder, capture_output=True, text=True, timeout=30, env=env)
                    rows.append(dict(name=f'sim/{linkbase}/{loadfile}/{loadbase}', command=cmd, exit=r.returncode, passed=r.returncode == 0, stdout=r.stdout, stderr=r.stderr))

(w / 'results.json').write_text(json.dumps(rows, indent=2) + '\n')

failed = sum((not r['passed'] for r in rows))

print(f'{len(rows)} subprocess checks, {failed} failures')

for r in rows:
    if not r['passed']:
        print('FAIL', r['name'], r.get('actual'), r['stderr'][-350:])

raise SystemExit(bool(failed))
