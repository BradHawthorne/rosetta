#!/usr/bin/env python3
"""diskiigs must never follow a forged or cyclic subdirectory link.

External audit 2026-12-17 (ledger EXT-01, EXT-02).  A directory entry whose
storage type says "subdirectory" ($D) carries a key-block pointer, and the
tools used to follow it without looking at the block it names:

  * 'delete -r' descended into whatever the pointer named.  With one entry
    in TEST/SUB relabelled $D and pointed at block 2 (the volume directory),
    it erased every file on the disk, freed the volume directory's own blocks
    and exited 0.
  * 'list -R' and 'extract-all' recurse by path; a link back to an ancestor
    made the walk re-enter it until the stack overflowed.

A real subdirectory's key block starts with a subdirectory header (storage
$E) whose parent_pointer names the directory block holding its entry.  The
images here are built from scratch in a temp directory (no committed disk
images): diskiigs creates a clean volume and this script forges the links.

Cases (--case):
  delete   forged links: delete -r must refuse and leave the image untouched;
           a clean delete -r of the same tree must still work.
  list     list -R on forged/cyclic images must stop with an error, no crash.
  extract  extract-all on the same images: an error, no crash, no runaway tree.
"""
import argparse
import hashlib
import subprocess
import sys
import tempfile
from pathlib import Path

BLOCK = 512
ENTRY = 39
failures = []


def check(label, ok, detail=""):
    print(("  PASS  " if ok else "  FAIL  ") + label + (("   " + detail) if detail and not ok else ""))
    if not ok:
        failures.append(label)


class Volume:
    """Just enough ProDOS to find entries and forge links (independent of libdisk)."""

    def __init__(self, data):
        self.d = bytearray(data)

    def blk(self, n):
        return self.d[n * BLOCK:(n + 1) * BLOCK]

    def entries(self, key):
        """Yield (block, offset, entry bytes) for every live entry of a directory."""
        cur, seen = key, set()
        while cur and cur not in seen:
            seen.add(cur)
            b = self.blk(cur)
            off = 4 + ENTRY if cur == key else 4
            while off + ENTRY <= BLOCK:
                e = b[off:off + ENTRY]
                if e[0] and (e[0] >> 4) not in (0xE, 0xF):
                    yield cur, off, e
                off += ENTRY
            cur = b[2] | (b[3] << 8)

    def find(self, path):
        """(entry block, offset, key pointer, storage) of a volume-relative path."""
        key, hit = 2, None
        for comp in path.split("/"):
            hit = None
            for blk, off, e in self.entries(key):
                if bytes(e[1:1 + (e[0] & 15)]).decode() == comp.upper():
                    hit = (blk, off, e[0x11] | (e[0x12] << 8), e[0] >> 4)
                    break
            if hit is None:
                raise KeyError(path)
            key = hit[2]
        return hit

    def relink(self, path, storage, key):
        """Rewrite an entry's storage nibble and key pointer in place."""
        blk, off, _, _ = self.find(path)
        p = blk * BLOCK + off
        self.d[p] = (storage << 4) | (self.d[p] & 15)
        self.d[p + 0x11] = key & 0xFF
        self.d[p + 0x12] = key >> 8

    def plant_entry(self, raw_name, storage, key):
        """Write a raw entry into the first free slot of the volume directory."""
        off = 4 + ENTRY
        while self.d[2 * BLOCK + off]:
            off += ENTRY
        p = 2 * BLOCK + off
        self.d[p:p + ENTRY] = bytes(ENTRY)
        self.d[p] = (storage << 4) | len(raw_name)
        self.d[p + 1:p + 1 + len(raw_name)] = raw_name
        self.d[p + 0x11] = key & 0xFF
        self.d[p + 0x12] = key >> 8

    def set_parent_pointer(self, dir_path, value):
        """Rewrite a subdirectory header's parent_pointer (+$27/$28 of its key block)."""
        key = self.find(dir_path)[2]
        p = key * BLOCK + 4 + 0x23
        self.d[p] = value & 0xFF
        self.d[p + 1] = value >> 8


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--diskiigs", required=True)
    ap.add_argument("--case", required=True, choices=("delete", "list", "extract"))
    a = ap.parse_args()
    dk = str(Path(a.diskiigs).resolve())

    with tempfile.TemporaryDirectory(prefix="dsk-dirguard-") as t:
        tmp = Path(t)

        def run(*args, timeout=60):
            try:
                return subprocess.run([dk, *map(str, args)], capture_output=True, text=True,
                                      errors="replace", timeout=timeout, cwd=tmp)
            except subprocess.TimeoutExpired as exc:
                return subprocess.CompletedProcess(exc.cmd, -999, "", "TIMEOUT")

        # A 280-block volume like the audit's: TEST/SUB/{F1,N1}, plus a file at
        # the root and a second tree that must survive any delete.
        base = tmp / "base.po"
        (tmp / "f3000").write_bytes(bytes(i & 0xFF for i in range(3000)))
        (tmp / "f100").write_bytes(b"n" * 100)
        steps = [("create", base, 280, "AUDIT"),
                 ("mkdir", base, "TEST/SUB"),
                 ("mkdir", base, "KEEP/DEEP"),
                 ("add", base, tmp / "f3000", "TEST/SUB/F1", "06", "0000"),
                 ("add", base, tmp / "f100", "TEST/SUB/N1", "06", "0000"),
                 ("add", base, tmp / "f3000", "ROOTFILE", "06", "0000"),
                 ("add", base, tmp / "f100", "KEEP/DEEP/K1", "06", "0000")]
        for s in steps:
            r = run(*s)
            if r.returncode != 0:
                print("setup failed:", s, r.stdout, r.stderr)
                return 2
        clean = base.read_bytes()
        v = Volume(clean)
        test_key = v.find("TEST")[2]
        f1_key = v.find("TEST/SUB/F1")[2]

        def forged(name, mutate):
            vol = Volume(clean)
            mutate(vol)
            path = tmp / (name + ".po")
            path.write_bytes(bytes(vol.d))
            return path

        images = {
            # The audit's image: N1 claims to be a directory whose key is the volume directory.
            "to_volume_dir": forged("to_volume_dir", lambda vol: vol.relink("TEST/SUB/N1", 0xD, 2)),
            # A link to an ancestor: TEST's header says its parent is the root, not SUB.
            "to_ancestor": forged("to_ancestor", lambda vol: vol.relink("TEST/SUB/N1", 0xD, test_key)),
            # A link to a file's index block (no directory header at all).
            "to_data_block": forged("to_data_block", lambda vol: vol.relink("TEST/SUB/N1", 0xD, f1_key)),
            # A key pointer past the end of the volume.
            "past_end": forged("past_end", lambda vol: vol.relink("TEST/SUB/N1", 0xD, 0x7FFF)),
            # A cycle a header check alone cannot see: TEST's back-link is zeroed
            # (as images written before parent linkage existed have it), and
            # SUB/N1 points back at TEST.
            "legacy_cycle": forged("legacy_cycle", lambda vol: (vol.set_parent_pointer("TEST", 0),
                                                                 vol.relink("TEST/SUB/N1", 0xD, test_key))),
        }
        # The audit's list/extract crash inputs: a $D entry whose name is NUL
        # bytes, so its path is the empty string -- the volume directory again.
        # (Not a delete case: such a name cannot be typed as a path.)
        nul = forged("nul_name", lambda vol: vol.plant_entry(bytes(5), 0xD, 0))

        def free_blocks(img):
            r = run("info", img)
            for line in r.stdout.splitlines():
                if line.lower().startswith("free blocks:"):
                    return int(line.split(":")[1])
            return None

        if a.case == "delete":
            for name, img in images.items():
                before = hashlib.sha256(img.read_bytes()).hexdigest()
                r = run("delete", img, "TEST/SUB", "-r")
                check(f"{name}: delete -r refuses (exit 1, no crash)", r.returncode == 1,
                      f"rc={r.returncode} {r.stderr.strip()[-300:]}")
                after = hashlib.sha256(img.read_bytes()).hexdigest()
                check(f"{name}: the image is byte-identical after the refusal", before == after)
                check(f"{name}: the refusal names the damaged entry",
                      "N1" in r.stderr.upper(), r.stderr.strip()[-300:])
            # Control: the same tree, undamaged, still deletes and frees exactly its blocks.
            ok = tmp / "clean.po"
            ok.write_bytes(clean)
            free0 = free_blocks(ok)
            r = run("delete", ok, "TEST/SUB", "-r")
            check("clean: delete -r succeeds", r.returncode == 0, r.stderr.strip()[-300:])
            listing = run("list", ok, "-R").stdout.upper()
            check("clean: TEST/SUB is gone; TEST, ROOTFILE and KEEP/DEEP/K1 remain",
                  "TEST/SUB" not in listing and "ROOTFILE" in listing and "KEEP/DEEP/K1" in listing
                  and "TEST" in listing, listing)
            # SUB's key block (1), F1 (3000 bytes: a sapling, 1 index + 6 data = 7)
            # and N1 (a seedling, 1).
            free1 = free_blocks(ok)
            check("clean: exactly SUB's 9 blocks were freed",
                  free0 is not None and free1 == free0 + 9, f"{free0} -> {free1}")
        elif a.case == "list":
            for name, img in list(images.items()) + [("nul_name", nul)]:
                r = run("list", img, "/", "-R", "-l")
                check(f"{name}: list -R exits 1 (no crash, no hang)", r.returncode == 1,
                      f"rc={r.returncode} {r.stderr.strip()[-300:]}")
                check(f"{name}: the listing is finite", r.stdout.count("\n") < 40,
                      f"{r.stdout.count(chr(10))} lines")
                check(f"{name}: the error names the damaged entry",
                      ("N1" if name != "nul_name" else "NOT A VALID PRODOS NAME") in r.stderr.upper(),
                      r.stderr.strip()[-300:])
                check(f"{name}: the healthy entries were listed",
                      "TEST/SUB/F1" in r.stdout and "KEEP/DEEP/K1" in r.stdout, r.stdout[-400:])
            r = run("list", base, "/", "-R", "-l")
            check("clean: list -R succeeds", r.returncode == 0, r.stderr.strip()[-300:])
        else:
            for name, img in list(images.items()) + [("nul_name", nul)]:
                out = tmp / ("x_" + name)
                r = run("extract-all", img, out, "--meta")
                check(f"{name}: extract-all exits 1 (no crash, no hang)", r.returncode == 1,
                      f"rc={r.returncode} {r.stderr.strip()[-300:]}")
                depth = max((len(p.relative_to(out).parts) for p in out.rglob("*")), default=0) \
                    if out.exists() else 0
                check(f"{name}: no runaway directory tree on the host", depth <= 4, f"depth {depth}")
                check(f"{name}: the error names the damaged entry",
                      ("N1" if name != "nul_name" else "NOT A VALID PRODOS NAME") in r.stderr.upper(),
                      r.stderr.strip()[-300:])
            out = tmp / "x_clean"
            r = run("extract-all", base, out, "--meta")
            check("clean: extract-all succeeds", r.returncode == 0, r.stderr.strip()[-300:])
            check("clean: KEEP/DEEP/K1 extracted", (out / "KEEP" / "DEEP" / "K1").is_file())

    print(f"{len(failures)} failure(s)")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
