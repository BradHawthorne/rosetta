#!/usr/bin/env python3
"""run_census.py - measure cciigs against the GSnux GNU C census, group by group.

The census (GSnux captures/gnuc-census-20261015) listed every non-ISO construct a gutted Linux kernel's 404 generic
translation units use, and grouped them:
  A  syntax only: accept and ignore          B  real semantics
  C  avoidable by GSnux headers or patches   I  ISO C to complete (64-bit/struct returns)
  W  needs the int32 mode                    P  the GNU preprocessor forms
  S  worked when the census ran
Each construct has a tiny probe (probes_def.py). A compile probe is "accepted" when cciigs exits 0 and the output
passes the probe's checks: no GNU keyword taken as an external symbol, the expected constant present, and, for a
construct that should change the output, output that differs from the construct-free base form. A preprocessor probe
is accepted when -E output carries the expected marker (or, for the compiled form, the file compiles).

usage: run_census.py --cc CCIIGS [--work DIR] [--json OUT] [--cc-arg ARG ...] [--group A,P] [--quiet]
Prints one line per probe and a per-group summary. Exit 0 always (a measurement, not a gate).
"""
import argparse
import json
import os
import re
import subprocess
import sys
import tempfile

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import probes_def  # noqa: E402

# the census's attribute names (sorted), from its census.json
ATTRS = ['alias', 'aligned', 'alloc_size', 'always_inline', 'assume_aligned', 'cleanup', 'cold', 'const',
         'counted_by', 'designated_init', 'error', 'externally_visible', 'fallthrough', 'format', 'gnu_inline',
         'malloc', 'no_instrument_function', 'no_profile_instrument_function', 'no_sanitize_address',
         'no_stack_protector', 'noclone', 'noinline', 'nonnull', 'nonstring', 'noreturn', 'packed', 'pure', 'section',
         'transparent_union', 'unused', 'used', 'visibility', 'warn_unused_result', 'warning', 'weak']

# ---- the census's grouping (from its scripts/report.py) --------------------------------------------------------------
ATTR_GROUP = {"section": "B", "used": "B", "aligned": "B", "packed": "B", "weak": "B", "cleanup": "B", "error": "B",
              "warning": "B", "alias": "C", "transparent_union": "C"}
for _a in ("unused", "no_instrument_function", "gnu_inline", "always_inline", "noinline", "noreturn", "cold", "hot",
           "format", "nonnull", "const", "pure", "alloc_size", "malloc", "assume_aligned", "warn_unused_result",
           "designated_init", "counted_by", "nonstring", "fallthrough", "noclone", "no_sanitize_address",
           "no_profile_instrument_function", "no_stack_protector", "externally_visible", "visibility"):
    ATTR_GROUP[_a] = "A"
BUILTIN_GROUP = {"__builtin_has_attribute": "C", "__builtin_counted_by_ref": "C", "__builtin_return_address": "C",
                 "__builtin_frame_address": "C", "__builtin_extract_return_addr": "C", "__builtin_prefetch": "B"}
CONSTRUCT_GROUP = {
    "gnu:statement_expression": "B", "kw:typeof": "S", "kw:typeof(c23)": "S", "kw:_Generic": "S",
    "kw:__typeof__": "A", "kw:__typeof": "A", "kw:__typeof_unqual__": "A", "kw:typeof_unqual(c23)": "S",
    "kw:__auto_type": "B", "gnu:local_label": "C", "gnu:label_address_&&": "C", "gnu:computed_goto": "C",
    "gnu:elvis_?:": "B", "gnu:case_range": "B", "gnu:designated_range_initializer": "B", "gnu:binary_constant": "S",
    "gnu:escape_\\e": "B", "gnu:__extension__": "A", "gnu:__const": "A", "gnu:__signed__": "A", "gnu:__restrict": "A",
    "gnu:__alignof__": "B", "gnu:enum_forward_declaration": "S", "gnu:empty_struct_or_union": "S",
    "gnu:zero_length_array": "S", "gnu:zero_length_array(file scope)": "S", "c23:empty_initializer_{}": "S",
    "c23:empty_initializer_{}(c23)": "S", "gnu:file_scope_register_var": "C", "ms:anonymous_tagged_member": "S",
    "gnu:cast_to_union": "S", "gnu:void_pointer_arithmetic": "S", "gnu:sizeof_void": "B",
    "gnu:return_void_expression": "S", "gnu:enumerator_beyond_int": "B", "gnu:enumerator_beyond_16bit_int": "B",
    "gnu:extra_semicolon_in_struct": "A", "gnu:extra_semicolon_file_scope": "A",
    "gnu:compound_literal_static_initializer": "S", "gnu:flexible_struct_in_struct": "S",
    "gnu:flexible_array_initializer": "S", "gnu:function_pointer_object_pointer": "S",
    "gnu:cast_nonscalar_same_type": "S", "gnu:nonconstant_case_label": "S",
    "asm:barrier(empty, memory clobber)": "B", "asm:empty(no clobber)": "B", "asm:plain_template": "C",
    "asm:with_operands": "C", "asm:with_operands(m)": "C", "asm:goto": "C", "asm:top_level": "C",
    "asm:label_or_register_var(file scope)": "C", "asm:label_or_register_var(local)": "C",
    "iso:64-bit return by value": "I", "iso:struct return by value (2 B)": "I",
    "iso:struct return by value (4 B)": "I", "iso:struct return by value (8 B)": "I",
    "iso:struct return by value (16 B)": "I", "iso:bit_fields (wider than 16 bits)": "W",
    "attr:(plain spelling, before declaration)": "A", "attr:(__attribute keyword)": "A",
}

# ---- the preprocessor probes (from the census's scripts/probe_pp.py) -------------------------------------------------
PP = [
    ("pp:__has_attribute", "#if defined(__has_attribute) && __has_attribute(noreturn)\nYES\n#else\nNO\n#endif\n", "YES"),
    ("pp:__has_builtin", "#if defined(__has_builtin) && __has_builtin(__builtin_expect)\nYES\n#else\nNO\n#endif\n",
     "YES"),
    ("pp:__has_include", "#if defined(__has_include)\nYES\n#else\nNO\n#endif\n", "YES"),
    ("pp:__COUNTER__", "#define P2(a, b) a ## b\n#define P(a, b) P2(a, b)\nP(a, __COUNTER__) P(a, __COUNTER__)\n",
     "a0 a1"),
    ("pp:##__VA_ARGS__ (GNU comma)", "#define P(fmt, ...) f(fmt, ##__VA_ARGS__)\nP(x) P(x, 1)\n", "f(x) f(x, 1)"),
    ("pp:__VA_OPT__", "#define P(fmt, ...) f(fmt __VA_OPT__(,) __VA_ARGS__)\nP(x) P(x, 1)\n", "f(x ) f(x , 1)"),
    ("pp:named variadic (args...)", "#define P(fmt, args...) f(fmt, ## args)\nP(x) P(x, 1)\n", "f(x) f(x, 1)"),
    ("pp:_Pragma", "#define D _Pragma(\"GCC diagnostic push\")\nD int x;\n", "int x"),
    ("pp:#warning", "#warning hello\nint ok;\n", "int ok"),
    ("pp:__BASE_FILE__", "const char *b = __BASE_FILE__;\n", '= "'),
    ("pp:__INCLUDE_LEVEL__", "int l = __INCLUDE_LEVEL__;\n", "int l = 0"),
    ("pp:_Pragma (compiled, not just -E)", "#define D _Pragma(\"GCC diagnostic push\")\nD int probe(void) { return 0; }\n",
     "COMPILE"),
    ("pp:__has_c_attribute", "#if defined(__has_c_attribute)\nYES\n#else\nNO\n#endif\n", "YES"),
]

GNU_WORDS = {"__attribute__", "__attribute", "__asm__", "__asm", "asm", "__typeof__", "__typeof", "__label__",
             "__extension__", "__auto_type", "__typeof_unqual__", "__alignof__", "__const", "__signed__", "__restrict"}


def group_of(key):
    if key.startswith("pp:"):
        return "P"
    if key in CONSTRUCT_GROUP:
        return CONSTRUCT_GROUP[key]
    if key.startswith("attr:"):
        return ATTR_GROUP.get(key[5:], "A")
    if key.startswith("builtin:"):
        return BUILTIN_GROUP.get(key[8:], "B")
    if key.startswith("pragma:"):
        return "S"
    if key.startswith("iso:"):
        return "S"
    return "?"


def norm(s):
    return " ".join(s.split())


def norm_asm(text):
    return "\n".join(l.rstrip() for l in text.splitlines() if l.strip() and not l.lstrip().startswith(";"))


def compile_c(cc, extra, code, std, stem):
    with open(stem + ".c", "w", encoding="utf-8", newline="\n") as f:
        f.write(code)
    r = subprocess.run([cc, "-S", "--std=" + std, "-O2"] + extra + ["-o", stem + ".s", stem + ".c"],
                       capture_output=True, text=True, timeout=120)
    msg = (r.stderr + r.stdout).strip().splitlines()
    err = next((l for l in msg if "error" in l.lower()), msg[0] if msg else "")
    asm = ""
    if r.returncode == 0 and os.path.exists(stem + ".s"):
        asm = open(stem + ".s", encoding="utf-8", errors="replace").read()
    return r.returncode, err.replace(stem, "").strip()[:160], asm


def judge_compile(cc, extra, p, stem):
    std = p.get("std", "c11")
    rc, err, asm = compile_c(cc, extra, p["code"], std, stem)
    if rc != 0:
        return "rejected", err
    notes = []
    bogus = sorted(set(m for m in re.findall(r"\bEXTERN\s+(\w+)", asm)
                       if m in GNU_WORDS or m.startswith("__builtin_")))
    if bogus:
        return "misparsed", "output declares EXTERN " + ", ".join(bogus)
    if p.get("expect_const") is not None:
        want = "#$%04X" % p["expect_const"]
        if want not in asm.upper():
            return "wrong value", "no constant %d in output" % p["expect_const"]
        notes.append("folds to %d" % p["expect_const"])
    if p.get("base"):
        brc, _, basm = compile_c(cc, extra, p["base"], std, stem + ".base")
        if brc == 0:
            same = norm_asm(asm) == norm_asm(basm)
            if same and p.get("effect"):
                return "ignored", "output identical to the base form, but the construct should matter"
            notes.append("same as base" if same else "differs from base")
    return "accepted", "; ".join(notes)


def judge_pp(cc, extra, key, code, want, stem):
    with open(stem + ".c", "w", encoding="utf-8", newline="\n") as f:
        f.write(code)
    if want == "COMPILE":
        r = subprocess.run([cc, "-S", "--std=c11"] + extra + ["-o", stem + ".s", stem + ".c"],
                           capture_output=True, text=True, timeout=120)
        msg = (r.stderr + r.stdout).strip().splitlines()
        return ("accepted", "compiles") if r.returncode == 0 else ("rejected", (msg[0] if msg else "")[:160])
    r = subprocess.run([cc, "-E", "--std=c11"] + extra + [stem + ".c"], capture_output=True, text=True, timeout=120)
    out = norm(r.stdout)
    squeeze = "".join(r.stdout.split())  # cciigs -E spaces its tokens: compare token text, not layout
    if r.returncode != 0:
        msg = (r.stderr.strip().splitlines() or [""])[0]
        return "rejected", msg.replace(stem, "")[:160]
    if "".join(want.split()) in squeeze:
        return "accepted", ""
    return "wrong value", "output %r" % out[-80:]


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--cc", required=True)
    ap.add_argument("--work")
    ap.add_argument("--json")
    ap.add_argument("--cc-arg", action="append", default=[])
    ap.add_argument("--group", default="")
    ap.add_argument("--quiet", action="store_true")
    a = ap.parse_args()
    groups = set(a.group.split(",")) if a.group else None
    work = a.work or tempfile.mkdtemp(prefix="cciigs-census-")
    os.makedirs(work, exist_ok=True)
    rows = []
    items = [("c", p["key"], p) for p in probes_def.all_probes(ATTRS)]
    items += [("pp", k, (c, w)) for k, c, w in PP]
    for kind, key, p in items:
        g = group_of(key)
        if groups and g not in groups:
            continue
        stem = os.path.join(work, re.sub(r"[^A-Za-z0-9_.-]+", "_", key).strip("_")[:80])
        if kind == "c":
            verdict, note = judge_compile(a.cc, a.cc_arg, p, stem)
        else:
            verdict, note = judge_pp(a.cc, a.cc_arg, key, p[0], p[1], stem)
        rows.append({"key": key, "group": g, "verdict": verdict, "note": note})
        if not a.quiet:
            print(f"{g} {verdict:12s} {key:52s} {note[:70]}")
    summary = {}
    for r in rows:
        s = summary.setdefault(r["group"], {"total": 0, "accepted": 0})
        s["total"] += 1
        s["accepted"] += r["verdict"] == "accepted"
    print("group accepted/total: " + "  ".join(f"{g}={s['accepted']}/{s['total']}" for g, s in sorted(summary.items())))
    acc = sum(r["verdict"] == "accepted" for r in rows)
    print(f"overall {acc}/{len(rows)}")
    if a.json:
        with open(a.json, "w", encoding="utf-8") as f:
            json.dump({"cc": a.cc, "cc_args": a.cc_arg, "summary": summary, "probes": rows}, f, indent=1)
    return 0


if __name__ == "__main__":
    sys.exit(main())
