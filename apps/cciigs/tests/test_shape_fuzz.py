#!/usr/bin/env python3
"""Random C programs, run under every code shape, against an oracle.  Ledger CG-shape-fuzz.

The idealized shape (CG-acc-near, -frameless, -sumglobal, -asmframe) changed how the accumulator
generator addresses globals, sets frames and keeps MPW's frame around asm.  Each unit had its own
hand-written fixtures; nothing generated programs it had not seen.

This test generates them, from fixed seeds, and evaluates each one in Python with C's rules for
a 16-bit int and a 32-bit long (the usual arithmetic conversions, wrap-around, division that
truncates toward zero, conversion through a prototype).  The programs use what those units
touched:
  - int, unsigned, long and unsigned long globals, fields of a global struct, a __far long;
  - functions of one to three parameters of any of those types, some pascal, some with locals,
    some with none (frameless), some calling earlier functions inside expressions;
  - functions that store globals (called as statements only, so evaluation order is defined);
  - asm statements: a tool call's shape (`ldy #^gs / ldx #gs`), immediates, and an absolute
    operand (which keeps MPW's frame);
  - if / else, ?:, &&, ||, !, ~, casts, shifts of unsigned values, / and % by constants;
  - (CG-shape-fuzz-arrays) initialized global arrays of int, unsigned and long, read with an
    index of any of the four types (`xa[(e) & 7]`, a scaled index when e is a long) and, in
    functions that store globals, written the same way.
main calls every function, stores each result, then every global and (in the simulator) every
array element, as unsigned long words; the oracle's values are the expected ones.  Where the
arrays go is drawn from a second random stream, and the REGRESS seeds have none, so each is
still the program that found its bug.

Each program runs in the simulator for the default (the idealized shape, --gen=best), -O2,
--gen=acc, --shape=mpw and --gen=stack.  Arguments: the value harness's tools, and optionally
--seeds N (default 24) and --first S (default 1); the seeds that found a bug (REGRESS) always run
too.  A failure prints the seed and the program.  For a wider hunt, run it by hand with a larger
--seeds (4,000 seeds were clean when it was registered).

Found so far: seeds 447 and 718, a branch on a narrowed long's stale flags (CG-acc-staleflags).
The arrays were added after a scaled long index stored to a temp before it was scaled
(CG-acc-sumspill's first build): the generator had made no long-indexed array.
"""
import random
import re
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[3] / "tools"))
import value_harness as vh  # noqa: E402

OUT = 0x14000
# Seeds that found a bug, always run first: 447 and 718 (CG-acc-staleflags).
REGRESS = (447, 718)
TYPES = ("i", "u", "l", "ul")
CNAME = {"i": "int", "u": "unsigned", "l": "long", "ul": "unsigned long"}
BITS = {"i": 16, "u": 16, "l": 32, "ul": 32}
SIGNED = {"i": True, "u": False, "l": True, "ul": False}
# The arrays (CG-shape-fuzz-arrays): name, element type, C element type.  Elements of two and
# four bytes, so an index is scaled.
ARRS = (("ia", "i", "int"), ("ha", "u", "unsigned"), ("la", "l", "long"))


def wrap(v, t):
    b = BITS[t]
    v &= (1 << b) - 1
    if SIGNED[t] and v >= 1 << (b - 1):
        v -= 1 << b
    return v


def common(a, b):
    if "ul" in (a, b):
        return "ul"
    if "l" in (a, b):
        return "l"
    if "u" in (a, b):
        return "u"
    return "i"


class E:
    """An expression: C text, type, and a function of the environment giving its value."""
    def __init__(self, c, t, ev):
        self.c, self.t, self.ev = c, t, ev


def lit(t, v):
    v = wrap(v, t)
    if t == "i":
        return E("(%d)" % v if v >= 0 else "(-%d)" % -v, t, lambda env: v) if v != -32768 else \
            E("((int)0x8000)", t, lambda env: v)
    if t == "u":
        return E("%dU" % v, t, lambda env: v)
    if t == "l":
        return E("(%dL)" % v if v > -2**31 else "((long)0x80000000UL)", t, lambda env: v)
    return E("%dUL" % v, t, lambda env: v)


def conv(e, t):
    """e converted to t (as assignment, a prototype or a cast does)."""
    if e.t == t:
        return e
    return E("(%s)%s" % (CNAME[t], e.c), t, lambda env, f=e.ev: wrap(f(env), t))


def tdiv(a, b):
    q = abs(a) // abs(b)
    return q if (a >= 0) == (b > 0) else -q


class Gen:
    def __init__(self, seed, arrays=None):
        self.r = random.Random(seed)
        self.ra = random.Random(seed * 7919 + 1)     # where the arrays go
        self.arrays = seed not in REGRESS if arrays is None else arrays
        self.globals = []          # (name, type, C lvalue)
        self.funcs = []            # dicts

    def const(self, t):
        r = self.r
        k = r.random()
        if k < 0.4:
            v = r.randint(-20, 40)
        elif k < 0.7:
            v = r.randint(-(1 << (BITS[t] - 1)), (1 << (BITS[t] - 1)) - 1)
        else:
            v = r.choice([0, 1, -1, 255, 256, 0x7FFF, 0x8000, 0xFFFF, 0x10000, 70000, -70000])
        return lit(t, v)

    def var(self, scope):
        name, t, lv = self.r.choice(scope)
        return E(lv, t, lambda env, n=name: env[n])

    def indexed(self, e):
        """Sometimes an array element indexed by `e` instead of `e`."""
        if not self.arrays or self.ra.random() >= 0.15:
            return e
        an, at, _c = self.ra.choice(ARRS)
        return E("%s[(%s) & 7]" % (an, e.c), at,
                 lambda env, f=e.ev, an=an: env["$g"]["@" + an][f(env) & 7])

    def expr(self, scope, depth, pure_calls):
        r = self.r
        if depth <= 0 or r.random() < 0.25:
            leaf = self.var(scope) if scope and r.random() < 0.7 else self.const(r.choice(TYPES))
            return self.indexed(leaf)
        k = r.random()
        if k < 0.35:
            a, b = self.expr(scope, depth - 1, pure_calls), self.expr(scope, depth - 1, pure_calls)
            op = r.choice(["+", "-", "*", "&", "|", "^"])
            t = common(a.t, b.t)
            fn = {"+": lambda x, y: x + y, "-": lambda x, y: x - y, "*": lambda x, y: x * y,
                  "&": lambda x, y: x & y, "|": lambda x, y: x | y, "^": lambda x, y: x ^ y}[op]
            return E("(%s %s %s)" % (a.c, op, b.c), t,
                     lambda env: wrap(fn(wrap(a.ev(env), t), wrap(b.ev(env), t)), t))
        if k < 0.47:
            a, b = self.expr(scope, depth - 1, pure_calls), self.expr(scope, depth - 1, pure_calls)
            op = r.choice(["<", "<=", ">", ">=", "==", "!="])
            t = common(a.t, b.t)
            fn = {"<": lambda x, y: x < y, "<=": lambda x, y: x <= y, ">": lambda x, y: x > y,
                  ">=": lambda x, y: x >= y, "==": lambda x, y: x == y, "!=": lambda x, y: x != y}[op]
            return E("(%s %s %s)" % (a.c, op, b.c), "i",
                     lambda env: int(fn(wrap(a.ev(env), t), wrap(b.ev(env), t))))
        if k < 0.55:
            a = self.expr(scope, depth - 1, pure_calls)
            if SIGNED[a.t]:
                a = conv(a, "u" if BITS[a.t] == 16 else "ul")
            n = r.randint(0, BITS[a.t] - 1 if r.random() < 0.3 else 7)
            op = r.choice(["<<", ">>"])
            fn = (lambda x: x << n) if op == "<<" else (lambda x: x >> n)
            return E("(%s %s %d)" % (a.c, op, n), a.t, lambda env: wrap(fn(a.ev(env)), a.t))
        if k < 0.62:
            a = self.expr(scope, depth - 1, pure_calls)
            d = r.choice([1, 2, 3, 5, 7, 10, 16, 100, 1000])
            op = r.choice(["/", "%"])
            t = common(a.t, "i")
            if op == "/":
                fn = (lambda x: tdiv(x, d)) if SIGNED[t] else (lambda x: x // d)
            else:
                fn = (lambda x: x - tdiv(x, d) * d) if SIGNED[t] else (lambda x: x % d)
            return E("(%s %s %d)" % (a.c, op, d), t, lambda env: wrap(fn(wrap(a.ev(env), t)), t))
        if k < 0.68:
            a = self.expr(scope, depth - 1, pure_calls)
            op = r.choice(["-", "~", "!"])
            if op == "!":
                return E("(!%s)" % a.c, "i", lambda env: int(a.ev(env) == 0))
            fn = (lambda x: -x) if op == "-" else (lambda x: ~x)
            return E("(%s%s)" % (op, a.c), a.t, lambda env: wrap(fn(a.ev(env)), a.t))
        if k < 0.74:
            a, b = self.expr(scope, depth - 1, pure_calls), self.expr(scope, depth - 1, pure_calls)
            op = r.choice(["&&", "||"])
            if op == "&&":
                return E("(%s && %s)" % (a.c, b.c), "i",
                         lambda env: int(a.ev(env) != 0 and b.ev(env) != 0))
            return E("(%s || %s)" % (a.c, b.c), "i",
                     lambda env: int(a.ev(env) != 0 or b.ev(env) != 0))
        if k < 0.80:
            c = self.expr(scope, depth - 1, pure_calls)
            a, b = self.expr(scope, depth - 1, pure_calls), self.expr(scope, depth - 1, pure_calls)
            t = common(a.t, b.t)
            return E("(%s ? %s : %s)" % (c.c, a.c, b.c), t,
                     lambda env: wrap(a.ev(env) if c.ev(env) else b.ev(env), t))
        if k < 0.87:
            return conv(self.expr(scope, depth - 1, pure_calls), r.choice(TYPES))
        if pure_calls:
            f = r.choice(pure_calls)
            args = [conv(self.expr(scope, depth - 1, pure_calls), pt) for _n, pt in f["params"]]
            return E("%s(%s)" % (f["name"], ", ".join(a.c for a in args)), f["ret"],
                     lambda env, f=f, args=args: self.call(f, [a.ev(env) for a in args], env["$g"]))
        return self.var(scope) if scope else self.const("i")

    def call(self, f, argv, g):
        env = dict(g)
        env["$g"] = g
        for (n, _t), v in zip(f["params"], argv):
            env[n] = v
        for n, t in f["locals"]:
            env[n] = 0
        return wrap(self.run(f["body"], env, g), f["ret"])

    def run(self, body, env, g):
        for st in body:
            kind = st[0]
            if kind == "set":
                _k, n, glob, e = st
                v = e.ev(env)
                env[n] = v
                if glob:
                    g[n] = v
                    for k2 in g:          # globals also visible in this env
                        env[k2] = g[k2]
            elif kind == "if":
                _k, c, a, b = st
                r = self.run(a if c.ev(env) else b, env, g)
                if r is not None:
                    return r
            elif kind == "aset":
                _k, an, at, ix, e = st
                g["@" + an][ix.ev(env) & 7] = wrap(e.ev(env), at)
            elif kind == "ret":
                return st[1].ev(env)
        return None

    def gen_globals(self):
        names = [("gi", "i"), ("gu", "u"), ("gl", "l"), ("gv", "ul")]
        decl = ["int gi;", "unsigned gu;", "long gl;", "unsigned long gv;",
                "struct S { int a; long b; unsigned c; } gs;", "__far long fl;"]
        for n, t in names:
            self.globals.append((n, t, n))
        self.globals += [("gs.a", "i", "gs.a"), ("gs.b", "l", "gs.b"), ("gs.c", "u", "gs.c"),
                         ("fl", "l", "fl")]
        self.init = {}
        if self.arrays:
            for an, at, cn in ARRS:
                lo, hi = {"i": (-32768, 32767), "u": (0, 65535),
                          "l": (-(2 ** 31) + 1, 2 ** 31 - 1)}[at]
                vals = [self.ra.randint(lo, hi) if self.ra.random() < 0.5 else
                        self.ra.randint(-20, 40) % (hi + 1) if at == "u" else
                        self.ra.randint(-20, 40) for _ in range(8)]
                self.init[an] = vals
                decl.append("%s %s[8] = {%s};" % (cn, an, ", ".join(
                    lit(at, v).c for v in vals)))
        return decl

    def asm_stmt(self):
        return self.r.choice([
            "    asm {\n        ldy #^gs\n        ldx #gs\n        nop\n    }\n",
            "    asm {\n        lda #$1234\n        tax\n        nop\n    }\n",
            "    asm {\n        phb\n        pea 0x0000\n        plb\n        plb\n        plb\n    }\n",
            "    asm {\n        lda gi\n    }\n",
        ])

    def gen_func(self, idx):
        r = self.r
        name = "f%d" % idx
        params = [("p%d" % k, r.choice(TYPES)) for k in range(r.randint(0, 3))]
        nloc = r.choice([0, 0, 1, 2])
        locs = [("v%d" % k, r.choice(TYPES)) for k in range(nloc)]
        ret = r.choice(TYPES)
        pure = r.random() < 0.6
        pascal = r.random() < 0.2
        pure_calls = [f for f in self.funcs if f["pure"]]
        scope = [(n, t, n) for n, t in params] + [(n, t, n) for n, t in locs] + \
                [(n, t, lv) for n, t, lv in self.globals]
        lines, body = [], []

        def stmts(n, depth):
            out, text = [], []
            for _ in range(n):
                if self.arrays and not pure and self.ra.random() < 0.15:
                    an, at, _c = self.ra.choice(ARRS)
                    ix = self.expr(scope, 1, pure_calls)
                    e = conv(self.expr(scope, depth, pure_calls), at)
                    out.append(("aset", an, at, ix, e))
                    text.append("    %s[(%s) & 7] = %s;\n" % (an, ix.c, e.c))
                    continue
                k = r.random()
                if k < 0.45 and locs:
                    ln, lt = r.choice(locs)
                    e = conv(self.expr(scope, depth, pure_calls), lt)
                    out.append(("set", ln, False, e))
                    text.append("    %s = %s;\n" % (ln, e.c))
                elif k < 0.7 and not pure:
                    gn, gt, glv = r.choice(self.globals)
                    e = conv(self.expr(scope, depth, pure_calls), gt)
                    out.append(("set", gn, True, e))
                    text.append("    %s = %s;\n" % (glv, e.c))
                elif k < 0.85 and depth > 1:
                    c = self.expr(scope, 2, pure_calls)
                    a, at = stmts(1, depth - 1)
                    b, bt = stmts(1, depth - 1)
                    out.append(("if", c, a, b))
                    text.append("    if (%s) {\n%s    } else {\n%s    }\n" %
                                (c.c, "".join("    " + x for x in at), "".join("    " + x for x in bt)))
            return out, text

        if r.random() < 0.3:
            lines.append(self.asm_stmt())
        b, t = stmts(r.randint(0, 3), 3)
        body += b
        lines += t
        if r.random() < 0.2:
            lines.append(self.asm_stmt())
        e = conv(self.expr(scope, 3, pure_calls), ret)
        body.append(("ret", e))
        lines.append("    return %s;\n" % e.c)
        sig = "%s%s %s(%s)" % ("pascal " if pascal else "", CNAME[ret], name,
                               ", ".join("%s %s" % (CNAME[t], n) for n, t in params) or "void")
        text = sig + " {\n" + "".join("    %s %s;\n" % (CNAME[t], n) for n, t in locs) + \
            "".join("    %s = 0;\n" % n for n, _t in locs) + "".join(lines) + "}\n"
        f = {"name": name, "params": params, "locals": locs, "ret": ret, "pure": pure,
             "body": body, "text": text}
        self.funcs.append(f)

    def program(self, nfuncs=6, out=OUT, sentinel=None):
        """The program and its expected words.  `out`: where main stores them;
        `sentinel`: a last word stored, after which main spins (the GS/OS lane,
        scripts/differential/gsos_shape_gate.py, CG-shape-gsos)."""
        decl = self.gen_globals()
        for i in range(nfuncs):
            self.gen_func(i)
        g = {n: 0 for n, _t, _lv in self.globals}
        for an, vals in self.init.items():
            g["@" + an] = list(vals)
        main = ["void main(void) {\n", "    unsigned long *o = (unsigned long *)0x%X;\n" % out]
        for n, t, lv in self.globals:
            c = self.const(t)
            g[n] = c.ev(None)
            main.append("    %s = %s;\n" % (lv, c.c))
        expect = []
        gscope = [(n, t, lv) for n, t, lv in self.globals]
        pure_calls = [f for f in self.funcs if f["pure"]]
        for f in self.funcs:
            args = [conv(self.expr(gscope, 2, pure_calls), pt) for _n, pt in f["params"]]
            env = dict(g)
            env["$g"] = g
            v = self.call(f, [a.ev(env) for a in args], g)
            main.append("    o[%d] = (unsigned long)%s(%s);\n" %
                        (len(expect), f["name"], ", ".join(a.c for a in args)))
            expect.append(wrap(v, "ul"))
        for n, t, lv in self.globals:
            main.append("    o[%d] = (unsigned long)%s;\n" % (len(expect), lv))
            expect.append(wrap(g[n], "ul"))
        if sentinel is None:              # the arrays, in the simulator only
            for an, _at, _c in (ARRS if self.arrays else ()):
                for k in range(8):
                    main.append("    o[%d] = (unsigned long)%s[%d];\n" % (len(expect), an, k))
                    expect.append(wrap(g["@" + an][k], "ul"))
        if sentinel is not None:
            main.append("    o[%d] = 0x%XUL;\n    for (;;) ;\n" % (len(expect), sentinel))
            expect.append(sentinel)
        main.append("}\n")
        src = "\n".join(decl) + "\n" + "".join(f["text"] for f in self.funcs) + "".join(main)
        return src, expect


def main():
    for flag in ("--cc", "--as", "--ln", "--sim", "--rt"):
        if flag not in sys.argv:
            print("ERROR: required tool/runtime argument missing: " + flag)
            return 2
    runtime = vh._explicit("--rt")
    vh._runtime_obj = lambda tmp: (runtime, None)
    seeds = int(sys.argv[sys.argv.index("--seeds") + 1]) if "--seeds" in sys.argv else 24
    first = int(sys.argv[sys.argv.index("--first") + 1]) if "--first" in sys.argv else 1
    failures = 0
    run = list(REGRESS) + [s for s in range(first, first + seeds) if s not in REGRESS]
    for seed in run:
        src, expect = Gen(seed).program()
        asserts = [(OUT + 4 * i, 32, v) for i, v in enumerate(expect)]
        case = {"name": "shape_fuzz_%d" % seed, "lang": "c", "runtime": True, "load": 0x2000,
                "src": src, "asserts": asserts}
        bad = []
        for opt, label in ((None, "default"), ("-O2", "-O2"), ("--gen=acc", "--gen=acc"),
                           ("--shape=mpw", "MPW shape"), ("--gen=stack", "stack generator")):
            ok, log = vh.run_case(dict(case), opt=opt)
            if ok is None:
                print(log)
                return 77
            if not ok:
                bad.append((label, "\n".join(ln for ln in log.splitlines()
                                             if re.search(r"MISMATCH|REFUSED|violation|FAULT|rc=[1-9]",
                                                          ln))[:1200]))
        print(f"  {'PASS' if not bad else 'FAIL'}  seed {seed}: {len(expect)} values" +
              ("" if not bad else ", failing: " + ", ".join(b[0] for b in bad)))
        if bad:
            failures += 1
            for label, detail in bad:
                print(f"    [{label}]\n" + "\n".join("      " + ln for ln in detail.splitlines()))
            print("    --- program ---\n" + "\n".join("    " + ln for ln in src.splitlines()))
    print(f"\n{failures} failure(s)")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
