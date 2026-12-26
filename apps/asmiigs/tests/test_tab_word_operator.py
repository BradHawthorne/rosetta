#!/usr/bin/env python3
"""A TAB before a binary word operator continues the operand.

NuMustang's card code pads each page with

        alignpg1   EQU   (*-Card_code)<TAB>and $FF
                   DCB.B $100-alignpg1,$00     ;align to next page

and gives its own check for the result (`aerror` when a card segment is not 256 bytes).  The operand field ended at the
TAB (a tab followed by a letter starts a comment), so `and $FF` was dropped: alignpg1 was the whole offset (0x11F1)
instead of its low byte (0xF1) and the pad count went negative.  A SPACE before the same operator worked, so the field
rule depended on which blank character separated the tokens.

Invariant: the operand is one expression.  When what has been read is a complete operand and the next token is a binary
word operator (AND OR EOR XOR MOD) that is itself followed by an operand, the operand continues, whatever blank precedes it.
Prose after a tab ("and then ...", "or else") is still a comment: the word is not followed by an operand.

usage: ASMIIGS_BIN=... test_tab_word_operator.py
"""
import os
import subprocess
import sys
import tempfile

ASM = os.environ.get("ASMIIGS_BIN")
T = "\t"


def src(*lines):
    return "\n".join(l.replace("~", T) for l in lines) + "\n"


HEAD = ["~~MACHINE 65816", "~~START"]
CASES = {
    # (expression with TAB before the operator, expected word)
    "and_paren": (src(*HEAD, "x~EQU~($1234)~and $FF", "~~dc.w~x", "~~END"), "34 00"),
    "and_plain": (src(*HEAD, "x~EQU~$1234~and $FF", "~~dc.w~x", "~~END"), "34 00"),
    "and_tab_after": (src(*HEAD, "x~EQU~$1234~and~$FF", "~~dc.w~x", "~~END"), "34 00"),
    "or": (src(*HEAD, "x~EQU~$1200~or $34", "~~dc.w~x", "~~END"), "34 12"),
    "eor": (src(*HEAD, "x~EQU~$1234~eor $FF", "~~dc.w~x", "~~END"), "CB 12"),
    "xor": (src(*HEAD, "x~EQU~$1234~xor $FF", "~~dc.w~x", "~~END"), "CB 12"),
    "mod": (src(*HEAD, "x~EQU~$1234~mod $100", "~~dc.w~x", "~~END"), "34 00"),
    "upper": (src(*HEAD, "x~EQU~$1234~AND $FF", "~~dc.w~x", "~~END"), "34 00"),
    # the same on a data directive and with a trailing comment after the whole expression
    "dc_operand": (src(*HEAD, "~~dc.w~$1234~and $FF~~;mask", "~~END"), "34 00"),
    "two_ops": (src(*HEAD, "x~EQU~$FFFF~and $0FFF~and $00FF", "~~dc.w~x", "~~END"), "FF 00"),
    # a PC-relative pad, the NuMustang shape: the pad after 300 bytes is 256-(300 and $FF) = 212
    "pad": (src(*HEAD, "~~dcb.b~300,1", "al~EQU~(*-start)~and $FF", "~~dcb.b~$100-al,2", "~~END"), "PAD"),
    # prose after a tab is still a comment: the word is not followed by an operand
    "prose_and": (src(*HEAD, "~~dc.b~1~and then some", "~~END"), "01"),
    "prose_or": (src(*HEAD, "~~dc.b~1~or else", "~~END"), "01"),
    "prose_eor_digit_word": (src(*HEAD, "~~dc.b~1~mod time", "~~END"), "01"),
}


def assemble(td, name, text):
    p = os.path.join(td, name + ".aii")
    with open(p, "w", newline="\n", encoding="ascii") as f:
        f.write(text)
    out = os.path.join(td, name + ".bin")
    r = subprocess.run([ASM, p, "--format", "bin", "-o", out], capture_output=True, text=True, timeout=120)
    return r, out


def main():
    if not ASM or not os.path.exists(ASM):
        print("SKIP: ASMIIGS_BIN not set or missing")
        return 77
    bad = 0
    with tempfile.TemporaryDirectory(prefix="tabop_") as td:
        for name, (text, want) in CASES.items():
            r, out = assemble(td, name, text)
            data = open(out, "rb").read() if r.returncode == 0 and os.path.exists(out) else None
            if want == "PAD":
                ok = data is not None and len(data) == 512 and data[300:] == b"\x02" * 212
                got = "len=%s" % (len(data) if data is not None else None)
            else:
                got = " ".join("%02X" % b for b in data) if data is not None else ""
                ok = data is not None and got == want
            print("%s %s%s" % ("PASS" if ok else "FAIL", name, "" if ok else "\n  want %s\n  got  %s\n  %s" % (
                want, got, (r.stderr or r.stdout).strip()[:300])))
            bad += not ok
    print("\n%s: asmiigs_tab_word_operator" % ("FAIL (%d)" % bad if bad else "PASS"))
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
