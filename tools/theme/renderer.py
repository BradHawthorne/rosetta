"""
Renderer backends for the theme previewer.

  PlaceholderRenderer — runs NOW with no C dependency.  Draws SCHEMATIC widgets from the
      theme's colours, clearly stamped, so the data pipeline (theme -> pixels) is
      demonstrable before the chrome renderer is host-built.  It is NOT WYSIWYG and never claims to be.

  SchemeRenderer  — the REAL renderer: ctypes FFI to a host build of the chrome renderer
      (the drawing library over a stub surface).  Pixel-identical to the target.
      Stubbed until the host library is built (see README "Real renderer").

Requires Pillow.   MIT (c) 2026 Brad Hawthorne <brad@aii.gs>.
"""
from __future__ import annotations
import os, json
from PIL import Image, ImageDraw, ImageFont

CANVAS = (640, 400)        # the target render buffer — true UI scale
_FONT = ImageFont.load_default()


def _rgb(s: str):
    s = s.lstrip("#")
    return tuple(int(s[i:i + 2], 16) for i in (0, 2, 4))


def _state_index(state: str) -> int:
    return {"active": 0, "normal": 0, "pressed": 1, "disabled": 2, "inactive": 2}.get(state, 0)


class Renderer:
    name = "base"
    def render(self, theme, scene: str, state: str = "active", depth: int = 24) -> Image.Image:
        raise NotImplementedError


class PlaceholderRenderer(Renderer):
    """Schematic, theme-coloured stand-in so the GUI runs before the C renderer exists."""
    name = "placeholder"

    def render(self, theme, scene, state="active", depth=24):
        import specimen
        si = _state_index(state)
        bg = _rgb(theme.brush("documentWindowBackground", "#DDDDDD"))
        img = Image.new("RGB", CANVAS, bg)
        d = ImageDraw.Draw(img)
        x0, y = 12, 10
        for kind, label, opt in specimen.SCENES.get(scene, []):
            y = self._draw(d, theme, si, x0, y, kind, label, opt)
        d.rectangle([0, CANVAS[1] - 16, CANVAS[0], CANVAS[1]], fill=(0, 0, 0))
        d.text((4, CANVAS[1] - 14),
               "PLACEHOLDER (schematic) — real preview renders via the chrome renderer",
               font=_FONT, fill=(255, 255, 255))
        return img

    def _draw(self, d, theme, si, x, y, kind, label, opt):
        fill = _rgb(theme.state("buttonFill")[si])
        frame = _rgb(theme.state("buttonFrame")[si])
        txt = _rgb(theme.state("buttonText")[si])
        if kind == "window":
            tb = max(16, theme.metric("titleBarHeight", 19))
            d.rectangle([x, y, x + 430, y + tb], fill=_rgb(theme.brush("titleBarActive", "#BBBBBB")),
                        outline=(0, 0, 0))
            d.text((x + 24, y + 3), label, font=_FONT, fill=_rgb(theme.text_color("windowTitleActive")))
            if opt.get("closebox"):
                d.rectangle([x + 6, y + 4, x + 14, y + 12], outline=(0, 0, 0))
            return y + tb + 6
        if kind in ("button",):
            w = 96 if opt.get("variant") == "default" else 80
            d.rectangle([x, y, x + w, y + 22], fill=fill, outline=frame)
            if opt.get("variant") == "default":
                d.rectangle([x - 3, y - 3, x + w + 3, y + 25], outline=frame)  # default ring
            d.text((x + 8, y + 6), label, font=_FONT, fill=txt)
            return y + 32
        if kind in ("checkbox", "radio"):
            d.rectangle([x, y + 2, x + 12, y + 14], outline=frame,
                        fill=fill if opt.get("value") else (255, 255, 255))
            d.text((x + 20, y + 3), f"{kind}: {label}", font=_FONT, fill=txt)
            return y + 22
        if kind == "thermometer":
            frac = opt.get("value", 0) / max(1, opt.get("max", 100))
            d.rectangle([x, y, x + 200, y + 12], outline=frame, fill=_rgb(theme.brush("mercuryBg", "#FFFFFF")))
            d.rectangle([x, y, x + int(200 * frac), y + 12], fill=_rgb(theme.brush("mercury", "#9999CC")))
            d.text((x + 210, y + 1), label, font=_FONT, fill=txt)
            return y + 22
        if kind == "groupbox":
            d.rectangle([x, y + 6, x + 430, y + 40], outline=_rgb(theme.brush("deco", "#888888")))
            d.text((x + 8, y), label, font=_FONT, fill=txt)
            return y + 48
        if kind == "menubar":
            d.rectangle([x, y, x + 430, y + 18], fill=_rgb(theme.brush("documentWindowBackground", "#EEEEEE")),
                        outline=(0, 0, 0))
            d.text((x + 4, y + 4), label, font=_FONT, fill=txt)
            return y + 26
        # generic (statictext, popup, scrollbar, listbox, …)
        d.text((x, y + 3), f"[{kind}] {label}", font=_FONT, fill=txt)
        return y + 20


class SchemeRenderer(Renderer):
    """REAL renderer via ctypes FFI to a host build of the chrome renderer.

    C ABI (the host library, see the host renderer shim):
        int chrome_render(const uint32_t *colors, int n_colors,
                          const int32_t *metrics, int n_metrics,
                          const char *scene, int state, int depth,
                          uint8_t *out_rgba, int w, int h);
    colors are in `_colors()` order; metrics in `METRIC_KEYS` order.
    Built host-side from the drawing library + chrome renderer over a stub RGBA surface.
    """
    name = "scheme"
    LIB_NAMES = ["libchrome.dll", "chrome.dll", "libchrome.so", "libchrome.dylib"]

    _STATE = {"active": 1, "normal": 1, "pressed": 2, "disabled": 0, "inactive": 0}

    def __init__(self):
        import ctypes
        here = os.path.dirname(__file__)
        # help the DLL find any (optional) MinGW runtime deps
        if hasattr(os, "add_dll_directory"):
            for d in (r"C:\msys64\ucrt64\bin", r"C:\msys64\mingw64\bin"):
                if os.path.isdir(d):
                    try: os.add_dll_directory(d)
                    except OSError: pass
        self.lib = None
        for n in self.LIB_NAMES:
            p = os.path.join(here, n)
            if os.path.exists(p):
                self.lib = ctypes.CDLL(p)
                break
        if not self.lib:
            raise RuntimeError(
                "chrome renderer host library not found. Build the host chrome-renderer "
                "library (needs MinGW-w64 gcc); it drops next to this file and the previewer "
                "becomes WYSIWYG-identical to the target. (See README.)")
        self.lib.chrome_render.argtypes = [
            ctypes.POINTER(ctypes.c_uint32), ctypes.c_int,       # colors, n
            ctypes.POINTER(ctypes.c_int32), ctypes.c_int,        # metrics, n
            ctypes.POINTER(ctypes.c_uint16), ctypes.c_int,       # fonts, n
            ctypes.c_char_p, ctypes.c_int, ctypes.c_int,         # scene, state, depth
            ctypes.POINTER(ctypes.c_uint8), ctypes.c_int, ctypes.c_int]
        self.lib.chrome_render.restype = ctypes.c_int
        # SET_SCHEME render path: load a PVSC bundle + render with REAL scheme art (as the target does).
        rs = getattr(self.lib, "chrome_render_scheme", None)
        if rs is not None:
            rs.argtypes = [ctypes.POINTER(ctypes.c_uint8), ctypes.c_int,      # bin, len
                           ctypes.c_char_p, ctypes.c_int, ctypes.c_int,       # scene, state, depth
                           ctypes.POINTER(ctypes.c_uint8), ctypes.c_int, ctypes.c_int]
            rs.restype = ctypes.c_int
        self._has_scheme = rs is not None

    @staticmethod
    def _colors(theme):
        """Flatten a theme to the canonical color order (see the host renderer)."""
        h = lambda s: int(str(s).lstrip("#"), 16)
        fill = theme.state("buttonFill"); frame = theme.state("buttonFrame"); txt = theme.state("buttonText")
        vals = [
            theme.brush("documentWindowBackground", "#CCCCCC"),  # 0 desk
            theme.brush("titleBarActive", "#BBBBBB"),            # 1 frame_fill
            theme.brush("content", "#F0F0F0"),                   # 2 content_fill
            frame[0],                                            # 3 stroke
            theme.brush("deco", "#999999"),                      # 4 deco_window
            theme.brush("deco", "#888888"),                      # 5 deco
            fill[0], fill[1], fill[2],                           # 6-8 state_fill
            frame[0], frame[1], frame[2],                        # 9-11 state_frame
            txt[0], txt[1], txt[2],                              # 12-14 state_text
            theme.brush("mercury", "#9999EE"),                   # 15 mercury
            theme.brush("mercuryBg", "#EEEEEE"),                 # 16 mercury_bg
            "#444444", "#FFFFFF", "#000000",                     # 17 canvas 18 white 19 black
        ]
        return [h(v) for v in vals]

    # canonical metric order — matches the on-target set-metrics call.
    # 0 = "auto / keep default" (theme.metric returns 0 for keys it doesn't define).
    METRIC_KEYS = [
        "titleBarHeight", "menuBarHeight", "scrollBarWidth", "pushButtonHeight",
        "popupButtonHeight", "checkBoxSize", "radioButtonSize", "focusRectOutset",
        "defaultRingPen", "disclosureTriangleW", "littleArrowsW", "littleArrowsH",
        "progressBarThickness", "tabHeightLarge", "sliderThumb",
    ]

    @staticmethod
    def _metrics(theme):
        return [int(theme.metric(k, 0)) for k in SchemeRenderer.METRIC_KEYS]

    # font role -> font handle (shared with the card reader). 0 = keep default.
    FONT_HANDLES = {
        "Chicago-12": 1, "Charcoal-12": 1, "Geneva-9": 2, "Geneva-12": 3,
        "Monaco-9": 4, "Monaco-12": 5, "Shaston-16": 6, "Courier-9": 7, "Courier-12": 8,
        "Helvetica-9": 9, "Helvetica-12": 10, "Times-9": 11, "Times-12": 12, "Venice-12": 13,
    }

    @staticmethod
    def _fonts(theme):
        roles = (theme.font("title", "Chicago-12"), theme.font("label", "Geneva-9"),
                 theme.font("value", "Monaco-9"))
        return [SchemeRenderer.FONT_HANDLES.get(r, 0) for r in roles]

    @staticmethod
    def _scheme_bytes(theme):
        """Compile the theme to a PVSC bundle so the previewer renders via the SCHEME path —
        real scheme art (pxm pixmaps) + applied colors/metrics/fonts, exactly as the target does.
        Returns None if the theme has no buildable scheme (caller falls back to the loose path)."""
        try:
            import theme as _theme, scheme_format
            cols = SchemeRenderer._colors(theme)
            mets = SchemeRenderer._metrics(theme)
            fh = SchemeRenderer._fonts(theme)
            pixmaps = _theme._build_pixmaps(theme)
            return scheme_format.pack_scheme(cols, mets, fh, pixmaps, theme.id)
        except Exception:
            return None

    def render(self, theme, scene, state="active", depth=24):
        import ctypes
        w, h = CANVAS
        buf = (ctypes.c_uint8 * (w * h * 4))()
        st = self._STATE.get(state, 1)
        # Prefer the SCHEME path so scheme art (and the theme's own colors) actually render.
        if self._has_scheme:
            blob = self._scheme_bytes(theme)
            if blob:
                barr = (ctypes.c_uint8 * len(blob)).from_buffer_copy(blob)
                rc = self.lib.chrome_render_scheme(barr, len(blob), (scene or "").encode(),
                                                   st, depth, buf, w, h)
                if rc == 0:
                    return Image.frombytes("RGBA", (w, h), bytes(buf)).convert("RGB")
        # Fallback: the loose colors/metrics/fonts path (procedural, no scheme art).
        cols = self._colors(theme); arr = (ctypes.c_uint32 * len(cols))(*cols)
        mets = self._metrics(theme); marr = (ctypes.c_int32 * len(mets))(*mets)
        fonts = self._fonts(theme); farr = (ctypes.c_uint16 * len(fonts))(*fonts)
        rc = self.lib.chrome_render(arr, len(cols), marr, len(mets), farr, len(fonts),
                                    (scene or "").encode(), st, depth, buf, w, h)
        if rc != 0:
            raise RuntimeError(f"chrome_render rc={rc}")
        return Image.frombytes("RGBA", (w, h), bytes(buf)).convert("RGB")


def best_available():
    """Prefer the real renderer; fall back to placeholder with a note."""
    try:
        return SchemeRenderer(), None
    except Exception as e:
        return PlaceholderRenderer(), str(e)
