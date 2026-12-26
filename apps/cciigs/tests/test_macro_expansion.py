#!/usr/bin/env python3
"""cciigs macro replacement and #if, measured against the C standard's answers.

Every expected output below is either an EXAMPLE from C11 6.10.3.3-6.10.3.5,
C23 6.10.4.1, or follows from the rules there; -E output is compared token by
token (runs of white space are one separator).  CC-28: the expander worked on
text, so a comma inside a string argument split it, MAX(MAX(a,b),c) stopped
expanding after two levels, a macro name produced by an expansion was never
replaced, `#` and `##` were rewritten inside string literals in a body, and
output past 1024 tokens or 32 arguments was dropped -- all with exit 0.  `#if`
had its own text evaluator: octal was read as decimal, function-like macros and
operator precedence inside a macro were wrong, leftover tokens, a missing `)`
and division by zero were accepted, and `#define S S` / `#if S` overflowed the
stack.
"""
import argparse
import re
import subprocess
import sys
import tempfile
from pathlib import Path

# (name, source, expected -E output).  An expected value that is a tuple
# accepts any of its members (an unspecified result in the standard).
EXPAND = [
    # C11 6.10.3.5 EXAMPLE 3
    ('std-example-3',
     '#define x 3\n#define f(a) f(x * (a))\n#undef x\n#define x 2\n#define g f\n'
     '#define z z[0]\n#define h g(~\n#define m(a) a(w)\n#define w 0,1\n#define t(a) a\n'
     '#define p() int\n#define q(x) x\n#define r(x,y) x ## y\n#define str(x) # x\n'
     'f(y+1) + f(f(z)) % t(t(g)(0) + t)(1);\n'
     'g(x+(3,4)-w) | h 5) & m\n(f)^m(m);\n'
     'p() i[q()] = { q(1), r(2,3), r(4,), r(,5), r(,) };\n'
     'char c[2][6] = { str(hello), str() };\n',
     'f ( 2 * ( y + 1 ) ) + f ( 2 * ( f ( 2 * ( z [ 0 ] ) ) ) ) % f ( 2 * ( 0 ) ) + t ( 1 ) ; '
     'f ( 2 * ( 2 + ( 3 , 4 ) - 0 , 1 ) ) | f ( 2 * ( ~ 5 ) ) & f ( 2 * ( 0 , 1 ) ) ^ m ( 0 , 1 ) ; '
     'int i [ ] = { 1 , 23 , 4 , 5 , } ; '
     'char c [ 2 ] [ 6 ] = { "hello" , "" } ;'),
    # C11 6.10.3.5 EXAMPLE 4 (less the #include line)
    ('std-example-4',
     '#define str(s) # s\n#define xstr(s) str(s)\n'
     '#define debug(s, t) printf("x" # s "= %d, x" # t "= %s", \\\n x ## s, x ## t)\n'
     '#define INCFILE(n) vers ## n\n#define glue(a, b) a ## b\n#define xglue(a, b) glue(a, b)\n'
     '#define HIGHLOW "hello"\n#define LOW LOW ", world"\n'
     'debug(1, 2);\n'
     'fputs(str(strncmp("abc\\0d", "abc", \'\\4\') // this goes away\n == 0) str(: @\\n), s);\n'
     'xstr(INCFILE(2).h)\n'
     'glue(HIGH, LOW);\nxglue(HIGH, LOW)\n',
     'printf ( "x" "1" "= %d, x" "2" "= %s" , x1 , x2 ) ; '
     'fputs ( "strncmp(\\"abc\\\\0d\\", \\"abc\\", \'\\\\4\') == 0" ": @\\n" , s ) ; '
     '"vers2.h" '
     '"hello" ; "hello" ", world"'),
    # C11 6.10.3.5 EXAMPLE 5
    ('std-example-5',
     '#define t(x,y,z) x ## y ## z\n'
     'int j[] = { t(1,2,3), t(,4,5), t(6,,7), t(8,9,),\n t(10,,), t(,11,), t(,,12), t(,,) };\n',
     'int j [ ] = { 123 , 45 , 67 , 89 , 10 , 11 , 12 , } ;'),
    # C11 6.10.3.5 EXAMPLE 7
    ('std-example-7',
     '#define debug(...) fprintf(stderr, __VA_ARGS__)\n'
     '#define showlist(...) puts(#__VA_ARGS__)\n'
     '#define report(test, ...) ((test)?puts(#test):\\\n printf(__VA_ARGS__))\n'
     'debug("Flag");\ndebug("X = %d\\n", x);\n'
     'showlist(The first, second, and third items.);\n'
     'report(x>y, "x is %d but y is %d", x, y);\n',
     'fprintf ( stderr , "Flag" ) ; fprintf ( stderr , "X = %d\\n" , x ) ; '
     'puts ( "The first, second, and third items." ) ; '
     '( ( x > y ) ? puts ( "x>y" ) : printf ( "x is %d but y is %d" , x , y ) ) ;'),
    # C11 6.10.3.3 EXAMPLE
    ('std-hash-hash',
     '#define hash_hash # ## #\n#define mkstr(a) # a\n#define in_between(a) mkstr(a)\n'
     '#define join(c, d) in_between(c hash_hash d)\nchar p[] = join(x, y);\n',
     'char p [ ] = "x ## y" ;'),
    # C11 6.10.3.4p4: either result is allowed
    ('std-6.10.3.4', '#define f(a) a*g\n#define g(a) f(a)\nf(2)(9)\n',
     ('2 * 9 * g', '2 * f ( 9 )')),
    ('string-comma-arg', '#define F(a,b) b a\nF("x,y", 1)\n', '1 "x,y"'),
    ('string-paren-arg', '#define F(a) [a]\nF(")")\n', '[ ")" ]'),
    ('char-comma-arg', "#define F(a,b) b a\nF(',', 2)\n", "2 ','"),
    ('comment-in-args', '#define F(a,b) b a\nF(1 /* , */, 2)\n', '2 1'),
    ('multiline-args', '#define F(a,b) b a\nF(1,\n2)\n', '2 1'),
    ('name-from-expansion', '#define G F\n#define F(x) <x>\nG(1)\n', '< 1 >'),
    ('args-after-expansion', '#define F(x) [x]\n#define CALL F(\nCALL 3)\n', '[ 3 ]'),
    ('nested-same-macro', '#define ID(x) x\nID(ID(ID(3)))\n', '3'),
    ('nested-max', '#define MAX(a,b) ((a)>(b)?(a):(b))\nMAX(MAX(1,2),3)\n',
     '( ( ( ( 1 ) > ( 2 ) ? ( 1 ) : ( 2 ) ) ) > ( 3 ) ? ( ( ( 1 ) > ( 2 ) ? ( 1 ) : ( 2 ) ) ) : ( 3 ) )'),
    ('deep-nesting', '#define ID(x) x\n' + 'ID(' * 60 + '7' + ')' * 60 + '\n', '7'),
    ('hide-set', '#define x 2+x\nx\n', '2 + x'),
    ('indirect-self', '#define a b\n#define b a\na b\n', 'a b'),
    ('painted-stays-painted', '#define f(x) x f\n#define g f(1)(2)\ng\n', '1 f ( 2 )'),
    ('deep-object-chain', ''.join('#define M%d M%d\n' % (i, i + 1) for i in range(40))
     + '#define M40 42\nM0\n', '42'),
    ('stringize-ws', '#define S(x) #x\nS(  a   +   b  )\nS( a/**/b )\nS(a\n  b)\n',
     '"a + b" "a b" "a b"'),
    ('stringize-literals', '#define S(x) #x\nS("a\\n" \'"\' \\n)\n',
     '"\\"a\\\\n\\" \'\\"\' \\n"'),
    ('stringize-empty', '#define S(x) #x\nS()\n', '""'),
    ('paste-raw-arg', '#define A 1\n#define CAT(a,b) a##b\nCAT(A,B)\n', 'AB'),
    ('paste-then-rescan', '#define AB done\n#define CAT(a,b) a##b\nCAT(A,B)\n', 'done'),
    ('xcat', '#define A 1\n#define CAT(a,b) a##b\n#define XCAT(a,b) CAT(a,b)\nXCAT(A,2)\n', '12'),
    ('paste-operators', '#define P(a,b) a##b\nP(<,<=) P(-,>) P(+,+) P(x,1) P(1,e5)\n',
     '<<= -> ++ x1 1e5'),
    ('hash-in-body-string', '#define F(x) "#x" x\nF(1)\n', '"#x" 1'),
    ('hashhash-in-body-string', '#define F(x) "a##b" x\nF(1)\n', '"a##b" 1'),
    ('param-in-body-string', '#define F(x) "x" x\nF(1)\n', '"x" 1'),
    ('many-args', '#define F(' + ','.join('a%d' % i for i in range(40)) + ') a39 a0\nF('
     + ','.join(str(i) for i in range(40)) + ')\n', '39 0'),
    ('many-va-args', '#define V(...) [__VA_ARGS__]\nV(' + ','.join(str(i) for i in range(60)) + ')\n',
     '[ ' + ' , '.join(str(i) for i in range(60)) + ' ]'),
    ('big-expansion', '#define T10 x x x x x x x x x x\n'
     '#define T100 T10 T10 T10 T10 T10 T10 T10 T10 T10 T10\n'
     '#define T1000 T100 T100 T100 T100 T100 T100 T100 T100 T100 T100\nT1000 T1000 end\n',
     ' '.join(['x'] * 2000 + ['end'])),
    ('big-fn-expansion', '#define T10(v) v v v v v v v v v v\n#define T100(v) T10(T10(v))\n'
     '#define T1000(v) T10(T100(v))\nT1000(y) end\n', ' '.join(['y'] * 1000 + ['end'])),
    ('empty-arg', '#define F(a,b) [a|b]\nF(,)\n', '[ | ]'),
    ('one-param-empty', '#define F(a) [a]\nF()\n', '[ ]'),
    ('zero-params', '#define F() z\nF()\n', 'z'),
    ('fn-name-no-paren', '#define F(x) x\nint F;\n', 'int F ;'),
    ('fn-name-paren-next-line', '#define F(x) <x>\nF\n(1)\n', '< 1 >'),
    ('fn-name-at-end-of-expansion', '#define F(x) <x>\n#define G F\nG\n', 'F'),
    ('va-args', '#define V(f, ...) f(__VA_ARGS__)\nV(g, 1, 2)\nV(h)\n', 'g ( 1 , 2 ) h ( )'),
    ('va-args-prescan', '#define N 5\n#define V(...) [__VA_ARGS__]\nV(N, N)\n', '[ 5 , 5 ]'),
    ('object-like-paren-space', '#define O (x)\nO\n', '( x )'),
    ('defined-expansion', '#define N 3\n#define P (N+1)\nP\n', '( 3 + 1 )'),
    ('keyword-as-macro', '#define int long\n#define pascal\nint pascal f;\n', 'long f ;'),
    ('line-in-macro', '#define L __LINE__\nint a = L;\n\nint b = __LINE__;\n', 'int a = 2 ; int b = 4 ;'),
    ('arg-macro-not-invoked', '#define F(x) x\n#define G(y) y(1)\nG(F)\n', '1'),
    # Review of the token expander (2026-10-28).  A directive between a
    # function-like name and its '(' ends the lookahead (GCC; ORCA/C's
    # FindMacro): it was carried out and the '(' after it taken.
    ('directive-ends-lookahead-undef', '#define f(x) [x]\nf\n#undef f\n(1)\n', 'f ( 1 )'),
    ('directive-ends-lookahead-if0', '#define f(x) [x]\nf\n#if 0\n(1)\n#endif\n(2)\n', 'f ( 2 )'),
    ('directive-ends-lookahead-null', '#define f(x) [x]\nf\n#\n(3)\n', 'f ( 3 )'),
    ('directive-ends-lookahead-via-g', '#define f(x) [x]\n#define g f\ng\n#undef f\n(4)\n', 'f ( 4 )'),
    ('paren-on-a-later-line', '#define f(x) [x]\nf\n\n(5)\n', '[ 5 ]'),
    # A replacement that ended inside an argument's expansion no longer
    # disables its macro (hide sets kept it disabled).
    ('finished-expansion-reenabled', '#define A ) B\n#define B() A\n#define F(p) p ( p\nF(A)\n',
     ') ) B B'),
    ('defer-expand',
     '#define EMPTY()\n#define DEFER(id) id EMPTY()\n#define EXPAND(x) x\n'
     '#define A() a DEFER(B)()()\n#define B() A\nA()\nEXPAND(A())\nEXPAND(EXPAND(A()))\n',
     'a B ( ) ( ) a a B ( ) ( ) a a a B ( ) ( )'),
    # A macro that expands to nothing leaves its white space (6.10.3.2p2).
    ('empty-expansion-keeps-space',
     '#define S(x) #x\n#define XS(x) S(x)\n#define E\n#define F()\n#define C(a,b) a##b\n'
     'XS(- E-) XS(a F()+) XS(x C(,)y)\n', '"- -" "a +" "x y"'),
    # Preprocessing numbers are one token (6.4.8).
    ('ppnum-paste-hex', '#define HEX(n) 0x##n\nHEX(7fff) HEX(1F)\n', '0x7fff 0x1F'),
    ('ppnum-paste-valid',
     '#define P(a,b) a##b\n#define S(x) #x\n#define XS(x) S(x)\n'
     'XS(P(1,x)) XS(P(12,ab)) XS(P(1,_)) XS(P(0x,7fff))\n', '"1x" "12ab" "1_" "0x7fff"'),
    ('ppnum-not-split', '#define x 5\n#define S(x) #x\n#define XS(a) S(a)\nXS(1x 0x1e+1)\n',
     '"1x 0x1e+1"'),
    # Comments and splices in the line structure (5.1.1.2 phases 2 and 3).
    ('directive-trailing-comment', '#if 1\n#endif /* a\n b */\nint x;\n', 'int x ;'),
    ('undef-multiline-comment', '#define int long\n#undef /* c\n */ int\nint b;\n', 'int b ;'),
    ('null-directive-comment', '# /* c\n */\nint b;\n', 'int b ;'),
    ('line-same-number', '#line 1\n#define X 2\nX\n', '2'),
    ('hash-after-splice', 'int x; \\\n#define Y 1\nY\n', 'int x ; # define Y 1 Y'),
    ('hash-after-comment', 'int a /* c\n*/ # define X 1\nX\n', 'int a # define X 1 X'),
]

# Mode-specific expansions: (name, std, source, expected)
EXPAND_STD = [
    # trigraphs (C 5.2.1.1) are replaced in translation phase 1, in ISO C
    # up to C17, as ORCA/C replaces them in every mode; they never were (CC-45)
    ('c99-trigraph-directive', 'c99', '??=define T 1\nT\n', '1'),
    ('c89-trigraph-directive', 'c89', '??=define T 2\nT\n', '2'),
    ('c17-trigraph-directive', 'c17', '??=define T 3\nT\n', '3'),
    ('c99-trigraph-all', 'c99', "??( ??) ??< ??> ??! ??' ??-\n", "[ ] { } | ^ ~"),
    ('c99-trigraph-in-string', 'c99', '"a??!b??/n"\n', '"a|b\\n"'),
    ('c99-trigraph-splice', 'c99', 'int x = 1 ??/\n+ 2; __LINE__\n', 'int x = 1 + 2 ; 2'),
    ('c99-trigraph-not', 'c99', '"???=" "??x" "?"\n', '"?#" "??x" "?"'),
    # C23 removed them and GNU mode leaves them, as gcc
    ('c23-trigraph-kept', 'c23', '"a??!b"\n', '"a??!b"'),
    ('gnu99-trigraph-kept', 'gnu99', '"a??!b"\n', '"a??!b"'),
    # digraphs (C95 6.4.6p3) are the tokens they stand for, spelt as written,
    # in every mode, as ORCA/C's scanner has them (isDigraph); each was two
    # tokens, so %:define was no directive (CC-44)
    ('c99-digraph-directive', 'c99', '%:define D 1\nD\n', '1'),
    ('c89-digraph-directive', 'c89', '%:define D 2\nD\n', '2'),
    ('gnu99-digraph-directive', 'gnu99', '%:define D 3\nD\n', '3'),
    ('c99-digraph-spelling', 'c99', 'a<:1:> <%x%>\n', 'a <: 1 :> <% x %>'),
    ('c99-digraph-stringize-op', 'c99', '%:define S(x) %:x\nS(a)\n', '"a"'),
    ('c99-digraph-stringized', 'c99', '#define S(x) #x\nS(<: :> <% %> %: %:%:)\n', '"<: :> <% %> %: %:%:"'),
    ('c99-digraph-paste', 'c99', '#define P(a,b) a%:%:b\nP(x,y)\n', 'xy'),
    ('c99-digraph-pasted', 'c99', '#define P(a,b) a##b\nP(<,:)\n', '<:'),
    ('c99-digraph-not-percent', 'c99', 'a %:% b %= c\n', 'a %: % b %= c'),
    # #line's operands are macro-replaced (C 6.10.4p5), as ORCA/C reads them;
    # a macro operand was ignored and __LINE__ stayed where it was (CC-43)
    ('c99-line-macro', 'c99', '#define N 100\n#line N\n__LINE__\n', '100'),
    ('c99-line-macro-file', 'c99', '#define N 200 "f.c"\n#line N\n__LINE__ __FILE__\n', '200 "f.c"'),
    ('c99-line-fnlike', 'c99', '#define L(n) n\n#define F "g.c"\n#line L(7) F\n__LINE__ __FILE__\n', '7 "g.c"'),
    ('c99-line-plain', 'c99', '#line 42 "h.c"\n__LINE__ __FILE__\n#line 9\n__LINE__ __FILE__\n', '42 "h.c" 9 "h.c"'),
    # ORCA/C's predefined set (Scanner.pas): its own names in the ORCA modes,
    # the four unimplemented-feature macros in every mode, and __VERSION__
    # (CC-41); only __STDC__, __STDC_HOSTED__ and __STDC_VERSION__ existed
    ('c89-orca-predefines', 'c89',
     '__ORCAC__ __ORCAC_HAS_LONG_LONG__ __STDC_NO_VLA__ __STDC_NO_COMPLEX__'
     ' __STDC_NO_THREADS__ __STDC_NO_ATOMICS__\n', '1 1 1 1 1 1'),
    ('c99-orca-predefines', 'c99', '__ORCAC__ __ORCAC_HAS_LONG_LONG__ __STDC_NO_VLA__\n', '1 1 1'),
    ('c99-version-string', 'c99', '#if defined(__VERSION__) && defined(_Pragma)\nok\n#endif\n', 'ok'),
    ('gnu99-not-orca', 'gnu99',
     '#ifdef __ORCAC__\norca\n#else\ngnu\n#endif\n__STDC_NO_VLA__\n', 'gnu 1'),
    # GNU mode: as gcc, a standard macro can be undefined or redefined, with
    # a warning
    ('gnu99-undef-stdc-takes-effect', 'gnu99', '#undef __STDC__\n#ifndef __STDC__\ngone\n#endif\n', 'gone'),
    ('gnu99-redefine-version-takes-effect', 'gnu99', '#define __STDC_VERSION__ 1L\n__STDC_VERSION__\n', '1L'),
    # C17 is its own standard, 201710L, as ORCA/C's -s c17 / c18 and gcc's
    # -std=c17 / gnu17 give it; --std=c17 was unknown (c99) and gnu17 was
    # C11's 201112L
    ('c17-stdc-version', 'c17', '__STDC_VERSION__ __STDC_NO_VLA__\n', '201710L 1'),
    ('c18-stdc-version', 'c18', '__STDC_VERSION__\n', '201710L'),
    ('gnu17-stdc-version', 'gnu17', '__STDC_VERSION__\n', '201710L'),
    ('gnu18-stdc-version', 'gnu18', '__STDC_VERSION__\n', '201710L'),
    ('c11-stdc-version', 'c11', '__STDC_VERSION__\n', '201112L'),
    # __STDC_HOSTED__ (C99 6.10.8): 1 in every mode, as ORCA/C for an
    # application and gcc; ORCA's c99misc.c stops with #error without it
    ('c89-stdc-hosted', 'c89', '#if __STDC_HOSTED__ == 1\nok\n#endif\n__STDC_HOSTED__\n', 'ok 1'),
    ('c23-stdc-hosted', 'c23', '#if defined __STDC_HOSTED__ && __STDC_HOSTED__\nok\n#endif\n', 'ok'),
    # C23 6.10.4.1 EXAMPLE
    ('c23-va-opt', 'c23',
     '#define F(...) f(0 __VA_OPT__(,) __VA_ARGS__)\n'
     '#define G(X, ...) f(0, X __VA_OPT__(,) __VA_ARGS__)\n'
     '#define SDEF(sname, ...) S sname __VA_OPT__(= { __VA_ARGS__ })\n#define EMP\n'
     'F(a,b,c)\nF()\nF(EMP)\nG(a,b,c)\nG(a,)\nG(a)\nSDEF(foo);\nSDEF(bar, 1, 2);\n',
     'f ( 0 , a , b , c ) f ( 0 ) f ( 0 ) f ( 0 , a , b , c ) f ( 0 , a ) f ( 0 , a ) '
     'S foo ; S bar = { 1 , 2 } ;'),
    ('gnu-comma-paste', 'gnu99',
     '#define E(fmt, ...) f(fmt, ##__VA_ARGS__)\nE(1)\nE(1,2)\nE(1,)\n',
     'f ( 1 ) f ( 1 , 2 ) f ( 1 , )'),
    # A macro whose only parameter is `...`: F() passes one empty argument in
    # ISO C, so the comma stays; GCC drops it in GNU mode alone.
    ('gnu-comma-sole-variadic', 'gnu99',
     '#define ONE(...) one(9, ##__VA_ARGS__)\nONE()\nONE(1)\n', 'one ( 9 ) one ( 9 , 1 )'),
    ('iso-comma-sole-variadic', 'c99',
     '#define ONE(...) one(9, ##__VA_ARGS__)\nONE()\nONE(1)\n', 'one ( 9 , ) one ( 9 , 1 )'),
    ('gnu-named-variadic', 'gnu99',
     '#define E(fmt, args...) f(fmt, args)\nE(1, 2, 3)\n', 'f ( 1 , 2 , 3 )'),
    # C23 #embed parameters (6.10.4.2); f.bin is "ABCDE", e.bin is empty.
    # Each expected output is gcc 16's -E -std=c23 on the same source.
    ('c23-embed-limit', 'c23', '#embed "f.bin" limit(3)\n', '65 , 66 , 67'),
    ('c23-embed-prefix-suffix', 'c23', '#embed "f.bin" prefix(P,) suffix(,S)\n',
     'P , 65 , 66 , 67 , 68 , 69 , S'),
    ('c23-embed-if-empty', 'c23', '#embed "e.bin" prefix(P) suffix(S) if_empty(EMPTY)\n', 'EMPTY'),
    ('c23-embed-limit-zero-is-empty', 'c23', '#embed "f.bin" limit(0) prefix(P) if_empty(Z)\n', 'Z'),
    ('c23-embed-empty-nothing', 'c23', 'a\n#embed "e.bin" prefix(P) suffix(S)\nb\n', 'a b'),
    ('c23-embed-underscored', 'c23', '#define L 2\n#embed "f.bin" __limit__(L+1) __prefix__(<) __suffix__(>)\n',
     '< 65 , 66 , 67 >'),
    ('c23-embed-clauses-expanded', 'c23', '#define P 9\n#define E 7\n'
     '#embed "f.bin" limit(1) prefix(P,) suffix(,P)\n#embed "e.bin" if_empty(E)\n', '9 , 65 , 9 7'),
    ('c23-embed-params-from-macro', 'c23', '#define LIM limit(2)\n#embed "f.bin" LIM\n', '65 , 66'),
    ('c23-embed-balanced-clause', 'c23', '#embed "f.bin" limit(1) prefix({ (a) [b] },)\n',
     '{ ( a ) [ b ] } , 65'),
    ('c23-has-embed-params', 'c23',
     '#if __has_embed("f.bin" limit(1)) == 1 && __has_embed("f.bin" limit(0)) == 2'
     ' && __has_embed("f.bin" foo) == 0 && __has_embed("f.bin" gnu::foo(1)) == 0'
     ' && __has_embed("e.bin") == 2 && __has_embed("f.bin" prefix(x) suffix() if_empty(y)) == 1\nok\n#endif\n',
     'ok'),
    ('gnu-has-operands-valid', 'gnu23',
     '#if __has_attribute(packed) && __has_attribute(gnu::packed) && __has_attribute(gnu :: packed)'
     ' && __has_attribute(__packed__) && !__has_builtin(no_such) && !__has_c_attribute(nodiscard)\nok\n#endif\n',
     'ok'),
    ('c23-has-embed', 'c23',
     '#if __has_embed("nope.bin") == __STDC_EMBED_NOT_FOUND__ && defined(__has_embed)\nok\n#endif\n', 'ok'),
    ('c23-bool-redefine', 'c23', '#define bool int\n#undef true\n#if true && !false\nok\n#endif\nbool\n',
     'ok int'),
    ('c23-digit-separator-in-if', 'c23', "#if 1'000 == 1000\nok\n#endif\n", 'ok'),
    ('c11-prefixed-char-in-if', 'c11', "#if L'a' == 97 && u'b' == 98 && U'c' == 99\nok\n#endif\n", 'ok'),
    # a scanner token each, not yet: kept adjacent, not an invalid paste
    ('c11-prefix-paste', 'c11', '#define W(s) L##s\nW("abc")\n', 'L "abc"'),
    ('c23-colon-paste', 'c23', '#define P(a,b) a##b\nP(:,:)\n', ': :'),
    # a #define inside the macro's own argument list (6.10.3p11) crashed
    ('gnu-redefined-in-own-args', 'gnu99', '#define F(x) x\nF(1\n#define F(a,b,c,d,e,f,g,h) h\n)\n', '1'),
    # C23 #elifdef / #elifndef (6.10.2); GCC takes them in GNU modes too
    ('c23-elifdef', 'c23',
     '#define X\n#if 0\nA\n#elifdef X\nB\n#elifndef X\nC\n#else\nD\n#endif\n'
     '#if 0\nA\n#elifdef NOPE\nB\n#elifndef NOPE\nC\n#else\nD\n#endif\n'
     '#ifdef X\nE\n#elifdef X\nF\n#endif\n'
     '#if 0\n#if 1\nG\n#elifdef X\nH\n#endif\n#endif\n'
     '#if 1\nL\n#elifdef\n#endif\n',
     'B C E L'),
    ('c99-define-no-space-expands', 'c99', '#define A+1\n#define B"x"\nA B\n', '+ 1 "x"'),
    ('c23-elifdef-not-evaluated-extra', 'c23', '#if 1\nok\n#elifdef A B\n#endif\n', 'ok'),
    ('gnu-elifdef', 'gnu99', '#define X\n#if 0\nA\n#elifdef X\nB\n#else\nC\n#endif\n', 'B'),
    # strict C17: a nonstandard directive in a skipped group is not read
    # (6.10p4), so the #else group is the one taken -- as gcc -std=c17
    ('c17-elifdef-not-a-directive', 'c17',
     '#define X\n#if 0\nA\n#elifdef X\nB\n#else\nC\n#endif\n', 'C'),
]

# #if: (name, prelude, expression, expected branch 'T'/'F', or 'ERR')
IF_CASES = [
    ('macro-precedence', '#define A 1+1', 'A*2 == 3', 'T'),
    ('macro-precedence2', '#define A 1+1', 'A*2 == 4', 'F'),
    ('fn-macro', '#define F(x) ((x)*2)', 'F(3) == 6', 'T'),
    ('fn-macro-nested', '#define F(x) ((x)*2)\n#define G(y) F(y)+1', 'G(2) == 5', 'T'),
    ('octal', '', '010 == 8', 'T'),
    ('octal-9', '', '09', 'ERR'),
    ('hex', '', '0x1F == 31', 'T'),
    ('leftover', '', '1 2', 'ERR'),
    ('missing-rparen', '', '(1', 'ERR'),
    ('extra-rparen', '', '1)', 'ERR'),
    ('div-zero', '', '1/0', 'ERR'),
    ('mod-zero', '', '1%0', 'ERR'),
    ('div-zero-unevaluated', '', '0 && 1/0', 'F'),
    ('mod-zero-unevaluated', '', '1 || 1%0', 'T'),
    ('ternary-unevaluated', '', '1 ? 1 : 1/0', 'T'),
    ('self-ref', '#define S S', 'S', 'F'),
    ('mutual-ref', '#define P Q\n#define Q P', 'P', 'F'),
    ('self-ref-defined', '#define S S', 'defined(S) && S == 0', 'T'),
    ('empty-expr', '', '', 'ERR'),
    ('empty-macro-expr', '#define E', 'E', 'ERR'),
    ('ternary', '', '0 ? 2 : 3 == 3', 'T'),
    ('ternary-nest', '', '1 ? 0 ? 5 : 6 : 7', 'T'),
    ('comma-paren', '', '(1, 0)', 'F'),
    ('unknown-ident', '', 'FOO == 0', 'T'),
    ('defined-forms', '#define X 1', 'defined X && defined(X) && !defined Y', 'T'),
    ('defined-not-expanded', '#define N X', 'defined N', 'T'),
    ('defined-no-name', '', 'defined', 'ERR'),
    ('defined-number', '', 'defined 3', 'ERR'),
    ('defined-unclosed', '#define X', 'defined(X', 'ERR'),
    ('stray-char', '', '1 @ 2', 'ERR'),
    ('string', '', '"a"', 'ERR'),
    ('float', '', '1.0', 'ERR'),
    ('assign', '', '1 = 1', 'ERR'),
    ('long-suffix', '', '0x7fffffffL > 0', 'T'),
    ('ull', '', '18446744073709551615u == -1', 'T'),
    ('big-unsuffixed-is-unsigned', '', '18446744073709551615 > 0', 'T'),
    ('shift', '', '(1 << 40) > 0', 'T'),
    ('char', '', "'A' == 65", 'T'),
    ('multichar', '', "'ab' == 24930", 'T'),
    ('unbalanced-ternary', '', '1 ? 2', 'ERR'),
    ('macro-paren-tail', '#define L (1', 'L)', 'T'),
    ('true-ident-c99', '', 'true', 'F'),
    ('keyword-ident', '', 'int', 'F'),
    ('relational-chain', '', '3 > 2 > 1', 'F'),
    ('unsigned-propagate', '', '(0u - 1) > 0', 'T'),
    ('signed-compare', '', '-1 < 0', 'T'),
    ('mixed-compare', '', '-1 > 0u', 'T'),
    ('unary-chain', '', '- - 1 == 1 && !!3 == 1 && ~0 == -1', 'T'),
    ('logical-result', '', '(2 && 3) == 1 && (0 || 5) == 1', 'T'),
    ('bitops', '', '(6 & 3) == 2 && (6 | 3) == 7 && (6 ^ 3) == 5', 'T'),
    ('stdc-version', '', '__STDC_VERSION__ >= 199901L', 'T'),
    ('line-in-if', '', '__LINE__ == 2', 'T'),
    ('comment-in-if', '', '1 /* two */ + /* three */ 1 == 2 // tail', 'T'),
    ('splice-in-if', '', '1 + \\\n 1 == 2', 'T'),
    ('macro-arg-across-if', '#define F(a,b) (a-b)', 'F(5,2) == 3', 'T'),
    ('ppnum-hex-plus', '', '0xE+12 == 26', 'ERR'),
    ('ppnum-suffix-macro', '#define x 5', '1x == 15', 'ERR'),
    ('long-unary-chain', '', ' '.join(['-'] * 5001) + ' 1 == -1', 'T'),
    ('long-ternary-chain', '', '0 ? 0 : ' * 5000 + '1', 'T'),
    ('ternary-chain-unsigned', '', '(0 ? 1u : 0 ? 2 : -1) > 0', 'T'),
    ('ternary-chain-unevaluated', '', '1 ? 1 : 0 ? 1/0 : 2/0', 'T'),
]

# Diagnostics in a mode: (name, std, source, required substring of stderr)
DIAG_STD = [
    ('va-opt-no-paren', 'c23', '#define F(a,...) a __VA_OPT__ x\n', '__VA_OPT__ must be followed'),
    ('va-opt-nested', 'c23', '#define F(a,...) __VA_OPT__(__VA_OPT__(x))\n', 'may not appear'),
    ('va-opt-hashhash-start', 'c23', '#define F(a,...) __VA_OPT__(## a)\n', 'either end of __VA_OPT__'),
    ('va-opt-hashhash-end', 'c23', '#define F(a,...) __VA_OPT__(a ##)\n', 'either end of __VA_OPT__'),
    ('va-opt-not-variadic', 'c23', '#define F(a) __VA_OPT__(a)\n', 'variadic'),
    ('redefined-in-own-args', 'c99', '#define F(x) x\nF(1\n#define F(a,b,c,d,e,f,g,h) h\n)\n', 'redefine'),
    ('elifdef-no-name', 'c23', '#if 0\n#elifdef\n#endif\n', 'no macro name given in #elifdef'),
    ('elifndef-not-identifier', 'c23', '#if 0\n#elifndef 3\n#endif\n', 'macro names must be identifiers'),    ('elifdef-after-else', 'c23', '#if 0\n#else\n#elifdef X\n#endif\n', '#elifdef after #else'),
    ('elifdef-without-if', 'c23', '#elifdef X\n', '#elifdef without #if'),
    ('elifdef-c17-active', 'c17', '#elifdef X\n', 'unknown preprocessor command #elifdef'),
    ('embed-unknown-param', 'c23', '#embed "f.bin" foo(1)\n', "unknown embed parameter 'foo'"),
    ('embed-vendor-param', 'c23', '#embed "f.bin" gnu::foo(1)\n', "unknown embed parameter 'gnu::foo'"),
    ('embed-negative-limit', 'c23', '#embed "f.bin" limit(-1)\n', 'negative embed parameter operand'),
    ('embed-duplicate-param', 'c23', '#embed "f.bin" limit(1) __limit__(2)\n', "duplicate embed parameter 'limit'"),
    ('embed-unbalanced', 'c23', '#embed "f.bin" prefix(()\n', 'unbalanced'),
    ('embed-unbalanced-bracket', 'c23', '#embed "f.bin" prefix([)]\n', 'unbalanced'),
    ('embed-defined-in-limit', 'c23', '#embed "f.bin" limit(defined X)\n', "'defined' in #embed parameter"),
    ('embed-limit-no-paren', 'c23', '#embed "f.bin" limit\n', "expected '(' after embed parameter 'limit'"),
    ('embed-limit-empty', 'c23', '#embed "f.bin" limit()\n', 'missing expression'),
    ('embed-limit-not-constant', 'c23', '#embed "f.bin" limit(1 2)\n', 'missing binary operator'),
    ('embed-not-found-limit-zero', 'c23', '#embed "nope.bin" limit(0)\n', 'cannot find #embed file'),
    ('has-embed-negative-limit', 'c23', '#if __has_embed("f.bin" limit(-1))\n#endif\n',
     'negative embed parameter operand'),
    # the operand of __has_attribute / __has_c_attribute: a name or
    # scope::name; of __has_builtin: a name (gcc 16; IF-11)
    ('has-attribute-number', 'gnu23', '#if __has_attribute(3)\nT\n#endif\n', "__has_attribute' requires an identifier"),
    ('has-attribute-empty', 'gnu23', '#if __has_attribute()\nT\n#endif\n', "__has_attribute' requires an identifier"),
    ('has-attribute-string', 'gnu23', '#if __has_attribute("s")\nT\n#endif\n', "__has_attribute' requires an identifier"),
    ('has-attribute-two-names', 'gnu23', '#if __has_attribute(packed x)\nT\n#endif\n', "missing ')' after '__has_attribute'"),
    ('has-attribute-scope-only', 'gnu23', '#if __has_attribute(gnu::)\nT\n#endif\n', "attribute identifier required after scope"),
    ('has-attribute-leading-scope', 'gnu23', '#if __has_attribute(::packed)\nT\n#endif\n', "__has_attribute' requires an identifier"),
    ('has-builtin-scoped', 'gnu23', '#if __has_builtin(gnu::packed)\nT\n#endif\n', "missing ')' after '__has_builtin'"),
    ('has-builtin-empty', 'gnu23', '#if __has_builtin()\nT\n#endif\n', "__has_builtin' requires an identifier"),
    ('has-c-attribute-number', 'gnu23', '#if __has_c_attribute(3)\nT\n#endif\n', "__has_c_attribute' requires an identifier"),
    ('elifdef-extra', 'c23', '#if 0\n#elifdef A B\n#endif\n', 'extra tokens at end of #elifdef directive'),
]

# Diagnostics: (name, source, required substring of stderr)
DIAG = [
    # an octal constant has octal digits; 09 was read as decimal 9 (CC-46)
    ('octal-digit-9', 'int f = 09;\n', 'invalid digit "9" in octal constant'),
    ('octal-digit-8', '#if 018\n#endif\n', 'invalid digit "8" in octal constant'),
    ('define-no-name', '#define\nint a;\n', 'no macro name'),
    ('define-number-name', '#define 3 x\n', 'macro names must be identifiers'),
    ('define-defined', '#define defined 1\n', 'defined'),
    ('undef-line', '#undef __LINE__\n', '__LINE__'),
    # ORCA/C error 10, as for __STDC__ (6.10.8p2)
    ('undef-stdc-hosted', '#undef __STDC_HOSTED__\n', '__STDC_HOSTED__'),
    # tokens after a directive's operand: ORCA/C error 11, "end of line
    # expected" (DoUndef, ProcessIf, DoElse, DoEndif, GetFileName)
    ('undef-extra', '#define A\n#undef A B\n', 'extra tokens at end of #undef directive'),
    # a digraph and the token it stands for are spelt differently, so the
    # definitions differ (6.10.3p1; ORCA/C compares isDigraph)
    ('digraph-redefinition', '#define A [\n#define A <:\n', 'cannot redefine macro "A" differently'),
    # #line takes a decimal digit sequence and an optional plain string
    # (ORCA/C errors 180 and 11, gcc's errors); each was accepted (CC-43)
    ('line-hex', '#line 0x10\n', '#line requires a decimal digit sequence'),
    ('line-suffix', '#line 10u\n', '#line requires a decimal digit sequence'),
    ('line-empty', '#define E\n#line E\n', '#line requires a decimal digit sequence'),
    ('line-identifier', '#line x\n', '#line requires a decimal digit sequence'),
    ('line-wide-file', '#line 10 L"a.c"\n', 'invalid #line file name'),
    ('line-file-not-string', '#line 10 a.c\n', 'invalid #line file name'),
    ('line-extra', '#line 10 "a.c" x\n', 'extra tokens at end of #line directive'),
    # ORCA/C's read-only macros: #undef is its error 10, and #define -- even
    # the same definition -- its redefinition error (CC-41)
    ('undef-stdc-version', '#undef __STDC_VERSION__\n', 'cannot undefine standard macro __STDC_VERSION__'),
    ('undef-stdc-no-vla', '#undef __STDC_NO_VLA__\n', 'cannot undefine standard macro __STDC_NO_VLA__'),
    ('undef-orcac', '#undef __ORCAC__\n', 'cannot undefine standard macro __ORCAC__'),
    ('define-stdc-same', '#define __STDC__ 1\n', 'cannot redefine standard macro "__STDC__"'),
    ('define-orcac-same', '#define __ORCAC__ 1\n', 'cannot redefine standard macro "__ORCAC__"'),
    ('define-version', '#define __VERSION__ "x"\n', 'cannot redefine standard macro "__VERSION__"'),
    ('define-pragma', '#define _Pragma(x) x\n', '"_Pragma" cannot be used as a macro name'),
    # an escape's value must fit its type (6.4.4.4p9, a constraint): ORCA/C
    # error 162; it was truncated in silence (IF-09)
    ('octal-escape-range', "int c = '\\400';\n", 'octal escape sequence out of range'),
    ('hex-escape-range', 'char s[] = "a\\x100b";\n', 'hex escape sequence out of range'),
    ('hex-escape-range-long', "int c = '\\x123456789abcdef01';\n", 'hex escape sequence out of range'),
    ('escape-range-in-if', "#if '\\777'\n#endif\n", 'octal escape sequence out of range'),
    ('ifdef-extra', '#ifdef A B\n#endif\n', 'extra tokens at end of #ifdef directive'),
    ('ifndef-extra', '#ifndef A B\n#endif\n', 'extra tokens at end of #ifndef directive'),
    ('else-extra', '#if 1\n#else B\n#endif\n', 'extra tokens at end of #else directive'),
    ('endif-extra', '#if 0\n#endif B\n', 'extra tokens at end of #endif directive'),
    ('include-extra', '#include "nope.h" B\n', 'extra tokens at end of #include directive'),
    ('duplicate-param', '#define F(a,a) a\n', 'duplicate macro parameter'),
    ('param-missing-comma', '#define F(a b) a\n', 'macro parameter'),
    ('param-unclosed', '#define F(a\n', 'macro parameter'),
    ('hash-not-param', '#define F(x) #y\n', "'#' is not followed by a macro parameter"),
    ('hashhash-start', '#define F(x) ## x\n', "'##' cannot appear at either end"),
    ('hashhash-end', '#define G x ##\n', "'##' cannot appear at either end"),
    ('va-args-outside', '#define F(x) __VA_ARGS__\n', '__VA_ARGS__'),
    ('unterminated-call', '#define F(x) x\nF(1\n', 'unterminated argument list'),
    ('too-few-args', '#define F(a,b) a\nF(1)\n', 'requires 2 arguments'),
    ('too-many-args', '#define F(a,b) a\nF(1,2,3)\n', 'passed 3 arguments'),
    ('zero-params-given-one', '#define F() z\nF(1)\n', 'passed 1 arguments'),
    ('redefinition', '#define A 1\n#define A 2\n', 'redefin'),
    ('redefinition-params', '#define F(a) a\n#define F(b) a\n', 'redefin'),
    ('bad-paste', '#define P(a,b) a##b\nP(+,-)\n', 'pasting'),
    ('if-no-expr', '#if\n#endif\n', '#if with no expression'),
    ('if-div-zero', '#if 1/0\n#endif\n', 'division by zero'),
    ('if-leftover', '#if 1 2\n#endif\n', 'missing binary operator'),
    ('undef-only-comment', '#undef /* c\n */\nint b;\n', 'no macro name given in #undef'),
]

# These must compile cleanly under -E (no diagnostic, exit 0)
CLEAN = [
    ('identical-redefinition', '#define A (1-1)\n#define A /* c */ (1-1) /* d */\n'
     '#define F(a) ( a )\n#define F( a )( /* w */ \\\n a /* x\n */ )\nA F(2)\n'),
    ('skipped-garbage', '#if 0\n#if 1/0\n#define F(a,a)\n#endif\n#elif 1\nok\n#endif\n'),
    ('elif-not-evaluated', '#if 1\nok\n#elif 1/0\nno\n#endif\n'),
    ('stray-in-stringize', '#define S(x) #x\nS(@ $ `)\n'),
    # in a skipped group only a directive's name is read (6.10p4), and a
    # comment is no token: neither is "extra" on the line
    ('extra-tokens-skipped', '#if 0\n#ifdef A B\n#else C\n#endif D\n#if 1\n#else E\n#endif F\n#endif\n'),
    ('directive-comments-not-extra', '#define A\n#undef A /* c */\n#ifdef A // c\n#else /* c\n */\n#endif // c\n'),
]

# Command-line definitions: (name, flags, source, expected -E output).  -D
# is applied after --std's predefines, as gcc does; they were applied
# before, so the predefines overwrote them (DEF-02).
CMDLINE = [
    ('c23-d-overrides-keyword-macros', ['--std=c23', '-Dtrue=0', '-Dbool=int', '-D__STDC_NO_VLA__=0'],
     'true false bool __STDC_NO_VLA__\n', '0 0 int 0'),  # C23 false is a predefined macro here, a keyword in gcc
    ('c89-d-stdc-version', ['--std=c89', '-D__STDC_VERSION__=199409L'],
     '__STDC_VERSION__\n', '199409L'),
    ('c23-d-no-value', ['--std=c23', '-Dfalse'], 'false\n', '1'),
]

# GNU mode: a warning, as gcc's, and exit 0: (name, std, source, stderr substring)
WARN_STD = [
    # a trigraph left alone is reported, as gcc's -Wtrigraphs (CC-45)
    ('gnu99-trigraph-ignored', 'gnu99', 'char *s = "a??!b";\n', "trigraph '??!' ignored"),
    ('c23-trigraph-ignored', 'c23', 'int a = 1 ??- 2;\n', "trigraph '??-' ignored"),
    ('gnu99-trigraph-comment-splice', 'gnu99', '// x ??/\nint z;\n', "trigraph '??/' ignored"),
    ('gnu-endif-label', 'gnu99', '#if 1\n#endif LABEL\nint x;\n', 'extra tokens at end of #endif directive'),
    ('gnu-undef-extra', 'gnu99', '#define A\n#undef A B\n', 'extra tokens at end of #undef directive'),
    # C99 6.10.3p3: white space after an object-like macro's name (DEF-10)
    ('gnu-undef-stdc', 'gnu99', '#undef __STDC__\n', 'undefining "__STDC__"'),
    ('gnu-redefine-stdc-same', 'gnu99', '#define __STDC__ 1\n', '"__STDC__" redefined'),
    ('gnu-line-extra', 'gnu99', '#line 10 "a.c" 3\n', 'extra tokens at end of #line directive'),
    ('gnu-octal-escape-range', 'gnu99', "int c = '\\400';\n", 'octal escape sequence out of range'),
    ('gnu-hex-escape-range', 'gnu99', 'char s[] = "\\xFFF";\n', 'hex escape sequence out of range'),
    ('c99-define-no-space', 'c99', '#define A+1\nint a = A;\n', 'ISO C99 requires whitespace after the macro name'),
    ('c23-define-no-space-string', 'c23', '#define B"x"\nB\n', 'ISO C99 requires whitespace after the macro name'),
    # C 6.6p4: a signed #if result outside intmax_t wraps and is diagnosed,
    # as gcc 16 does case for case (IF-08)
    ('if-overflow-add', 'c99', '#if 9223372036854775807 + 1 < 0\nT\n#endif\n', 'integer overflow in preprocessor expression'),
    ('if-overflow-sub', 'c99', '#if -9223372036854775807 - 2 > 0\nT\n#endif\n', 'integer overflow in preprocessor expression'),
    ('if-overflow-mul', 'c99', '#if 4611686018427387904 * 2\nT\n#endif\n', 'integer overflow in preprocessor expression'),
    ('if-overflow-mul-neg', 'c99', '#if -3 * 4611686018427387904\nT\n#endif\n', 'integer overflow in preprocessor expression'),
    ('if-overflow-div', 'c99', '#if (-9223372036854775807-1) / -1\nT\n#endif\n', 'integer overflow in preprocessor expression'),
    ('if-overflow-neg', 'c99', '#if -(-9223372036854775807-1)\nT\n#endif\n', 'integer overflow in preprocessor expression'),
    ('if-overflow-shl', 'c99', '#if 1 << 63\nT\n#endif\n', 'integer overflow in preprocessor expression'),
    ('if-overflow-shl-wide', 'c99', '#if 1 << 64\nT\n#endif\n', 'integer overflow in preprocessor expression'),
]

# Nothing on stderr and exit 0: (name, std, source)
QUIET_STD = [
    # a floating constant's digits are decimal, leading 0 or not (CC-46)
    ('c99-float-leading-zeros', 'c99', 'double a = 00.00, b = 09.5, c = 00e5, d = 08e-1, e = 0000.25;\n'),
    # ... but not in a comment, where it changes nothing (gcc)
    ('gnu99-trigraph-in-comments', 'gnu99', '/* x ??= y */\n// x ??= y\nint z;\n'),
    ('c99-trigraph-replaced-quietly', 'c99', '??=define T 1\nint t = T;\n'),
    ('c99-line-in-skipped-group', 'c99', '#if 0\n#line 0x10 L"x" junk\n#endif\n'),
    # a standard macro absent in this mode is the program's to define
    ('c89-define-stdc-version', 'c89', '#define __STDC_VERSION__ 199409L\n'),
    ('gnu99-define-orcac', 'gnu99', '#define __ORCAC__ 1\n#undef __ORCAC__\n'),
    ('c17-is-known', 'c17', 'int x;\n'),
    ('c18-is-known', 'c18', 'int x;\n'),
    ('c89-define-no-space', 'c89', '#define A+1\nA\n'),
    ('c99-escapes-in-range', 'c99', "int a = '\\377', b = '\\xff', c = '\\x00ff', d = '\\0';\n"
     'char s[] = "\\377\\x7f\\0010";\n'),
    ('c99-escape-range-skipped', 'c99', "#if 0\nint c = '\\400';\n#endif\n"),
    ('c99-define-comment-is-space', 'c99', '#define C/**/2\n#define E\nC E\n'),
    ('c99-function-like-no-space', 'c99', '#define F(x)x\n#define G()1\nF(1) G()\n'),
    # ...and where gcc gives no overflow warning, neither does cciigs
    ('if-no-overflow-skipped', 'c99', '#if 0 && (9223372036854775807 + 1) || (0 ? 9223372036854775807 * 2 : 1)\nT\n#endif\n'),
    ('if-no-overflow-unsigned', 'c99', '#if 18446744073709551615u + 1 == 0\nT\n#endif\n'),
    ('if-no-overflow-mod', 'c99', '#if (-9223372036854775807-1) % -1 == 0\nT\n#endif\n'),
    ('if-no-overflow-fits', 'c99', '#if -4611686018427387904 * 2 == (-9223372036854775807-1) && -1 << 1 == -2 && 1 << 62\nT\n#endif\n'),
    ('if-no-overflow-zero-shift', 'c99', '#if !(0 << 70) && !(1 >> 70)\nT\n#endif\n'),
]


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--cciigs", required=True)
    args = ap.parse_args()
    if not Path(args.cciigs).exists():
        print("SKIP: cciigs not present")
        return 0
    tmp = Path(tempfile.mkdtemp(prefix="cc28_"))
    # resources for the #embed parameter cases
    (tmp / "f.bin").write_bytes(b"ABCDE")
    (tmp / "e.bin").write_bytes(b"")
    failures = []

    def run(name, src, *flags):
        p = tmp / (name + ".c")
        p.write_text(src, encoding="latin-1", newline="\n")
        try:
            return subprocess.run([args.cciigs, "-E", *flags, str(p)], capture_output=True,
                                  text=True, encoding="latin-1", timeout=30, cwd=tmp)
        except subprocess.TimeoutExpired:
            return None

    def norm(s):
        return re.sub(r"\s+", " ", s).strip()

    def check(label, ok, detail=""):
        if not ok:
            failures.append(label)
            print("  FAIL  %s   %s" % (label, detail))

    for name, src, want in EXPAND:
        r = run(name, src)
        wants = want if isinstance(want, tuple) else (want,)
        got = norm(r.stdout) if r else "TIMEOUT"
        check("expand " + name, r is not None and r.returncode == 0 and got in [norm(w) for w in wants],
              "rc=%s got=%r stderr=%r" % (r and r.returncode, got[:120], r and r.stderr[:160]))
    for name, std, src, want in EXPAND_STD:
        r = run(name, src, "--std=" + std)
        got = norm(r.stdout) if r else "TIMEOUT"
        check("expand " + name, r is not None and r.returncode == 0 and got == norm(want),
              "rc=%s got=%r stderr=%r" % (r and r.returncode, got[:120], r and r.stderr[:160]))
    for name, pre, expr, want in IF_CASES:
        r = run("if-" + name, "%s\n#if %s\nint T;\n#else\nint F;\n#endif\n" % (pre, expr))
        if r is None:
            got = "TIMEOUT"
        elif r.returncode != 0:
            got = "ERR"
        else:
            got = "T" if "int T" in r.stdout else "F" if "int F" in r.stdout else "?"
        check("#if " + name, got == want, "want %s got %s stderr=%r" % (want, got, r and r.stderr[:160]))
    for name, src, sub in DIAG:
        r = run("diag-" + name, src)
        check("diagnostic " + name, r is not None and r.returncode != 0 and sub in r.stderr,
              "rc=%s stderr=%r" % (r and r.returncode, r and r.stderr[:200]))
    for name, std, src, sub in DIAG_STD:
        r = run("diag-" + name, src, "--std=" + std)
        check("diagnostic " + name, r is not None and 0 < r.returncode < 128 and sub in r.stderr,
              "rc=%s stderr=%r" % (r and r.returncode, r and r.stderr[:200]))
    for name, flags, src, want in CMDLINE:
        r = run("cmd-" + name, src, *flags)
        got = norm(r.stdout) if r else "TIMEOUT"
        check("command line " + name, r is not None and r.returncode == 0 and got == norm(want),
              "rc=%s got=%r stderr=%r" % (r and r.returncode, got[:120], r and r.stderr[:160]))
    for name, std, src, sub in WARN_STD:
        r = run("warn-" + name, src, "--std=" + std)
        check("warning " + name, r is not None and r.returncode == 0 and sub in r.stderr,
              "rc=%s stderr=%r" % (r and r.returncode, r and r.stderr[:200]))
    for name, std, src in QUIET_STD:
        r = run("quiet-" + name, src, "--std=" + std)
        check("quiet " + name, r is not None and r.returncode == 0 and r.stderr == "",
              "rc=%s stderr=%r" % (r and r.returncode, r and r.stderr[:200]))
    for name, src in CLEAN:
        r = run("clean-" + name, src)
        check("clean " + name, r is not None and r.returncode == 0 and "error" not in r.stderr,
              "rc=%s stderr=%r" % (r and r.returncode, r and r.stderr[:200]))

    # #embed of more bytes than the old 1024-token expansion buffer held
    blob = bytes((i * 7) & 0xFF for i in range(600))
    (tmp / "blob.bin").write_bytes(blob)
    r = run("embed", 'unsigned char b[] = {\n#embed "blob.bin"\n};\n', "--std=c23", "-I", str(tmp))
    nums = re.findall(r"\b\d+\b", r.stdout) if r else []
    check("#embed of 600 bytes keeps all 600", r is not None and r.returncode == 0
          and [int(n) for n in nums] == list(blob), "rc=%s %d numbers" % (r and r.returncode, len(nums)))

    # a header's first line is a line start: its directive runs
    (tmp / "hdr.h").write_text("#ifndef HDR_H\n#define HDR_H\n#define HV 7\n#endif\n", newline="\n")
    r = run("include-first-line", '#include "hdr.h"\nint v = HV;\n#include "hdr.h"\n')
    got = norm(r.stdout) if r else "TIMEOUT"
    check("an included header's first-line directive runs",
          r is not None and r.returncode == 0 and got == "int v = 7 ;",
          "rc=%s got=%r stderr=%r" % (r and r.returncode, got[:120], r and r.stderr[:160]))

    # -E output read again: a `#` that begins an output line would become a
    # directive, so it is written after a space, as gcc does (HASH-07)
    r = run("hash-line-start", "#define EMPTY\n#define H #\nEMPTY # define X 1\nH undef Y\nX\n")
    lines = r.stdout.splitlines() if r else []
    check("-E never starts a line with a '#' token",
          r is not None and r.returncode == 0 and not any(l.startswith("#") for l in lines)
          and norm(r.stdout) == "# define X 1 # undef Y X",
          "rc=%s out=%r" % (r and r.returncode, r and r.stdout[:120]))

    # a bad escape is one diagnostic: the literal around it is still one
    # token, kept as written (IF-09; it was cut at the escape, and the rest
    # of the literal came back as "unterminated")
    r = run("escape-range-once", 'char s[] = "a\\x100b"; int c = \'\\400\';\n', "--std=c99")
    errs = [l for l in (r.stderr.splitlines() if r else []) if ": error:" in l]
    check("an out-of-range escape is one error and one token",
          r is not None and r.returncode != 0 and len(errs) == 2
          and norm(r.stdout) == 'char s [ ] = "a\\x100b" ; int c = \'\\400\' ;',
          "rc=%s errs=%r out=%r" % (r and r.returncode, errs, r and r.stdout[:120]))

    # #include MACRO (C 6.10.2p4): the macro-replaced line is the header name,
    # as ORCA/C's GetFileName and gcc read it.  It was refused as an invalid
    # delimiter (CC-42)
    (tmp / "hdr42.h").write_text("IN_HDR\n", encoding="latin-1", newline="\n")
    for label, src in (
            ("quoted", '#define H "hdr42.h"\n#include H\nafter\n'),
            ("angle", '#define H <hdr42.h>\n#include H\nafter\n'),
            ("stringized", '#define S(x) #x\n#define X(x) S(x)\n#include X(hdr42.h)\nafter\n'),
            ("angle-pieces", '#define D hdr42\n#define H <D.h>\n#include H\nafter\n')):
        r = run("computed-include-" + label, src, "-I", str(tmp))
        check("computed #include, " + label,
              r is not None and r.returncode == 0 and norm(r.stdout) == "IN_HDR after",
              "rc=%s out=%r err=%r" % (r and r.returncode, r and r.stdout[-80:], r and r.stderr[:160]))
    for label, src, want in (
            ("empty", '#define E\n#include E\n', '#include expects "FILENAME" or <FILENAME>'),
            ("number", '#define G 42\n#include G\n', '#include expects "FILENAME" or <FILENAME>'),
            ("unclosed", '#define H <hdr42.h\n#include H\n', '#include expects "FILENAME" or <FILENAME>'),
            ("extra", '#define H "hdr42.h" x\n#include H\n', 'extra tokens at end of #include directive')):
        r = run("computed-include-" + label, src, "-I", str(tmp))
        check("computed #include, " + label + " is an error",
              r is not None and r.returncode != 0 and want in r.stderr,
              "rc=%s err=%r" % (r and r.returncode, r and r.stderr[:160]))
    r = run("computed-include-gnu-extra", '#define H "hdr42.h" x\n#include H\n', "-I", str(tmp), "--std=gnu99")
    check("computed #include, extra tokens warn in GNU mode",
          r is not None and r.returncode == 0 and "warning: extra tokens at end of #include directive" in r.stderr
          and norm(r.stdout) == "IN_HDR", "rc=%s err=%r" % (r and r.returncode, r and r.stderr[:160]))

    total = 12 + (len(EXPAND) + len(EXPAND_STD) + len(IF_CASES) + len(DIAG) + len(DIAG_STD) +
             len(CMDLINE) + len(WARN_STD) + len(QUIET_STD) + len(CLEAN) + 1)
    print()
    if failures:
        print("FAIL: cciigs_macro_expansion - %d of %d: %s" % (len(failures), total, failures))
        return 1
    print("PASS: cciigs_macro_expansion (%d cases)" % total)
    return 0


if __name__ == "__main__":
    sys.exit(main())
