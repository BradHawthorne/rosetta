#!/usr/bin/env python3
"""A template-record field is an assembly-time offset, not a public GEQU.

Orchard 6.1 build census, defect F (program plan GSOS61-38).

The same template is included by every module that uses it:

    direct_page record $100,decrement
    cur_base    ds.l 1
    size
                endr

    dib ...
    trx_len
    trx_rqst    ds.l 1

    NewCtlRecord record 0
    ...
    RecordSize

MPW keeps those names in the assembler. Two objects that both include the
template must link. Rosetta published the bare label as a GEQU
(`direct_page.size`, `dib.trx_len`), and the linker rejected the second
copy because each object files the GEQU in its own segment. A DS field
stays private (ASM-09). ROSETTA_EXPORT_RECORD_MEMBERS=1, the opt-in that
published the fields again, was removed by ASM-186; setting it changes nothing.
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

# ds.l 1 is four bytes, so the bare label `size` is offset 4.
BODY = """\
\tmachine m65816
\tlonga on
page\trecord 0
cur\tds.l 1
size
\tendr
"""

MOD_A = BODY + """\
moda\tproc
\tlda #page.cur
\tlda #size
\tlda #page.size
\trtl
\tendp
\tend
"""

MOD_B = BODY + """\
modb\tproc
\tlda #page.cur
\tlda #size
\tlda #page.size
\trtl
\tendp
\tend
"""

WANT = bytes.fromhex(
    "A9 00 00"  # lda #page.cur
    "A9 04 00"  # lda #size
    "A9 04 00"  # lda #page.size
    "6B"
)


def exports_of(omf: str) -> set[str]:
    r = subprocess.run([DUMP, omf], capture_output=True, text=True)
    if r.returncode != 0:
        raise SystemExit(f"dumpiigs failed\n{r.stdout}{r.stderr}")
    return set(re.findall(r"(?:GLOBAL|GEQU)\s+sym=(\S+)", r.stdout))


def assemble(src: str, omf: str, extra_env: dict[str, str] | None = None) -> str:
    env = dict(os.environ)
    if extra_env:
        env.update(extra_env)
    r = subprocess.run([ASM, src, "-o", omf], capture_output=True, text=True, env=env)
    if r.returncode != 0:
        raise SystemExit(f"assemble failed\n{r.stdout}{r.stderr}")
    segs = segment_code(omf) or []
    return b"".join(body for _name, body in segs).hex()


def link(objects: list[str], out: str) -> subprocess.CompletedProcess[str]:
    return subprocess.run([LINK, *objects, "-o", out], capture_output=True, text=True)


def main() -> int:
    if (not ASM or not os.path.isfile(ASM) or not DUMP or not os.path.isfile(DUMP)
            or not LINK or not os.path.isfile(LINK)):
        print("SKIP: ASMIIGS_BIN, DUMPIIGS_BIN or LINKIIGS_BIN is not set")
        return 77

    failures: list[str] = []

    def check(label: str, ok: bool, detail: str = "") -> None:
        print(f"  {'PASS' if ok else 'FAIL'}  {label}" + (f"  {detail}" if detail else ""))
        if not ok:
            failures.append(label)

    with tempfile.TemporaryDirectory(prefix="gsos61_38_") as td:
        a_s, b_s = os.path.join(td, "a.s"), os.path.join(td, "b.s")
        a_o, b_o = os.path.join(td, "a.omf"), os.path.join(td, "b.omf")
        linked = os.path.join(td, "linked.omf")
        for path, text in ((a_s, MOD_A), (b_s, MOD_B)):
            with open(path, "w", newline="\n") as fh:
                fh.write(text)

        code_a = assemble(a_s, a_o)
        code_b = assemble(b_s, b_o)
        exp_a = exports_of(a_o)
        linked_run = link([a_o, b_o], linked)
        link_text = (linked_run.stdout or "") + (linked_run.stderr or "")

        check("template offsets assemble to the field values",
              code_a.endswith(WANT.hex()) and code_b.endswith(WANT.hex()),
              f"a={code_a} b={code_b}")
        check("a DS field is not a public GEQU",
              "page.cur" not in exp_a, f"exports={sorted(exp_a)}")
        check("a bare template label is not a public GEQU",
              "page.size" not in exp_a, f"exports={sorted(exp_a)}")
        check("two objects that include the template link",
              linked_run.returncode == 0 and "defined twice" not in link_text,
              f"rc={linked_run.returncode} {link_text.strip()}")

        # ASM-192: the label settles on every pass and the switch that chose
        # that is gone. Setting it changes nothing: the label stays private
        # and the offset is still 4.
        settle = {"ROSETTA_RECORD_LABEL_SETTLE": "1"}
        as_o = os.path.join(td, "as.omf")
        bs_o = os.path.join(td, "bs.omf")
        code_as = assemble(a_s, as_o, settle)
        assemble(b_s, bs_o, settle)
        exp_as = exports_of(as_o)
        settle_link = link([as_o, bs_o], os.path.join(td, "settle.omf"))
        settle_text = (settle_link.stdout or "") + (settle_link.stderr or "")
        check("settle keeps the offset and does not publish the label",
              code_as.endswith(WANT.hex()) and "page.size" not in exp_as
              and settle_link.returncode == 0 and "defined twice" not in settle_text,
              f"code={code_as} exports={sorted(exp_as)} rc={settle_link.returncode} "
              f"{settle_text.strip()}")

        # ASM-186: the opt-in is gone. Setting the old variable publishes
        # nothing, and the two objects still link.
        opt = {"ROSETTA_EXPORT_RECORD_MEMBERS": "1"}
        ao = os.path.join(td, "ao.omf")
        bo = os.path.join(td, "bo.omf")
        assemble(a_s, ao, opt)
        assemble(b_s, bo, opt)
        exp_opt = exports_of(ao)
        opt_link = link([ao, bo], os.path.join(td, "opt.omf"))
        opt_text = (opt_link.stdout or "") + (opt_link.stderr or "")
        check("the removed opt-in publishes no template field",
              "page.cur" not in exp_opt and "page.size" not in exp_opt,
              f"exports={sorted(exp_opt)}")
        check("and the two objects still link",
              opt_link.returncode == 0 and "defined twice" not in opt_text,
              f"rc={opt_link.returncode} {opt_text.strip()}")

    if failures:
        print(f"FAIL: {len(failures)} assertion(s)")
        return 1
    print("PASS: template-record fields stay private")
    return 0


if __name__ == "__main__":
    sys.exit(main())
