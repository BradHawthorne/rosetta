#!/usr/bin/env python3
"""
theme — the Rosetta theme tool CLI.

  theme validate <file.theme>          coverage check vs the widget catalog
  theme build    <file.theme> [-o D]   compile -> scheme bundle (.scheme.json) + preview PNG
  theme preview  [file.theme]          launch the GUI previewer
  theme import   --appearance NAME     scaffold a .theme from a reference theme (+ provenance)
  theme list                           list available themes

A scheme bundle is the artifact the card loads (via the SET_SCHEME path):
the canonical color array + baked-in metrics + fonts + provenance.

MIT (c) 2026 Brad Hawthorne <brad@aii.gs>.
"""
import os, sys, json, argparse, glob
import theme_format

HERE = os.path.dirname(os.path.abspath(__file__))
THEMES = os.path.join(HERE, "themes")

# What the renderer / card actually consume — the required coverage set.
REQ_BRUSH = ["documentWindowBackground", "titleBarActive", "content", "deco", "mercury", "mercuryBg"]
REQ_STATE = ["buttonFill", "buttonFrame", "buttonText"]
REQ_FONT = ["title", "label", "value"]
REQ_METRIC = ["titleBarHeight", "scrollBarWidth", "pushButtonHeight", "focusRectOutset", "defaultRingPen"]


def _has(d, *path):
    for k in path:
        if not isinstance(d, dict) or k not in d:
            return False
        d = d[k]
    return True


def cmd_validate(args):
    t = theme_format.load_theme(args.file)
    miss = []
    for k in REQ_BRUSH:
        if not _has(t.data, "colors", "brush", k): miss.append("brush." + k)
    for k in REQ_STATE:
        if not _has(t.data, "colors", "state", k): miss.append("state." + k)
    for k in REQ_FONT:
        if not _has(t.data, "fonts", k): miss.append("fonts." + k)
    for k in REQ_METRIC:
        if not _has(t.data, "metrics", k): miss.append("metrics." + k)
    total = len(REQ_BRUSH) + len(REQ_STATE) + len(REQ_FONT) + len(REQ_METRIC)
    prov = t.provenance()
    print(f"{t.name} ({t.id}): {total - len(miss)}/{total} required keys present "
          f"[inherits: {t.data.get('theme', {}).get('inherits', '—')}]")
    print(f"  provenance: origin={prov.get('origin', '?')} author={prov.get('author') or '—'} "
          f"source={prov.get('source', '—')}")
    if miss:
        print("  MISSING:", ", ".join(miss))
        return 1
    print("  OK — full coverage")
    return 0


def cmd_build(args):
    import renderer
    t = theme_format.load_theme(args.file)
    out = args.o or os.path.join(HERE, "build")
    os.makedirs(out, exist_ok=True)
    bundle = {
        "format": 1,
        "id": t.id,
        "name": t.name,
        "provenance": t.provenance(),
        "colors": renderer.SchemeRenderer._colors(t),   # canonical color order, 0xRRGGBB
        "metrics": t.data.get("metrics", {}),
        "fonts": t.data.get("fonts", {}),
    }
    bp = os.path.join(out, t.id + ".scheme.json")
    with open(bp, "w", encoding="utf-8") as f:
        json.dump(bundle, f, indent=2)
    # ...and the card-loadable PVSC v2 container (SET_SCHEME; see SCHEME_FORMAT.md).
    import scheme_format
    cols = bundle["colors"]
    mets = renderer.SchemeRenderer._metrics(t)
    fh = renderer.SchemeRenderer._fonts(t)
    pixmaps = _build_pixmaps(t)                       # role-keyed [assets] PNGs -> 'pxm ' resources
    blob = scheme_format.pack_scheme(cols, mets, fh, pixmaps, t.id)
    binp = os.path.join(out, t.id + ".scheme.bin")
    with open(binp, "wb") as f:
        f.write(blob)
    r, note = renderer.best_available()
    img = r.render(t, "Window art (winart)", "active")   # show real scheme art, not the procedural dialog
    pp = os.path.join(out, t.id + ".preview.png")
    img.save(pp)
    print(f"built {bp}")
    print(f"      {binp}  ({len(blob)} B PVSC v2 — SET_SCHEME; {len(pixmaps)} pixmap(s))")
    print(f"      {pp}  (renderer={r.name}{'; ' + note if note else ''})")
    return 0


def cmd_preview(args):
    import theme_preview
    theme_preview.main()
    return 0


def cmd_import(args):
    if getattr(args, "appearance_pxm", None):
        return _import_appearance_pxm(args.appearance_pxm)
    if getattr(args, "all_appearance", None):
        return _import_all_appearance(args.all_appearance)
    if args.kaleidoscope:
        return _import_kaleidoscope(args)
    if not args.appearance:
        print("import: specify --appearance NAME, --kaleidoscope FILE, "
              "--appearance-pxm FILE.rsrc, or --all-appearance DIR"); return 2
    name = args.appearance
    safe = name.lower().replace(" ", "-").replace("'", "")
    dest = os.path.join(THEMES, safe + ".theme")
    if os.path.exists(dest) and not args.force:
        print(f"refusing to overwrite {dest} (use --force)"); return 1
    content = f'''# Imported scaffold — hand-tune [colors]/[metrics] from the reference theme.
# (Auto color extraction from the OS 8/9 'thme'/'scen'/'clut' resource format is a TODO —
#  the theme-file format isn't fully reverse-engineered; the resource dumps + PICTs are in
#  a local (unshipped) Copland resource-dump trove for eyedropping.)

[theme]
name = "{name}"
id = "{safe}"
inherits = "platinum"

[provenance]
origin  = "imported"
author  = ""        # fill from the source theme's vers / About credits — never strip it
source  = "{name} (reference OS 9 Appearance theme)"
license = ""
note    = "Scaffold inheriting Platinum; tune to match the source."
'''
    with open(dest, "w", encoding="utf-8") as f:
        f.write(content)
    print(f"scaffolded {dest} (inherits platinum). Now tune [colors]/[metrics] to match {name!r}.")
    return 0


def _import_kaleidoscope(args):
    import ksimport
    assets_dir = None if args.no_rasterize else THEMES
    toml, inv, summary = ksimport.import_scheme(args.kaleidoscope, name=args.name, assets_dir=assets_dir)
    dest = os.path.join(THEMES, summary["id"] + ".theme")
    if os.path.exists(dest) and not args.force:
        print(f"refusing to overwrite {dest} (use --force)"); return 1
    with open(dest, "w", encoding="utf-8") as f:
        f.write(toml)
    invp = os.path.join(THEMES, summary["id"] + ".inventory.txt")
    with open(invp, "w", encoding="utf-8") as f:
        f.write(inv)
    print(f"imported {summary['name']!r}: {summary['types']} resource types, "
          f"{summary['tables']} color table(s) -> {summary['brushes']} brush(es) mapped, "
          f"{summary.get('assets', 0)} bitmap(s) rasterized -> {summary.get('roles', 0)} mapped to widget roles")
    print(f"  author: {summary['author'] or '(none in vers — fill manually)'}")
    print(f"  wrote {dest}")
    print(f"        {invp}")
    print("  (inherits platinum; tune from the inventory + source art if needed)")
    return 0


def _import_appearance_pxm(path):
    """Import one Mac OS 8-9 Appearance pxm# theme (.rsrc) via pxmimport -> a role-keyed .theme."""
    import pxmimport
    dest, assets = pxmimport.emit_theme(path, THEMES)
    a = pxmimport.audit_theme(path)
    print(f"imported {a['id']!r}: {a['pxm_count']} pxm# pieces, {len(assets)} decoded to roles -> {dest}")
    for role, rp, nm in assets:
        print(f"   {role:<20} <- pxm# {nm!r}")
    return 0


def _import_all_appearance(directory):
    """Batch-import every *.rsrc Appearance theme in a directory."""
    import pxmimport
    files = sorted(glob.glob(os.path.join(directory, "*.rsrc")))
    if not files:
        print(f"no *.rsrc themes in {directory}"); return 1
    total = 0
    for p in files:
        try:
            dest, assets = pxmimport.emit_theme(p, THEMES)
            total += len(assets)
            print(f"  {os.path.basename(p):<34} -> {len(assets):>2} roles  {os.path.basename(dest)}")
        except Exception as e:
            print(f"  {os.path.basename(p):<34} ERROR {e}")
    print(f"imported {len(files)} Appearance themes -> {total} role assets total "
          f"(into {THEMES}). Run `theme build themes/<id>-appearance.theme` to pack any.")
    return 0


def _build_pixmaps(t):
    """Resolve [assets] PNGs into 'pxm ' pixmap dicts (RGBA8888 + 9-slice insets).
    Role keys bind to their role id; NON-role keys (raw carrier: orphan cicn/PICT, unmapped pxm#,
    carried extra frames) are PRESERVED at a reserved high-id band (0xF000+) so nothing is dropped —
    the card ignores unknown ids harmlessly and the bytes round-trip (ladder rung 2: ORGANIZE)."""
    import scheme_format
    from PIL import Image
    out, base = [], os.path.dirname(os.path.abspath(t.path))
    orphan = 0xF000
    for key, val in t.data.get("assets", {}).items():
        rid = scheme_format.ROLES.get(key)
        if rid is None:                      # carry, don't drop (preserved; unbound on the card)
            rid = orphan; orphan += 1
        src = val.get("src") if isinstance(val, dict) else val
        insets = tuple((val.get("slice") if isinstance(val, dict) else None) or (0, 0, 0, 0))
        if not src:
            continue
        p = src if os.path.isabs(src) else os.path.join(base, src)
        if not os.path.exists(p):
            print(f"  [assets] {key}: missing {src}"); continue
        im = Image.open(p).convert("RGBA")
        out.append({"role_id": rid, "w": im.width, "h": im.height, "fmt": 0,
                    "insets": insets, "pixels": im.tobytes()})
    return out


_CNAMES = ["desk", "frameFill", "content", "stroke", "decoWin", "deco", "fill0", "fill1", "fill2",
           "frame0", "frame1", "frame2", "text0", "text1", "text2", "mercury", "mercuryBg",
           "canvas", "white", "black"]


def cmd_inspect(args):
    """Human-readable viewer for a .scheme (PVSC) container: map + decoded params + extract pixmaps."""
    import scheme_format, renderer
    data = open(args.file, "rb").read()
    s = scheme_format.read_scheme(data)
    print(f"{os.path.basename(args.file)}  PVSC v{s['version']}  ({len(data)} B)  id={s['id'] or '—'}")
    print(f"  resource map ({len(s['entries'])}):")
    for e in s["entries"]:
        role = f"  {scheme_format.ROLE_NAMES.get(e['id'], '')}" if e["type"].rstrip() == "pxm" else ""
        print(f"    {e['type']:<5} id={e['id']:<4} @{e['off']:<6} {e['len']:>8} B{role}")
    if s["params"]:
        p = s["params"]
        print("  [parm] colors:")
        for i, c in enumerate(p["colors"]):
            print(f"    [{i:>2}] {_CNAMES[i]:<10} #{c:06X}")
        print("  [parm] metrics:", dict(zip(renderer.SchemeRenderer.METRIC_KEYS, p["metrics"])))
        print("  [parm] fonts (handles):", p["fonts"])
    if s["pixmaps"]:
        out = args.o or (os.path.splitext(args.file)[0] + "_inspect")
        os.makedirs(out, exist_ok=True)
        from PIL import Image
        print(f"  [pxm ] {len(s['pixmaps'])} pixmap(s) -> {out}/:")
        for px in s["pixmaps"]:
            if px["fmt"] == 0:
                im = Image.frombytes("RGBA", (px["w"], px["h"]), px["pixels"])
                fn = f"{px['role']}_{px['w']}x{px['h']}.png"
                im.save(os.path.join(out, fn))
                print(f"    {px['role']:<16} {px['w']}x{px['h']} slice={px['insets']} -> {fn}")
    return 0


def cmd_manifest(args):
    """Emit the host-half manifest: the handle → scheme-bundle (+ assets) catalog the GS/OS
    shim links so it can send `SET_SCHEME handle` without querying the card. Scans built
    `*.scheme.bin` in the build dir and assigns stable handles (1..N by sorted id)."""
    out = args.o or os.path.join(HERE, "build")
    bins = sorted(glob.glob(os.path.join(out, "*.scheme.bin")))
    schemes = []
    for i, b in enumerate(bins, start=1):
        sid = os.path.basename(b)[:-len(".scheme.bin")]
        entry = {"handle": i, "id": sid, "bin": os.path.basename(b), "bytes": os.path.getsize(b)}
        tp = os.path.join(THEMES, sid + ".theme")
        if os.path.exists(tp):
            assets = theme_format.load_theme(tp).data.get("assets", {})
            if assets:
                entry["assets"] = assets
        schemes.append(entry)
    man = {"format": 1, "note": "host half — GS/OS shim links handle->bin; card loads bins out-of-band",
           "schemes": schemes}
    mp = os.path.join(out, "manifest.json")
    os.makedirs(out, exist_ok=True)
    with open(mp, "w", encoding="utf-8") as f:
        json.dump(man, f, indent=2)
    print(f"manifest: {len(schemes)} scheme(s) -> {mp}")
    for s in schemes:
        extra = f"  +{len(s['assets'])} assets" if s.get("assets") else ""
        print(f"  handle {s['handle']}: {s['id']} ({s['bytes']} B){extra}")
    return 0


def cmd_contact(args):
    """Render every theme × every scene into one labeled grid (regression / overview)."""
    import renderer, specimen
    from PIL import Image, ImageDraw
    r, note = renderer.best_available()
    paths = [p for p in sorted(glob.glob(os.path.join(THEMES, "*.theme")))
             if not os.path.basename(p).startswith("_")]
    themes = [theme_format.load_theme(p) for p in paths]
    scenes = list(specimen.SCENES.keys())
    cw = int(renderer.CANVAS[0] * args.scale)
    ch = int(renderer.CANVAS[1] * args.scale)
    ml, mt, gap = 96, 18, 6
    W = ml + len(scenes) * (cw + gap)
    H = mt + len(themes) * (ch + gap)
    sheet = Image.new("RGB", (W, H), (235, 235, 235))
    d = ImageDraw.Draw(sheet)
    for ci, sc in enumerate(scenes):
        d.text((ml + ci * (cw + gap) + 2, 4), sc, fill=(0, 0, 0))
    for ri, t in enumerate(themes):
        y = mt + ri * (ch + gap)
        d.text((4, y + ch // 2 - 4), t.name[:14], fill=(0, 0, 0))
        for ci, sc in enumerate(scenes):
            try:
                cell = r.render(t, sc, args.state).resize((cw, ch), Image.NEAREST)
            except Exception:
                cell = Image.new("RGB", (cw, ch), (200, 0, 0))
            sheet.paste(cell, (ml + ci * (cw + gap), y))
    out = args.o or os.path.join(HERE, "build", "contact_sheet.png")
    os.makedirs(os.path.dirname(out), exist_ok=True)
    sheet.save(out)
    print(f"contact sheet: {len(themes)} themes × {len(scenes)} scenes @ state={args.state} "
          f"-> {out}  ({W}x{H}, renderer={r.name}{'; ' + note if note else ''})")
    return 0


def cmd_list(args):
    for p in sorted(glob.glob(os.path.join(THEMES, "*.theme"))):
        b = os.path.basename(p)
        if b.startswith("_"): continue
        t = theme_format.load_theme(p)
        print(f"  {t.id:<14} {t.name:<22} ({t.provenance().get('origin', '?')})")
    return 0


def cmd_resource(args):
    """Wrap a .scheme.bin (PVSC bundle) as reziigs source for the rCustomScheme
    GS/OS resource. The resource is the GS/OS-native source of truth for
    a theme; `reziigs <out>.r` then `diskiigs add-forked` deploys it onto a ProDOS
    volume, the OS LoadResource's it and applies it via SET_SCHEME. Bridges the
    theme tool's PVSC output to the resource-fork deploy pipeline."""
    with open(args.file, "rb") as f:
        blob = f.read()
    if blob[:4] != b"PVSC":
        print(f"  not a PVSC bundle (bad magic): {args.file}", file=sys.stderr)
        return 1
    hexs = " ".join(f"{b:02X}" for b in blob)
    out = args.o or (os.path.splitext(args.file)[0] + ".r")
    base = os.path.basename(args.file)
    with open(out, "w", encoding="utf-8") as f:
        f.write("/* Theme resource: rCustomScheme = a PVSC\n")
        f.write(f" * scheme bundle ({len(blob)} bytes, from {base}). The GS/OS-resource\n")
        f.write(" * source of truth for a theme; SET_SCHEME applies it to the card chrome.\n")
        f.write(f" * Deploy: reziigs {os.path.basename(out)} -o t.res ; "
                "diskiigs add-forked <vol> - t.res <PRODOS_PATH> C0DE\n */\n")
        f.write(f'resource rCustomScheme({args.id}) {{ $"{hexs}" }};\n')
    print(f"wrote {out}  (rCustomScheme id {args.id}, {len(blob)} B PVSC bundle)")
    return 0


def main(argv=None):
    ap = argparse.ArgumentParser(prog="theme", description="Rosetta theme tool")
    sub = ap.add_subparsers(dest="cmd", required=True)
    v = sub.add_parser("validate"); v.add_argument("file"); v.set_defaults(fn=cmd_validate)
    b = sub.add_parser("build"); b.add_argument("file"); b.add_argument("-o"); b.set_defaults(fn=cmd_build)
    p = sub.add_parser("preview"); p.add_argument("file", nargs="?"); p.set_defaults(fn=cmd_preview)
    i = sub.add_parser("import")
    i.add_argument("--appearance", help="scaffold a .theme by name (inherits platinum)")
    i.add_argument("--kaleidoscope", help="import from a Kaleidoscope scheme / resource fork file")
    i.add_argument("--appearance-pxm", dest="appearance_pxm",
                   help="import a Mac OS 8-9 Appearance pxm# theme (.rsrc): decode pxm# art -> roles")
    i.add_argument("--all-appearance", dest="all_appearance", metavar="DIR",
                   help="batch-import every *.rsrc Appearance theme in DIR")
    i.add_argument("--name", help="override the theme name")
    i.add_argument("--no-rasterize", action="store_true", help="skip rasterizing PICT art to PNG")
    i.add_argument("--force", action="store_true"); i.set_defaults(fn=cmd_import)
    sub.add_parser("list").set_defaults(fn=cmd_list)
    mf = sub.add_parser("manifest"); mf.add_argument("-o"); mf.set_defaults(fn=cmd_manifest)
    rs = sub.add_parser("resource"); rs.add_argument("file"); rs.add_argument("-o")
    rs.add_argument("--id", type=int, default=1); rs.set_defaults(fn=cmd_resource)
    ins = sub.add_parser("inspect"); ins.add_argument("file"); ins.add_argument("-o")
    ins.set_defaults(fn=cmd_inspect)
    c = sub.add_parser("contact"); c.add_argument("-o")
    c.add_argument("--scale", type=float, default=0.6); c.add_argument("--state", default="active")
    c.set_defaults(fn=cmd_contact)
    args = ap.parse_args(argv)
    return args.fn(args)


if __name__ == "__main__":
    sys.exit(main())
