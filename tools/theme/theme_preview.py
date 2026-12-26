#!/usr/bin/env python3
"""
Rosetta Theme Previewer — GUI to preview GS/OS Appearance themes.

Models the Kaleidoscope control-panel preview + the Mac OS 8.5 "Themes" gallery:
  left  = theme gallery   |   right = live specimen (the widget zoo)
  toolbar = scene / state / depth toggles   |   hot-reload on .theme change.

Renders via the native chrome renderer when its host library is present (WYSIWYG-identical
to the target renderer); otherwise falls back to a clearly-stamped schematic placeholder so
the GUI is usable today.

Run:  python theme_preview.py        (needs Python 3.11+, Pillow; Tkinter ships with Python)

MIT (c) 2026 Brad Hawthorne <brad@aii.gs>.
"""
import os, glob, copy, tkinter as tk
from tkinter import ttk
from PIL import Image, ImageChops, ImageDraw, ImageOps, ImageTk

import theme_format
import renderer
import specimen

HERE = os.path.dirname(os.path.abspath(__file__))
THEMES_DIR = os.path.join(HERE, "themes")


def list_themes():
    out = []
    for p in sorted(glob.glob(os.path.join(THEMES_DIR, "*.theme"))):
        if os.path.basename(p).startswith("_"):   # hide bases (_base.theme)
            continue
        out.append(p)
    return out


class App:
    def __init__(self, root):
        self.root = root
        root.title("Rosetta Theme Previewer")
        self.renderer, self.fallback_note = renderer.best_available()
        self._mtimes = {}
        self._snapshot = None          # a captured Theme to diff live edits against
        self.themes = list_themes()
        names = [os.path.splitext(os.path.basename(p))[0] for p in self.themes]

        bar = ttk.Frame(root, padding=6)
        bar.pack(side="top", fill="x")
        self.scene = tk.StringVar(value=("Window art (winart)" if "Window art (winart)" in specimen.SCENES
                                          else next(iter(specimen.SCENES))))
        self.state = tk.StringVar(value="active")
        self.depth = tk.StringVar(value="24")
        ttk.Label(bar, text="Scene:").pack(side="left")
        ttk.Combobox(bar, textvariable=self.scene, values=list(specimen.SCENES),
                     width=14, state="readonly").pack(side="left", padx=4)
        ttk.Label(bar, text="State:").pack(side="left")
        ttk.Combobox(bar, textvariable=self.state, values=specimen.STATES,
                     width=10, state="readonly").pack(side="left", padx=4)
        ttk.Label(bar, text="Depth:").pack(side="left")
        ttk.Combobox(bar, textvariable=self.depth, values=[str(d) for d in specimen.DEPTHS],
                     width=4, state="readonly").pack(side="left", padx=4)
        ttk.Label(bar, text="Compare:").pack(side="left")
        self.compare = tk.StringVar(value="(off)")
        ttk.Combobox(bar, textvariable=self.compare, values=["(off)", "(snapshot)"] + names,
                     width=14, state="readonly").pack(side="left", padx=4)
        self.diff = tk.BooleanVar(value=False)
        ttk.Checkbutton(bar, text="Diff", variable=self.diff,
                        command=self.rerender).pack(side="left", padx=4)
        ttk.Button(bar, text="Snapshot", command=self.take_snapshot).pack(side="left", padx=4)
        for v in (self.scene, self.state, self.depth, self.compare):
            v.trace_add("write", lambda *_: self.rerender())
        ttk.Label(bar, text=f"renderer: {self.renderer.name}").pack(side="right")

        body = ttk.Frame(root)
        body.pack(side="top", fill="both", expand=True)
        self.gallery = tk.Listbox(body, width=26, exportselection=False)
        self.gallery.pack(side="left", fill="y")
        self.gallery.bind("<<ListboxSelect>>", lambda *_: self.rerender())
        for n in names:
            self.gallery.insert("end", n)
        if self.themes:
            self.gallery.selection_set(0)

        # --- scrollable preview pane (holds a single render or the A|B composite) ---
        cf = ttk.Frame(body)
        cf.pack(side="left", fill="both", expand=True, padx=6, pady=6)
        self.canvas = tk.Canvas(cf, background="#808080", highlightthickness=0)
        hsb = ttk.Scrollbar(cf, orient="horizontal", command=self.canvas.xview)
        vsb = ttk.Scrollbar(cf, orient="vertical", command=self.canvas.yview)
        self.canvas.configure(xscrollcommand=hsb.set, yscrollcommand=vsb.set)
        self.canvas.grid(row=0, column=0, sticky="nsew")
        vsb.grid(row=0, column=1, sticky="ns")
        hsb.grid(row=1, column=0, sticky="ew")
        cf.rowconfigure(0, weight=1)
        cf.columnconfigure(0, weight=1)
        self._img_id = self.canvas.create_image(0, 0, anchor="nw")

        # --- color editor panel (right): click a swatch to recolor + write back ---
        ep = ttk.Frame(body, padding=(4, 6))
        ep.pack(side="right", fill="y")
        ttk.Label(ep, text="Edit colors", font=("", 9, "bold")).pack(anchor="w")
        ttk.Label(ep, text="click a swatch →", foreground="#666").pack(anchor="w")
        ecanvas = tk.Canvas(ep, width=200, highlightthickness=0)
        esb = ttk.Scrollbar(ep, orient="vertical", command=ecanvas.yview)
        self.swatches = ttk.Frame(ecanvas)
        self.swatches.bind("<Configure>",
                           lambda e: ecanvas.configure(scrollregion=ecanvas.bbox("all")))
        ecanvas.create_window((0, 0), window=self.swatches, anchor="nw")
        ecanvas.configure(yscrollcommand=esb.set)
        ecanvas.pack(side="left", fill="y", expand=True)
        esb.pack(side="right", fill="y")
        self._editor_path = None

        self.status = ttk.Label(root, padding=4, anchor="w", relief="sunken")
        self.status.pack(side="bottom", fill="x")

        self.rerender()
        self.poll()

    def current_theme_path(self):
        sel = self.gallery.curselection()
        return self.themes[sel[0]] if sel else (self.themes[0] if self.themes else None)

    def rerender(self):
        path = self.current_theme_path()
        if not path:
            self.status.config(text="No .theme files in themes/")
            return
        try:
            theme = theme_format.load_theme(path)
            if path != self._editor_path:
                self.build_editor(theme, path)
            scene, state, depth = self.scene.get(), self.state.get(), int(self.depth.get())
            imgA = self.renderer.render(theme, scene, state, depth)
            cmp = self.compare.get()
            extra = ""
            imgB = bname = None
            if cmp == "(snapshot)":
                if self._snapshot is not None:
                    imgB = self.renderer.render(self._snapshot, scene, state, depth)
                    bname = "snapshot"
                else:
                    extra = "   |   (click Snapshot to set a baseline)"
            elif cmp and cmp != "(off)":
                themeB = theme_format.load_theme(os.path.join(THEMES_DIR, cmp + ".theme"))
                imgB = self.renderer.render(themeB, scene, state, depth)
                bname = themeB.name
            if imgB is not None:
                panels = [(imgA, f"A:  {theme.name}"), (imgB, f"B:  {bname}")]
                if self.diff.get():
                    panels.append((self._diff_image(imgA, imgB), "Diff  (changed pixels)"))
                img = self._compose(panels)
                extra = f"   |   B: {bname}" + ("   |   diff" if self.diff.get() else "")
            else:
                img = imgA
            self._photo = ImageTk.PhotoImage(img)
            self.canvas.itemconfig(self._img_id, image=self._photo)
            self.canvas.configure(scrollregion=(0, 0, img.width, img.height))
            prov = theme.provenance()
            note = f"  |  ⚠ {self.fallback_note}" if self.fallback_note else ""
            self.status.config(
                text=f"{('A: ' if extra else '')}{theme.name}   origin={prov.get('origin','?')} "
                     f"author={prov.get('author','?')} source={prov.get('source','—')}{extra}{note}")
        except Exception as e:
            self.status.config(text=f"render error: {e}")

    def build_editor(self, theme, path):
        for w in self.swatches.winfo_children():
            w.destroy()
        cols = theme.data.get("colors", {})

        def add(section, key, value, index=None, tag=""):
            row = ttk.Frame(self.swatches)
            row.pack(fill="x", pady=1)
            sw = tk.Label(row, bg=value, width=3, relief="solid", borderwidth=1)
            sw.pack(side="left")
            sw.bind("<Button-1>",
                    lambda e, s=section, k=key, i=index, c=value: self.pick(s, k, i, c))
            ttk.Label(row, text=f"{key}{tag}").pack(side="left", padx=4)

        for k, v in cols.get("brush", {}).items():
            add("colors.brush", k, v)
        for k, v in cols.get("text", {}).items():
            add("colors.text", k, v)
        for k, triad in cols.get("state", {}).items():
            for i, lbl in enumerate(("N", "P", "D")):
                if i < len(triad):
                    add("colors.state", k, triad[i], i, f"[{lbl}]")

        # metrics (int spinboxes — live: the renderer consumes them, so the preview updates)
        mets = theme.data.get("metrics", {})
        if mets:
            ttk.Separator(self.swatches).pack(fill="x", pady=4)
            ttk.Label(self.swatches, text="Metrics (live)",
                      font=("", 8, "bold")).pack(anchor="w")
            for k, v in mets.items():
                if not isinstance(v, int):
                    continue
                row = ttk.Frame(self.swatches); row.pack(fill="x")
                var = tk.IntVar(value=v)
                sb = ttk.Spinbox(row, from_=0, to=400, width=5, textvariable=var)
                sb.pack(side="left")

                def commit(key=k, var=var):
                    try:
                        self.set_value("metrics", key, int(var.get()))
                    except (tk.TclError, ValueError):
                        pass
                sb.configure(command=commit)
                sb.bind("<Return>", lambda e, f=commit: f())
                sb.bind("<FocusOut>", lambda e, f=commit: f())
                ttk.Label(row, text=k).pack(side="left", padx=4)

        # fonts (the renderer maps title→Chicago / label→Geneva / value→Monaco; this is metadata)
        fonts = theme.data.get("fonts", {})
        if fonts:
            ttk.Separator(self.swatches).pack(fill="x", pady=4)
            ttk.Label(self.swatches, text="Fonts", font=("", 8, "bold")).pack(anchor="w")
            choices = ["Chicago-12", "Geneva-9", "Geneva-12", "Monaco-9", "Monaco-12",
                       "Shaston-16", "Courier-9", "Courier-12", "Helvetica-9", "Helvetica-12",
                       "Times-9", "Times-12", "Venice-12"]
            for role, v in fonts.items():
                row = ttk.Frame(self.swatches); row.pack(fill="x")
                var = tk.StringVar(value=v)
                cb = ttk.Combobox(row, textvariable=var, values=choices, width=12)
                cb.pack(side="left")

                def commit(role=role, var=var):
                    self.set_value("fonts", role, var.get())
                cb.bind("<<ComboboxSelected>>", lambda e, f=commit: f())
                cb.bind("<Return>", lambda e, f=commit: f())
                ttk.Label(row, text=role).pack(side="left", padx=4)
        self._editor_path = path

    def set_value(self, section, key, value):
        path = self.current_theme_path()
        if not path:
            return
        theme_format.set_theme_color(path, section, key, value)
        self.rerender()

    def pick(self, section, key, index, current):
        from tkinter import colorchooser
        path = self.current_theme_path()
        if not path:
            return
        rgb, _ = colorchooser.askcolor(current, parent=self.root, title=key)
        if not rgb:
            return
        hx = "#%02X%02X%02X" % tuple(int(round(c)) for c in rgb)
        if index is None:
            theme_format.set_theme_color(path, section, key, hx)
        else:
            cur = theme_format.load_theme(path).data.get("colors", {}) \
                .get(section.split(".")[-1], {}).get(key, ["#000000"] * 3)
            triad = list(cur)
            while len(triad) <= index:
                triad.append("#000000")
            triad[index] = hx
            theme_format.set_theme_color(path, section, key, triad)
        self.build_editor(theme_format.load_theme(path), path)
        self.rerender()

    def take_snapshot(self):
        """Capture the current theme's resolved data as the baseline to diff edits against."""
        path = self.current_theme_path()
        if not path:
            return
        t = theme_format.load_theme(path)
        self._snapshot = theme_format.Theme(copy.deepcopy(t.data), path)
        self.compare.set("(snapshot)")   # engage compare-vs-snapshot
        self.diff.set(True)              # ...and show the diff
        self.rerender()                  # in case the vars were already at these values

    def _compose(self, panels):
        """Lay out [(img, label), …] left-to-right with a label strip + dividers."""
        gap, lab = 8, 16
        W = sum(p[0].width for p in panels) + gap * (len(panels) - 1)
        H = max(p[0].height for p in panels) + lab
        out = Image.new("RGB", (W, H), (96, 96, 96))
        d = ImageDraw.Draw(out)
        x = 0
        for n, (img, label) in enumerate(panels):
            if n:
                d.line([(x - gap // 2, 0), (x - gap // 2, H)], fill=(40, 40, 40))
            d.text((x + 4, 3), label, fill=(255, 255, 255))
            out.paste(img, (x, lab))
            x += img.width + gap
        return out

    @staticmethod
    def _diff_image(imgA, imgB):
        """A−B diff: faint grayscale layout for context, changed pixels glowing magenta."""
        a, b = imgA.convert("RGB"), imgB.convert("RGB")
        mask = ImageChops.difference(a, b).convert("L").point(lambda v: 255 if v > 16 else 0)
        base = ImageOps.grayscale(a).convert("RGB").point(lambda v: int(v * 0.35))
        base.paste(Image.new("RGB", a.size, (255, 0, 255)), (0, 0), mask)
        return base

    def poll(self):
        changed = False
        for p in self.themes + glob.glob(os.path.join(THEMES_DIR, "_*.theme")):
            try:
                m = os.path.getmtime(p)
            except OSError:
                continue
            if self._mtimes.get(p) != m:
                self._mtimes[p] = m
                changed = True
        if changed:
            self.rerender()
        self.root.after(500, self.poll)


def main():
    root = tk.Tk()
    root.geometry("1000x560")
    App(root)
    root.mainloop()


if __name__ == "__main__":
    main()
