#!/usr/bin/env python3
"""The "\\p" Pascal-string prefix, by value and by diagnostic.

Source of the rule: ORCA/C's own scanner (external/ORCA/Sources/CC.2.2.0/Scanner.pas, EscapeCh and the ch_string
case).  Read there, not guessed:
  * `\\p` as the FIRST character of a string literal makes it a p-string: the first byte is replaced by the count of
    bytes that follow it (escapes count as one byte each), and `\\p` anywhere else is the character 'p';
  * every string literal, p-string included, ends with a NUL that is part of the object (sizeof("\\pOK") == 4);
  * in a concatenation the p-string must be the first literal and its length byte is recomputed over the whole;
  * a length byte holds 0..255 only.
cciigs has two escape personalities: the default (ISO/ORCA/MPW-IIgs) modes, where `\\p` means this, and GNU mode
(--std=gnu*), where it is an unknown escape and gives 'p' as it always did.  The NUL rule is ORCA/C's; MPW-IIgs C has
no source on disk, so its trailing byte is not separately measured (owner decision D7: one rule in both IIgs modes).

Strings are measured as objects, not as C strings: a p-string whose length byte is 0 ("\\p") and a literal with an
embedded NUL ("a\\0b") are whole objects too.

usage: test_pstring_values.py --cc ... --as ... --ln ... --sim ... --rt ...
"""
import os
import subprocess
import sys
import tempfile

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))  # also under python -I
import test_builtin_values as values  # noqa: E402

GNU = ["--std=gnu11"]
R = values.RES


def case(name, globals_src, body, expected, cflags=()):
    return {"name": name, "lang": "c", "runtime": True, "cflags": list(cflags),
            "src": "static volatile unsigned int *o;\n" + globals_src
                   + "\nvoid main(void) { o = (volatile unsigned int *)VH_RESULT;\n" + body + "\n}",
            "asserts": [(R + 2 * i, 16, v) for i, v in enumerate(expected)]}


def bytes_of(var, n):
    return " ".join(f"o[{i + 1}] = (unsigned char){var}[{i}];" for i in range(n))


values.CASES = [
    # the object: length byte, the text, the NUL; sizeof counts all of it
    case("global_array", 'static char a[] = "\\pOK";',
         "o[0] = sizeof(a); " + bytes_of("a", 4), [4, 2, 0x4F, 0x4B, 0]),
    case("local_array", "",
         'char a[] = "\\pOK"; o[0] = sizeof(a); ' + bytes_of("a", 4), [4, 2, 0x4F, 0x4B, 0]),
    case("pointer", 'static const char *p = "\\pZZ";',
         "o[0] = (unsigned char)p[0]; o[1] = (unsigned char)p[1]; o[2] = (unsigned char)p[3];", [2, 0x5A, 0]),
    # the empty p-string is two bytes: length 0 and the NUL (the length byte used to end the C string)
    case("empty", 'static char a[] = "\\p";', "o[0] = sizeof(a); o[1] = (unsigned char)a[0]; o[2] = (unsigned char)a[1];",
         [2, 0, 0]),
    # a declared size larger than the string: the rest is zero (Dialog2Defs.h FServerNameTextBuf[35])
    case("sized_array", 'static char a[8] = "\\pHi";',
         "o[0] = sizeof(a); " + bytes_of("a", 8), [8, 2, 0x48, 0x69, 0, 0, 0, 0]),
    # escapes count as one byte each: \x41 \101 \n \r
    case("escapes_count_once", 'static char a[] = "\\p\\x41\\101\\n\\r";',
         "o[0] = sizeof(a); " + bytes_of("a", 6), [6, 4, 0x41, 0x41, 10, 13]),
    # a high-bit byte is one byte of text (the corpus has Mac-Roman text)
    case("high_bit", 'static char a[] = "\\p\\xa9" "x";', "o[0] = sizeof(a); " + bytes_of("a", 4), [4, 2, 0xA9, 0x78]),
    # adjacent literals: the length byte covers the whole concatenation
    case("concatenated", 'static char a[] = "\\pAB" "CD" "\\x45";',
         "o[0] = sizeof(a); " + bytes_of("a", 7), [7, 5, 0x41, 0x42, 0x43, 0x44, 0x45]),
    # only the FIRST character: elsewhere \p is 'p'
    case("not_leading", 'static char a[] = "x\\py";', "o[0] = sizeof(a); " + bytes_of("a", 4), [4, 0x78, 0x70, 0x79]),
    case("not_leading_after_p", 'static char a[] = "\\p\\pq";',
         "o[0] = sizeof(a); " + bytes_of("a", 4), [4, 2, 0x70, 0x71]),
    case("char_constant", "", "o[0] = '\\p';", [0x70]),
    # 255 is the longest a length byte holds
    case("longest", 'static char a[] = "\\p' + "z" * 255 + '";',
         "o[0] = sizeof(a); o[1] = (unsigned char)a[0]; o[2] = (unsigned char)a[255]; o[3] = (unsigned char)a[256];",
         [257, 255, 0x7A, 0]),
    # an ordinary string with an embedded NUL is an object of its stated length
    case("embedded_nul", 'static char a[] = "a\\0b";', "o[0] = sizeof(a); " + bytes_of("a", 4), [4, 0x61, 0, 0x62]),
    # a backslash-newline inside a literal is a line splice (C phase 2): no byte at all.  It gave a
    # newline byte (ErrorHandling.c UnknownUser, PasswordDefs.h ConfirmMsg), and the p-string counts what is left
    case("splice", 'static char a[] = "ab\\\ncd";', "o[0] = sizeof(a); " + bytes_of("a", 5), [5, 0x61, 0x62, 0x63, 0x64, 0]),
    case("splice_pascal", 'static char a[] = "\\pab\\r\\\ncd";', "o[0] = sizeof(a); " + bytes_of("a", 6),
         [7, 5, 0x61, 0x62, 13, 0x63, 0x64]),
    # GNU mode: \p is an unknown escape, 'p', as it always was
    case("gnu_mode", 'static char a[] = "\\pOK";', "o[0] = sizeof(a); " + bytes_of("a", 4),
         [4, 0x70, 0x4F, 0x4B], cflags=GNU),
    case("std_c89", 'static char a[] = "\\pOK";', "o[0] = sizeof(a); " + bytes_of("a", 4),
         [4, 2, 0x4F, 0x4B], cflags=["--std=c89"]),
]

LONG = "z" * 256

# (source, flags, "ok" + diagnostic fragment that must appear or None for "no diagnostic at all", or "error" fragment)
DIAGNOSTICS = [
    ('char a[] = "\\pOK";', [], ("ok", None)),
    ('char a[] = "\\pOK";', GNU, ("ok", "unknown escape sequence '\\p'")),
    ('char a[] = "x\\py";', [], ("ok", "'\\p' is the character 'p' here: it marks a Pascal string only as the first character")),
    ('int a = \'\\p\';', [], ("ok", "'\\p' is the character 'p' here: it marks a Pascal string only as the first character")),
    ('#if 0\nchar a[] = "x\\py";\n#endif\nint b;', [], ("ok", None)),
    ('char a[] = "\\p' + LONG + '";', [], ("error", "Pascal string of 256 bytes: the length byte holds at most 255")),
    ('char a[] = "\\p' + "z" * 200 + '" "' + "z" * 100 + '";', [],
     ("error", "Pascal string of 300 bytes: the length byte holds at most 255")),
]


def diagnostics(cc):
    failures = 0
    with tempfile.TemporaryDirectory(prefix="pstring_") as tmp:
        src, out = os.path.join(tmp, "d.c"), os.path.join(tmp, "d.s")
        for i, (text, flags, (kind, want)) in enumerate(DIAGNOSTICS):
            with open(src, "w", newline="\n") as f:
                f.write(text + "\n")
            r = subprocess.run([cc, "-S"] + flags + [src, "-o", out], capture_output=True, text=True)
            err = r.stderr
            if kind == "error":
                ok = r.returncode != 0 and want in err
            elif want is None:
                ok = r.returncode == 0 and "warning:" not in err
            else:
                ok = r.returncode == 0 and want in err
            print(f"{'PASS' if ok else 'FAIL'} diag {i} {flags or ['default']} {text.splitlines()[0][:50]!r}")
            if not ok:
                failures += 1
                print(f"  rc={r.returncode} want={kind}:{want!r}\n  stderr: {err.strip()[:400]}")
    return failures


if __name__ == "__main__":
    cc = sys.argv[sys.argv.index("--cc") + 1] if "--cc" in sys.argv else None
    bad = diagnostics(cc) if cc else 1
    rc = values.main()
    sys.exit(1 if (bad or rc) else 0)