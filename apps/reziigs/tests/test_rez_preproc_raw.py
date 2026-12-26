#!/usr/bin/env python3
"""Conditionals, embedded NULs, raw resources, FourCC types.  Ledger REZ-01.

The four items this row had left open, each of which exited 0:

1. **`#ifdef` dropped BOTH arms.**  The skip counted `#ifdef`/`#ifndef`/`#if`
   up and `#endif` down and had no notion of `#else`, and every `#ifdef` was
   hardcoded FALSE because `#define` is handled by the parser while the region
   skipping happens in the lexer -- the two could never agree.  A three-resource
   input compiled two, with the missing resource reported nowhere.

2. **An embedded NUL truncated the string.**  The token carried a bare
   `char *`, so every consumer measured with `strlen`: `pstring "x\\0x00y"`
   emitted `01 78` -- one byte of a three-byte string, with the length byte
   agreeing, which is exactly what made it look correct.

3. **`data` and `read` produced nothing.**  MPW Rez's two raw-resource forms
   were lexed -- `TOK_DATA` and `TOK_READ` exist -- and referenced nowhere, so
   the top-level "skip unknown tokens" branch swallowed them and the file
   compiled ZERO resources.

4. **A FourCC resource type was truncated.**  `resource 'TEST' (1)` emitted the
   resource under type `'TS'`, the last two characters.  An Apple IIgs resource
   type is 16 bits; there is no correct truncation, so 3- and 4-character
   literals are refused by name while 1- and 2-character ones still pack.

Every assertion has its opposite beside it: the conditional cases cover defined
AND undefined AND nested, the NUL cases assert exact bytes, `read` with a
missing file must FAIL rather than emit an empty resource, and the FourCC
refusal must not touch `'GB'`, a numeric code, or a named type.
"""
from __future__ import annotations

import os
import re
import subprocess
import sys
import tempfile

REZ = os.environ.get("REZIIGS_BIN")
# A IIGS resource type is a number (ledger REZ-04): the fixtures' type names
# are #defined, as Types.rez defines Apple's.
TYPE_DEFS = "#define rTest $8100\n"


def main() -> int:
    if not REZ or not os.path.exists(REZ):
        print("SKIP: REZIIGS_BIN not set or missing")
        return 77

    failures = []

    def check(label, ok, detail=""):
        print("  %s  %s%s" % ("PASS" if ok else "FAIL", label,
                              ("   " + str(detail)) if detail else ""))
        if not ok:
            failures.append(label)

    with tempfile.TemporaryDirectory() as td:
        def compile_r(src, name="t"):
            p = os.path.join(td, name + ".r")
            out = os.path.join(td, name + ".res")
            if os.path.exists(out):
                os.remove(out)
            with open(p, "w", encoding="ascii", newline="\n") as fh:
                fh.write(TYPE_DEFS + src)
            r = subprocess.run([REZ, "-v", p, "-o", out], capture_output=True,
                               text=True, timeout=120, cwd=td)
            blob = b""
            if os.path.exists(out):
                with open(out, "rb") as fh:
                    blob = fh.read()
            m = re.search(r"Compiled (\d+) resource", r.stdout + r.stderr)
            return r, (int(m.group(1)) if m else None), blob

        def ids(blob):
            got, i = [], 0
            while True:
                j = blob.find(b"\x29\x80", i)
                if j < 0 or j + 4 > len(blob):
                    break
                got.append(blob[j + 2] | (blob[j + 3] << 8))
                i = j + 2
            return sorted(set(got))

        # --- 1. conditionals -------------------------------------------------
        BODY = ("resource rVersion (1) { $\"11\" };\n"
                "#ifdef WANT\n"
                "resource rVersion (2) { $\"22\" };\n"
                "#else\n"
                "resource rVersion (3) { $\"33\" };\n"
                "#endif\n"
                "resource rVersion (4) { $\"44\" };\n")
        for label, src, want in [
            ("#ifdef taken", "#define WANT 1\n" + BODY, [1, 2, 4]),
            ("#ifdef not taken -> #else arm", BODY, [1, 3, 4]),
            ("#ifndef not defined -> then arm",
             BODY.replace("#ifdef WANT", "#ifndef WANT"), [1, 2, 4]),
            ("#ifdef, no #else, not defined",
             "resource rVersion (1) { $\"11\" };\n#ifdef WANT\n"
             "resource rVersion (2) { $\"22\" };\n#endif\n"
             "resource rVersion (4) { $\"44\" };\n", [1, 4]),
            ("nested #ifdef inside a taken arm",
             "#define A 1\nresource rVersion (1) { $\"11\" };\n"
             "#ifdef A\n#ifdef B\nresource rVersion (2) { $\"22\" };\n"
             "#else\nresource rVersion (3) { $\"33\" };\n#endif\n"
             "#else\nresource rVersion (4) { $\"44\" };\n#endif\n"
             "resource rVersion (5) { $\"55\" };\n", [1, 3, 5]),
        ]:
            r, n, blob = compile_r(src)
            check("%s -> ids %s" % (label, want),
                  r.returncode == 0 and ids(blob) == want,
                  "rc=%d compiled=%s ids=%s" % (r.returncode, n, ids(blob)))

        # --- 2. embedded NUL -------------------------------------------------
        for label, field, extra, want in [
            ("pstring", "pstring;", "", [0x03, 0x78, 0x00, 0x79]),
            ("cstring", "cstring;", "", [0x78, 0x00, 0x79, 0x00]),
            ("string", "string;", "  byte = 255;\n", [0x78, 0x00, 0x79, 0xFF]),
        ]:
            src = ("type rTest {\n  %s\n%s};\n"
                   "resource rTest(1) { \"x\\0x00y\" };\n" % (field, extra))
            r, n, blob = compile_r(src)
            want_b = bytes(want)
            check("%s carries the embedded NUL" % label,
                  r.returncode == 0 and want_b in blob,
                  "rc=%d, wanted %s" % (r.returncode,
                                        " ".join("%02X" % c for c in want)))

        # --- 3. data / read --------------------------------------------------
        with open(os.path.join(td, "blob.bin"), "wb") as fh:
            fh.write(bytes([0xDE, 0xAD, 0xBE, 0xEF]))
        r, n, blob = compile_r('data rVersion (1) { $"AABBCC" };\n', "d")
        check("`data` emits its payload",
              r.returncode == 0 and n == 1 and bytes([0xAA, 0xBB, 0xCC]) in blob,
              "rc=%d compiled=%s" % (r.returncode, n))
        r, n, blob = compile_r('read rVersion (2) "blob.bin";\n', "rd")
        check("`read` emits the file's bytes",
              r.returncode == 0 and n == 1 and
              bytes([0xDE, 0xAD, 0xBE, 0xEF]) in blob,
              "rc=%d compiled=%s" % (r.returncode, n))
        r, n, blob = compile_r('read rVersion (3) "no_such.bin";\n', "rm")
        check("`read` with a missing file FAILS", r.returncode != 0,
              "rc=%d" % r.returncode)
        check("  ...and names the file",
              "no_such.bin" in (r.stdout + r.stderr),
              (r.stdout + r.stderr).strip()[:90])

        # --- 4. FourCC resource types ---------------------------------------
        for label, src, want_fail in [
            ("4-char 'TEST'", "resource 'TEST' (1) { $\"AA\" };\n", True),
            ("3-char 'ABC'", "resource 'ABC' (1) { $\"AA\" };\n", True),
            ("4-char type decl", "type 'TEST' {\n  integer;\n};\n", True),
            ("2-char 'GB' still packs", "resource 'GB' (1) { $\"AA\" };\n", False),
            ("numeric code still works", 'resource $8029 (1) { $"AA" };\n', False),
            ("named type still works", 'resource rVersion (1) { $"AA" };\n', False),
        ]:
            r, n, blob = compile_r(src, "fc")
            failed = r.returncode != 0
            check("%s: %s" % (label, "refused" if want_fail else "accepted"),
                  failed == want_fail, "rc=%d" % r.returncode)
            if want_fail:
                check("  ...and says a IIgs type is 16 bits",
                      "16 bits" in (r.stdout + r.stderr),
                      (r.stdout + r.stderr).strip()[:90])

    print()
    if failures:
        print("FAIL: rez_preproc_raw - %d assertion(s): %s"
              % (len(failures), failures[:6]))
        return 1
    print("PASS: rez_preproc_raw - conditionals, NULs, data/read and FourCC "
          "types all behave")
    return 0


if __name__ == "__main__":
    sys.exit(main())
