#!/usr/bin/env python3
"""A Record Export member's bare and qualified spellings agree.  Ledger ASM-40.

`name Record Export` (and `name Record` with no origin) is not an offset
template: it emits its body as real storage, and each member is a LABEL at its
own address, reachable as `Record.member` and -- when no symbol of that name
already exists -- by the bare name too.

The bare alias was defined only when the name was absent:

        symbol_t *raw = symtab_lookup(ctx->symbols, parsed.label);
        if (!raw || (raw->flags & SYMF_FORWARD)) { ... }

which conflated "do not shadow a symbol the user already defined" with "define
this alias once, ever".  The qualified name was redefined every pass and tracked
the settled layout; the bare one kept its PASS 1 value.  Two coordinate systems
for one member, and the tool exited 0.

Measured on Apple's own System Loader (`GS.OS/Loader/Loader.a`, whose `Globals
Record` holds the loader's variables and whose code addresses them by bare
name): `save_a` is defined at $00A0, and the pre-fix build assembled
`sta save_a` as `8D 74 00` at two sites and `8D A0 00` at two others -- the same
symbol resolving to two addresses in one build.  $0074 is `File_Buff`, "Address
of File Buffer", so the loader's register-save path wrote the accumulator over
its own file-buffer pointer.  645 bytes of that module changed when this was
fixed.

Asserted here in the small, both directions:

  * bare == qualified for a member nothing shadows.  This is the fix.
  * a PRE-EXISTING `equ` of the same name still wins, and the qualified spelling
    still gives the member's address.  Without this, "always redefine the bare
    name" would pass the first assertion and silently start overwriting user
    symbols -- which is the rule the `!raw` guard was there to enforce and which
    must survive.
  * members are laid out consecutively, so a fix that made both spellings agree
    on a WRONG address would not pass.
"""
from __future__ import annotations

import os
import re
import subprocess
import sys
import tempfile

ASM = os.environ.get("ASMIIGS_BIN")

T = "\t"

# The shape that reproduces it, delta-debugged from the ORCA integration fixture.
# The load-bearing part is `lda #between_proc_opcode` with the symbol UNDEFINED:
# pass 1 cannot size that immediate, so the PROC -- and the record after it --
# move between passes.  That movement is the whole defect; replacing it with a
# resolved constant makes the fixture pass against the pre-fix build, which is
# how four earlier "minimal" fixtures came to agree and let this sit open.
SRC = ("shared_state{T}ds 2\n"
       "BoundaryConsumer{T}proc\n"
       "{T}{T}lda #between_proc_opcode\n"
       "{T}{T}rtl\n"
       "{T}{T}endp\n"
       "data_cell{T}equ 10\n"
       "ExportedData{T}record export\n"
       "data_cell{T}ds 2\n"
       "other_cell{T}ds 4\n"
       "third_cell{T}ds 2\n"
       "{T}{T}endr\n"
       "{T}{T}dc.w ExportedData.data_cell\n"
       "{T}{T}dc.w ExportedData.other_cell\n"
       "{T}{T}dc.w ExportedData.third_cell\n"
       "{T}{T}dc.w other_cell\n"
       "{T}{T}dc.w third_cell\n"
       "{T}{T}dc.w data_cell\n"
       "SectionReuse{T}section\n").format(T=T)

def main() -> int:
    if not ASM or not os.path.exists(ASM):
        print("SKIP: ASMIIGS_BIN not set or missing")
        return 77

    failures = []

    def check(label, ok, detail=""):
        print("  %s  %s%s" % ("PASS" if ok else "FAIL", label,
                              ("   " + str(detail)) if detail else ""))
        if not ok:
            failures.append(label)

    with tempfile.TemporaryDirectory() as td:
        p = os.path.join(td, "rec.s")
        with open(p, "w", encoding="ascii", newline="\n") as fh:
            fh.write(SRC)
        lst = os.path.join(td, "rec.lst")
        r = subprocess.run([ASM, p, "-o", os.path.join(td, "rec.omf"),
                            "-l", lst], capture_output=True, text=True,
                           timeout=120)
        check("the fixture assembles", r.returncode == 0,
              "rc=%d %s" % (r.returncode, (r.stdout + r.stderr).strip()[:120]))
        try:
            listing = open(lst, encoding="utf-8", errors="replace").read()
        except OSError:
            listing = ""

        v = {}
        for ln in listing.splitlines():
            m = re.match(r"\s*\d+\s+[0-9A-F]{6}\s+([0-9A-F]{2}) ([0-9A-F]{2})"
                         r"\s+dc\.w (\S+)", ln)
            if m:
                v[m.group(3)] = int(m.group(2) + m.group(1), 16)

        need = ["ExportedData.data_cell", "ExportedData.other_cell",
                "ExportedData.third_cell", "other_cell", "third_cell",
                "data_cell"]
        missing = [k for k in need if k not in v]
        check("all six spellings resolved", not missing, missing)
        if missing:
            print("\nFAIL: record_export_bare - could not read the listing")
            return 1

        check("bare other_cell == ExportedData.other_cell",
              v["other_cell"] == v["ExportedData.other_cell"],
              "bare=$%X qualified=$%X" % (v["other_cell"],
                                          v["ExportedData.other_cell"]))
        check("bare third_cell == ExportedData.third_cell",
              v["third_cell"] == v["ExportedData.third_cell"],
              "bare=$%X qualified=$%X" % (v["third_cell"],
                                          v["ExportedData.third_cell"]))
        # Agreeing on a wrong address would still be wrong: the members are
        # 2 and 4 bytes, so the three addresses must be 2 and 4 apart.
        check("members are laid out consecutively (+2, +4)",
              v["ExportedData.other_cell"] == v["ExportedData.data_cell"] + 2 and
              v["ExportedData.third_cell"] == v["ExportedData.other_cell"] + 4,
              "data=$%X other=$%X third=$%X" % (v["ExportedData.data_cell"],
                                                v["ExportedData.other_cell"],
                                                v["ExportedData.third_cell"]))
        # The guard that must survive: a user's own EQU is not overwritten.
        check("a pre-existing EQU still wins over the bare alias",
              v["data_cell"] == 10, "data_cell=$%X, wanted 10" % v["data_cell"])
        check("  ...while the qualified spelling still gives the address",
              v["ExportedData.data_cell"] != 10,
              "ExportedData.data_cell=$%X" % v["ExportedData.data_cell"])

    print()
    if failures:
        print("FAIL: record_export_bare - %d assertion(s): %s"
              % (len(failures), failures[:6]))
        return 1
    print("PASS: record_export_bare - bare and qualified member spellings agree, "
          "and a user EQU still wins")
    return 0


if __name__ == "__main__":
    sys.exit(main())
