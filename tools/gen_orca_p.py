#!/usr/bin/env python3
"""gen_orca_p.py -- owned ORCA/MPW IIGS syntax compatible Pascal units from the Rosetta fact base.

  gen_orca_c.py   fact tables -> <Types.h> <Control.h> ...      ORCA/C headers
  gen_orca_p.py   fact tables -> Types.p Controls.p ...         MPW Pascal units   <- this

Why (ledger P-iface, owner decision 9: ORCA syntax compatible / MPW IIGS syntax compatible Pascal)
--------------------------------------------------------------------
GS/OS's Pascal sources (SetStart, GSCalc, FindFileGS, Teach) name the MPW IIgs Pascal
interface units: `USES Types, QuickDraw, Events, Controls, Windows ...`.  pciigs had
none under those names: apps/pciigs/include/iigs holds ORCA-named units (ControlMgr,
WindowMgr) with calls and constants only, never built to .sym, and IIgsTypes defines
three types.  These units come from the SAME facts and loaders as the ORCA/C headers
(tools/gen_orca_c.py: data/orca_ctypes.tsv, data/orca_records.tsv, data/sigdb.tsv,
data/equates.tsv) and the same call/constant emitters as the ORCA-named units
(tools/gen_pascal_iface.py: routine_line, const_lines), so C and Pascal never disagree.

Translation of the C-declarator facts (orca_ctypes.tsv):
    int, unsigned int, short       -> Integer        char *, function pointers -> Ptr
    long, unsigned long            -> LongInt        char **                   -> Handle
    unsigned char                  -> Byte           String(n)                 -> String[n]
    struct X (recorded)            -> X = record ... end
    struct X * / ** (recorded X)   -> ^X / ^<X's pointer name>
    struct X * / ** (layout not recorded)   -> Ptr / Handle
    Pascal's own names (boolean, integer, byte, nil, true, false) are not redeclared, and
    names differing only in case (Boolean/boolean/BOOLEAN) are declared once.

Usage:  python tools/gen_orca_p.py [--out DIR]      (default DIR: apps/pciigs/include/orca)
"""
import os
import re
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)
sys.path.insert(0, HERE)
import gen_orca_c as oc  # noqa: E402
import gen_pascal_iface as gp  # noqa: E402
import gen_tbox_equates  # noqa: E402
import gen_records  # noqa: E402

OUTDIR = os.path.join(ROOT, "apps", "pciigs", "include", "orca")

# ORCA/C header name -> MPW Pascal unit name, where they differ.
PASCAL_NAME = {"Event": "Events", "Control": "Controls", "Window": "Windows", "Menu": "Menus",
               "Dialog": "Dialogs", "Font": "Fonts", "List": "Lists"}
# Pascal's own identifiers: never redeclared by an interface unit.
BUILTIN = {"boolean", "integer", "longint", "char", "real", "string", "nil", "true", "false", "text"}
SCALAR_P = {"int": "Integer", "unsigned int": "Integer", "short": "Integer", "long": "LongInt",
            "unsigned long": "LongInt", "unsigned char": "Byte", "char": "Char", "signed char": "-128..127"}
VARIANTS = os.path.join(ROOT, "data", "orca_variants.tsv")
# sigdb records (gen_records.parse) that are C library types, not interface records.
REC_SKIP = oc.REC_SKIP


RECORD_CALLS = os.path.join(ROOT, "data", "orca_record_calls.tsv")
PASCAL_LIB = os.path.join(ROOT, "data", "orca_pascal_lib.tsv")


def load_pascal_lib():
    """unit -> [(name, declaration)] from orca_pascal_lib.tsv (ledger P-sane-dec): MPW unit
    routines that are library code, declared in the interface and defined by the runtime."""
    out = {}
    for line in open(PASCAL_LIB, encoding="utf-8"):
        if not line.strip() or line.startswith("#"):
            continue
        unit, decl = line.rstrip("\n").split("\t")[:2]
        name = re.match(r"\s*(?:Procedure|Function)\s+(\w+)", decl, re.I).group(1)
        out.setdefault(unit, []).append((name, decl))
    return out


def load_record_calls():
    """unit -> [{name, toolset, func, params, result}] from orca_record_calls.tsv (ledger
    PC-tool-rec): toolbox calls whose result is a record of more than two words."""
    out = {}
    for line in open(RECORD_CALLS, encoding="utf-8"):
        if not line.strip() or line.startswith("#"):
            continue
        unit, name, ts, func, params, result = line.rstrip("\n").split("\t")[:6]
        out.setdefault(unit, []).append({"name": name, "toolset": ts, "func": func,
                                         "params": params, "result": result})
    return out


def load_variants():
    """record -> {arm: [(field, type)]} from orca_variants.tsv."""
    out = {}
    for line in open(VARIANTS, encoding="utf-8"):
        if line.startswith("#") or not line.strip():
            continue
        rec, arm, field, ftype = line.rstrip("\n").split("\t")[:4]
        out.setdefault(rec, {}).setdefault(int(arm), []).append((field, ftype))
    return out


def pname(header):
    return PASCAL_NAME.get(header, header)


class Translator:
    def __init__(self, ctypes, records):
        self.flat = {n: d for rows in ctypes.values() for n, k, d, _ in rows if k == "typedef"}
        self.recorded = {r for recs in records.values() for r, _, _ in recs}
        # struct X * -> the first name the table gives that declarator (CtlRecPtr for struct CtlRec *)
        self.ptr_name = {}
        for rows in ctypes.values():
            for n, k, d, _ in rows:
                if k == "typedef" and d.replace(" ", "") .endswith("*%s") and d.startswith("struct ") \
                        and d.count("*") == 1:
                    self.ptr_name.setdefault(d.split()[1], n)

    def type_of(self, ctype):
        """Pascal type expression for a C field/typedef type (no %s)."""
        t = ctype.strip()
        m = re.fullmatch(r"(.+)\[(\d+)\]", t)
        if m:
            base, n = m.group(1).strip(), int(m.group(2))
            elem = "Char" if base == "char" else self.type_of(base)
            return f"packed array[1..{n}] of {elem}"
        if t in SCALAR_P:
            return SCALAR_P[t]
        if t in ("void *",):
            return "Ptr"
        return t

    def typedef(self, name, defn):
        """Pascal right-hand side for typedef NAME = DEFN, or None when Pascal has no use for it."""
        d = defn.replace("%s", "").strip()
        if "(*" in defn:
            return "Ptr"
        if d.startswith("String("):
            return f"String[{d[len('String('):d.index(')')]}]"
        m = re.fullmatch(r"(.+?)\s*\[(\d+)\]", d)
        if m:   # ledger P-iface-types: an array typedef (QuickDraw Pattern = unsigned char[32])
            return self.type_of(f"{m.group(1)}[{m.group(2)}]")
        if d in ("unsigned char", "signed char"):
            return "0..255" if d == "unsigned char" else "-128..127"   # Byte, SignedByte: subranges
        if d in SCALAR_P:
            return SCALAR_P[d]
        if d == "char *":
            return "^Byte"
        if d == "char **":
            return "^Ptr"
        m = re.fullmatch(r"struct (\w+)\s*(\**)", d)
        if m:
            tag, stars = m.group(1), len(m.group(2))
            if stars == 0:
                return "record" if tag in self.recorded else None
            if tag not in self.recorded:
                return "Ptr" if stars == 1 else "Handle"
            if stars == 1:
                return f"^{tag}"
            p = self.ptr_name.get(tag)
            return f"^{p}" if p and p != name else None
        m = re.fullmatch(r"(\w+)\s*(\*+)", d)
        if m:
            base, stars = m.group(1), len(m.group(2))
            base = SCALAR_P.get(base, base)          # int * -> ^Integer
            if stars == 1:
                return f"^{base}"
            p = next((n for n, dd in self.flat.items() if dd.replace(" ", "") == f"{base}*%s"), None)
            return f"^{p}" if p else "Handle"
        return d if d in self.flat else None


def build():
    ctypes = oc.load_ctypes()
    records = oc.load_records()
    tr = Translator(ctypes, records)
    equates = gen_tbox_equates.load_equates()
    ts_map = gen_tbox_equates.load_toolsets()
    calls, gsos_calls = gp.load_calls()
    record_calls = load_record_calls()
    pascal_lib = load_pascal_lib()
    header_of = {n: h for h, rows in ctypes.items() for n, _, _, _ in rows}
    header_of.update({r: h for h, recs in records.items() for r, _, _ in recs})
    files = {}
    declared = set()   # lower-case names any unit declared (Pascal is case-insensitive)

    def deps(header):
        need = set(oc.REQUIRES.get(header, []))
        for _r, _s, fields in records.get(header, []):
            for _f, ft in fields:
                h = header_of.get(ft.split("[")[0].strip())
                if h:
                    need.add(h)
        for n, k, d, _ in ctypes.get(header, []):
            for word in re.findall(r"[A-Za-z_]\w*", d.replace("%s", "")):
                h = header_of.get(word)
                if h:
                    need.add(h)
        need |= sig_need.get(header, set())
        return sorted(pname(h) for h in need - {header, "Types"})

    variants = load_variants()
    rec_size = {r: s for recs in records.values() for r, s, _ in recs}
    ctypes_flat = {n: d for rows in ctypes.values() for n, k, d, _ in rows if k == "typedef"}

    # The sigdb_gen.h records (gen_records.parse, as <OrcaRecords.h>).  A field keeps its recorded type
    # when the interface declares it at the recorded width (OpenRecGS.pathname: GSString255Ptr), and the
    # record then lives in the latest unit, in emission order, that declares such a type, which uses the
    # others: as MPW's GSOS unit holds OpenRecGS.  A record with no such field is in Types.  Otherwise a
    # 4-byte pointer or handle field is Ptr, else Byte / Integer / LongInt by width, or bytes.  A field of
    # unknown width, or overlapping one already laid out, is left to padding, so every offset and the
    # size stay the recorded ones.  A record that orca_records.tsv or a type name covers is not repeated.
    order = ["Types"] + [h for h, _ in oc.MANAGERS]
    rank = {h: i for i, h in enumerate(order)}
    covered = {n.lower() for n in ctypes_flat} | {r.lower() for r in rec_size}
    sig_home, sig_need = {}, {}
    for rname, size, sfields in gen_records.parse():
        if not sfields or rname in REC_SKIP or rname.lower() in covered:
            continue
        body, end, seen, need = [], 0, set(), set()
        for t, fn, off, w in sorted(sfields, key=lambda f: f[2]):
            if not w or off < end or not re.fullmatch(r"[A-Za-z_]\w*", fn) or fn.lower() in seen:
                continue
            if off > end:
                body.append(f"      _pad{end}: packed array[1..{off - end}] of Byte;")
            seen.add(fn.lower())
            tt = t.strip()
            if tt in header_of and (tt in rec_size or tr.typedef(tt, ctypes_flat.get(tt, "")) is not None
                                    or tt.lower() in BUILTIN) \
                    and oc.width_of(tt, ctypes_flat, rec_size) == w:
                pt = tt
                need.add(header_of[tt])
            elif w == 4 and tt.endswith(("Ptr", "Hndl", "Handle", "ProcPtr")):
                pt = "Ptr"
            else:
                pt = {1: "Byte", 2: "Integer", 4: "LongInt"}.get(w, f"packed array[1..{w}] of Byte")
            body.append(f"      {fn + '_' if fn.lower() in gp.RESERVED else fn}: {pt};")
            end = off + w
        if size > end:
            body.append(f"      _pad{end}: packed array[1..{size - end}] of Byte;")
        if body:
            home = max(need, key=lambda h: rank.get(h, 0), default="Types")
            sig_home.setdefault(home, []).append((rname, size, body))
            sig_need.setdefault(home, set()).update(need)

    def sigdb_section(header):
        L = []
        for rname, size, body in sig_home.get(header, []):
            if rname.lower() in declared:
                continue
            declared.add(rname.lower())
            L += [f"   {rname} = packed record   {{ sigdb_gen.h }}"] + body + [f"   end;   {{ {size} bytes }}"]
        return (["Type"] + L + [""]) if L else []

    def record_body(name, size, fields, c):
        """`NAME = packed record ... end;` with the variant arms of orca_variants.tsv.  PACKED: a Byte
        field is one byte (pciigs PC-packed), as the facts record it."""
        def flist(fs, ind):
            return [f"{ind}{fn}: {tr.type_of(ft)};" for fn, ft in fs]
        arms = variants.get(name, {})
        for arm, fs in arms.items():
            w = sum(oc.width_of(ft, ctypes_flat, rec_size) for _, ft in fs)
            if size and w > size:
                raise SystemExit(f"gen_orca_p: {name} arm {arm} is {w} bytes, the record {size}")
        out = [f"   {name} = packed record{c}"]
        if not arms:
            out += flist(fields, "      ")
        else:
            out.append("      case integer of")
            for arm in [0] + sorted(arms):
                fs = fields if arm == 0 else arms[arm]
                body = " ".join(f"{fn}: {tr.type_of(ft)};" for fn, ft in fs).rstrip(";")
                out.append(f"      {arm}: ({body});")
        out.append(f"   end;   {{ {size} bytes }}" if size else "   end;   { leading fields only }")
        return out

    def order_records(recs_out):
        # A record whose field is another record of this section comes after it: Pascal
        # sizes a field when it parses it (Rect's topLeft/botRight are Points).  Stable.
        names = {n.lower(): n for n, _ in recs_out}
        body = {n: lines for n, lines in recs_out}
        deps = {n: {names[w.lower()] for ln in lines[1:] for w in re.findall(r"[A-Za-z_]\w*", ln)
                    if w.lower() in names and names[w.lower()] != n} for n, lines in recs_out}
        done, out = set(), []

        def visit(n, stack=()):
            if n in done or n in stack:
                return
            for d in sorted(deps[n], key=[m for m, _ in recs_out].index):
                visit(d, stack + (n,))
            done.add(n)
            out.extend(body[n])
        for n, _ in recs_out:
            visit(n)
        return out

    def type_section(header):
        # Pascal: a field's type must be declared before its record, while `^T` may name a T
        # declared later in the section.  So: plain aliases, then pointer types, then records.
        alias, ptrs, named, recs_out = [], [], [], []
        rows = ctypes.get(header, [])
        recs = {r: (s, f) for r, s, f in records.get(header, [])}
        for name, kind, defn, note in rows:
            if kind != "typedef" or name.lower() in BUILTIN or name.lower() in declared:
                continue
            rhs = tr.typedef(name, defn)
            if rhs is None:
                continue
            declared.add(name.lower())
            c = f"   {{ {note} }}" if note else ""
            if rhs == "record":
                size, fields = recs[name]
                recs_out.append((name, record_body(name, size, fields, c)))
            elif rhs.startswith("^"):
                ptrs.append(f"   {name} = {rhs};{c}")
            elif re.fullmatch(r"[A-Za-z_]\w*", rhs) and rhs.lower() not in BUILTIN \
                    and rhs not in SCALAR_P.values():
                named.append(f"   {name} = {rhs};{c}")     # names a type: after the pointers
            else:
                alias.append(f"   {name} = {rhs};{c}")
        L = alias + ptrs + named + order_records(recs_out)
        return (["Type"] + L + [""]) if L else []

    def var_section(header):
        L = [f"   {n}: {tr.type_of(d)};" for n, k, d, _ in ctypes.get(header, []) if k == "extern"]
        return (["Var"] + L + [""]) if L else []

    def define_consts(header):
        L = []
        for n, k, d, _ in ctypes.get(header, []):
            if k == "define" and n.lower() not in BUILTIN and n.lower() not in declared:
                declared.add(n.lower())
                v = d.rstrip("L")
                L.append(f"   {n} = {gp.pas_value(v)};")
        return (["Const"] + L + [""]) if L else []

    banner = ["{{ " + "=" * 68,
              "   {unit} -- owned ORCA / MPW IIGS syntax compatible Pascal unit: {what}.",
              "",
              "   GENERATED by tools/gen_orca_p.py from the facts tools/gen_orca_c.py",
              "   reads (data/orca_ctypes.tsv, orca_records.tsv, sigdb.tsv, equates.tsv).",
              "   DO NOT HAND-EDIT -- regenerate.  Names, values, widths and layouts are",
              "   interface FACTS; no vendor text is reproduced.",
              "   " + "=" * 68 + " }}", ""]

    def unit(name, what, uses, body):
        L = [f"Unit {name};", ""] + [b.format(unit=name, what=what) for b in banner]
        L += ["Interface", ""]
        if uses:
            L += [f"Uses {', '.join(uses)};", ""]
        L += body + ["Implementation", "", "End.", ""]
        return L

    files["Types.p"] = unit("Types", "base types and globals", [],
                            define_consts("Types") + type_section("Types") + sigdb_section("Types")
                            + var_section("Types"))
    for header, units in oc.MANAGERS:
        name = pname(header)
        body = define_consts(header) + type_section(header) + sigdb_section(header)
        for u in units:
            rows = sorted(set(equates.get(u, [])), key=lambda r: r[0])
            emitted = set(declared)
            cl, _n, _s = gp.const_lines(rows, emitted)
            body += cl
            declared.update(emitted)
            ts = ts_map.get(u)
            if u == "GSOS":
                rows_, tsn = sorted(gsos_calls, key=lambda r: r["callnum"]), None
            elif ts and ts != "0x00":
                rows_, tsn = sorted(calls.get(ts.lower(), []), key=lambda r: r["callnum"]), int(ts, 16)
            else:
                rows_, tsn = [], None
            for r in rows_:
                # sigdb spells some calls two ways (GetROMFont, GetRomFont); Pascal names are
                # case-insensitive, so the first spelling is declared.
                x = None if r["name"].lower() in declared else gp.routine_line(r, tsn)
                if x:
                    declared.add(r["name"].lower())
                    body.append(x)
            # Ledger PC-tool-rec: calls whose result is a record of more than two words.
            for rc in record_calls.get(u, []):
                if rc["name"].lower() in declared:
                    continue
                ps = [gp.PARAM.get(k, "longint") for k in rc["params"].split(",") if k]
                plist = "(" + "; ".join(f"p{i+1}: UNIV {t}" for i, t in enumerate(ps)) + ")" if ps else ""
                body.append(f"Function {rc['name']}{plist}: {rc['result']}; "
                            f"TOOL (${int(rc['func'], 16):02X}, ${int(rc['toolset'], 16):02X});")
                declared.add(rc["name"].lower())
            # Ledger P-sane-dec: library routines the unit declares (the runtime defines them).
            for name_, decl in pascal_lib.get(u, []):
                if name_.lower() not in declared:
                    body.append(decl)
                    declared.add(name_.lower())
        body.append("")
        files[name + ".p"] = unit(name, ", ".join(units) or "ProDOS 16 types", ["Types"] + deps(header), body)
    return files


def main():
    files = build()
    outdir = sys.argv[sys.argv.index("--out") + 1] if "--out" in sys.argv else OUTDIR
    os.makedirs(outdir, exist_ok=True)
    for fname, lines in sorted(files.items()):
        with open(os.path.join(outdir, fname), "w", encoding="utf-8", newline="\n") as f:
            f.write("\n".join(lines))
    print(f"wrote {len(files)} units -> {outdir}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
