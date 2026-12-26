#!/usr/bin/env python3
"""Host gate for SET_SCHEME task #58 (the chrome consumer / VISIBLE reskin) — the
fully host-provable slice: prove that the SET_SCHEME apply actually RE-THEMES the
rendered chrome, with no card and no flash.

The #54 gate (test_pb_cmd_gate.c) proves the TAG_CMD record round-trips PB->PV
byte-exact. This gate proves the next link: that feeding two different schemes
through the LITERAL card apply path (pv_scheme_load -> pv_scheme_set_active ->
pv_chrome_set_colors/metrics/fonts -> render) produces two DIFFERENT pictures whose
pixels carry each scheme's own colors. That is exactly what op 0x04 buys the user.

It runs the REAL card code: libpvchrome.dll is a host build of picovu
drawing/{drawing,nfnt_render,pv_chrome,pv_scheme}.c, and pvchrome_render_scheme()
is the byte-for-byte card path (host/pvchrome_host.c:557 — pv_scheme_load(0,..) +
pv_scheme_set_active(0,&th) + do_render). So a green here is a real proof of the
card-side apply, missing only the DVI scanout (the lone flash-gated step, #57).

Asserts (all geometry-free / robust):
  1. render_scheme(A) and render_scheme(B) both succeed (rc==0).
  2. PIXEL CARRIES THE SCHEME COLOR — the desktop ring (the 1px canvas border) is
     >=90% the scheme's desk color (colors[0]); a second color (content_fill,
     colors[2]) appears as an exact pixel. Proven for BOTH A and B against THEIR
     OWN colors, which are disjoint -> non-vacuous.
  3. RESKIN — A and B differ over a large fraction of the buffer (not equivalence;
     the opposite of the #54 ".scheme==.theme" identity check).
  4. DETERMINISM — render_scheme(A) twice is byte-identical (no hidden global state).
  5. FAIL-CLOSED — a malformed bundle returns rc==2, never a half-applied render.

Pure host; the only dependency is libpvchrome.dll (built by host/build.ps1) +
scheme_format.py (the PVSC byte layout, source of truth). No PIL, no tool binaries.

MIT (c) 2026 Brad Hawthorne <brad@aii.gs>.
"""
from __future__ import annotations
import os, sys, ctypes

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import scheme_format

CANVAS = (640, 400)                 # the card render buffer (renderer.py CANVAS)
LIB_NAMES = ["libpvchrome.dll", "pvchrome.dll", "libpvchrome.so", "libpvchrome.dylib"]

# Two schemes whose 20 colors are PAIRWISE DISJOINT, so any pixel-color match ties
# the rendered glass to that scheme's own palette (no ambiguity, no coincidence).
# Order = the canonical pv_chrome color order (renderer.py _colors / pvchrome_host
# apply_colors): 0 desk, 1 frame_fill, 2 content_fill, 3 stroke, 4 deco_window,
# 5 deco, 6-8 state_fill, 9-11 state_frame, 12-14 state_text, 15 mercury,
# 16 mercury_bg, 17 canvas, 18 white, 19 black.
SCHEME_A = [  # "platinum" — light
    0xCCCCCC, 0xBBBBBB, 0xF0F0F0, 0x111111, 0x999999, 0x888888,
    0xDDDDDD, 0xC4C4C4, 0xAAAAAA, 0x010101, 0x020202, 0x030303,
    0x121212, 0x131313, 0x141414, 0x9999EE, 0xEEEEEE, 0x444444,
    0xFEFEFE, 0x050505,
]
SCHEME_B = [  # "charcoal" — dark, every entry distinct from A
    0x33363B, 0x2A2D31, 0x202326, 0xE6E6E6, 0x55585D, 0x44474B,
    0x3C3F44, 0x4C4F54, 0x5C5F64, 0xF1F1F1, 0xF2F2F2, 0xF3F3F3,
    0xC8CCD0, 0xC9CDD1, 0xCACED2, 0x6677CC, 0x1B1E22, 0xBBBBBB,
    0xF8F8F8, 0x0A0A0A,
]
# Identical metrics + fonts for both, so the ONLY independent variable is color —
# the desk-ring/colour-tie assertions stay clean. (m>0 applied; 0 = keep default.)
METRICS = [19, 18, 16, 22, 20, 12, 12, 3, 2, 11, 13, 13, 12, 22, 16]
FONTS = [0, 0, 0]


def _assert(cond, msg):
    if not cond:
        print(f"RESKIN-GATE FAIL: {msg}", file=sys.stderr)
        sys.exit(1)


def _load_lib():
    if hasattr(os, "add_dll_directory"):
        for d in (r"C:\msys64\ucrt64\bin", r"C:\msys64\mingw64\bin"):
            if os.path.isdir(d):
                try: os.add_dll_directory(d)
                except OSError: pass
    for n in LIB_NAMES:
        p = os.path.join(HERE, n)
        if os.path.exists(p):
            lib = ctypes.CDLL(p)
            rs = getattr(lib, "pvchrome_render_scheme", None)
            _assert(rs is not None, f"{n} lacks pvchrome_render_scheme (rebuild host/build.ps1)")
            rs.argtypes = [ctypes.POINTER(ctypes.c_uint8), ctypes.c_int,        # bin, len
                           ctypes.c_char_p, ctypes.c_int, ctypes.c_int,         # scene, state, depth
                           ctypes.POINTER(ctypes.c_uint8), ctypes.c_int, ctypes.c_int]
            rs.restype = ctypes.c_int
            return lib, rs
    _assert(False, "libpvchrome not found next to this file — run host/build.ps1 (needs MinGW gcc)")


def _bundle(colors):
    return scheme_format.pack_scheme(colors, METRICS, FONTS, (), "reskin")


def _render(rs, blob, scene, state=1):
    w, h = CANVAS
    buf = (ctypes.c_uint8 * (w * h * 4))()
    barr = (ctypes.c_uint8 * len(blob)).from_buffer_copy(blob)
    rc = rs(barr, len(blob), scene.encode(), state, 24, buf, w, h)
    return rc, bytes(buf)


def _px(buf, x, y):
    o = (y * CANVAS[0] + x) * 4
    return buf[o], buf[o + 1], buf[o + 2]          # (R, G, B)


def _rgb(c):
    return ((c >> 16) & 0xFF, (c >> 8) & 0xFF, c & 0xFF)


def _desk_frame_pixels(buf):
    # The desktop background frame: the full bottom row + the side columns BELOW the
    # menubar. (The TOP edge is the menu bar — it carries content_fill, not desk — so
    # it is excluded.) This frame is pure desktop margin in every windowed chrome scene.
    w, h = CANVAS
    out = [_px(buf, x, h - 1) for x in range(w)]            # bottom row (all desktop)
    for y in range(h // 4, h - 1):                          # side columns, clear of the menubar
        out.append(_px(buf, 0, y)); out.append(_px(buf, w - 1, y))
    return out


def _diff_fraction(a, b):
    # changed-pixel fraction, thresholded per channel like theme_preview _diff (v>16)
    w, h = CANVAS
    changed = 0
    for i in range(0, len(a), 4):
        if (abs(a[i] - b[i]) > 16 or abs(a[i + 1] - b[i + 1]) > 16
                or abs(a[i + 2] - b[i + 2]) > 16):
            changed += 1
    return changed / (w * h)


def _exact_pixel_present(buf, rgb):
    r, g, bl = rgb
    for i in range(0, len(buf), 4):
        if buf[i] == r and buf[i + 1] == g and buf[i + 2] == bl:
            return True
    return False


def _check_color_tie(name, buf, colors):
    desk = _rgb(colors[0])
    frame = _desk_frame_pixels(buf)
    hits = sum(1 for p in frame if p == desk)
    frac = hits / len(frame)
    _assert(frac >= 0.92,
            f"{name}: desktop frame is {frac:.1%} desk {desk}, want >=92% "
            f"(the rendered desktop must carry the scheme's desk color = colors[0])")
    content = _rgb(colors[2])
    _assert(_exact_pixel_present(buf, content),
            f"{name}: scheme content_fill {content} (colors[2]) never reaches a pixel "
            f"(a second scheme color must render)")
    return frac


def run(scene="finder"):
    lib, rs = _load_lib()
    blobA, blobB = _bundle(SCHEME_A), _bundle(SCHEME_B)

    rcA, A = _render(rs, blobA, scene)
    rcB, B = _render(rs, blobB, scene)
    _assert(rcA == 0, f"render_scheme(A) rc={rcA} (want 0)")
    _assert(rcB == 0, f"render_scheme(B) rc={rcB} (want 0)")

    # 2. pixel carries the scheme color — proven for each scheme vs its OWN palette.
    fa = _check_color_tie("A", A, SCHEME_A)
    fb = _check_color_tie("B", B, SCHEME_B)

    # 3. reskin — the two schemes paint a materially different picture.
    frac = _diff_fraction(A, B)
    _assert(frac >= 0.25,
            f"A vs B differ in only {frac:.1%} of pixels (want >=25%): SET_SCHEME "
            f"did not visibly re-theme")

    # 4. determinism — same scheme twice is byte-identical (no hidden global state).
    rcA2, A2 = _render(rs, blobA, scene)
    _assert(rcA2 == 0 and A2 == A, "render_scheme(A) is not deterministic across calls")

    # 5. fail-closed — a malformed bundle returns rc==2, never a half-render.
    rcBad, _ = _render(rs, b"XXXX" + bytes(160), scene)
    _assert(rcBad == 2, f"malformed bundle rc={rcBad} (want 2 = fail-closed)")

    print(f"RESKIN-GATE PASS [{scene}]: SET_SCHEME re-themes the chrome on the real card "
          f"apply path -- A desk-frame {fa:.0%}, B desk-frame {fb:.0%}, A!=B over {frac:.0%} "
          f"of the buffer, deterministic, fail-closed. (Card-identical via libpvchrome; "
          f"only the DVI scanout is flash-gated, #57.)")


# pytest entry points (collectable) — same asserts, a couple of scenes.
def test_reskin_finder():
    run("finder")


def test_reskin_dialog():
    run("dialog")


if __name__ == "__main__":
    scenes = sys.argv[1:] or ["finder", "dialog", "tier2"]
    for s in scenes:
        run(s)
