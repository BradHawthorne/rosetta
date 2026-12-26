#!/usr/bin/env python3
"""CASE OBJECT: names compare without regard to case and keep their spelling.  Ledger ASM-case-object.

Teach's MacRez.asm (ToolBoxMisc/Teach, GS/OS 6.0.1) includes 'E16.dialog' and, before its
dialog templates, says

        case on
        case object

then writes `dc.w ButtonItem`, `dc.w UserItem+ItemDisable`, `dc.w StatText+ItemDisable` and
`dc.w EditLine`.  The interface file spells those `buttonItem`, `userItem`, `statText` and
`editLine`.  MPW's assembler has three case modes: ON (names are distinct by case), OFF (they
are not) and OBJECT (they are not distinct while assembling, and the object file keeps each
name as written, which is what a case-sensitive link against Pascal's `PutDialog640` needs).
asmiigs took ON and OFF and ignored OBJECT, so the file stayed in `case on`, the four names
became external references, and Teach's link reported ButtonItem, StatText, EditLine and
UserItem undefined.

Checks:
  - MacRez's form: after `case on` / `case object`, `dc.w ButtonItem` and `dc.w
    StatText+ItemDisable` take the values of `buttonItem` and `statText`+`itemDisable`, with no
    external reference;
  - `case obj`, the short spelling, does the same;
  - a segment defined under CASE OBJECT keeps its spelling (`PutDialog640`) in the object;
  - the control: under `case on` alone `ButtonItem` and `buttonItem` stay distinct.
"""
import os
import subprocess
import sys
import tempfile

ASM = os.environ.get("ASMIIGS_BIN")
failures = []


def check(label, ok, detail=""):
    print(f"  {'PASS' if ok else 'FAIL'}  {label}" + (f"   {detail}" if detail else ""))
    if not ok:
        failures.append(label)


def asm(td, name, text, *flags):
    src = os.path.join(td, name + ".aii")
    with open(src, "w", newline="\n") as f:
        f.write(text)
    out = os.path.join(td, name + ".obj")
    r = subprocess.run([ASM, *flags, src, "-o", out], capture_output=True, text=True)
    data = open(out, "rb").read() if os.path.exists(out) else b""
    return r, data


EQU = "buttonItem\tEQU\t$000A\nstatText\tEQU\t$000F\nitemDisable\tEQU\t$8000\n"
TABLE = ("PutDialog640\tPROC\tEXPORT\n\tdc.w\tButtonItem\n\tdc.w\tStatText+ItemDisable\n"
         "\tENDP\n\tEND\n")


def main():
    if not ASM or not os.path.exists(ASM):
        print("ASMIIGS_BIN not set")
        return 77
    with tempfile.TemporaryDirectory() as td:
        for name, directive in (("case_object", "\tcase on\n\tcase object\n"),
                                ("case_obj", "\tcase on\n\tcase obj\n")):
            r, obj = asm(td, name, EQU + directive + TABLE)
            out = r.stdout + r.stderr
            check(f"{name}: no external reference", r.returncode == 0 and "External reference" not in out,
                  out.strip()[-200:])
            check(f"{name}: dc.w ButtonItem, StatText+ItemDisable = 0A 00 0F 80",
                  b"\x0a\x00\x0f\x80" in obj, obj[-48:].hex())
            check(f"{name}: the segment keeps its spelling PutDialog640", b"PutDialog640" in obj)
        r, obj = asm(td, "case_on", EQU + "\tcase on\n" + TABLE)
        out = r.stdout + r.stderr
        check("case on alone keeps ButtonItem and buttonItem distinct",
              "External reference: ButtonItem" in out, out.strip()[-200:])
    print(f"\n{len(failures)} failure(s)")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
