"""cciigs -g: every instruction range must carry its OWN C line (LOOPA-10).

`;@rosetta-source-v1` markers are a range annotation: an instruction belongs to
the most recent marker above it.  The fork's guestview and any agent that
stack-symbolizes or steps read them that way, so code attributed to the wrong
marker is wrong data, not a cosmetic slip.

The original contract (test_source_locations.py, which runs this file as part
of the registered `cciigs_source_locations` test) checked that SOME marker named
the right line.  It never checked which instructions sit under which marker, and
four shapes were wrong (ledger LOOPA-10 / closed-loop audit A11):

  * a declaration with an initializer (`int y = g();`) emitted no marker, so its
    code -- the call included -- inherited the PREVIOUS statement's line; at the
    top of a function it had no C location at all;
  * code a statement emits AFTER a nested statement (a for-step, a do-while
    condition, a loop back-edge, the jump over an else) inherited the nested
    statement's last line, so a for-step call was reported inside the body;
  * the implicit return at the end of a function inherited the last statement's
    line (inside an `if` it named a line the path never executed);
  * the prologue carried no location.

This builds one fixture covering declarations (first, mixed, multi-declarator
across lines), for init/cond/step on separate lines, while and do-while, if/else,
switch/case/default/break, return expressions, compound literals and the
implicit epilogue, and asserts the marker->line map instruction by instruction at
-O0 and at -O2, plus that -g leaves the executable assembly unchanged.

Anchors are unique calls: `JSL c_xxx` must map to the fixture line containing
`c_xxx(`, which survives every optimisation level because calls are never
removed or duplicated.
"""
import argparse
from pathlib import Path
import re
import subprocess
import sys
import tempfile

FIXTURE = r'''int c_top(void); int c_stmt(void); int c_decl(void);
int c_multi1(void); int c_multi2(void);
int c_finit(void); int c_fcond(void); int c_fstep(void); int c_fbody(void);
int c_finit2(void); int c_fcond2(void); int c_fstep2(void); int c_fbody2(void);
int c_wcond(void); int c_wbody(void); int c_dobody(void); int c_docond(void);
int c_ifcond(void); int c_then(void); int c_else(void);
int c_sw(void); int c_case1(void); int c_case2(void); int c_dflt(void);
int c_cl1(void); int c_cl2(void); int c_cl3(void);
int c_ret1(void); int c_ret2(void); int c_vthen(void);
struct P { int x; int y; };
int sink;
int
constructs(int a)
{
    int z = c_top();
    a = a + c_stmt();
    int y = c_decl();
    int p = c_multi1(),
        q = c_multi2();
    int i;
    for (int k = c_finit();
         k < c_fcond();
         k += c_fstep()) {
        sink = c_fbody();
    }
    for (i = c_finit2(); i < c_fcond2(); i += c_fstep2())
        sink = c_fbody2();
    while (c_wcond())
        sink = c_wbody();
    do {
        sink = c_dobody();
    } while (c_docond());
    if (c_ifcond())
        sink = c_then();
    else
        sink = c_else();
    switch (c_sw()) {
    case 1:
        sink = c_case1();
        break;
    case 2: sink = c_case2(); break;
    default:
        sink = c_dflt();
    }
    struct P pt = (struct P){ c_cl1(), c_cl2() };
    sink = ((struct P){ c_cl3(), 0 }).x;
    return c_ret1() + z + y + p + q + pt.y +
           c_ret2();
}
void
vfun(int c)
{
    if (c)
        c_vthen();
}   /* END-vfun */
'''

MARKER = re.compile(r'^;@rosetta-source-v1 line=(\d+) filehex=([0-9a-f]+|-)\s*$')
BRANCHES = {'BRA', 'BRL', 'JMP', 'JML'}
NON_INSN = {'LONGA', 'LONGI', 'DS', 'DC', 'ENDP', 'END', 'EXPORT', 'IMPORT',
            'EXTERN', 'ENTRY', 'ALIGN'}


def fixture_line(needle):
    hits = [i for i, text in enumerate(FIXTURE.splitlines(), 1) if needle in text]
    assert len(hits) == 1, f'fixture needle {needle!r} is not unique: {hits}'
    return hits[0]


def instruction_map(asm):
    """[(function, mnemonic, operand, c_line)] for every instruction in a PROC."""
    out, func, line = [], None, 0
    for raw in asm.splitlines():
        m = MARKER.match(raw)
        if m:
            line = int(m.group(1)) if m.group(2) != '-' else 0
            continue
        code = raw.split(';', 1)[0].rstrip()
        if not code.strip():
            continue
        if not raw[0].isspace():
            fields = code.split()
            if len(fields) >= 2 and fields[1] == 'PROC':
                func = fields[0]
            continue          # labels and PROC lines carry no instruction
        fields = code.split(None, 1)
        mnem = fields[0].upper()
        if mnem in NON_INSN:
            if mnem == 'ENDP':
                func = None
            continue
        if func is not None:
            out.append((func, mnem, fields[1].strip() if len(fields) > 1 else '', line))
    return out


def check(insns, opt):
    errors = []

    def expect(what, got, want):
        if got != want:
            errors.append(f'{opt}: {what}: C line {got}, expected {want}')

    unlocated = [(f, m, o) for f, m, o, ln in insns if ln == 0]
    if unlocated:
        errors.append(f'{opt}: {len(unlocated)} instructions carry no C location, '
                      f'first {unlocated[:3]}')

    def call_index(name):
        idx = [i for i, (_, m, o, _) in enumerate(insns) if m == 'JSL' and o == name]
        assert len(idx) == 1, f'{opt}: expected one JSL {name}, found {len(idx)}'
        return idx[0]

    calls = ['c_top', 'c_stmt', 'c_decl', 'c_multi1', 'c_multi2', 'c_finit',
             'c_fcond', 'c_fstep', 'c_fbody', 'c_finit2', 'c_fcond2', 'c_fstep2',
             'c_fbody2', 'c_wcond', 'c_wbody', 'c_dobody', 'c_docond', 'c_ifcond',
             'c_then', 'c_else', 'c_sw', 'c_case1', 'c_case2', 'c_dflt', 'c_cl1',
             'c_cl2', 'c_cl3', 'c_vthen']
    for name in calls:
        expect(f'JSL {name}', insns[call_index(name)][3], fixture_line(f'{name}()'))
    # A statement is the unit: both calls of a two-line return are the return.
    for name in ('c_ret1', 'c_ret2'):
        expect(f'JSL {name}', insns[call_index(name)][3], fixture_line('return c_ret1('))

    def next_branch(after_call):
        i = call_index(after_call) + 1
        while insns[i][1] not in BRANCHES:
            i += 1
        return insns[i][3]

    def next_back_edge(after_call):
        # Ledger CC-loop-rotate: a while or for is tested after its body, so its
        # back-edge is the test's conditional branch, not a BRA.
        i = call_index(after_call) + 1
        while not (insns[i][1] in BRANCHES or
                   (len(insns[i][1]) == 3 and insns[i][1][0] == 'B' and insns[i][1] != 'BIT')):
            i += 1
        return insns[i][3]

    # Code a statement emits after its nested statement is the statement's own:
    # the test after the step is the condition's line, never the body's.
    expect('for back-edge (the test after the step)', next_back_edge('c_fstep'),
           fixture_line('k < c_fcond('))
    expect('one-line for back-edge', next_back_edge('c_fstep2'),
           fixture_line('c_fstep2()'))
    expect('while back-edge', next_back_edge('c_wbody'), fixture_line('while (c_wcond('))
    expect('jump over the else', next_branch('c_then'), fixture_line('if (c_ifcond('))
    expect('break after case 1', next_branch('c_case1'),
           fixture_line('sink = c_case1();') + 1)

    # The prologue belongs to the function; the implicit epilogue to its `}`.
    for func, name_line in (('constructs', 'constructs(int a)'),
                            ('vfun', 'vfun(int c)')):
        body = [ins for ins in insns if ins[0] == func]
        assert body, f'{opt}: no instructions for {func}'
        expect(f'{func} prologue', body[0][3], fixture_line(name_line))
    vfun = [ins for ins in insns if ins[0] == 'vfun']
    expect('vfun implicit epilogue', vfun[-1][3], fixture_line('END-vfun'))
    return errors


def compile_and_check(compiler, root, tag, text, source, same_file, opts):
    errors = []
    source.write_text(text)
    for opt in opts:
        texts = []
        for debug in (False, True):
            target = root / f'{tag}{opt}{debug}.s'
            result = subprocess.run(
                [str(compiler), '-S', opt, *(['-g'] if debug else []),
                 '-o', str(target), str(source)],
                capture_output=True, text=True)
            assert result.returncode == 0, result.stdout + result.stderr
            texts.append(target.read_text())
        label = f'{tag} {opt}'
        plain = [i[:3] for i in instruction_map(texts[0])]
        debug = instruction_map(texts[1])
        if plain != [i[:3] for i in debug]:
            errors.append(f'{label}: -g changed the executable instructions '
                          f'({len(plain)} without -g, {len(debug)} with)')
        # Every marker must be whole: nothing truncated, nothing appended.
        files, malformed = set(), []
        for raw in texts[1].splitlines():
            if raw.startswith(';@rosetta-source'):
                m = MARKER.match(raw)
                if not m:
                    malformed.append(raw)
                elif m.group(2) != '-':
                    files.add(bytes.fromhex(m.group(2)).decode('utf-8', 'replace'))
        if malformed:
            errors.append(f'{label}: {len(malformed)} malformed markers, e.g. '
                          f'({len(malformed[0])} chars) ...{malformed[0][-60:]!r}')
            continue    # the line map of a corrupted file says nothing more
        if not files or not all(same_file(f) for f in files):
            names = sorted(f if len(f) < 40 else f'{f[:20]}...({len(f)} chars)'
                           for f in files)
            errors.append(f'{label}: markers name {names}')
        errors += check(debug, label)
    return errors


def run(compiler):
    errors = []
    with tempfile.TemporaryDirectory(prefix='rosetta-c-linemap-') as temporary:
        root = Path(temporary)
        source = root / 'constructs.c'
        errors += compile_and_check(
            compiler, root, 'fixture', FIXTURE, source,
            lambda f: Path(f).resolve() == source.resolve(), ('-O0', '-O2'))
        # A long file name.  The native peephole (-O1/-O2) held each assembly
        # line in a 256-byte buffer and read them back 511 bytes at a time, so a
        # marker whose hex filename overflowed lost its tail AND its newline and
        # swallowed the next line -- an instruction, when one followed.  A
        # 150-character name (a ~340-byte marker) overflows the line buffer and
        # loses its newline; a 300-character one (a ~640-byte marker) is also
        # split by the read-back and comes out with its middle missing.  #line
        # keeps the test free of filesystem path limits, and line 1 keeps the
        # fixture's line numbers.
        for n in (150, 300):
            long_name = 'long-' + 'n' * (n - 12) + '-name.c'
            errors += compile_and_check(
                compiler, root, f'name{n}', f'#line 1 "{long_name}"\n' + FIXTURE,
                root / f'long{n}.c', lambda f, want=long_name: f == want,
                ('-O0', '-O1', '-O2'))
    if errors:
        print('C source line map: FAIL')
        for e in errors:
            print('  ' + e)
        return 1
    print('C source line map: PASS (declarations, loops, if/else, switch, return, '
          'compound literals, prologue/epilogue at -O0 and -O2; 150- and 300-character '
          'file names at -O0/-O1/-O2)')
    return 0


if __name__ == '__main__':
    parser = argparse.ArgumentParser()
    parser.add_argument('--cciigs', required=True, type=Path)
    sys.exit(run(parser.parse_args().cciigs))
