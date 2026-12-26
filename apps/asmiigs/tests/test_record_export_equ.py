#!/usr/bin/env python3
"""An exported equate inside a Record is an OMF GEQU.

Orchard 6.1 build census, defect E (program plan GSOS61-37).

Init1.Src keeps the console terminator list in a data record:

    std_buffer  Record Export
                Export term_list,term_list_len:equ
    term_list   dc.b ...
    term_list_end
    term_list_len equ term_list_end-term_list
                EndR

The object kept GLOBAL term_list and dropped term_list_len, so scm.lnk
reported Undefined symbol 'term_list_len'. The same equate in a PROC
already emits a GEQU whose value is the length. A name that was not
exported stays private: exporting every record field is defect F.
"""
from __future__ import annotations

import os
import re
import subprocess
import sys
import tempfile

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", "..", ".."))
sys.path.insert(0, os.path.join(ROOT, "scripts"))
from corpus_roundtrip import segment_code  # noqa: E402

ASM = os.environ.get("ASMIIGS_BIN")
DUMP = os.environ.get("DUMPIIGS_BIN")
LINK = os.environ.get("LINKIIGS_BIN")

RECORD = """\
\tmachine m65816
std_buffer\trecord export
\texport tl,tl_len:equ
tl
\tdc.b 1,2,3,4
tl_end
tl_len\tequ tl_end-tl
hidden\tequ 9
\tendr
\tend
"""

PROC = """\
\tmachine m65816
holder\tproc
\texport pl,pl_len:equ
pl
\tdc.b 1,2,3,4
pl_end
pl_len\tequ pl_end-pl
\trtl
\tendp
\tend
"""

TEMPLATE = """\
\tmachine m65816
tmpl\trecord 0
\tds.b 4
\texport span:equ
span\tequ 4
other\tequ 3
\tendr
\tend
"""

USE = """\
\tmachine m65816
\timport tl_len
use\tproc
\tdc.w tl_len
\trtl
\tendp
\tend
"""


def exports(omf: str) -> dict[str, str | None]:
    """Name -> GEQU value text, or None when the symbol is a positional GLOBAL."""
    r = subprocess.run([DUMP, omf], capture_output=True, text=True)
    if r.returncode != 0:
        raise SystemExit(f"dumpiigs failed\n{r.stdout}{r.stderr}")
    found: dict[str, str | None] = {}
    for line in r.stdout.splitlines():
        m = re.search(r"(GLOBAL|GEQU)\s+sym=(\S+)", line)
        if not m:
            continue
        kind, name = m.group(1), m.group(2)
        val = None
        if kind == "GEQU":
            vm = re.search(r"val=\$([0-9A-Fa-f]+)", line)
            val = vm.group(1) if vm else ""
        found[name] = val
    return found


def assemble(src: str, path: str) -> None:
    r = subprocess.run([ASM, src, "-o", path], capture_output=True, text=True)
    if r.returncode != 0:
        raise SystemExit(f"assemble failed\n{r.stdout}{r.stderr}")


def main() -> int:
    if (not ASM or not os.path.isfile(ASM) or not DUMP or not os.path.isfile(DUMP)
            or not LINK or not os.path.isfile(LINK)):
        print("SKIP: ASMIIGS_BIN, DUMPIIGS_BIN or LINKIIGS_BIN is not set")
        return 77

    with tempfile.TemporaryDirectory(prefix="gsos61_37_") as td:
        rec_s = os.path.join(td, "rec.s")
        rec_o = os.path.join(td, "rec.omf")
        proc_s = os.path.join(td, "proc.s")
        proc_o = os.path.join(td, "proc.omf")
        tmpl_s = os.path.join(td, "tmpl.s")
        tmpl_o = os.path.join(td, "tmpl.omf")
        use_s = os.path.join(td, "use.s")
        use_o = os.path.join(td, "use.omf")
        linked = os.path.join(td, "linked.omf")
        for path, text in ((rec_s, RECORD), (proc_s, PROC),
                           (tmpl_s, TEMPLATE), (use_s, USE)):
            with open(path, "w", newline="\n") as f:
                f.write(text)

        assemble(rec_s, rec_o)
        assemble(proc_s, proc_o)
        assemble(tmpl_s, tmpl_o)
        assemble(use_s, use_o)
        linked_run = subprocess.run(
            [LINK, rec_o, use_o, "-o", linked],
            capture_output=True, text=True)
        linked_code = b"".join(
            body for _name, body in (segment_code(linked) or []))

        rec = exports(rec_o)
        proc = exports(proc_o)
        tmpl = exports(tmpl_o)
        code = b"".join(body for _name, body in (segment_code(rec_o) or []))

        failures = []

        def check(label: str, ok: bool, detail: str) -> None:
            print(f"  {'PASS' if ok else 'FAIL'}  {label}  {detail}")
            if not ok:
                failures.append(label)

        check("record GEQU tl_len is the byte length",
              rec.get("tl_len") is not None and int(rec["tl_len"] or "0", 16) == 4,
              f"exports={rec}")
        check("record still exports the data label",
              "tl" in rec, f"exports={rec}")
        check("record data bytes are the four constants",
              bytes([1, 2, 3, 4]) in code, code.hex())
        check("an equate that was not exported stays private",
              "hidden" not in rec, f"exports={rec}")
        check("proc GEQU pl_len is the byte length",
              proc.get("pl_len") is not None and int(proc["pl_len"] or "0", 16) == 4,
              f"exports={proc}")
        check("template GEQU span is the constant",
              tmpl.get("span") is not None and int(tmpl["span"] or "0", 16) == 4,
              f"exports={tmpl}")
        check("a template equate that was not exported stays private",
              "other" not in tmpl and not any(n.startswith("tmpl.") for n in tmpl),
              f"exports={tmpl}")
        link_text = (linked_run.stdout or "") + (linked_run.stderr or "")
        check("the linker resolves tl_len to the length",
              linked_run.returncode == 0
              and "Undefined symbol" not in link_text
              and bytes([4, 0]) in linked_code,
              f"rc={linked_run.returncode} code={linked_code.hex()} "
              f"{linked_run.stdout}{linked_run.stderr}")

        if failures:
            print(f"FAIL: {len(failures)} assertion(s)")
            return 1
        print("PASS: exported record equate is a GEQU")
        return 0


if __name__ == "__main__":
    sys.exit(main())
