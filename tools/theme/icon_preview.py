#!/usr/bin/env python3
"""
icon_preview — view Apple IIgs icons the converter (iconconv.py) emits, the way you'd open them
in an icon resource editor. Renders to a labeled contact-sheet PNG (no GUI dependency).

Handles either:
  * a bare `.icon` (one QD II Aux Icon record) + its `.pal.json` 16-colour palette, or
  * a `$CA` "ICN" icon file (header + iconRecords) — decoded with a palette (--pal FILE, else a
    neutral default; real IIgs icons index the active system palette, which an icon pack ships once).

MIT (c) 2026 Brad Hawthorne <brad@aii.gs>.
"""
import struct, json, os
from PIL import Image, ImageDraw
import iconconv

# A neutral 16-grey fallback palette for previewing $CA files that ship no palette.
DEFAULT_PAL = [(i * 17, i * 17, i * 17) for i in range(16)]


def _gsos_string(d, p):
    n = struct.unpack_from("<H", d, p)[0]
    return d[p + 2:p + 2 + n].decode("ascii", "replace"), p + 2 + n


def read_icn_file(blob):
    """Parse a $CA ICN file -> list of {name, file_type, aux_type, big, small} (icon bytes)."""
    nxt, bid = struct.unpack_from("<IH", blob, 0)
    if bid != 0x0001:
        raise ValueError("not an ICN ($CA) file (iBlkID != $0001)")
    _, p = _gsos_string(blob, 6)
    out = []
    while p + 2 <= len(blob):
        dlen = struct.unpack_from("<H", blob, p)[0]
        if dlen < 2 or p + dlen > len(blob):
            break
        rec = blob[p:p + dlen]
        name, q = _gsos_string(rec, 2)
        ftype, aux = struct.unpack_from("<HH", rec, q); q += 4
        isz = struct.unpack_from("<H", rec, q + 2)[0]            # big icon iconSize
        big = rec[q:q + 8 + 2 * isz]
        out.append({"name": name, "file_type": ftype, "aux_type": aux, "big": big})
        p += dlen
    return out


def _icon_strip(icons, palette, scale=6):
    cells = []
    for it in icons:
        img = iconconv.iigs_icon_to_image(it["icon"], palette, scale)
        bg = Image.new("RGB", img.size, (255, 255, 255)); bg.paste(img, (0, 0), img)
        cells.append((it.get("name", ""), bg))
    pad, gap, lab = 10, 16, 16
    cw = max((c.width for _, c in cells), default=32)
    ch = max((c.height for _, c in cells), default=32)
    W = pad + len(cells) * (cw + gap)
    sheet = Image.new("RGB", (W, pad + ch + lab + 8), (210, 210, 210))
    d = ImageDraw.Draw(sheet)
    x = pad
    for name, c in cells:
        sheet.paste(c, (x, pad))
        d.text((x, pad + ch + 4), name[:14], fill=(0, 0, 0))
        x += cw + gap
    return sheet


def _load(src, pal):
    """Return (icons, palette) for a .icn container or a bare .icon (+ sidecar palette)."""
    blob = open(src, "rb").read()
    if src.lower().endswith(".icn"):
        icons = [{"name": r["name"], "icon": r["big"]} for r in read_icn_file(blob)]
        palette = pal or DEFAULT_PAL
    else:
        sidecar = src + ".pal.json"
        palette = pal or (json.load(open(sidecar)) if os.path.exists(sidecar) else DEFAULT_PAL)
        icons = [{"name": os.path.basename(src), "icon": blob}]
    return icons, [tuple(c) for c in palette]


def gui(src, pal=None, scale=6):
    """Open a Tk window showing the icons in a scrollable grid (the 'icon resource editor' view)."""
    import tkinter as tk
    from PIL import ImageTk
    icons, palette = _load(src, pal)
    root = tk.Tk(); root.title(f"icon_preview — {os.path.basename(src)} ({len(icons)} icons)")
    canvas = tk.Canvas(root, width=560, height=460, bg="#b0b0b0", highlightthickness=0)
    sb = tk.Scrollbar(root, orient="vertical", command=canvas.yview); canvas.configure(yscrollcommand=sb.set)
    sb.pack(side="right", fill="y"); canvas.pack(side="left", fill="both", expand=True)
    frame = tk.Frame(canvas, bg="#b0b0b0"); canvas.create_window((0, 0), window=frame, anchor="nw")
    keep = []
    cols = 5
    for i, it in enumerate(icons):
        img = iconconv.iigs_icon_to_image(it["icon"], palette, scale)
        bg = Image.new("RGB", img.size, (255, 255, 255)); bg.paste(img, (0, 0), img)
        tkimg = ImageTk.PhotoImage(bg); keep.append(tkimg)
        cell = tk.Frame(frame, bg="#b0b0b0", padx=8, pady=6)
        cell.grid(row=i // cols, column=i % cols)
        tk.Label(cell, image=tkimg, bg="#b0b0b0").pack()
        tk.Label(cell, text=it["name"][:14], bg="#b0b0b0", font=("Geneva", 8)).pack()
    frame.update_idletasks(); canvas.configure(scrollregion=canvas.bbox("all"))
    root.mainloop()


def main(argv=None):
    import sys
    argv = argv if argv is not None else sys.argv[1:]
    if not argv:
        print("usage: icon_preview.py <file.icon|file.icn> [--gui] [--pal pal.json] [-o out.png]"); return 2
    src = argv[0]
    pal = None; use_gui = False
    out = os.path.splitext(src)[0] + ".view.png"
    i = 1
    while i < len(argv):
        if argv[i] == "--pal": pal = json.load(open(argv[i + 1])); i += 2
        elif argv[i] == "-o": out = argv[i + 1]; i += 2
        elif argv[i] == "--gui": use_gui = True; i += 1
        else: i += 1
    if use_gui:
        gui(src, pal); return 0
    icons, palette = _load(src, pal)
    _icon_strip(icons, palette).save(out)
    print(f"wrote {out}  ({len(icons)} icon(s), 6x)")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
