#!/usr/bin/env python3
"""Explicit pipe policy: option parsing, actual emitted bytes, and manifest.

Primary oracle: ORCA/M 2.1 FEval.asm EV3A--EV3F (logical lines425--465)
uses wrapping left shifts and arithmetic right shifts for absolute expressions.
With no --bind-pipe/--dialect-orca the binding is per file (ASM-178): the manifest
reports effective=per_file, from=source; these MPW-shaped fixtures assemble as OR.
ICP/NSP at1241--1246 places pipe at multiplication precedence. Defaults retain
Rosetta/MPW bitwise OR. --work optionally retains every source and result.
"""

from pathlib import Path
import argparse, json, os, struct, subprocess

ap = argparse.ArgumentParser()
ap.add_argument('--asmiigs', type=Path, required=True)
ap.add_argument('--work', type=Path)
args = ap.parse_args()

_temporary = None

if args.work is None:
    import tempfile
    _temporary = tempfile.TemporaryDirectory(prefix='asmiigs-pipe-')
    args.work = Path(_temporary.name)

tool = args.asmiigs.resolve()

work = args.work.resolve()

work.mkdir(parents=True, exist_ok=True)

values = [('($12345678)|-16', 4294967288, 4660),
 ('($123456)|-8', 4294967294, 4660),
 ('1|31', 31, 2147483648),
 ('$80000000|-1', 4294967295, 3221225472),
 ('$80000000|-31', 4294967265, 4294967295),
 ('$80000000|-32', 4294967264, 4294967295),
 ('$80000000|-256', 4294967040, 4294967295),
 ('$80000000|-257', 4294967039, 0),
 ('$7FFFFFFF|-32', 4294967295, 0),
 ('$FFFFFFFF|1', 4294967295, 4294967294),
 ('$80000000|0', 2147483648, 2147483648),
 ('1|255', 255, 0),
 ('1|256', 257, 0),
 ('1|$80000000', 2147483649, 0),
 ('2+3|2', 7, 14),
 ('2|1+1', 2, 5),
 ('8|-1*3', 4294967293, 12),
 ('1|2|3', 3, 32),
 ('4|1<<2', 20, 32),
 ('1||0', 1, 1),
 ('0|0', 0, 0),
 ("'|'", 124, 124),
 ("'a|b'", 6388834, 6388834)]

head = ' MACHINE 65816\n LONGA ON\n LONGI ON\n'

fixtures = {'dc': (head + 'Probe PROC\n' + ''.join((' DC.L ' + x[0] + '\n' for x in values)) + ' ENDP\n', lambda shift: b''.join((struct.pack('<I', x[2 if shift else 1]) for x in values))), 'integer_dc': (head + 'Probe PROC\n' + ''.join((' dc i4"' + x[0] + '"\n' for x in values)) + ' ENDP\n', lambda shift: b''.join((struct.pack('<I', x[2 if shift else 1]) for x in values))), 'macro_dc': (head + " MACRO\n&label Emit &v\n dc i4'(&v)|-8'\n MEND\nProbe PROC\n Emit $12345678\n Emit $80000000\n ENDP\n", lambda shift: struct.pack('<II', 1193046 if shift else 4294967288, 4286578688 if shift else 4294967288)), 'instructions': (head + ' MACRO\n&label LoadShift &v\n LDA #(&v)|-16\n MEND\nProbe PROC\n LoadShift $12345678\n LDX #($12345678|-16)\n LONGA OFF\n LDA #($1234|-8)\n STP\n ENDP\n', lambda shift: bytes.fromhex('a93412a23412a912db' if shift else 'a9f8ffa2f8ffa9fcdb'))}

modes = [('default', [], {}, False, False, 'source', 'default'),
 ('mpw', ['--bind-pipe', 'mpw'], {}, False, False, 'cli', 'default'),
 ('orca', ['--bind-pipe', 'orca'], {}, True, False, 'cli', 'default'),
 ('master', ['--dialect-orca'], {}, True, True, 'master-cli', 'cli'),
 ('master_then_mpw',
  ['--dialect-orca', '--bind-pipe', 'mpw'],
  {},
  False,
  True,
  'cli',
  'cli'),
 ('mpw_then_master',
  ['--bind-pipe', 'mpw', '--dialect-orca'],
  {},
  False,
  True,
  'cli',
  'cli'),
 ('env_master', [], {'ROSETTA_DIALECT_ORCA': '1'}, True, True, 'master-env', 'env'),
 ('env_off', [], {'ROSETTA_DIALECT_ORCA': '0'}, False, False, 'source', 'env'),
 ('env_override',
  ['--bind-pipe', 'mpw'],
  {'ROSETTA_DIALECT_ORCA': '1'},
  False,
  True,
  'cli',
  'env'),
 ('mixed_case', ['--bind-pipe', 'OrCa'], {}, True, False, 'cli', 'default'),
 ('last_binding',
  ['--bind-pipe', 'orca', '--bind-pipe', 'mpw'],
  {},
  False,
  False,
  'cli',
  'default')]

rows = []

for mode, flags, updates, shift, master, pipe_from, master_from in modes:
    for name, (source, expected_fn) in fixtures.items():
        folder = work / (mode + '-' + name)
        folder.mkdir(exist_ok=True)
        (folder / 'input.s').write_text(source)
        env = {k: v for k, v in os.environ.items() if not k.startswith('ROSETTA_') and (not k.startswith('ASM_'))}
        env.update(updates)
        cmd = [str(tool), 'input.s', '--format', 'bin', '-o', 'output.bin', '--ingest-report', 'manifest.json', *flags]
        p = subprocess.run(cmd, cwd=folder, capture_output=True, text=True, timeout=30, env=env)
        expected = expected_fn(shift)
        actual = (folder / 'output.bin').read_bytes() if (folder / 'output.bin').exists() else b''
        row = dict(mode=mode, fixture=name, exit=p.returncode, expected=expected.hex(), actual=actual.hex(), bytes_ok=p.returncode == 0 and expected == actual, stdout=p.stdout, stderr=p.stderr)
        try:
            manifest = json.loads((folder / 'manifest.json').read_text())
            dialect = manifest['toolchain_dialect']
            flag = dialect['flags']['dialect-orca']
            binding = dialect.get('bindings', {}).get('pipe', {})
            row['manifest_ok'] = flag == {'on': master, 'from': master_from} and binding.get('effective') == ('orca_shift' if shift else 'per_file' if pipe_from == 'source' else 'mpw_or') and (binding.get('from') == pipe_from)
            row['observed_dialect'] = dict(master=flag, pipe=binding)
        except Exception as exc:
            row['manifest_ok'] = False
            row['manifest_error'] = str(exc)
        rows.append(row)

for name, flags, needle in [('invalid_' + str(i), ['--bind-pipe', v], 'expected orca or mpw') for i, v in enumerate(['', 'shift', 'or', 'm', 'o', 'orcas', 'mpwx', 'orca ', 'mpw,'])] + [('unsupported_bang', ['--bind-bang', 'orca'], 'not implemented'), ('unsupported_colon', ['--bind-colon', 'mpw'], 'not implemented')]:
    folder = work / name
    folder.mkdir(exist_ok=True)
    (folder / 'input.s').write_text(head + 'Probe PROC\n DC.L 2|1\n ENDP\n')
    p = subprocess.run([str(tool), 'input.s', '--format', 'bin', '-o', 'output.bin', *flags], cwd=folder, capture_output=True, text=True, timeout=30)
    rows.append(dict(mode=name, exit=p.returncode, rejection_ok=p.returncode != 0 and needle in p.stderr and (not (folder / 'output.bin').exists()), stdout=p.stdout, stderr=p.stderr))

(work / 'results.json').write_text(json.dumps(rows, indent=2) + '\n')

failures = sum((not r[k] for r in rows for k in ('bytes_ok', 'manifest_ok', 'rejection_ok') if k in r))

print('checks', sum((k in r for r in rows for k in ('bytes_ok', 'manifest_ok', 'rejection_ok'))), 'failures', failures)

for r in rows:
    if r.get('bytes_ok') is False:
        print('BYTE FAIL', r['mode'], r['fixture'], r['expected'], r['actual'], r['stderr'][:150])

raise SystemExit(bool(failures))
