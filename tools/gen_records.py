#!/usr/bin/env python3
"""gen_records.py -- fourth arm: emit toolbox RECORD/STRUCT definitions.

  gen_tbox.py          sigdb        -> <iigs/tbox.h>       C prototypes
  gen_tbox_equates.py  equates      -> <iigs/equates/*.h>  C constants
  gen_orca_iface.py    both         -> E16.*/M16.*         ASM equates + macros
  gen_pascal_iface.py  both         -> <iigs/*.p>          Pascal units
  gen_records.py       sigdb_gen.h  -> records, 3 targets  <- this

Why
---
All three consumers gained calls and constants but still had no record layouts,
so any toolbox call taking a parameter block had to be fed a hand-built buffer
with hand-computed offsets.  sigdb_gen.h already carries 146 structs with typed,
offset-and-width-annotated fields; that data simply had no emitter.

No v2 dependency
----------------
Unlike the constant table, this needs no extraction pass: sigdb_gen.h is already
in v3 and manifest-flagged clean.  This tool reads it directly, so no vendored
copyrighted header is opened.

Attribution
-----------
sig_structs[] carries no unit field (same gap that blocked constants), so
records are NOT split per manager.  That is the right shape anyway -- record
types are global to the interface, not owned by one tool set -- so everything
lands in a single aggregate per consumer.

Layout fidelity
---------------
Field ORDER, OFFSET and WIDTH come from the fact table and are authoritative.
The vendor's semantic type name is preserved as an annotation, while the emitted
type is chosen by width so the ABI layout is exact:

    width 1 -> byte      width 2 -> word      width 4 -> long/pointer

Emitted layouts are asserted against the recorded struct size; mismatches are
reported rather than silently emitted.

Usage:
  python tools/gen_records.py            # write
  python tools/gen_records.py --dry-run  # report only
"""
import os, re, sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)
SRC = os.path.join(ROOT, "apps", "asmiigs", "include", "sigdb_gen.h")
TSV = os.path.join(ROOT, "data", "structs.tsv")
C_OUT = os.path.join(ROOT, "apps", "cciigs", "include", "iigs", "records.h")
P_OUT = os.path.join(ROOT, "apps", "pciigs", "include", "iigs", "IIgsRecords.p")
A_OUT = os.path.join(ROOT, "interfaces", "owned", "orca", "E16.Records")

C_TYPE = {1: "tbByte", 2: "tbWord", 4: "tbLong"}
P_TYPE = {1: "byte", 2: "integer", 4: "longint"}

PAS_RESERVED = {w.lower() for w in """
and array begin case const div do downto else end file for function goto if in
label mod nil not of or packed procedure program record repeat set then to type
until var while with unit interface implementation uses string
""".split()}
C_RESERVED = {"auto","break","case","char","const","continue","default","do",
              "double","else","enum","extern","float","for","goto","if","int",
              "long","register","return","short","signed","sizeof","static",
              "struct","switch","typedef","union","unsigned","void","volatile","while"}

FIELD_RE = re.compile(r'\{\s*"([^"]*)"\s*,\s*"([^"]*)"\s*,\s*(\d+)\s*,\s*(\d+)\s*\}')
STRUCT_RE = re.compile(r'\{\s*"([^"]+)"\s*,\s*(\d+)\s*,\s*(\d+)\s*,\s*(sig_sf_\d+)\s*\}')


def parse():
    src = open(SRC, encoding="utf-8", errors="replace").read()
    arrays = {}
    for m in re.finditer(r"static const sig_field_t (sig_sf_\d+)\[\]\s*=\s*\{(.*?)\n\};",
                         src, re.S):
        arrays[m.group(1)] = [(t, n, int(o), int(w))
                              for t, n, o, w in FIELD_RE.findall(m.group(2))]
    block = re.search(r"static const sig_struct_t sig_structs\[\]\s*=\s*\{(.*?)\n\};",
                      src, re.S)
    structs = []
    if block:
        for name, size, nf, ref in STRUCT_RE.findall(block.group(1)):
            structs.append((name, int(size), arrays.get(ref, [])))
    return sorted(structs, key=lambda s: s[0])


def safe(name, reserved, prefix="f_"):
    return prefix + name if name.lower() in reserved or not name else name


def c_records(structs, ctype, skip=(), typer=None, tagged=False):
    """The C typedef of each record, typed by width through CTYPE ({1: byte, 2: word,
    4: long} type names).  Shared by <iigs/records.h> (tb* names) and the ORCA/C
    interface headers (tools/gen_orca_c.py, ORCA names); each record is guarded by
    _IIGS_REC_<NAME>, so the two never define one record twice.  TYPER(type, width),
    when given, may name the C type for a field from its recorded semantic type
    (None keeps the width-chosen one); <iigs/records.h> passes none.  TAGGED gives
    each struct its record's name as a tag (`struct OpenRecGS`), as the ORCA/C
    interface does (LogonCDEV Dialog2.c declares `extern struct OpenRecGS myOpen`)."""
    C = []
    for name, size, fields in structs:
        if not fields or name in skip:
            continue
        C.append(f"/* {name} -- {size} bytes */")
        C.append(f"#ifndef _IIGS_REC_{name.upper()}")
        C.append(f"#define _IIGS_REC_{name.upper()}")
        C.append(f"typedef struct {name} {{" if tagged else "typedef struct {")
        emitted_end = 0
        for t, fn, o, w in fields:
            nm = safe(fn, C_RESERVED)
            named = typer(t, w) if typer and w else None
            if named:
                decl = f"{named:<8} {nm};"
            elif w in ctype:
                decl = f"{ctype[w]:<8} {nm};"
            elif w:
                # Non-scalar but known width (a nested record): a byte array
                # keeps the layout exact rather than widening or narrowing it.
                decl = f"{ctype[1]:<8} {nm}[{w}];"
            else:
                # Ledger CC-01, second half.  A width of 0 means the fact table
                # does not know this field's size.  This used to emit
                # `tbByte nm[1]`, which ADDS A PHANTOM BYTE -- and several
                # records carry two such fields at the SAME offset, which C
                # cannot express at all.  `ChangeVectorGSPB` is documented as 6
                # bytes and came out 14.
                #
                # Emit it as a comment: the field is recorded, and the RECORD's
                # size (an interface fact) stays authoritative.
                C.append(f"    /* {nm}: +{o}, width unknown -- not emitted */")
                continue
            C.append(f"    {decl:<38}/* +{o:<4} {w}b  {t} */")
            if o + w > emitted_end:
                emitted_end = o + w
        # Pad to the documented size so sizeof() equals the interface fact.
        if size > emitted_end:
            C.append(f"    {ctype[1]:<8} _pad[{size - emitted_end}];"
                     f"{'':<12}/* to the documented {size}-byte size */")
        C.append(f"}} {name};")
        C.append("#endif")
        C.append("")
    return C


def main():
    dry = "--dry-run" in sys.argv
    structs = parse()
    total_f = sum(len(f) for _, _, f in structs)

    # layout sanity: last field end vs recorded size
    bad = []
    for name, size, fields in structs:
        if fields:
            end = max(o + w for _, _, o, w in fields)
            if end > size:
                bad.append((name, size, end))

    print(f"structs parsed : {len(structs)}")
    print(f"fields         : {total_f}")
    print(f"layout warnings: {len(bad)}")
    for n, s, e in bad[:5]:
        print(f"  {n}: recorded size {s} < last field end {e}")

    # ---- fact table -----------------------------------------------------
    tsv = ["# structs.tsv -- Rosetta OWNED record-layout FACT TABLE.",
           "#",
           "# Normalized out of apps/asmiigs/include/sigdb_gen.h so the layout facts",
           "# live beside equates.tsv / sigdb.tsv / toolsets.tsv rather than only",
           "# inside a generated C header.",
           "#",
           "# Field order, offset and width are authoritative; 'type' is the vendor's",
           "# semantic name, preserved as annotation.",
           "#",
           "struct\tsize\tfield\ttype\toffset\twidth"]
    for name, size, fields in structs:
        for t, fn, o, w in fields:
            tsv.append(f"{name}\t{size}\t{fn}\t{t}\t{o}\t{w}")

    # ---- C --------------------------------------------------------------
    C = ["/* records.h -- OWNED IIgs toolbox record layouts.",
         " *",
         " * GENERATED by tools/gen_records.py from data/structs.tsv.",
         " * DO NOT HAND-EDIT -- regenerate.",
         " *",
         " * Field order, offset and width are interface FACTS.  The emitted type is",
         " * chosen by width so the ABI layout is exact; the vendor's semantic type",
         " * name is preserved in the trailing comment.  No vendor source text is",
         " * reproduced.",
         " */", "", "#ifndef _IIGS_RECORDS_H", "#define _IIGS_RECORDS_H", "",
         "#include <iigs/types.h>", ""]
    C += c_records(structs, C_TYPE)
    C += [f"#endif /* _IIGS_RECORDS_H */"]

    # ---- Pascal ---------------------------------------------------------
    P = ["Unit IIgsRecords;", "",
         "{ " + "=" * 68,
         "   IIgsRecords -- OWNED IIgs toolbox record layouts.",
         "",
         "   GENERATED by tools/gen_records.py from data/structs.tsv.",
         "   DO NOT HAND-EDIT -- regenerate.",
         "",
         "   Field order, offset and width are interface FACTS.  Emitted types are",
         "   chosen by width so the layout is exact; the vendor's semantic type name",
         "   is preserved as a trailing comment.  No vendor source text is reproduced.",
         "   " + "=" * 68 + " }", "",
         "Interface", "", "Uses IIgsTypes;", "", "Type"]
    for name, size, fields in structs:
        if not fields:
            continue
        P.append(f"   {{ {name} -- {size} bytes }}")
        P.append(f"   {name} = record")
        pas_end = 0
        for t, fn, o, w in fields:
            nm = safe(fn, PAS_RESERVED)
            if w in P_TYPE:
                ty = P_TYPE[w] + ";"
            elif w:
                ty = f"packed array[0..{w-1}] of byte;"
            else:
                # Ledger CC-01: same reasoning as the C emitter -- an unknown
                # width used to add a phantom byte and inflate the record.
                P.append(f"      {{ {nm}: +{o}, width unknown -- not emitted }}")
                continue
            P.append(f"      {nm:<28}: {ty:<34}{{ +{o} {w}b {t} }}")
            if o + w > pas_end:
                pas_end = o + w
        if size > pas_end:
            P.append(f"      {'_pad':<28}: packed array[0..{size - pas_end - 1}] of byte;"
                     f"  {{ to the documented {size}-byte size }}")
        P.append("   end;")
        P.append("")
    P += ["Implementation", "", "End."]

    # ---- ASM ------------------------------------------------------------
    A = ["; " + "=" * 73,
         ";  E16.Records  --  OWNED IIgs toolbox record field offsets.",
         ";",
         ";  GENERATED by tools/gen_records.py from data/structs.tsv",
         ";  (Rosetta owned fact table).  DO NOT HAND-EDIT -- regenerate.",
         ";",
         ";  One equate per field, named <Record>_<field>, valued at the field's",
         ";  byte offset within the record.  Offsets and widths are interface",
         ";  FACTS.  No vendor source text is reproduced.",
         "; " + "=" * 73, ""]
    for name, size, fields in structs:
        if not fields:
            continue
        A.append(f"; {name} -- {size} bytes")
        w_ = max((len(f"{name}_{fn}") for _, fn, _, _ in fields), default=8)
        for t, fn, o, w in fields:
            A.append(f"{name}_{fn:<{max(w_-len(name)-1,1)}} gequ ${o:04X}"
                     f"       ; {w}b {t}")
        A.append("")

    if dry:
        print("\n(dry run -- nothing written)")
        return 0

    for path, body in ((TSV, "\n".join(tsv)), (C_OUT, "\n".join(C)),
                       (P_OUT, "\n".join(P)), (A_OUT, "\n".join(A))):
        os.makedirs(os.path.dirname(path), exist_ok=True)
        with open(path, "w", encoding="utf-8", newline="\n") as f:
            f.write(body + "\n")
    print(f"\nwrote:\n  {TSV}\n  {C_OUT}\n  {P_OUT}\n  {A_OUT}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
