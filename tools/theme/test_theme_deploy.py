#!/usr/bin/env python3
"""Deterministic rail: a theme (a PVSC scheme bundle) wraps as the rCustomScheme
GS/OS resource and round-trips through the resource-fork deploy pipeline byte-identical.

Chain:
  pack_scheme (the theme tool's authoring)  ->  PVSC bundle (golden)
  theme resource                            ->  reziigs source (rCustomScheme)
  reziigs                                   ->  the resource fork
  diskiigs add-forked                       ->  deployed on a ProDOS volume
  diskiigs extract --rsrc                   ->  the fork read back
  parse the IIgs resource map               ->  slice the rCustomScheme data
  ASSERT  data == golden bundle  AND  read_scheme(data) parses to the golden params

This is the deterministic golden the build stands on. Pure host; both tool binaries
(reziigs, diskiigs) are passed in.

MIT (c) 2026 Brad Hawthorne <brad@aii.gs>.
"""
import argparse, os, subprocess, sys, tempfile, struct
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import scheme_format

RCUSTOMSCHEME = 0xC0DE
HERE = os.path.dirname(os.path.abspath(__file__))


def run(cmd):
    return subprocess.run(cmd, capture_output=True, text=True)


def golden_bundle():
    """A deterministic PVSC v2 bundle: 20 distinct colors, 15 metrics, 3 fonts, id."""
    colors  = [0x100000 + i for i in range(20)]
    metrics = [i - 7 for i in range(15)]          # spans negative + positive
    fonts   = [1, 2, 3]
    return scheme_format.pack_scheme(colors, metrics, fonts, scheme_id="golden"), \
           (colors, metrics, fonts)


def rd16(b, o): return b[o] | (b[o + 1] << 8)
def rd32(b, o): return b[o] | (b[o + 1] << 8) | (b[o + 2] << 16) | (b[o + 3] << 24)


def extract_resource(fork, want_type):
    """Slice the data of the first resource of `want_type` from an IIgs resource
    fork (resHeader 140 / resMap / 20-byte resReference index)."""
    if len(fork) < 16:
        return None
    map_off = rd32(fork, 4)                        # rFileToMap
    if map_off + 32 > len(fork):
        return None
    to_index = rd16(fork, map_off + 14)            # mapToIndex (from map start)
    used     = rd32(fork, map_off + 24)            # mapIndexUsed
    idx = map_off + to_index
    for i in range(used):
        e = idx + i * 20
        if e + 20 > len(fork):
            break
        rtype = rd16(fork, e + 0)
        roff  = rd32(fork, e + 6)
        rsize = rd32(fork, e + 12)
        if rtype == want_type and roff + rsize <= len(fork):
            return fork[roff:roff + rsize]
    return None


def main():
    ap = argparse.ArgumentParser(description="theme-deploy deterministic rail")
    ap.add_argument("--reziigs", required=True)
    ap.add_argument("--diskiigs", required=True)
    args = ap.parse_args()
    for t in (args.reziigs, args.diskiigs):
        if not os.path.exists(t):
            print(f"FAIL: tool not found: {t}"); return 1

    bundle, (colors, metrics, fonts) = golden_bundle()
    here = os.path.dirname(os.path.abspath(__file__))

    with tempfile.TemporaryDirectory(prefix="theme_deploy_") as tmp:
        binp = os.path.join(tmp, "golden.scheme.bin")
        with open(binp, "wb") as f:
            f.write(bundle)

        # 1. theme resource: wrap the PVSC bundle as an rCustomScheme reziigs source.
        rp = os.path.join(tmp, "golden.r")
        r = run([sys.executable, os.path.join(here, "theme.py"), "resource", binp, "-o", rp, "--id", "1"])
        if r.returncode != 0 or not os.path.exists(rp):
            print(f"FAIL: theme resource: {(r.stdout or '') + (r.stderr or '')}"); return 1

        # 2. reziigs -> the resource fork.
        res = os.path.join(tmp, "golden.res")
        r = run([args.reziigs, "-o", res, rp])
        if r.returncode != 0 or not os.path.exists(res):
            print(f"FAIL: reziigs: {(r.stdout or '') + (r.stderr or '')}"); return 1

        # 3. mint a volume + add-forked the theme resource (empty data fork).
        vol = os.path.join(tmp, "themes.po")
        if run([args.diskiigs, "create", vol, "1600", "THEMES"]).returncode != 0:
            print("FAIL: diskiigs create"); return 1
        # file type $BC (generic GS/OS doc); the rCustomScheme $C0DE is the RESOURCE
        # type inside the fork, set by reziigs — not the ProDOS file type here.
        if run([args.diskiigs, "add-forked", vol, "-", res, "THEME.THM", "BC", "0000"]).returncode != 0:
            print("FAIL: diskiigs add-forked"); return 1

        # 4. read the resource fork back.
        back = os.path.join(tmp, "back.res")
        if run([args.diskiigs, "extract", "--rsrc", vol, "THEME.THM", back]).returncode != 0 \
                or not os.path.exists(back):
            print("FAIL: diskiigs extract --rsrc"); return 1
        with open(back, "rb") as f:
            fork = f.read()

        # 5. slice the rCustomScheme resource data out of the fork.
        data = extract_resource(fork, RCUSTOMSCHEME)
        if data is None:
            print("FAIL: rCustomScheme ($C0DE) resource not found in the deployed fork"); return 1

        # 6. it must be the golden bundle, byte-identical, and parse to the golden params.
        if data != bundle:
            print(f"FAIL: deployed bundle != golden ({len(data)} vs {len(bundle)} B)"); return 1
        try:
            s = scheme_format.read_scheme(data)
        except Exception as e:
            print(f"FAIL: read_scheme rejected the round-tripped bundle: {e}"); return 1
        p = s.get("params")
        if not p or p["colors"] != [c & 0xFFFFFF for c in colors] \
                or p["metrics"] != metrics or p["fonts"] != fonts:
            print(f"FAIL: parsed params != golden ({p})"); return 1

    print(f"PASS: PVSC theme -> rCustomScheme resource -> add-forked -> extract --rsrc "
          f"round-trips byte-identical ({len(bundle)} B) and parses to the golden params")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
