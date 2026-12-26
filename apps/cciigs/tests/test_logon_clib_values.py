#!/usr/bin/env python3
"""strncpy, toupper/tolower, c2pstr and p2cstr in the owned C runtime.  Ledger R-logon-clib.

Logon (decision 9's C control panel) calls four C library routines that MPW's CLib supplied
and the owned runtime did not, so its link reported them undefined.  The owned headers
already declared them (<string.h>, <ctype.h>, and <strings.h> for the MPW string pair):

    p = strncpy(User_Name,(*myHandle),len);   *(p+len)=0;   c2pstr(p);      (Appleshare.c)
    cs=toupper(*s++);  ct=toupper(*t++);                                    (AutoLogon.c)
    p2cstr(pathbuf);   p2cstr(Password);                                    (four files)

What each does is the C standard's (strncpy, toupper, tolower) and MPW C's, which <strings.h>
records: c2pstr and p2cstr convert a string in place between C's NUL-terminated form and
Pascal's length byte, and return their argument.

Cases (at -O0 and -O2):
  - strncpy copies n bytes, pads with NULs when the source is shorter, writes no terminator
    when it is longer, and returns its first argument;
  - toupper and tolower change letters only, and leave other values (digits, $E1, -1) alone;
  - c2pstr and p2cstr round-trip "LOGON", handle the empty string, and return their argument;
  - Logon's own sequence: strncpy then `*(p+len)=0` then c2pstr.
"""
from pathlib import Path
import sys

sys.path.insert(0, str(Path(__file__).resolve().parents[3] / "tools"))
import value_harness as vh  # noqa: E402

HDR = ("#include <string.h>\n#include <strings.h>\n#include <ctype.h>\n"
       "unsigned long *const o = (unsigned long *)0x14000;\n"
       "unsigned char *const b = (unsigned char *)0x14100;\n")


def le(text):
    """Little-endian 32-bit words of a byte string, padded with zero."""
    raw = text.encode("latin-1")
    raw += b"\0" * (-len(raw) % 4)
    return [int.from_bytes(raw[i:i + 4], "little") for i in range(0, len(raw), 4)]


def words_at(addr, data):
    return [(addr + 4 * i, 32, w) for i, w in enumerate(le(data))]


CASES = [
    {"name": "strncpy_pad_truncate_return", "lang": "c", "runtime": True, "load": 0x2000,
     "src": HDR + "void main(void) {\n"
                  "  char *r; int i;\n"
                  "  for (i = 0; i < 16; i++) b[i] = 'x';\n"
                  "  r = strncpy((char *)b, \"ab\", 6L);\n"
                  "  o[0] = (unsigned long)r == 0x14100L;\n"
                  "  strncpy((char *)b + 8, \"LONGER\", 3L);\n"
                  "}\n",
     "asserts": [(0x14000, 32, 1)] + words_at(0x14100, "ab\0\0\0\0xxLONxxxxx")},
    {"name": "toupper_tolower", "lang": "c", "runtime": True, "load": 0x2000,
     "src": HDR + "void main(void) {\n"
                  "  o[0] = toupper('a'); o[1] = toupper('z'); o[2] = toupper('A');\n"
                  "  o[3] = toupper('5'); o[4] = toupper(0xE1); o[5] = (unsigned)toupper(-1);\n"
                  "  o[6] = tolower('Q'); o[7] = tolower('q'); o[8] = tolower('@');\n"
                  "  o[9] = toupper('`'); o[10] = toupper('{');\n"
                  "}\n",
     "asserts": [(0x14000, 32, ord('A')), (0x14004, 32, ord('Z')), (0x14008, 32, ord('A')),
                 (0x1400C, 32, ord('5')), (0x14010, 32, 0xE1), (0x14014, 32, 0xFFFF),
                 (0x14018, 32, ord('q')), (0x1401C, 32, ord('q')), (0x14020, 32, ord('@')),
                 (0x14024, 32, ord('`')), (0x14028, 32, ord('{'))]},
    {"name": "c2pstr_p2cstr", "lang": "c", "runtime": True, "load": 0x2000,
     "src": HDR + "void main(void) {\n"
                  "  char *r;\n"
                  "  strcpy((char *)b, \"LOGON\");\n"
                  "  r = c2pstr((char *)b);\n"
                  "  o[0] = (unsigned long)r == 0x14100L;\n"
                  "  o[1] = b[0]; o[2] = b[1]; o[3] = b[5];\n"
                  "  r = p2cstr((char *)b);\n"
                  "  o[4] = (unsigned long)r == 0x14100L;\n"
                  "  o[5] = b[5];\n"
                  "  b[8] = 0; c2pstr((char *)b + 8); o[6] = b[8];\n"
                  "  b[12] = 0; p2cstr((char *)b + 12); o[7] = b[12];\n"
                  "}\n",
     # b[0..5] is "LOGON" and its NUL again; b[8] (empty C string -> length 0) and
     # b[12] (length 0 -> empty C string) are each one byte.
     "asserts": [(0x14000, 32, 1), (0x14004, 32, 5), (0x14008, 32, ord('L')),
                 (0x1400C, 32, ord('N')), (0x14010, 32, 1), (0x14014, 32, 0),
                 (0x14018, 32, 0), (0x1401C, 32, 0), (0x14104, 16, ord('N')),
                 (0x14108, 8, 0), (0x1410C, 8, 0)] + words_at(0x14100, "LOGO")},
    {"name": "logon_user_name_sequence", "lang": "c", "runtime": True, "load": 0x2000,
     "src": HDR + "char User_Name[32];\n"
                  "void main(void) {\n"
                  "  char *p; static char src[] = \"User Q\"; int len = 4;\n"
                  "  p = strncpy(User_Name, src, len);\n"
                  "  *(p+len)=0;\n"
                  "  c2pstr(p);\n"
                  "  o[0] = User_Name[0]; o[1] = User_Name[1]; o[2] = User_Name[4];\n"
                  "}\n",
     "asserts": [(0x14000, 32, 4), (0x14004, 32, ord('U')), (0x14008, 32, ord('r'))]},
]


def main():
    for flag in ("--cc", "--as", "--ln", "--sim", "--rt"):
        if flag not in sys.argv:
            print("ERROR: required tool/runtime argument missing: " + flag)
            return 2
    runtime = vh._explicit("--rt")
    vh._runtime_obj = lambda tmp: (runtime, None)
    failures = 0
    for opt in ("-O0", "-O2"):
        for item in CASES:
            ok, log = vh.run_case(item, opt=opt)
            if ok is None:
                print(log)
                return 77
            print(f"{'PASS' if ok else 'FAIL'} {opt} {item['name']}")
            if not ok:
                failures += 1
                print(log)
    print(f"\n{failures} failure(s)")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
