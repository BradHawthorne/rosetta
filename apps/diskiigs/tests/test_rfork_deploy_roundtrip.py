#!/usr/bin/env python3
"""End-to-end resource-fork deploy round-trip: reziigs -> diskiigs.

Proves the wiring that closes the "resource-fork mint has no consumer" gap:
a reziigs-compiled resource fork is deployed onto a ProDOS volume as the
resource fork of a storage-type $5 extended file (empty data fork), and reads
back byte-identical. Exercises:
  - reziigs        (compile a Rez source -> resource-fork bytes)
  - diskiigs create / add-forked (with '-' empty data fork) / extract --rsrc / stat
  - libdisk_add_forked_file + libdisk_read_fork(RSRC)

Both tool binaries are passed in (CTest supplies $<TARGET_FILE:...>), so the
test is hermetic: it synthesizes its own Rez source and asserts the resource
fork survives the disk round-trip exactly. No committed Apple media.
"""

import argparse
import os
import subprocess
import sys
import tempfile

# A self-contained Rez source: one rPString with a pure hex-data body, so the
# emitted resource fork is deterministic and needs no -I include path.
REZ_SOURCE = 'resource rPString(1) { $"05 48656C6C6F" };\n'


def run(cmd):
    return subprocess.run(cmd, capture_output=True, text=True)


def main() -> int:
    ap = argparse.ArgumentParser(description="reziigs->diskiigs resource-fork deploy round-trip")
    ap.add_argument("--reziigs", required=True)
    ap.add_argument("--diskiigs", required=True)
    args = ap.parse_args()

    for tool in (args.reziigs, args.diskiigs):
        if not os.path.exists(tool):
            print(f"FAIL: tool not found: {tool}")
            return 1

    with tempfile.TemporaryDirectory(prefix="rfork_e2e_") as tmp:
        src = os.path.join(tmp, "theme.r")
        blob = os.path.join(tmp, "theme.res")
        vol = os.path.join(tmp, "vol.po")
        back_rsrc = os.path.join(tmp, "back.res")
        back_data = os.path.join(tmp, "back.data")
        with open(src, "w", encoding="utf-8") as f:
            f.write(REZ_SOURCE)

        # 1. reziigs compiles the Rez source into a standalone resource-fork blob.
        r = run([args.reziigs, "-o", blob, src])
        if r.returncode != 0 or not os.path.exists(blob):
            print(f"FAIL: reziigs compile: {(r.stdout or '') + (r.stderr or '')}")
            return 1
        with open(blob, "rb") as f:
            rfork = f.read()
        if not rfork:
            print("FAIL: reziigs produced an empty resource fork")
            return 1

        # 2. Mint a fresh ProDOS volume and deploy the rfork as a resource fork
        #    of an extended ($5) file with an EMPTY data fork ('-').
        r = run([args.diskiigs, "create", vol, "1600", "THEMEVOL"])
        if r.returncode != 0:
            print(f"FAIL: create: {(r.stdout or '') + (r.stderr or '')}")
            return 1
        r = run([args.diskiigs, "add-forked", vol, "-", blob, "SAMPLE.THEME", "BC", "0000"])
        if r.returncode != 0:
            print(f"FAIL: add-forked: {(r.stdout or '') + (r.stderr or '')}")
            return 1

        # 3. stat must report the extended storage type.
        r = run([args.diskiigs, "stat", vol, "SAMPLE.THEME"])
        if r.returncode != 0 or "Storage: 0x5" not in ((r.stdout or "") + (r.stderr or "")):
            print("FAIL: stat did not report extended storage type 0x5")
            return 1

        # 4. The resource fork must read back byte-identical to what reziigs emitted.
        r = run([args.diskiigs, "extract", "--rsrc", vol, "SAMPLE.THEME", back_rsrc])
        if r.returncode != 0 or not os.path.exists(back_rsrc):
            print(f"FAIL: extract --rsrc: {(r.stdout or '') + (r.stderr or '')}")
            return 1
        with open(back_rsrc, "rb") as f:
            got = f.read()
        if got != rfork:
            print(f"FAIL: resource fork mismatch (got {len(got)}B, want {len(rfork)}B)")
            return 1

        # 5. The data fork must be empty (we deployed '-').
        r = run([args.diskiigs, "extract", vol, "SAMPLE.THEME", back_data])
        if r.returncode != 0:
            print("FAIL: data-fork extract failed")
            return 1
        if os.path.getsize(back_data) != 0:
            print(f"FAIL: data fork not empty ({os.path.getsize(back_data)}B)")
            return 1

    print(f"PASS: reziigs->diskiigs resource fork round-trips byte-identical ({len(rfork)}B)")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
