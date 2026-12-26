#!/usr/bin/env python3
"""
pxmimport — front-end for the Mac OS 8.5–9 **Appearance** theme family (the `pxm#` pixmap themes,
see catalog/APPEARANCE_THEME_AUDIT.md). Parses a theme's resource fork and maps its NAMED widget
pixmaps (`pxm#`) onto our role vocabulary, reads `layo` (metrics) + `clut` (palette), and reports
porting coverage.

STATUS (2026-06-19): the deterministic layers are implemented — resource parse, the NAME→role
crosswalk, clut palette read, and a coverage report. The one remaining step is decoding the
`pxm#` PIXEL data to RGBA: the header is `0001 0001 0000 0000` + dims/rowBytes/depth/packType (24 B)
then pixel data, but the image/mask/embedded-clut split and packing (PackBits vs direct; 8bpp vs
32bpp) VARY per resource and need dedicated reverse-engineering against more samples — so this tool
does NOT yet emit `[assets]` PNGs. Names already map to roles, so once the pixel decoder lands,
`theme build` renders genuine Appearance art through the existing compositor with no other change.

MIT (c) 2026 Brad Hawthorne <brad@aii.gs> (code).  Imported theme art is the original author's — credit, don't claim.
"""
import struct, os, re
import ksimport


def canon(name):
    """Canonical piece name for classification: strip SchemeFactory state markers (the leading/
    trailing '*' runs like ***GrowBoxRight / LittleArrows*) and (window-type) qualifiers, so all
    state/context variants of a piece classify to the same role. The variants are still carried
    losslessly by emit_theme — canon governs only ROLE assignment, never preservation."""
    n = (name or "").strip().strip("*").strip()
    n = re.sub(r"^\([^)]*\)\s*", "", n)          # leading (DocWin) qualifier
    n = re.sub(r"\s*\([^)]*\)\s*$", "", n)        # trailing (PopupWindow) qualifier
    return n.strip()

# ---- NAME -> role crosswalk -------------------------------------------------
# Appearance pxm# names (SchemeFactory/AppearanceManager) -> our roles.json slugs. The names ARE
# the role (no ID guessing). Window/menu pieces map to the Window-Parts + Menus groups the
# compositor already consumes; the finer Appearance pieces (per-edge frame, slider sub-parts) are
# carried as Appearance-specific roles for future expansion (full coverage, nothing dropped).
NAME_TO_ROLE = {
    # window title / frame  (title-fill name varies per theme: a dedicated racing-stripes/fill
    # piece, or the "Doc Win Top" / "Util Win Title Bar" top edge that tiles between the corners)
    "DocWinRacingStripes":      "titleRepeatingArea",
    "Doc Win Top":              "titleRepeatingArea",
    "DocWinTop":                "titleRepeatingArea",
    "Util Win Title Bar":       "titleRepeatingArea",
    "Utility Window Title Bar": "titleRepeatingArea",
    "GrowBoxDetachedLeft":      "leftGrowBox",
    "GrowBoxDetachedRight":     "rightGrowBox",
    "NoGrowBoxLeft":            "leftGrowBox",
    "NoGrowBoxRight":           "rightGrowBox",
    "SmallGrowBoxLeft":         "leftGrowBox",
    "SmallGrowBoxRight":        "rightGrowBox",
    "Movable Modal Grow Box":   "rightGrowBox",
    # menus (the Menus group)
    "menu bottom right":        "pullDownMenuBorder",
    "Menu Bar background":      "menuBarBackground",
    "MenuHierarchicalArrow":    "menuHierarchicalArrow",   # the submenu glyph (NOT the menu background)
    "MenuScrollingUpArrow":     "menuScrollUp",
    "MenuScrollingDownArrow":   "menuScrollDown",
    # scrollbar parts (Tier-2 art) — Appearance names map 1:1 to the Scrollbar-Parts roles
    "ScrollArrowsSingleUp":     "scrollArrowUp",
    "ScrollArrowsSingleDown":   "scrollArrowDown",
    "ScrollArrowsSingleLeft":   "scrollArrowLeft",
    "ScrollArrowsSingleRight":  "scrollArrowRight",
    "scroll track vert":        "scrollTrackVert",
    "scroll track horz":        "scrollTrackHoriz",
    "VThumbTop":                "scrollThumbTop",
    "VThumbStretch":            "scrollThumbStretchV",
    "VThumbBottom":             "scrollThumbBottom",
    "VThumbCenter":             "scrollThumbCenterV",
    "HThumbLeft":               "scrollThumbLeft",
    "HThumbStretch":            "scrollThumbStretchH",
    "HThumbRight":              "scrollThumbRight",
    "HThumbCenter":             "scrollThumbCenterH",
    # progress bar parts (Tier-2 art)
    "ProgressBarLeftEnd":       "progressTrackLeft",
    "ProgressBarRightEnd":      "progressTrackRight",
    "ProgressBarTopStretch":    "progressTrackMid",
    "ProgressBarBottomStretch": "progressFillMid",
    "ProgressLeftComplete":     "progressFillLeft",
    "ProgressRightComplete":    "progressFillRight",
    # slider parts (Tier-2 art)
    "Slider Pole Horz":         "sliderTrackH",
    "Slider Pole Vert":         "sliderTrackV",
    "SliderThumbHoriz":         "sliderThumbH",
    "SliderThumbVert":          "sliderThumbV",
    # tab parts (Tier-2 art) — a north tab is a 3-slice cap+body+cap
    "North Tab Left":           "tabNorthLeft",
    "Tab Top North":            "tabNorthBody",
    "North Tab Right":          "tabNorthRight",
    # window side strips (the compositor tiles these down/across the frame)
    "Doc Window Left":          "windowSideLeft",
    "Doc Window Right":         "windowSideRight",
    "Doc Win Bottom":           "windowSideBottom",
    # window frame corners (1:1, complete the 9-slice frame)
    "Doc Win Top Left":         "windowCornerTL",
    "Doc Window Upper Right":   "windowCornerTR",
    "Doc Win Bottom Left":      "windowCornerBL",
    "Doc Window Bottom Right":  "windowCornerBR",
    # default-button ring (9-slice: 4 corners + 4 edges; note the source's "RIght" typo)
    "Default Button TL":        "defaultRingTL",
    "Default Button TR":        "defaultRingTR",
    "Default Button BL":        "defaultRingBL",
    "Default Button BR":        "defaultRingBR",
    "Default Button Top":       "defaultRingTop",
    "Default Button Bottom":    "defaultRingBottom",
    "Default Button Left":      "defaultRingLeft",
    "Default Button Right":     "defaultRingRight",
    "Default Button RIght":     "defaultRingRight",
    # slider directional thumbs + focus ring
    "SliderThumbNorth":         "sliderThumbN",
    "SliderThumbSouth":         "sliderThumbS",
    "SliderThumbEast":          "sliderThumbE",
    "SliderThumbWest":          "sliderThumbW",
    "SliderFocusTop":           "sliderFocusT",
    "SliderFocusBottom":        "sliderFocusB",
    "SliderFocusLeft":          "sliderFocusL",
    "SliderFocusRight":         "sliderFocusR",
    # GS/OS 7 HI extensions — widgets in MacOS 8/9 not present in GS/OS 6; bound at a named role so
    # future Rosetta-built GS/OS 7 apps (and a future compositor) can use them (rendered or carried).
    "LittleArrows":             "littleArrows",
    "AsyncArrows":              "asyncArrows",
    "HorzTickMark":             "tickMarkH",
    "VertTickMark":             "tickMarkV",
    "PopupButtonArrowSmall":    "popupArrowSmall",
    "PopupButtonArrowLarge":    "popupArrowLarge",
    "GrowBoxLeft":              "leftGrowBox",
    "GrowBoxRight":             "rightGrowBox",
}
# Multi-frame state sprites -> specific frames as roles. The Appearance controls pack all states
# in one sprite (Checkbox 12 frames, Radio/Disclosure 9, PopupArrow 3); we emit the frames the
# compositor needs (verified frame order: checkbox 0=off/2=on, radio 0=off/1=on, disclosure
# 0=closed/2=open). {pxm_name: [(role_slug, frame_index), ...]}.
FRAME_ROLES = {
    "Checkbox":        [("checkboxOff", 0), ("checkboxOn", 2)],
    "RadioButton":     [("radioOff", 0), ("radioOn", 1)],
    "Disclosure":      [("disclosureClosed", 0), ("disclosureOpen", 2)],  # closed=right, open=down
    "DisclosureDown":  [("disclosureOpen", 0)],   # themes with a separate down piece (dedup: first wins)
    "PopupArrow11pt":  [("popupArrow", 0)],
}
# Keyword -> role (case-insensitive substring, checked after exact match). Theme authors name the
# same part differently ("WindowLargeCloseBox" / "Large Default Close Box"), but the keyword is
# stable and unambiguous, so this maps the box/title parts across all 40 themes deterministically.
KEYWORD_ROLES = [
    ("racingstripes",  "titleRepeatingArea"),
    ("closebox",       "closeBox"),
    ("close box",      "closeBox"),
    ("collapse",       "collapseBox"),
    ("zoombox",        "zoomBox"),
    ("zoom box",       "zoomBox"),
    ("zoom",           "zoomBox"),
    ("growbox",        "leftGrowBox"),     # generic grow -> left slot (right handled by exact names)
    ("grow box",       "leftGrowBox"),
]
# Name PREFIXES that classify a piece to an Appearance-specific group (reported, not yet a 1:1 role).
GROUP_PREFIXES = [
    ("ScrollArrows",        "Scroll arrows"),
    ("SmallScrollArrows",   "Scroll arrows (small)"),
    ("scroll track",        "Scroll track"),
    ("SliderThumb",         "Slider thumb"),
    ("Small H Thumb",       "Scroll thumb (small H)"),
    ("Small V Thumb",       "Scroll thumb (small V)"),
    ("HThumb",              "Scroll thumb (H)"),
    ("VThumb",              "Scroll thumb (V)"),
    ("Slider Pole",         "Slider pole"),
    ("SliderFocus",         "Slider focus ring"),
    ("VSliderCaps",         "Slider caps"),
    ("HSliderCaps",         "Slider caps"),
    ("ProgressBar",         "Progress bar"),
    ("Progress",            "Progress bar"),
    ("move modal",          "Movable-modal window frame"),
    ("modal alert",         "Modal-alert window frame"),
    ("MovableModal",        "Movable-modal window frame"),
    ("Util Win",            "Utility window frame"),
    ("Util Wins",           "Utility window frame"),
    ("menu",                "Menu frame"),
    ("Menu",                "Menu glyph"),
]
# Keyword -> Appearance group (substring, case-insensitive), checked after roles/prefixes.
KEYWORD_GROUPS = [
    ("tab",         "Tabs"),
    ("button",      "Buttons"),
    ("bevel",       "Bevel buttons"),
    ("placard",     "Placards"),
    ("header",      "Headers"),
    ("checkbox",    "Checkboxes"),
    ("radio",       "Radio buttons"),
    ("disclos",     "Disclosure"),
    ("util win",    "Utility window frame"),
    ("title bar",   "Window title bar"),
    ("top edge",    "Window frame edge"),
    ("window",      "Window frame"),
]


def classify(name):
    name = canon(name)
    if name in NAME_TO_ROLE:
        return ("role", NAME_TO_ROLE[name])
    low = name.lower()
    # grow box: honour Left/Right (the generic 'grow' keyword must NOT force every box to the left)
    if "grow" in low and "box" in low:
        return ("role", "rightGrowBox" if "right" in low else "leftGrowBox")
    for kw, role in KEYWORD_ROLES:
        if kw in low:
            return ("role", role)
    for pre, grp in GROUP_PREFIXES:
        if name.startswith(pre):
            return ("group", grp)
    for kw, grp in KEYWORD_GROUPS:
        if kw in low:
            return ("group", grp)
    return ("unmapped", None)


def audit_theme(path):
    """Parse an Appearance theme resource fork -> a coverage dict."""
    fork = ksimport.parse_resources(ksimport.load_fork(path))
    pxm = fork.get("pxm#", [])
    names = [(rid, nm) for rid, nm, _ in pxm]
    roles, groups, unmapped = {}, {}, []
    for rid, nm in names:
        if not nm:
            unmapped.append((rid, "(unnamed)")); continue
        kind, val = classify(nm)
        if kind == "role":
            roles[nm] = val
        elif kind == "group":
            groups.setdefault(val, []).append(nm)
        else:
            unmapped.append((rid, nm))
    clut = fork.get("clut", [])
    pal = ksimport.parse_color_table(clut[0][2]) if clut else []
    return {
        "id": os.path.splitext(os.path.basename(path))[0],
        "pxm_count": len(pxm), "named": len([n for _, n in names if n]),
        "roles": roles, "groups": groups, "unmapped": unmapped,
        "layo": len(fork.get("layo", [])), "clut_entries": len(pal),
        "icons": {t: len(fork[t]) for t in ("icns", "icl8", "ics8", "icl4", "ics4") if t in fork},
    }


def report(a):
    L = [f"{a['id']}: {a['pxm_count']} pxm# ({a['named']} named), "
         f"{a['layo']} layo, {a['clut_entries']}-colour clut, icons={a['icons']}"]
    L.append(f"  -> {len(a['roles'])} mapped to existing roles:")
    for nm, role in sorted(a["roles"].items()):
        L.append(f"       {nm:<26} -> {role}")
    L.append(f"  -> {sum(len(v) for v in a['groups'].values())} classified to Appearance groups "
             f"(future roles):")
    for grp, ns in sorted(a["groups"].items()):
        L.append(f"       {grp:<28} x{len(ns)}")
    L.append(f"  -> {len(a['unmapped'])} unmapped (window-type previews / decor): "
             + ", ".join(n for _, n in a["unmapped"][:6]) + (" ..." if len(a["unmapped"]) > 6 else ""))
    return "\n".join(L)


def _sample_palette(adir, role_paths):
    """Derive a few key theme colors from the decoded role art so the theme's procedural widgets
    recolor instead of inheriting Platinum. Heuristic v1: title bar + window background sampled from
    the title / side / corner art; exact dctb/actb part-color semantics are a future refinement.
    role_paths: {role_slug: 'reldir/file.png'}."""
    from PIL import Image
    from collections import Counter
    cache = {}
    def pixels(role):
        if role not in role_paths:
            return []
        if role not in cache:
            p = os.path.join(adir, os.path.basename(role_paths[role]))
            try:
                cache[role] = [(r, g, b) for (r, g, b, a) in Image.open(p).convert("RGBA").getdata() if a > 128]
            except Exception:
                cache[role] = []
        return cache[role]
    def dom(roles):
        for role in roles:
            px = pixels(role)
            if px:
                return Counter(px).most_common(1)[0][0]
        return None
    sat = lambda c: 0 if max(c) == 0 else (max(c) - min(c)) / max(c)
    H = lambda c: "#%02X%02X%02X" % c
    lum = lambda c: 0.299 * c[0] + 0.587 * c[1] + 0.114 * c[2]
    # accent = the most saturated reasonably-frequent color across the art — the hue that
    # distinguishes e.g. paper-blueberry from paper-strawberry (which share a near-white window bg).
    allpx = Counter()
    for role in role_paths:
        allpx.update(pixels(role))
    def is_key(c):   # transparent-key colors that leak from imperfect masking (NOT real accents)
        r, g, b = c
        return (r > 240 and g < 28 and b > 240) or (r < 28 and g > 240 and b < 28)  # magenta / pure-green
    accent, best = None, 0.0
    for c, n in allpx.most_common(600):
        if is_key(c):
            continue
        score = sat(c) * min(1.0, n / 40.0)
        if sat(c) > 0.30 and score > best:
            best, accent = score, c
    title = dom(("titleRepeatingArea", "windowCornerTL", "windowSideLeft", "closeBox"))
    out = {}
    if title:
        out.setdefault("brush", {})["titleBarActive"] = H(title)
        out.setdefault("text", {})["windowTitleActive"] = "#FFFFFF" if lum(title) < 128 else "#000000"
        # window background from the TITLE's lightness, NOT a corner/border piece (a corner is often a
        # dark frame — sampling it painted dark purple/brown bodies on paper/paper-sky/paper8/etc.).
        if lum(title) >= 128:
            bg = tuple(min(255, int(c * 0.55 + 255 * 0.45)) for c in title)   # content lighter than title
        else:
            bg = tuple(int(c * 0.9) for c in title)                           # dark theme: a touch darker
        if accent:
            bg = tuple(int(b * 0.85 + a * 0.15) for b, a in zip(bg, accent))  # subtle theme hue
        b = out.setdefault("brush", {})
        b["documentWindowBackground"] = H(bg)
        b["content"] = H(bg)
    if accent:
        out.setdefault("brush", {})["mercury"] = H(accent)
    return out


def emit_theme(path, themes_dir, inherits="platinum"):
    """Decode an Appearance theme's role-mapped pxm# pieces to PNGs + write a `.theme` with a
    role-keyed [assets] block — so `theme build` packs them into a PVSC scheme the compositor renders."""
    import pxmdecode, os, re
    from PIL import Image
    fork = ksimport.parse_resources(ksimport.load_fork(path))
    cluts = pxmdecode.theme_cluts(fork)
    name = os.path.splitext(os.path.basename(path))[0]
    safe = re.sub(r"[^a-z0-9]+", "-", name.lower()).strip("-")
    adir = os.path.join(themes_dir, safe + "_appearance_assets")
    os.makedirs(adir, exist_ok=True)
    rel = os.path.basename(adir)
    # Pass 1: decode every piece; collect role CANDIDATES (a role may be contested by several pieces).
    decoded, role_cand = [], {}       # decoded:[(rid,nm,frames)] ; role_cand: role->[(area,idx,fidx,src)]
    for rid, nm, d in fork.get("pxm#", []):
        frames = pxmdecode.decode_pxm(d, cluts)
        if not frames:
            continue
        idx = len(decoded); decoded.append((rid, nm, frames))
        cn = canon(nm) if nm else ""
        if cn and cn in FRAME_ROLES:                     # multi-frame state sprite -> chosen frames
            for role, fidx in FRAME_ROLES[cn]:
                if fidx < len(frames):
                    fr = frames[fidx]
                    role_cand.setdefault(role, []).append((fr.width * fr.height, idx, fidx, f"{nm}#{fidx}"))
        elif cn:
            kind, role = classify(nm)
            if kind == "role":
                fr = frames[0]
                role_cand.setdefault(role, []).append((fr.width * fr.height, idx, 0, nm))
    # Pass 2: the LARGEST candidate wins each role (quality, not resource order); record the winner.
    assets, chosen = [], {}           # chosen:(idx,fidx)->role  (winning frames, excluded from carry)
    for role, cands in role_cand.items():
        area, idx, fidx, src = max(cands)
        fr = decoded[idx][2][fidx]
        fn = f"{role}.png"; fr.save(os.path.join(adir, fn))
        assets.append((role, f"{rel}/{fn}", src)); chosen[(idx, fidx)] = role
    # ORGANIZE (ladder rung 2): carry EVERY non-winning frame of EVERY piece — nothing decodable is
    # dropped (group/unmapped pieces, collision losers, un-chosen state frames), keyed by source id.
    raw, raw_seen = [], set()
    for idx, (rid, nm, frames) in enumerate(decoded):
        multi = len(frames) > 1
        for fi, fr in enumerate(frames):
            if (idx, fi) in chosen:
                continue
            key = f"pxm{rid}f{fi}" if multi else f"pxm{rid}"
            if key in raw_seen:
                continue
            fn = f"{key}.png"; fr.save(os.path.join(adir, fn))
            raw.append((key, f"{rel}/{fn}", (nm or "(unnamed)") + (f"#{fi}" if multi else "")))
            raw_seen.add(key)
    # palette (ladder rung 1): sample key brush/text colors from the decoded role art so procedural
    # widgets recolor instead of inheriting Platinum.
    palette = _sample_palette(adir, {r: rp for r, rp, _ in assets})
    # author / version credit (never stripped)
    author = ""
    for rid, _, d in fork.get("vers", []):
        s, l = ksimport.parse_vers(d)
        author = ksimport._toml_str(l or s) or author
    L = [f'# Imported by pxmimport from the Mac OS 8.5-9 Appearance theme "{name}".',
         "# Genuine pxm# widget art decoded to RGBA, mapped to roles by name. Art is the original",
         "# author's work (credited below); only our tool code is licensed.\n",
         "[theme]", f'name = "{name} (Appearance)"', f'id = "{safe}-appearance"',
         f'inherits = "{inherits}"\n', "[provenance]", 'origin  = "imported"',
         f'author  = "{author}"', f'source  = "{os.path.basename(path)} (Mac OS 8-9 Appearance pxm# theme)"',
         'license = ""',
         f'note    = "pxmimport: {len(assets)} role pieces + {len(raw)} carried (lossless) from pxm#."\n']
    for section in ("brush", "text", "state"):
        if palette.get(section):
            L.append(f"[colors.{section}]")
            for k, v in palette[section].items():
                L.append(f'{k:<24} = "{v}"')
            L.append("")
    L.append("[assets]")
    for role, relpath, nm in assets:
        L.append(f'{role:<22} = "{relpath}"   # pxm# "{nm}"')
    if raw:
        L += ["",
              "# carried (ORGANIZE): decodable pieces with no current role — preserved losslessly,",
              "# bound to no widget yet. Map to a GS/OS 7 HI role to render. Nothing dropped."]
        for key, relpath, nm in raw:
            L.append(f'{key:<22} = "{relpath}"   # pxm# "{nm}"')
    dest = os.path.join(themes_dir, safe + "-appearance.theme")
    open(dest, "w", encoding="utf-8").write("\n".join(L) + "\n")
    return dest, assets


if __name__ == "__main__":
    import sys, glob, os
    _themes = os.path.join(os.path.dirname(os.path.abspath(__file__)), "themes")
    if len(sys.argv) > 2 and sys.argv[1] == "--emit":
        dest, assets = emit_theme(sys.argv[2], _themes)
        print(f"wrote {dest} with {len(assets)} role assets:")
        for role, rp, nm in assets:
            print(f"   {role:<20} <- {nm}")
        sys.exit(0)
    args = sys.argv[1:]
    if not args:
        print("usage: pxmimport.py <theme.rsrc> [...]   |   pxmimport.py --emit <theme.rsrc>")
        sys.exit(2)
    for p in args:
        try:
            print(report(audit_theme(p)) + "\n")
        except Exception as e:
            print(f"{os.path.basename(p)}: ERROR {e}\n")
