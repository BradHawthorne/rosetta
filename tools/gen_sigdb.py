#!/usr/bin/env python3
# gen_sigdb.py -- Authoritative IIgs toolbox / GS-OS signature DB generator (C-SIGDB).
#
# OFFLINE MAINTENANCE SCRIPT.  Not part of any build or test of the shipped
# tables: data/sigdb.tsv and apps/asmiigs/include/sigdb_gen.h are checked in and
# hand-curated after generation (DOC-14 banner, the FILE struct removed).  Use this
# to regenerate candidate tables from a header set you hold and diff them against
# the checked-in files; do not overwrite those blindly.
#
# usage: gen_sigdb.py HEADERS_DIR [--tsv OUT.tsv] [--header OUT.h]
#   HEADERS_DIR  a directory of ORCA/C ORCACDefs-style *.h headers.  Rosetta v3
#                does not vendor them; pass wherever your copy lives.
#   --tsv / --header default to sigdb.tsv / sigdb_gen.h in the current directory.
#
# Restored from rosetta (v1, cidar-methodology 0a95a860) for v3, 2026-12-15.
#
# It parses the headers and extracts:
#   (a) toolbox call decls:   extern pascal <RET> <Name>(<args>) inline(0xFFTT,dispatcher);
#       -> {name, callnum=0xFFTT, toolset=FFTT&0xFF, func=FFTT>>8, ret, params[]}
#   (b) GS/OS class-1 macros: #define <Name>GS(arg) PDosInt(0x20NN,arg)
#       -> {name, callnum=0x20NN, class=1, dispatcher=$E100A8}
#   (c) struct typedefs:      typedef struct Name { <type> field; ... } Name, *NamePtr;
#       -> {name, fields[{type,name,offset,width}], size}
#   (d) constants:            #define NAME 0xVAL  (or decimal)
#       -> {name, value}
#
# Robust to: classic-Mac CR line endings already normalized to LF at vendor time;
# block-comment-wrapped /* ... extern pascal ... */ decls (SKIPPED); multi-line decls
# whose inline(...) lands on a later physical line (we parse a comment-stripped stream).
#
# Emits:
#   sigdb.tsv      -- one TSV row per toolbox+GSOS call (data/sigdb.tsv's format)
#   sigdb_gen.h    -- static const C tables (tools, gsos, structs, consts)
#
# Read-only over the headers.  Emits interface facts only (names, numbers,
# offsets, widths); scripts/check_sigdb_no_vendor_text.py can check the header.

import argparse, os, re, sys, json

DEFS_DIR = None   # set from the command line in main()
TSV_OUT = "sigdb.tsv"
HDR_OUT = "sigdb_gen.h"

# ---- C-type -> ABI kind / pha-result-word width -----------------------------
# Width in *bytes* of the value on the toolbox/Pascal stack (pha result space).
# Word/Boolean = 2, Long/Pointer/Handle/LongWord = 4, void = 0.
KIND_MAP = {
    "void":      ("VOID", 0),
    "Boolean":   ("BOOL2", 2),
    "Byte":      ("W2", 2),      # promoted to a word on the stack
    "char":      ("W2", 2),
    "int":       ("W2", 2),
    "short":     ("W2", 2),
    "unsigned":  ("W2", 2),
    "Word":      ("W2", 2),
    "Integer":   ("W2", 2),
    "Long":      ("L4", 4),
    "LongWord":  ("L4", 4),
    "long":      ("L4", 4),
    "Fixed":     ("L4", 4),
    "Frac":      ("L4", 4),
    "FixedFrac": ("L4", 4),
    "extended":  ("L4", 4),  # SANE returns are not stack-passed simply; coarse default
}

def kind_of(ctype):
    """Map a (possibly pointer/typedef) C return/param type to (kind, width_bytes)."""
    t = ctype.strip()
    if not t:
        return ("VOID", 0)
    if "*" in t or t.endswith("Ptr") or t.endswith("Handle") or t == "Pointer" or t == "Ref":
        return ("PTR4", 4)
    base = t.split()[-1] if " " in t else t
    if base in KIND_MAP:
        return KIND_MAP[base]
    # Unknown typedef returned by value => almost always a record/handle/word.
    # Records returned by value use the out-pointer ABI (toolglue.aii) -> 4 bytes ptr.
    return ("REC4", 4)

# ---- struct field width (for typedef struct layout) -------------------------
#
# BUG FIX 2026-07-22: this lookup was case-SENSITIVE, so "Word" resolved to 2
# but the equally common lowercase "word" fell through to 0 -- and a 0-width
# field leaves every LATER field in that record at a wrong offset.  255 of 767
# fields (33%), across 66 of 146 structs (45%), were affected.
#
# Caught by cross-checking the generated OpenRecGS layout against Apple's own
# System 6.0.1 source (GS.OS/Loader/Loader.Equates, "openParms" record): the two
# 8-byte TimeRec fields came out 0-wide, collapsing createDateTime, modDateTime
# and optionList onto the same offset (+22).
#
# Widths are ABI facts, so getting them wrong produces code that compiles
# cleanly and misbehaves only on hardware.
SIZED = {
    "byte": 1, "char": 1, "signedbyte": 1,
    "boolean": 2, "word": 2, "integer": 2, "int": 2, "short": 2,
    "unsigned": 2,
    "long": 4, "longword": 4, "pointer": 4, "ptr": 4, "handle": 4,
    "fixed": 4, "frac": 4, "ref": 4, "procptr": 4,
    "rect": 8, "point": 4,
    # Named record types whose size is a documented interface fact.
    "timerec": 8,
    # gsos.h spells DirEntryRecGS's eof "Longint" (2026-12-16, ROS-2): it was
    # 0 wide, so blockCount..resourceBlocks sat 4 bytes low.
    "longint": 4,
    # quickdraw.h declares no GrafPort struct, only "#define portSize 0xAA"
    # (Size of GrafPort); WindRec embeds one by value.
    "grafport": 0xAA,
}

UNKNOWN_FIELD_TYPES = {}   # type -> count, reported by main()


def field_width(ctype, known=None):
    t = ctype.strip()
    # Pointer/handle shapes are 4 bytes regardless of the pointee.
    if "*" in t or t.lower().endswith(("ptr", "handle", "hndl")):
        return 4
    base = (t.split()[-1] if " " in t else t).lower()
    if base in SIZED:
        return SIZED[base]
    # A record embedded by value (GrafPort in WindRec, GSString255 in
    # ResultBuf255, EnvelopeRec in InstrumentRec) takes the size of that
    # record once every one of its own fields is known (2026-12-16, ROS-2).
    if known and base in known:
        return known[base]
    UNKNOWN_FIELD_TYPES[t] = UNKNOWN_FIELD_TYPES.get(t, 0) + 1
    return 0  # unknown / nested struct -- offsets after this are best-effort

# ---- comment stripping ------------------------------------------------------
def strip_block_comments(text):
    """Remove /* ... */ (incl. multi-line). This DROPS commented-out decls, exactly
    the desired SKIP behavior for /* extern pascal ... */ blocks."""
    return re.sub(r"/\*.*?\*/", " ", text, flags=re.DOTALL)

def strip_line_comments(text):
    return re.sub(r"//[^\n]*", " ", text)

# ---- parsers ----------------------------------------------------------------
INLINE_RE = re.compile(
    r"extern\s+pascal\s+(?P<ret>[A-Za-z_][\w ]*?[\w*])\s+"
    r"(?P<name>[A-Za-z_]\w*)\s*"
    r"\((?P<args>[^)]*)\)\s*"
    r"inline\s*\(\s*0x(?P<num>[0-9A-Fa-f]{1,4})\s*,\s*dispatcher\s*\)",
    re.DOTALL)

GS_RE = re.compile(
    r"#define\s+(?P<name>\w+GS)\s*\([^)]*\)\s*PDosInt\s*\(\s*0x(?P<num>[0-9A-Fa-f]{3,4})")

DEFINE_RE = re.compile(
    r"#define\s+(?P<name>[A-Za-z_]\w*)\s+(?P<val>0x[0-9A-Fa-f]+|-?\d+)\s*(?:/|$|\n)")

STRUCT_RE = re.compile(
    r"typedef\s+struct\s+(?P<tag>\w+)?\s*\{(?P<body>[^{}]*)\}\s*(?P<names>[^;]+);",
    re.DOTALL)

def parse_args(argstr):
    a = argstr.strip()
    if a == "" or a.lower() == "void":
        return []
    out = []
    for part in a.split(","):
        part = part.strip()
        if not part:
            continue
        # drop the parameter name if present; keep the type
        # e.g. "Pointer theText" -> "Pointer" ; "Word" -> "Word"
        m = re.match(r"^(.*?)([A-Za-z_]\w*)?$", part)
        toks = part.split()
        if len(toks) == 1:
            ctype = toks[0]
        else:
            # if last token looks like an identifier (a name), strip it unless it's a type word
            if re.match(r"^[A-Za-z_]\w*$", toks[-1]) and toks[-1] not in KIND_MAP:
                ctype = " ".join(toks[:-1])
            else:
                ctype = part
        ctype = ctype.replace(" *", "*").strip()
        out.append(ctype)
    return out

def parse_struct_fields(body, known=None):
    fields = []
    offset = 0
    for raw in body.split(";"):
        decl = raw.strip()
        if not decl:
            continue
        decl = re.sub(r"\s+", " ", decl)
        toks = decl.split()
        if len(toks) < 2:
            continue
        # Ledger DOC-14: a multi-declarator line ("unsigned char *_ptr, *_base;")
        # is one field per declarator, all of the base type.  Unsplit, the
        # TYPE column took the rest of the line and fields were lost.
        m = re.match(r"^(.*?)([*\s]*[A-Za-z_]\w*\s*(?:\[\d+\])?)((?:\s*,\s*[*\s]*[A-Za-z_]\w*\s*(?:\[\d+\])?)*)$", decl)
        if not m or not m.group(1).strip():
            continue
        base = m.group(1).strip()
        declarators = [m.group(2)] + [d for d in m.group(3).split(",") if d.strip()]
        for d in declarators:
            d = d.strip()
            stars = len(d) - len(d.lstrip("* "))
            ptr = "*" in d[:stars]
            name = d.lstrip("* ").strip()
            # array? e.g. "Byte name[32]"
            arr = re.search(r"\[(\d+)\]", name)
            fname = re.sub(r"\s*\[\d+\]", "", name)
            ctype = base + ("*" if ptr else "")
            w = field_width(ctype, known)
            if arr:
                w = w * int(arr.group(1)) if w else 0
            fields.append({"type": ctype, "name": fname, "offset": offset, "width": w})
            offset += w
    return fields, offset

def main(argv=None):
    global DEFS_DIR, TSV_OUT, HDR_OUT
    ap = argparse.ArgumentParser(
        description="Regenerate candidate sigdb tables from ORCACDefs-style headers (offline).")
    ap.add_argument("headers_dir", help="directory holding the *.h headers")
    ap.add_argument("--tsv", default="sigdb.tsv", help="TSV output (default ./sigdb.tsv)")
    ap.add_argument("--header", default="sigdb_gen.h", help="C header output (default ./sigdb_gen.h)")
    args = ap.parse_args(argv)
    DEFS_DIR, TSV_OUT, HDR_OUT = args.headers_dir, args.tsv, args.header
    if not os.path.isdir(DEFS_DIR):
        print("ERROR: headers directory not found: %s" % DEFS_DIR, file=sys.stderr)
        return 2

    tools = []      # toolbox inline calls
    gsoscalls = []  # GS/OS class-1
    structs = []
    consts = []
    seen_tool = {}
    seen_gsos = set()
    seen_const = set()
    seen_struct = set()

    files = sorted(f for f in os.listdir(DEFS_DIR) if f.lower().endswith(".h"))
    for fn in files:
        path = os.path.join(DEFS_DIR, fn)
        with open(path, "r", encoding="latin-1") as fh:
            raw = fh.read()
        text = strip_line_comments(strip_block_comments(raw))

        # (a) toolbox calls
        for m in INLINE_RE.finditer(text):
            name = m.group("name")
            num = int(m.group("num"), 16)
            toolset = num & 0xFF
            func = (num >> 8) & 0xFF
            retkind, retw = kind_of(m.group("ret"))
            params = parse_args(m.group("args"))
            pkinds = [kind_of(p)[0] for p in params]
            if name in seen_tool:
                continue  # first definition wins (headers don't redefine, but be safe)
            seen_tool[name] = num
            tools.append({
                "name": name, "callnum": num, "toolset": toolset, "func": func,
                "ret": retkind, "ret_ctype": m.group("ret").strip(),
                "params": params, "param_kinds": pkinds, "file": fn,
            })

        # (b) GS/OS class-1
        for m in GS_RE.finditer(text):
            name = m.group("name")
            num = int(m.group("num"), 16)
            if name in seen_gsos:
                continue
            seen_gsos.add(name)
            gsoscalls.append({
                "name": name, "callnum": num, "class": 1,
                "dispatcher": "E100A8", "file": fn,
            })

        # (c) struct typedefs
        for m in STRUCT_RE.finditer(text):
            names = m.group("names")
            # primary name = first non-pointer typedef name
            primary = None
            for n in names.split(","):
                n = n.strip()
                if n and not n.startswith("*"):
                    primary = n
                    break
            if not primary:
                primary = (m.group("tag") or "").strip()
            if not primary or primary in seen_struct:
                continue
            seen_struct.add(primary)
            aliases = [n.strip() for n in names.split(",")
                       if n.strip() and not n.strip().startswith("*")]
            structs.append({"name": primary, "body": m.group("body"),
                            "aliases": aliases or [primary], "file": fn})

        # (d) #define constants
        for m in DEFINE_RE.finditer(text):
            name = m.group("name")
            if name in seen_const:
                continue
            val = m.group("val")
            try:
                ival = int(val, 0)
            except ValueError:
                continue
            seen_const.add(name)
            consts.append({"name": name, "value": ival, "file": fn})

    # Lay out the records.  A record whose every field has a width gives its
    # size to records that embed it by value; repeat until nothing changes.
    known = {}
    for _pass in range(16):
        UNKNOWN_FIELD_TYPES.clear()
        changed = False
        for st in structs:
            fields, size = parse_struct_fields(st["body"], known)
            st["fields"], st["size"] = fields, size
            if fields and all(f["width"] for f in fields):
                for a in st["aliases"]:
                    if known.get(a.lower()) != size:
                        known[a.lower()] = size
                        changed = True
        if not changed:
            break

    tools.sort(key=lambda t: (t["toolset"], t["func"], t["name"]))
    gsoscalls.sort(key=lambda g: (g["callnum"], g["name"]))
    structs.sort(key=lambda s: s["name"])
    consts.sort(key=lambda c: c["name"])

    emit_tsv(tools, gsoscalls)
    emit_header(tools, gsoscalls, structs, consts)

    summary = {
        "functions": len(tools),
        "gsoscalls": len(gsoscalls),
        "toolsets": len(set(t["toolset"] for t in tools)),
        "structs": len(structs),
        "consts": len(consts),
    }
    print(json.dumps(summary))
    return 0

def emit_tsv(tools, gsoscalls):
    os.makedirs(os.path.dirname(os.path.abspath(TSV_OUT)), exist_ok=True)
    with open(TSV_OUT, "w", encoding="utf-8", newline="\n") as f:
        f.write("# sigdb.tsv -- generated by tools/gen_sigdb.py from ORCACDefs-style headers\n")
        f.write("# kind\ttoolset\tfunc\tcallnum\tname\tret\tparams\n")
        for t in tools:
            f.write("TOOL\t0x%02X\t0x%02X\t0x%04X\t%s\t%s\t%s\n" % (
                t["toolset"], t["func"], t["callnum"], t["name"], t["ret"],
                ",".join(t["param_kinds"]) if t["param_kinds"] else "void"))
        for g in gsoscalls:
            f.write("GSOS\t0x21\t-\t0x%04X\t%s\tW2\tPTR4\n" % (g["callnum"], g["name"]))

def cident(s):
    return re.sub(r"\W", "_", s)

def emit_header(tools, gsoscalls, structs, consts):
    os.makedirs(os.path.dirname(os.path.abspath(HDR_OUT)), exist_ok=True)
    L = []
    L.append("/* sigdb_gen.h -- GENERATED by tools/gen_sigdb.py. DO NOT EDIT. */")
    L.append("/* Interface facts only: names, call numbers, offsets and widths. */")
    L.append("#ifndef SIGDB_GEN_H")
    L.append("#define SIGDB_GEN_H")
    L.append("")
    L.append("/* ABI kinds for return/param values on the toolbox/Pascal stack. */")
    L.append("typedef enum { SIG_VOID, SIG_W2, SIG_L4, SIG_PTR4, SIG_BOOL2, SIG_REC4 } sig_kind_t;")
    L.append("")
    L.append("typedef struct {")
    L.append("    const char *name;")
    L.append("    unsigned short callnum;   /* 0xFFTT */")
    L.append("    unsigned char  toolset;   /* callnum & 0xFF */")
    L.append("    unsigned char  func;      /* callnum >> 8   */")
    L.append("    sig_kind_t     ret;")
    L.append("    unsigned char  nparams;")
    L.append("    const sig_kind_t *params;")
    L.append("} sig_tool_t;")
    L.append("")
    L.append("typedef struct {")
    L.append("    const char *name;")
    L.append("    unsigned short callnum;   /* 0x20NN class-1 */")
    L.append("    unsigned long  dispatcher;/* 0xE100A8 */")
    L.append("} sig_gsos_t;")
    L.append("")
    L.append("typedef struct {")
    L.append("    const char *type;")
    L.append("    const char *name;")
    L.append("    unsigned short offset;")
    L.append("    unsigned short width;")
    L.append("} sig_field_t;")
    L.append("")
    L.append("typedef struct {")
    L.append("    const char *name;")
    L.append("    unsigned short size;")
    L.append("    unsigned char  nfields;")
    L.append("    const sig_field_t *fields;")
    L.append("} sig_struct_t;")
    L.append("")
    L.append("typedef struct {")
    L.append("    const char *name;")
    L.append("    long value;")
    L.append("} sig_const_t;")
    L.append("")
    # param arrays
    L.append("/* ===== SECTION: TOOLBOX CALLS (%d) ===== */" % len(tools))
    kmap = {"VOID":"SIG_VOID","W2":"SIG_W2","L4":"SIG_L4","PTR4":"SIG_PTR4",
            "BOOL2":"SIG_BOOL2","REC4":"SIG_REC4"}
    for i, t in enumerate(tools):
        if t["param_kinds"]:
            arr = ", ".join(kmap[k] for k in t["param_kinds"])
            L.append("static const sig_kind_t sig_tp_%d[] = { %s };" % (i, arr))
    L.append("")
    L.append("static const sig_tool_t sig_tools[] = {")
    for i, t in enumerate(tools):
        parr = ("sig_tp_%d" % i) if t["param_kinds"] else "0"
        L.append('    { "%s", 0x%04X, 0x%02X, 0x%02X, %s, %d, %s },' % (
            t["name"], t["callnum"], t["toolset"], t["func"],
            kmap[t["ret"]], len(t["param_kinds"]), parr))
    L.append("};")
    L.append("#define SIG_NTOOLS %d" % len(tools))
    L.append("")
    # gsos
    L.append("/* ===== SECTION: GS/OS CLASS-1 CALLS (%d) ===== */" % len(gsoscalls))
    L.append("static const sig_gsos_t sig_gsos[] = {")
    for g in gsoscalls:
        L.append('    { "%s", 0x%04X, 0xE100A8UL },' % (g["name"], g["callnum"]))
    L.append("};")
    L.append("#define SIG_NGSOS %d" % len(gsoscalls))
    L.append("")
    # structs
    L.append("/* ===== SECTION: STRUCT TYPEDEFS (%d) ===== */" % len(structs))
    for i, s in enumerate(structs):
        if s["fields"]:
            L.append("static const sig_field_t sig_sf_%d[] = {" % i)
            for fld in s["fields"]:
                ty = fld["type"].replace('"', "")
                L.append('    { "%s", "%s", %d, %d },' % (ty, fld["name"], fld["offset"], fld["width"]))
            L.append("};")
    L.append("static const sig_struct_t sig_structs[] = {")
    for i, s in enumerate(structs):
        farr = ("sig_sf_%d" % i) if s["fields"] else "0"
        L.append('    { "%s", %d, %d, %s },' % (s["name"], s["size"], len(s["fields"]), farr))
    L.append("};")
    L.append("#define SIG_NSTRUCTS %d" % len(structs))
    L.append("")
    # consts
    L.append("/* ===== SECTION: CONSTANTS (%d) ===== */" % len(consts))
    L.append("static const sig_const_t sig_consts[] = {")
    for c in consts:
        L.append('    { "%s", %dL },' % (c["name"], c["value"]))
    L.append("};")
    L.append("#define SIG_NCONSTS %d" % len(consts))
    L.append("")
    L.append("#endif /* SIGDB_GEN_H */")
    with open(HDR_OUT, "w", encoding="utf-8", newline="\n") as f:
        f.write("\n".join(L) + "\n")

if __name__ == "__main__":
    sys.exit(main())
