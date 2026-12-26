"""Every cciigs semantic diagnostic names the line it is about.

The parser gave a source location only to literals, identifiers and asm
blocks; every other node was allocated zeroed, so a diagnostic about an
operator, a statement or a declaration printed ``file:0:``.  Each fixture
below puts one diagnostic on a line marked ``/*E*/`` that is neither the
first nor the last line of the file, and the diagnostic must name exactly
that line -- an editor, the LSP and an agent reading the log all jump to it.
"""
import argparse
from pathlib import Path
import re
import subprocess
import tempfile

STRUCT = 'struct big { int a, b, c; };\n'

CASES = [
    ('addr_of_rvalue', 'not an lvalue',
     'int gp;\nint f(void) {\n  int *p;\n  p = &gp++; /*E*/\n  return *p;\n}\n'),
    ('assign_to_rvalue', 'not an lvalue',
     'int h(void) {\n  int a = 1;\n  (a + 1) = 3; /*E*/\n  return a;\n}\n'),
    ('increment_constant', 'not an lvalue',
     'int k(void) {\n  int r = 0;\n  r = r +\n    5++; /*E*/\n  return r;\n}\n'),
    ('no_member_dot', "no member named 'zz'",
     STRUCT + 'int m(void) {\n  struct big s;\n  s.a = 1;\n  return s.zz; /*E*/\n}\n'),
    ('no_member_arrow', "no member named 'zz'",
     STRUCT + 'int m(struct big *ps) {\n  ps->a = 1;\n  return ps->zz; /*E*/\n}\n'),
    ('break_outside_loop', "'break' not in loop",
     'int b(int x) {\n  x = x + 1;\n  break; /*E*/\n  return x;\n}\n'),
    ('continue_outside_loop', "'continue' not in loop",
     'int c(int x) {\n  x = x + 1;\n  continue; /*E*/\n  return x;\n}\n'),
    # CC-78: a long long return is supported; a pascal one is still refused.
    ('long_long_return', '64-bit value',
     'int pad;\npascal long long\n  g(void) /*E*/\n{\n  long long x = 3;\n  return x;\n}\n'),
    # CC-79: a static object's initializer that is not a constant folded to 0.
    ('static_init_from_object', 'not a compile-time constant',
     'int k;\nint pad;\nint n = k; /*E*/\nint tail;\n'),
    ('static_local_from_auto_address', 'not a compile-time constant',
     'int g(void) {\n  int loc = 1;\n  static int *p = &loc; /*E*/\n  return *p;\n}\n'),
    ('static_local_compound_literal', 'not a compile-time constant',
     'struct q { int a, b; };\nint h(void) {\n'
     '  static struct q *p = &(struct q){ 3, 4 }; /*E*/\n  return p->b;\n}\n'),
    ('static_double_from_object', 'not a compile-time constant',
     'double d;\nint pad;\nstatic double e = d; /*E*/\nint tail;\n'),
    ('struct_by_value_arg', 'by value is not supported',
     STRUCT + 'int take();\nint u(void) {\n  struct big s;\n  s.a = 0;\n  return take(s); /*E*/\n}\n'),
    ('struct_by_value_return', 'by value is not',
     STRUCT + 'struct big r(void) {\n  struct big s;\n  s.a = 0;\n  return s; /*E*/\n}\n'),
]

# CC-48: no function returns an array or a function, and no array holds
# functions (C 6.7.6.2p1, 6.7.6.3p1; ORCA/C's Deviance test D9.2.0.1).  Once
# declarators nested these were accepted, so each is now checked -- through a
# typedef too.
CASES += [
    ('func_returning_array', "'g' declared as function returning an array",
     'int pad;\nint ( g (float f) ) [] /*E*/\n{ return 0; }\nint z;\n'),
    ('func_returning_func', "'f' declared as function returning a function",
     'int pad;\nvoid ( f (void) ) (); /*E*/\nint z;\n'),
    ('array_of_funcs', "'a' declared as array of functions",
     'int pad;\nextern int a[3](void); /*E*/\nint z;\n'),
    ('typedef_array_return', "'h' declared as function returning an array",
     'typedef int A[3];\nA h(void); /*E*/\nint z;\n'),
]

# CC-49: storage classes (C 6.7.1p2, 6.7.1p7, 6.7.6.3p2, 6.9p2, 6.9.1p4;
# ORCA/C's Deviance test D4.3.0.1).  Every one was accepted, the last
# storage class of several winning.
CASES += [
    ('file_scope_auto', "file-scope declaration of 's' specifies 'auto'",
     'int pad;\nauto int s; /*E*/\nint z;\n'),
    ('file_scope_register', "file-scope declaration of 'f' specifies 'register'",
     'int pad;\nregister short f; /*E*/\nint z;\n'),
    ('two_storage_classes', 'multiple storage classes in declaration specifiers',
     'int f(void) {\n  int i = 0;\n  extern auto float y; /*E*/\n  return i;\n}\n'),
    ('static_typedef', 'multiple storage classes in declaration specifiers',
     'int f(void) {\n  int i = 0;\n  static typedef int *l; /*E*/\n  return i;\n}\n'),
    ('duplicate_storage_class', "duplicate 'static'",
     'int pad;\nstatic static int d; /*E*/\nint z;\n'),
    ('auto_function_definition', "function definition declared 'auto'",
     'int pad;\nauto double F1 (int a) /*E*/\n{ return a; }\nint z;\n'),
    ('register_function_definition', "function definition declared 'register'",
     'int pad;\nregister int Int (void) /*E*/\n{ return 0; }\nint z;\n'),
    ('static_parameter', "storage class specified for parameter 'x'",
     'int pad;\nint f(static int x) /*E*/\n{ return x; }\nint z;\n'),
    ('kr_extern_parameter', "storage class specified for parameter 'x'",
     'int pad;\nint f(x)\n  extern int x; /*E*/\n{ return x; }\nint z;\n'),
    ('storage_in_member', "storage class 'static' is not allowed here",
     'int pad;\nstruct s {\n  static int m; /*E*/\n};\nint z;\n'),
    ('storage_in_cast', "storage class 'register' is not allowed here",
     'int f(long v) {\n  int i = 0;\n  i = (register int)v; /*E*/\n  return i;\n}\n'),
]

# Errors only in GNU mode, as gcc: ORCA/C accepts these (CC-49).
GNU_CASES = [
    ('block_static_function', "invalid storage class for function 'g'",
     'int f(void) {\n  int i = 0;\n  static int g(void); /*E*/\n  return i;\n}\n'),
    # CC-52: the Mac OS Roman letters are ORCA/C's, not gcc's: a lone $80 is
    # still an error in GNU mode
    ('gnu_mac_roman_byte', 'unexpected character',
     'int f(void) {\n  int \x80 = 1; /*E*/\n  return 0;\n}\n'),
]

# CC-51: a struct conditional or comma is copied from, but it is still not
# an lvalue (C 6.5.15 footnote; 6.5.17 footnote)
CASES += [
    ('struct_conditional_target', 'not an lvalue',
     'struct S { int a; } s1, s2, s3;\nvoid f(int c) {\n  (c ? s1 : s2) = s3; /*E*/\n}\n'),
    ('struct_comma_target', 'not an lvalue',
     'struct S { int a; } s1, s2;\nvoid f(int c) {\n  (c, s1) = s2; /*E*/\n}\n'),
]

# CC-14: initializer constraint violations (ORCA/C errors 183 and 44).  Each
# was silent or an unlocated "error:" with exit 0; the automatic ones stored
# past the array into the frame.
CASES += [
    ('init_designator_past_end', 'array index out of bounds',
     'int pad;\nint a[3] = {\n  [5] = 1 /*E*/\n};\n'),
    ('init_designator_negative', 'array index out of bounds',
     'int pad;\nint a[3] = {\n  [-1] = 1 /*E*/\n};\n'),
    ('init_positional_excess', 'too many initializers',
     'int pad;\nint a[2] = { 1, 2,\n  3 }; /*E*/\nint z;\n'),
    ('init_elided_excess', 'too many initializers',
     'int pad;\nint m[2][2] = { 1, 2, 3, 4,\n  5 }; /*E*/\nint z;\n'),
    ('init_string_too_long', 'too many initializers',
     'int pad;\nchar s[3] =\n  "abcd"; /*E*/\nint z;\n'),
    ('init_struct_excess', 'too many initializers',
     'struct t { int x, y; };\nstruct t v = {\n  1, 2, 3 }; /*E*/\nint z;\n'),
    ('init_union_excess', 'too many initializers',
     'union u { int x; long y; };\nunion u v = {\n  1, 2 }; /*E*/\nint z;\n'),
    ('init_scalar_excess', 'too many initializers',
     'int f(void) {\n  int x = { 1, 2 }; /*E*/\n  return x;\n}\n'),
    ('init_local_designator', 'array index out of bounds',
     'int f(void) {\n  int b[2] = { [4] = 9 }; /*E*/\n  return b[0];\n}\n'),
    ('init_local_excess', 'too many initializers',
     'int f(void) {\n  int b[2] = { 1, 2, 3 }; /*E*/\n  return b[0];\n}\n'),
    ('init_local_string', 'too many initializers',
     'int f(void) {\n  char b[2] = "abc"; /*E*/\n  return b[0];\n}\n'),
    ('init_static_local_designator', 'array index out of bounds',
     'int f(void) {\n  static int b[2] = { [4] = 9 }; /*E*/\n  return b[0];\n}\n'),
    ('init_unknown_member', "no member named 'q'",
     'struct t { int x, y; };\nstruct t v = {\n  .q = 1 }; /*E*/\nint z;\n'),
]

# CC-16: bit-field declaration constraints (C 6.7.2.1p4-5; ORCA/C errors 54,
# 55 and 115).  A named zero-width field and a non-integer field compiled
# silently; a width over 16 was refused even for a long.
CASES += [
    ('bitfield_named_zero', 'cannot have width 0',
     'struct t {\n  int a : 0; /*E*/\n  int b;\n};\n'),
    ('bitfield_too_wide', 'not in 0..16',
     'struct t {\n  int a : 17; /*E*/\n  int b;\n};\n'),
    ('bitfield_negative', 'not in 0..16',
     'struct t {\n  unsigned a : -1; /*E*/\n  int b;\n};\n'),
    ('bitfield_bool_wide', 'not in 0..1',
     'struct t {\n  _Bool f : 2; /*E*/\n  int b;\n};\n'),
    ('bitfield_float', 'integer type',
     'struct t {\n  float f : 3; /*E*/\n  int b;\n};\n'),
    ('bitfield_long_long', 'integer type',
     'struct t {\n  long long q : 3; /*E*/\n  int b;\n};\n'),
    ('bitfield_not_constant', 'not an integer constant',
     'int n;\nstruct t {\n  int a : n; /*E*/\n  int b;\n};\n'),
]

# CC-17: every context that requires an integer constant expression folded
# whatever it was given with an evaluator that returns 0 for anything it cannot
# fold, so each of these compiled silently with exit 0 -- a zero-sized object,
# a store to index 0, a case 0, a static assertion that never fired.
CASES += [
    ('array_size_variable', 'array size is not an integer constant',
     'int g;\nint a[\n  g]; /*E*/\nint z;\n'),
    ('array_size_local_vla', 'array size is not an integer constant',
     'int f(int n) {\n  int v[n]; /*E*/\n  return v[0];\n}\n'),
    ('array_size_member', 'array size is not an integer constant',
     'int g;\nstruct t {\n  int m[g]; /*E*/\n};\n'),
    ('array_size_zero', 'array size 0 is not positive',
     'int pad;\nint a[0]; /*E*/\nint z;\n'),
    ('array_size_negative', 'array size -2 is not positive',
     'int pad;\nint a[1 - 3]; /*E*/\nint z;\n'),
    ('array_size_comma', 'array size is not an integer constant',
     'int pad;\nint a[(1, 2)]; /*E*/\nint z;\n'),
    ('designator_variable', 'array designator is not an integer constant',
     'int g;\nint d[4] = {\n  [g] = 1 }; /*E*/\nint z;\n'),
    ('case_variable', 'case label is not an integer constant',
     'int g;\nint f(int x) {\n  switch (x) { case g: return 1; } /*E*/\n  return 0;\n}\n'),
    ('enumerator_variable', 'enumerator value is not an integer constant',
     'int g;\nenum {\n  E = g }; /*E*/\nint z;\n'),
    ('static_assert_variable', 'static assertion is not an integer constant',
     'int g;\n_Static_assert(g, "x"); /*E*/\nint z;\n'),
    ('static_assert_expression', 'static assertion failed: boom',
     'int pad;\n_Static_assert(sizeof(long) - 4, "boom"); /*E*/\nint z;\n'),
    ('undeclared_identifier', "use of undeclared identifier 'q'",
     'int f(void) {\n  int a = 1;\n  return a + q; /*E*/\n}\n'),
]

# CC-18: switch label constraints (C 6.8.4.2p3, 6.8.1p2).  Each compiled
# silently; a duplicate dispatched to whichever label the table kept.
CASES += [
    ('case_duplicate', 'duplicate case value 2',
     'int f(int x) {\n  switch (x) { case 2: return 1;\n  case 1 + 1: return 2; } /*E*/\n  return 0;\n}\n'),
    ('case_duplicate_nested', 'duplicate case value 3',
     'int f(int x) {\n  switch (x) { case 3: if (x) {\n  case 3: return 2; } } /*E*/\n  return 0;\n}\n'),
    ('default_twice', 'multiple default labels',
     'int f(int x) {\n  switch (x) { default: x++;\n  default: return 2; } /*E*/\n  return 0;\n}\n'),
    ('case_outside_switch', "'case' label not in a switch",
     'int f(int x) {\n  x++;\n  case 4: return x; /*E*/\n}\n'),
    ('default_outside_switch', "'default' label not in a switch",
     'int f(int x) {\n  x++;\n  default: return x; /*E*/\n}\n'),
    # CC-20: line numbers are physical across a backslash-newline, in code,
    # in a string literal and in a #line directive.
    ('splice_continuation_line', "undeclared identifier 'q1'",
     'int f(void) {\n  int r = 1 + \\\n    q1; /*E*/\n  return r;\n}\n'),
    ('splice_after_string', "undeclared identifier 'q2'",
     'char *s = "ab\\\ncd";\nint g(void) {\n  return q2; /*E*/\n}\n'),
    ('splice_in_line_directive', "undeclared identifier 'q3'",
     '#line 3 \\\n"splice_in_line_directive.c"\nint pad;\nint h(void) { return q3; } /*E*/\nint z;\n'),
    # CC-21: a character constant ends at the end of its line, and an
    # apostrophe in a skipped group does not swallow the lines after it.
    ('unterminated_char', 'unterminated character constant',
     "int f(void) {\n  int c = 'a; /*E*/\n  return c;\n}\n"),
    ('apostrophe_in_skipped_group', "undeclared identifier 'q4'",
     "#if 0\ndon't\n#endif\nint g(void) { return q4; } /*E*/\nint z;\n"),
    # CC-22: an unbalanced conditional is an error, where it is.
    ('unterminated_if', 'no closing #endif', 'int a;\n#if 1 /*E*/\nint b;\n'),
    ('unterminated_ifdef', 'no closing #endif',
     '#ifdef A\n#endif\n#ifndef B /*E*/\n#if 0\n#endif\nint b;\n'),
    ('endif_without_if', '#endif without #if', 'int a;\n#endif /*E*/\nint b;\n'),
    ('else_without_if', '#else without #if',
     '#if 1\nint a;\n#else\n#endif\n#else /*E*/\nint z;\n'),
    ('elif_without_if', '#elif without #if', 'int a;\n#elif 1 /*E*/\nint b;\n'),
    ('else_after_else', '#else after #else', '#if 1\n#else\n#else /*E*/\n#endif\n'),
    ('elif_after_else', '#elif after #else', '#if 0\n#else\n#elif 1 /*E*/\n#endif\n'),
    ('else_after_else_skipped', '#else after #else',
     '#if 0\n#if 1\n#else\n#else /*E*/\n#endif\n#endif\n'),
    # A bare #ifndef read its name from the next line, eating that #endif.
    ('ifndef_without_name', 'no macro name', 'int a;\n#ifndef /*E*/\n#endif\nint b;\n'),
    ('ifdef_number', 'macro names must be identifiers',
     'int a;\n#ifdef 76.5 /*E*/\n#endif\nint b;\n'),
    ('undef_without_name', 'no macro name', 'int a;\n#undef /*E*/\nint b;\n'),
    # CC-25: an unknown directive was skipped without a word (ORCA/C error 8),
    # so `#include_next` or a misspelt `#inlcude` silently dropped the line.
    ('unknown_directive', 'unknown preprocessor command',
     'int a;\n#inlcude "x.h" /*E*/\nint b;\n'),
    ('keyword_directive', 'unknown preprocessor command', 'int a;\n#for /*E*/\nint b;\n'),
]

# Valid initializers that must compile without any diagnostic: the shapes a
# bounds check most easily rejects by mistake.
VALID = [
    # CC-21: nothing in a skipped group is diagnosed, an apostrophe included.
    ('skipped_apostrophe', "#if 0\nit's\n#elif 1\nint ok = 'ab';\n#endif\n"),
    # CC-25: the null directive, and an unknown one in a skipped group.
    ('null_and_skipped_directives', "#\n# /* nothing */\n#if 0\n#foo\n#endif\nint x;\n"),
    ('exact_string', 'char s[3] = "abc";\nchar t[] = { "xy" };\nchar u[4] = "ab";\n'),
    ('elision', 'int m[2][2] = { 1, 2, 3, 4 };\nstruct p { int a, b; } v[] = { 1, 2, 3, 4 };\n'
                'struct q { int a[2]; int b; } w = { 1, 2, 3 };\n'),
    ('nested_braces', 'int m[2][2] = { { 1 }, { 3, 4 } };\nstruct p { int a, b; } v[2] = { { 1, 2 }, 3, 4 };\n'),
    ('designators', 'enum { K = 3 };\nint a[4] = { [K] = 1, [0] = 2, 5 };\n'
                    'struct s { int x; int y[3]; } t = { .y[2] = 7, .x = 1 };\nint b[] = { [9] = 1 };\n'
                    'int g[2][3] = { [1][2] = 1, [0][1] = 2, 3 };\n'
                    'struct s w[2] = { [1].y[0] = 4, [0] = { 1 } };\n'),
    ('unions', 'union u { int x; long y; } a = { 1 }, b = { .y = 2 };\n'),
    ('bitfields', 'enum { W = 3 };\nstruct t { int a : W; int : 2; int : 0; unsigned long b : 32;\n'
                  '  _Bool c : 1; char d : 8; long e : W * 4 + 1; };\nstruct t v = { 1, 2, 1, 3, 4 };\n'),
    ('constant_contexts', 'struct s { int x; char m; };\nenum { N = 3, O = (int)&((struct s *)0)->m };\n'
                          'char a[N * 2], b[(unsigned)&((struct s *)0)->m], c[(int)2.5];\n'
                          '_Static_assert(sizeof(struct s) == 3, "layout");\n_Static_assert(O == 2);\n'
                          'int t[N] = { [N - 1] = 1 };\n'
                          'int f(int x) { switch (x) { case N: case (int)&((struct s *)0)->m: return 1; }'
                          ' return 0; }\n'),
    ('locals', 'int f(void) {\n  int b[3] = { [2] = 1, [0] = 2 };\n  char s[4] = "abc";\n'
               '  struct { int a, b; } p = { 1 };\n  int x = { 5 };\n  return b[0] + s[0] + p.a + x;\n}\n'),
]

# CC-49: every storage class C allows, where it allows it, stays quiet; and
# a block-scope static function declaration, which ORCA/C accepts.
VALID += [
    ('storage_classes_allowed',
     'static int sf(void);\nextern int ef(void);\ntypedef int T;\n'
     'int f(register int a, int b) {\n  auto int x = a;\n  register int y = b;\n'
     '  static int s;\n  extern int e;\n  extern int g(void);\n  typedef long L;\n'
     '  L q = 0;\n  return x + y + s + (int)q + (int)sizeof(T);\n}\n'
     'int k(a) register int a; { return a; }\nstatic int sf(void) { return 1; }\nint e;\n'),
    ('block_static_function_orca',
     'int f(void) {\n  static int g(void);\n  return g();\n}\nstatic int g(void) { return 1; }\n'),
]

# CC-52: ORCA/C's 73 Mac OS Roman letters name things in the IIgs modes,
# A-umlaut ($80) and a-umlaut ($8A) as two names.
VALID += [
    ('mac_roman_identifiers',
     'int \x80 = 1, \x8a = 2;\nint r\x8esum\x8e(int \xf5) { return \xf5 + \x80 + \x8a; }\n'),
]

# A warning goes through the same location rule.
WARNINGS = [
    ('automatic_alignment', 'alignment of automatic variable',
     'int w(void) {\n  int x = 0;\n  _Alignas(8) int y = 1; /*E*/\n  return x + y;\n}\n'),
]


def expected_line(source):
    lines = source.splitlines()
    marked = [i + 1 for i, text in enumerate(lines) if '/*E*/' in text]
    assert len(marked) == 1 and 1 < marked[0] < len(lines), (marked, source)
    return marked[0]


def diagnostics(compiler, root, name, source, std='c11'):
    path = root / f'{name}.c'
    # latin-1: one byte per character, so a case can carry a Mac OS Roman byte
    path.write_text(source, encoding='latin-1')
    result = subprocess.run([str(compiler), '--std=' + std, '-o', str(root / f'{name}.s'), str(path)],
                            capture_output=True, text=True)
    # a parser diagnostic also names its column: file:line:col:
    found = re.findall(r'^(.*?\.c):(-?\d+)(?::\d+)?: (error|warning): (.*)$', result.stderr, re.M)
    return result, [(Path(f).name, int(n), kind, msg) for f, n, kind, msg in found]


def run(compiler):
    failures = []
    with tempfile.TemporaryDirectory(prefix='rosetta-c-diag-') as temporary:
        root = Path(temporary)
        for group, kind, std in ((CASES, 'error', 'c11'), (WARNINGS, 'warning', 'c11'),
                                 (GNU_CASES, 'error', 'gnu11')):
            for name, text, source in group:
                want = expected_line(source)
                result, found = diagnostics(compiler, root, name, source, std)
                hits = [d for d in found if d[2] == kind and text in d[3]]
                if kind == 'error' and result.returncode == 0:
                    failures.append(f'{name}: compiled with exit 0, expected an error')
                elif not hits:
                    failures.append(f'{name}: no {kind} containing {text!r}: {result.stderr.strip()!r}')
                elif any(d[0] != f'{name}.c' or d[1] != want for d in hits):
                    failures.append(f'{name}: expected {name}.c:{want}, got '
                                    + ', '.join(f'{d[0]}:{d[1]}' for d in hits))
                zero = [d for d in found if d[1] <= 0]
                if zero:
                    failures.append(f'{name}: diagnostic without a line: {zero}')
        for name, source in VALID:
            result, found = diagnostics(compiler, root, name, source)
            if result.returncode != 0 or 'error' in result.stderr or 'warning' in result.stderr:
                failures.append(f'{name}: valid source rejected: {result.stderr.strip()!r}')
    assert not failures, '\n'.join(failures)
    print(f'C diagnostic locations: PASS ({len(CASES) + len(GNU_CASES)} errors, '
          f'{len(WARNINGS)} warnings, {len(VALID)} valid sources)')


if __name__ == '__main__':
    parser = argparse.ArgumentParser()
    parser.add_argument('--cciigs', required=True, type=Path)
    run(parser.parse_args().cciigs)
