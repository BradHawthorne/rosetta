#!/usr/bin/env python3
"""make_preview.py - turn a cold_boot_capture.py frame folder into stills + MP4.

    make_preview.py PNG_DIR OUT_DIR [--fps 4] [--press-at 55]
                    [--segments after:2.5-7,boot:10-20.5,boot:21-32,...]
                    [--stills act1=after:3,act2=boot:18,act3=boot:28,act4=boot:39]
                    [--keep-blanks]

Frames are ordered by guest time (boot_gNNN.NNs_* then after_press_gNNN.NNs_*,
the press time added from --press-at).  Every frame goes through the
fill-mode rule of fill_resolve.py (GSSquared's "shr" PNG verb ignores SCB bit
5; see that script), then is scaled to 1280x800 with nearest-neighbour
(SHR lines doubled; 320-mode frames widened 4x, 640-mode 1x) -- text-mode
frames, which the harness grabs from the SDL backbuffer, are resized
smoothly.  ffmpeg writes OUT_DIR/rosetta_xmas2026_preview.mp4 (H.264, yuv420p)
at --fps, which should be 1 / the capture spacing for real time.

--segments lists the pieces of the capture, in the order they should play,
as WINDOW:START-END where WINDOW is "boot" or "after" (after_press) and the
times are that window's guest seconds.  The showcase disk boots straight into
the app, so Act 1 (the Finder with the XMAS2026 icon and the Telemetry NDA) is
captured after the demo has quit and the harness has opened the volume and the
NDA; putting "after:" first makes the video run Act 1 -> Act 2 -> Act 3 ->
Act 4 -> the Finder again.

Unless --keep-blanks is given, two kinds of dead frame are dropped:
* text-mode frames.  The harness grabs those from the SDL backbuffer, which
  includes GSSquared's window border, so they are 1288x903 instead of
  1280x400 / 640x400.  While GS/OS reloads the Finder after the app quits
  the screen is the blue 80-column text screen for about 3.5 s.
* blank frames (one colour on 97 % or more of the screen: the black frames
  while the video mode changes).  At most one of each run is kept, so a mode
  change still reads as a short cut to black.

--stills writes named 1280x800 stills (NAME=WINDOW:TIME, TIME the nearest
captured frame) into OUT_DIR.

The harness runs GSSquared with SDL_AUDIODRIVER=dummy, so the video is silent.
"""
import argparse
import glob
import os
import re
import subprocess
import sys

from PIL import Image

SENT = (255, 0, 255)
NAME = re.compile(r"(boot|after_press)_g(\d+\.\d+)s_")


def resolve(im):
    im = im.convert("RGB")
    w, h = im.size
    px = im.load()
    for y in range(h):
        prev = None
        for x in range(w):
            p = px[x, y]
            if p == SENT and prev is not None:
                px[x, y] = prev
            else:
                prev = p
    return im


def norm(im):
    w, h = im.size
    if (w, h) in ((1280, 400), (640, 400)):
        return im.resize((1280, 800), Image.NEAREST)
    return im.resize((1280, 800), Image.LANCZOS)


def is_text_grab(im):
    return im.size not in ((1280, 400), (640, 400))


def is_blank(im):
    cols = im.convert("RGB").getcolors(1 << 24)
    if not cols:
        return False
    return max(c for c, _ in cols) >= 0.97 * im.size[0] * im.size[1]


def window(name):
    return "after_press" if name in ("after", "after_press") else name


def load(png_dir, press_at):
    frames = []
    for f in glob.glob(os.path.join(png_dir, "*.png")):
        m = NAME.search(os.path.basename(f))
        if m:
            g = float(m.group(2))
            t = g + (press_at if m.group(1) == "after_press" else 0.0)
            frames.append({"t": t, "g": g, "win": m.group(1), "path": f})
    frames.sort(key=lambda e: e["t"])
    return frames


def select(frames, segments):
    out = []
    for seg in segments.split(","):
        seg = seg.strip()
        if not seg:
            continue
        m = re.fullmatch(r"(boot|after|after_press):(\d+(?:\.\d+)?)-(\d+(?:\.\d+)?)", seg)
        if not m:
            raise SystemExit("bad segment %r (want boot:START-END or after:START-END)" % seg)
        win, a, b = window(m.group(1)), float(m.group(2)), float(m.group(3))
        out += [e for e in frames if e["win"] == win and a - 1e-6 <= e["g"] <= b + 1e-6]
    return out


def drop_dead(frames):
    out, dropped, blanks = [], [], 0
    for e in frames:
        im = Image.open(e["path"])
        if is_text_grab(im):
            dropped.append((e, "text"))
            continue
        if is_blank(resolve(im)):
            blanks += 1
            if blanks > 1:
                dropped.append((e, "blank"))
                continue
        else:
            blanks = 0
        out.append(e)
    return out, dropped


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("png_dir")
    ap.add_argument("out_dir")
    ap.add_argument("--fps", type=float, default=4.0)
    ap.add_argument("--press-at", type=float, default=0.0)
    ap.add_argument("--segments", default="")
    ap.add_argument("--stills", default="")
    ap.add_argument("--keep-blanks", action="store_true")
    a = ap.parse_args()
    frames = load(a.png_dir, a.press_at)
    if not frames:
        print("no frames")
        return 1
    os.makedirs(a.out_dir, exist_ok=True)
    if a.stills:
        for item in a.stills.split(","):
            name, _, where = item.strip().partition("=")
            win, _, ts = where.partition(":")
            win, ts = window(win), float(ts)
            cands = [e for e in frames if e["win"] == win]
            if not cands:
                print("no %s frames for still %s" % (win, name))
                return 1
            e = min(cands, key=lambda e: abs(e["g"] - ts))
            dst = os.path.join(a.out_dir, name + ".png")
            norm(resolve(Image.open(e["path"]))).save(dst)
            print("still %s <- %s" % (dst, os.path.basename(e["path"])))
    if a.segments:
        frames = select(frames, a.segments)
        if not frames:
            print("no frames in --segments")
            return 1
    if not a.keep_blanks:
        frames, dropped = drop_dead(frames)
        for e, why in dropped:
            print("drop %-5s %s" % (why, os.path.basename(e["path"])))
    seq = os.path.join(a.out_dir, "frames")
    os.makedirs(seq, exist_ok=True)
    for old in glob.glob(os.path.join(seq, "f*.png")):
        os.remove(old)
    for i, e in enumerate(frames):
        norm(resolve(Image.open(e["path"]))).save(os.path.join(seq, "f%04d.png" % i))
    mp4 = os.path.join(a.out_dir, "rosetta_xmas2026_preview.mp4")
    r = subprocess.run(["ffmpeg", "-y", "-loglevel", "error", "-framerate", str(a.fps), "-i",
                        os.path.join(seq, "f%04d.png"), "-c:v", "libx264", "-pix_fmt", "yuv420p",
                        "-r", "30", mp4], capture_output=True, text=True)
    if r.returncode:
        print(r.stderr)
        return 1
    print("%d frames, %.2f s -> %s" % (len(frames), len(frames) / a.fps, mp4))
    print("order: " + " ".join("%s%.2f" % ("a" if e["win"] == "after_press" else "b", e["g"])
                               for e in frames))
    return 0


if __name__ == "__main__":
    sys.exit(main())
