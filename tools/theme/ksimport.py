#!/usr/bin/env python3
"""
ksimport — read a classic-Mac resource fork (Kaleidoscope scheme, OS 8/9 theme, or any
resource file) and scaffold a Rosetta `.theme` from it.

What it extracts cleanly (documented, stable formats):
  * the resource INVENTORY (every type, count, bytes) — the "format map"
  * the scheme NAME + AUTHOR from 'vers'(1/2)  (carried into [provenance], never stripped)
  * COLOR TABLES — 'clut' palettes and the part-indexed window/control/dialog/alert color
    tables ('wctb' 'cctb' 'actb' 'dctb'); known part indices map to theme brush slots.

What it does NOT do (honestly): it does not rasterize the bitmap art ('PICT'/'ppat'/'cicn')
into a flat theme — those are recorded in the inventory as reference. A faithful import of a
bitmap Kaleidoscope scheme still needs hand-tuning; this gives a correct, provenance-tagged
starting point inheriting Platinum.

Input may be: an AppleDouble file (`._name` or unar's `name.rsrc`, magic 0x00051607),
or a raw resource fork. MIT (c) 2026 Brad Hawthorne <brad@aii.gs>.
"""
import struct

# ---- resource fork plumbing -------------------------------------------------

def _toml_str(s):
    """Make a resource-derived string safe to embed in a TOML basic string: drop control
    chars (the 'vers' long string can carry CR/LF/etc.), neutralize quotes/backslashes."""
    s = "".join(ch for ch in (s or "") if ch >= " " and ch != "\x7f")
    return s.replace("\\", "").replace('"', "'").strip()


def load_fork(path):
    """Return the raw resource-fork bytes from an AppleDouble file or a raw fork."""
    d = open(path, "rb").read()
    if d[:4] == b"\x00\x05\x16\x07":                       # AppleDouble
        n = struct.unpack(">H", d[24:26])[0]
        for i in range(n):
            eid, off, ln = struct.unpack(">III", d[26 + i * 12:38 + i * 12])
            if eid == 2:                                   # entry 2 = resource fork
                return d[off:off + ln]
        return b""
    return d                                               # assume raw fork


def parse_resources(rf):
    """Parse a resource fork -> {type_str: [(id, name, data), ...]}."""
    if len(rf) < 16:
        return {}
    do, mo, dl, ml = struct.unpack(">IIII", rf[:16])
    tlo, nlo = struct.unpack(">HH", rf[mo + 24:mo + 28])
    tl = mo + tlo
    nl = mo + nlo
    ntypes = struct.unpack(">h", rf[tl:tl + 2])[0] + 1
    out = {}
    for i in range(ntypes):
        off = tl + 2 + i * 8
        typ = rf[off:off + 4].decode("mac_roman", "replace")
        cnt = struct.unpack(">h", rf[off + 4:off + 6])[0] + 1
        rlo = struct.unpack(">H", rf[off + 6:off + 8])[0]
        items = []
        for j in range(cnt):
            r = tl + rlo + j * 12
            rid = struct.unpack(">h", rf[r:r + 2])[0]
            noff = struct.unpack(">h", rf[r + 2:r + 4])[0]
            doff = struct.unpack(">I", b"\x00" + rf[r + 5:r + 8])[0]
            name = ""
            if noff >= 0 and nl + noff < len(rf):
                ln = rf[nl + noff]
                name = rf[nl + noff + 1:nl + noff + 1 + ln].decode("mac_roman", "replace")
            sz = struct.unpack(">I", rf[do + doff:do + doff + 4])[0]
            data = rf[do + doff + 4:do + doff + 4 + sz]
            items.append((rid, name, data))
        out[typ] = items
    return out


# ---- color-table + vers decoders --------------------------------------------

def parse_color_table(data):
    """A classic Mac ColorTable (clut/wctb/cctb/actb/dctb) -> [(value, '#RRGGBB'), ...]."""
    if len(data) < 8:
        return []
    size = struct.unpack(">h", data[6:8])[0] + 1           # ctSize = count - 1
    out = []
    p = 8
    for _ in range(size):
        if p + 8 > len(data):
            break
        val, r, g, b = struct.unpack(">HHHH", data[p:p + 8])
        out.append((val, "#%02X%02X%02X" % (r >> 8, g >> 8, b >> 8)))
        p += 8
    return out


def parse_vers(data):
    """'vers' -> (short_version_string, long_string). The long string often holds author."""
    if len(data) < 8:
        return ("", "")
    p = 6
    sl = data[p]; short = data[p + 1:p + 1 + sl].decode("mac_roman", "replace"); p += 1 + sl
    long = ""
    if p < len(data):
        ll = data[p]; long = data[p + 1:p + 1 + ll].decode("mac_roman", "replace")
    return (short, long)


# Known part-index -> theme brush, for the part-indexed tables.  Window ('wctb'):
WCTB_MAP = {0: "content", 1: "documentWindowBackground", 2: "windowTitleActive",
            3: "titleBarActive", 4: "titleBarActive"}
COLOR_TABLE_TYPES = ("wctb", "cctb", "actb", "dctb")


# ---- the importer -----------------------------------------------------------

def import_scheme(path, name=None, assets_dir=None):
    """Returns (theme_toml_str, inventory_str, summary_dict).

    If assets_dir is given, rasterize the scheme's 'PICT' resources to PNGs there (via the
    vendored pictdecode) and reference them in an [assets] block — turning bitmap scheme art
    from inventory-only into usable assets.
    """
    rf = load_fork(path)
    res = parse_resources(rf)
    import os
    base = _toml_str(name or os.path.splitext(os.path.basename(path))[0]).strip()
    safe = base.lower().replace(" ", "-").replace("'", "").replace(".rsrc", "")

    # author / version from vers
    author = ""
    for t in ("vers",):
        for rid, _, data in res.get(t, []):
            s, l = parse_vers(data)
            if l and not author:
                author = _toml_str(l)
    # any STR/STR# that looks like a credit is left for the inventory (don't guess).

    # color tables -> brush overrides
    brushes = {}
    tables_found = []
    for typ in COLOR_TABLE_TYPES + ("clut",):
        for rid, rname, data in res.get(typ, []):
            ct = parse_color_table(data)
            if not ct:
                continue
            tables_found.append((typ, rid, rname, ct))
            if typ in COLOR_TABLE_TYPES:
                for val, hexc in ct:
                    slot = WCTB_MAP.get(val) if typ == "wctb" else None
                    if slot and slot not in brushes:
                        brushes[slot] = hexc

    # ---- rasterize bitmap art (PICT) -> PNG sidecars ----
    assets = []
    if assets_dir:
        try:
            import pictdecode
        except Exception:
            pictdecode = None
        if pictdecode is not None:
            assets_dir = os.path.join(assets_dir, safe + "_assets")
            os.makedirs(assets_dir, exist_ok=True)
            rel = os.path.basename(assets_dir)
            import scheme_format
            for typ, dec in (("PICT", pictdecode.to_image),
                             ("cicn", pictdecode.cicn_png),
                             ("ppat", pictdecode.ppat_png)):
                for rid, rname, data in res.get(typ, []):
                    try:
                        img = dec(data)
                    except Exception:
                        img = None
                    if img is not None and img.width and img.height:
                        fn = f"{typ}_{rid}.png"
                        img.save(os.path.join(assets_dir, fn))
                        # map every Kaleidoscope cicn to its widget role (full coverage, no dropping);
                        # unmapped art keeps a raw type+id key (inventory only).
                        role = scheme_format.KS_CICN_TO_ROLE.get(rid) if typ == "cicn" else None
                        key = scheme_format.ROLE_NAMES[role] if role else f"{typ.lower()}{rid}"
                        assets.append((key, f"{rel}/{fn}", img.size))

    # ---- build the .theme ----
    L = []
    L.append("# Imported by ksimport from a classic-Mac resource fork.")
    L.append("# Color-table-derived brushes are filled below; everything else inherits Platinum.")
    L.append("# Bitmap art (PICT/ppat/cicn) is NOT auto-converted — see the .inventory.txt and")
    L.append("# eyedrop from the source art if you want a pixel-faithful match.\n")
    L.append("[theme]")
    L.append(f'name = "{base}"')
    L.append(f'id = "{safe}"')
    L.append('inherits = "platinum"\n')
    L.append("[provenance]")
    L.append('origin  = "imported"')
    L.append(f'author  = "{author}"        # from \'vers\'; verify + never strip the original credit')
    L.append(f'source  = "{os.path.basename(path)} (classic-Mac resource fork)"')
    L.append('license = ""')
    L.append(f'note    = "ksimport scaffold; {len(tables_found)} color table(s) read, '
             f'{len(brushes)} brush(es) mapped."\n')
    if brushes:
        L.append("[colors.brush]")
        for k, v in brushes.items():
            L.append(f'{k:<24} = "{v}"')
        L.append("")
    if assets:
        L.append("[assets]")
        L.append("# rasterized from the scheme's PICT resources (reference art; tune/crop as needed)")
        for key, relpath, _ in assets:
            L.append(f'{key:<10} = "{relpath}"')
        L.append("")
    theme_toml = "\n".join(L)

    # ---- inventory report ----
    I = [f"resource inventory: {path}", f"  resource-fork bytes: {len(rf)}", ""]
    for typ in sorted(res, key=lambda t: -sum(len(d) for _, _, d in res[t])):
        items = res[typ]
        tot = sum(len(d) for _, _, d in items)
        names = ", ".join(n for _, n, _ in items if n)[:60]
        I.append(f"  {typ:<6} x{len(items):<4} {tot:>9} B   {names}")
    if tables_found:
        I.append("\ncolor tables read:")
        for typ, rid, rname, ct in tables_found:
            I.append(f"  {typ} {rid} {rname!r}: {len(ct)} entries")
            for val, hexc in ct[:16]:
                I.append(f"      [{val}] {hexc}")
            if len(ct) > 16:
                I.append(f"      ... (+{len(ct) - 16} more)")
    if assets:
        I.append(f"\nrasterized PICT art -> {len(assets)} PNG(s):")
        for key, relpath, size in assets:
            I.append(f"  {key}: {relpath}  {size[0]}x{size[1]}")
    inventory = "\n".join(I)

    import scheme_format as _sf
    nroles = sum(1 for k, _, _ in assets if k in _sf.ROLES)
    summary = {"id": safe, "name": base, "author": author, "types": len(res),
               "tables": len(tables_found), "brushes": len(brushes), "assets": len(assets),
               "roles": nroles}
    return theme_toml, inventory, summary


if __name__ == "__main__":
    import sys
    t, inv, s = import_scheme(sys.argv[1])
    print(inv)
    print("\n----- .theme -----\n")
    print(t)
    print("summary:", s)
