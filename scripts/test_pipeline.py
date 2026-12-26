#!/usr/bin/env python3
"""Toolchain Pipeline Integration Tests

Validates end-to-end workflows across multiple tools:
  cciigs -> asmiigs -> linkiigs
  pciigs -> asmiigs -> linkiigs
  asmiigs multi-module -> linkiigs

Usage: python test_pipeline.py [--cciigs PATH] [--pciigs PATH]
                                [--asmiigs PATH] [--linkiigs PATH]
"""

import argparse
import os
import subprocess
import sys
import tempfile

from omf_compare import parse_omf


def find_tool(base, name, override=None):
    """Locate a tool executable."""
    candidates = [
        override,
        os.path.join(base, "build", name, "Release", f"{name}.exe"),
        os.path.join(base, "build", name, "Debug", f"{name}.exe"),
        os.path.join(base, "build", name, f"{name}.exe"),
        os.path.join(base, "build", name, name),
    ]
    return next((c for c in candidates if c and os.path.exists(c)), None)


def run(cmd, check=True):
    """Run a command and return (returncode, stdout, stderr)."""
    r = subprocess.run(cmd, capture_output=True, text=True)
    if check and r.returncode != 0:
        print(f"    Command failed: {' '.join(cmd)}")
        if r.stderr:
            print(f"    stderr: {r.stderr[:500]}")
    return r.returncode, r.stdout, r.stderr


def is_valid_omf(path):
    """Require a complete, supported OMF record stream in every segment."""
    try:
        return bool(parse_omf(path))
    except (OSError, ValueError):
        return False


def omf_has_global(path, sym_name):
    """Check if an OMF file contains a GLOBAL record with the given name."""
    try:
        return any(record[0] == 'GLOBAL' and record[2] == sym_name
                   for seg in parse_omf(path) for record in seg['records'])
    except (OSError, ValueError):
        return False


def omf_has_interseg(path):
    """Check real INTERSEG/cINTERSEG records after validating the whole file."""
    try:
        return any(record[0] in ('INTERSEG', 'cINTERSEG')
                   for seg in parse_omf(path) for record in seg['records'])
    except (OSError, ValueError):
        return False


# ===========================================================================
# Test Cases
# ===========================================================================

def test_c_single_file(cc, asm, tmpdir):
    """Test 1: C source -> assembly -> OMF (single file, no runtime)."""
    c_src = os.path.join(tmpdir, "test1.c")
    s_out = os.path.join(tmpdir, "test1.s")
    omf_out = os.path.join(tmpdir, "test1.omf")

    with open(c_src, "w") as f:
        f.write("int main(void) { return 0; }\n")

    rc, _, _ = run([cc, c_src, "-o", s_out])
    if rc != 0:
        return False, "cciigs compilation failed"

    rc, _, _ = run([asm, s_out, "-o", omf_out])
    if rc != 0:
        return False, "asmiigs assembly failed"

    if not is_valid_omf(omf_out):
        return False, "Output is not valid OMF"

    return True, "C -> asm -> OMF pipeline works"


def test_pascal_single_file(pc, asm, tmpdir):
    """Test 2: Pascal source -> assembly -> OMF (single file)."""
    pas_src = os.path.join(tmpdir, "test2.pas")
    s_out = os.path.join(tmpdir, "test2.s")
    omf_out = os.path.join(tmpdir, "test2.omf")

    with open(pas_src, "w") as f:
        f.write("program test2;\nbegin\nend.\n")

    rc, _, _ = run([pc, pas_src, "-o", s_out])
    if rc != 0:
        return False, "pciigs compilation failed"

    rc, _, _ = run([asm, s_out, "-o", omf_out])
    if rc != 0:
        return False, "asmiigs assembly failed"

    if not is_valid_omf(omf_out):
        return False, "Output is not valid OMF"

    return True, "Pascal -> asm -> OMF pipeline works"


def test_global_record(cc, asm, tmpdir):
    """Test 3: GLOBAL record emitted for exported symbols."""
    c_src = os.path.join(tmpdir, "test3.c")
    s_out = os.path.join(tmpdir, "test3.s")
    omf_out = os.path.join(tmpdir, "test3.omf")

    with open(c_src, "w") as f:
        f.write("int foo(void) { return 42; }\n")

    rc, _, _ = run([cc, c_src, "-o", s_out])
    if rc != 0:
        return False, "cciigs compilation failed"

    rc, _, _ = run([asm, s_out, "-o", omf_out])
    if rc != 0:
        return False, "asmiigs assembly failed"

    if not omf_has_global(omf_out, "_foo"):
        # Check without underscore prefix too
        if not omf_has_global(omf_out, "foo"):
            return False, "GLOBAL record for foo/_foo not found in OMF"

    return True, "GLOBAL record emitted correctly"


def test_extern_runtime(cc, asm, tmpdir):
    """Test 4: EXTERN/IMPORT directives emitted for runtime symbols."""
    c_src = os.path.join(tmpdir, "test4.c")
    s_out = os.path.join(tmpdir, "test4.s")

    with open(c_src, "w") as f:
        f.write("int foo(int a, int b) { return a * b; }\n")

    rc, _, _ = run([cc, c_src, "-o", s_out])
    if rc != 0:
        return False, "cciigs compilation failed"

    # Read the .s file and check for IMPORT ~MUL16
    with open(s_out, "r") as f:
        asm_text = f.read()

    if "IMPORT ~MUL16" not in asm_text:
        return False, f"IMPORT ~MUL16 not found in assembly output"

    return True, "EXTERN/IMPORT emitted for runtime symbols"


def test_dc_address(cc, asm, tmpdir):
    """Test 5: DC A4 address type correctly assembled."""
    s_src = os.path.join(tmpdir, "test5.s")
    omf_out = os.path.join(tmpdir, "test5.omf")

    with open(s_src, "w") as f:
        f.write("""\
        LONGA ON
        LONGI ON
main    START
_S0     DC C'Hello',I1'0'
ptr     DC A4'_S0'
        NOP
        ENDP
        END
""")

    rc, _, stderr = run([asm, s_src, "-o", omf_out])
    if rc != 0:
        return False, f"asmiigs assembly failed: {stderr[:200]}"

    if not is_valid_omf(omf_out):
        return False, "Output is not valid OMF"

    # Verify file is larger than just NOP+string (address bytes were emitted)
    size = os.path.getsize(omf_out)
    if size < 100:
        return False, f"OMF too small ({size} bytes), DC A4 may have been ignored"

    return True, "DC A4 address type works"


def test_export_import_link(asm, link, tmpdir):
    """Test 6: EXPORT/EXTERN across two files -> linkiigs."""
    file_a = os.path.join(tmpdir, "mod_a.s")
    file_b = os.path.join(tmpdir, "mod_b.s")
    omf_a = os.path.join(tmpdir, "mod_a.omf")
    omf_b = os.path.join(tmpdir, "mod_b.omf")
    linked = os.path.join(tmpdir, "linked.omf")

    with open(file_a, "w") as f:
        f.write("""\
        LONGA ON
        LONGI ON
myfunc  START
        EXPORT myfunc
        LDA #$0042
        RTL
        ENDP
        END
""")

    with open(file_b, "w") as f:
        f.write("""\
        LONGA ON
        LONGI ON
        IMPORT myfunc
main    START
        JSL myfunc
        RTL
        ENDP
        END
""")

    rc, _, _ = run([asm, file_a, "-o", omf_a])
    if rc != 0:
        return False, "asmiigs failed on mod_a.s"

    rc, _, _ = run([asm, file_b, "-o", omf_b])
    if rc != 0:
        return False, "asmiigs failed on mod_b.s"

    if not omf_has_global(omf_a, "myfunc"):
        return False, "GLOBAL record for myfunc not found in mod_a.omf"

    rc, _, stderr = run([link, "-o", linked, omf_a, omf_b], check=False)
    if rc != 0:
        return False, f"linkiigs failed: {stderr[:300]}"

    if not is_valid_omf(linked):
        return False, "Linked output is not valid OMF"

    return True, "EXPORT/IMPORT -> linkiigs works"


def test_interseg_multi_proc(asm, tmpdir):
    """Test 7: Multi-PROC file generates INTERSEG records."""
    s_src = os.path.join(tmpdir, "test7.s")
    omf_out = os.path.join(tmpdir, "test7.omf")

    with open(s_src, "w") as f:
        f.write("""\
        LONGA ON
        LONGI ON
helper  START
        LDA #$0001
        RTL
        ENDP

main    START
        JSL helper
        RTL
        ENDP
        END
""")

    rc, _, stderr = run([asm, s_src, "-o", omf_out])
    if rc != 0:
        return False, f"asmiigs failed: {stderr[:300]}"

    if not is_valid_omf(omf_out):
        return False, "Output is not valid OMF"

    if not omf_has_interseg(omf_out):
        return False, "No cINTERSEG record found (cross-PROC JSL should generate one)"

    return True, "Multi-PROC INTERSEG records generated"


# ===========================================================================
# Main
# ===========================================================================

def main():
    parser = argparse.ArgumentParser(description="Toolchain pipeline integration tests")
    parser.add_argument("--max-failures", type=int, default=0,
                        help="ratchet: tolerate this many KNOWN failures "
                             "(ledger L65-13)")
    parser.add_argument("--cciigs", help="Path to cciigs")
    parser.add_argument("--pciigs", help="Path to pciigs")
    parser.add_argument("--asmiigs", help="Path to asmiigs")
    parser.add_argument("--linkiigs", help="Path to linkiigs")
    args = parser.parse_args()

    base = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))

    cc = find_tool(base, "cciigs", args.cciigs)
    pc = find_tool(base, "pciigs", args.pciigs)
    asm = find_tool(base, "asmiigs", args.asmiigs)
    link = find_tool(base, "linkiigs", args.linkiigs)

    if not asm:
        print("ERROR: Cannot find asmiigs")
        sys.exit(1)

    tests = []
    tmpdir = tempfile.mkdtemp(prefix="pipeline_")

    # Tests that need cciigs
    if cc:
        tests.append(("C single-file pipeline", lambda: test_c_single_file(cc, asm, tmpdir)))
        tests.append(("GLOBAL record emission", lambda: test_global_record(cc, asm, tmpdir)))
        tests.append(("EXTERN for runtime symbols", lambda: test_extern_runtime(cc, asm, tmpdir)))
    else:
        print("WARNING: cciigs not found, skipping C compiler tests")

    # Tests that need pciigs
    if pc:
        tests.append(("Pascal single-file pipeline", lambda: test_pascal_single_file(pc, asm, tmpdir)))
    else:
        print("WARNING: pciigs not found, skipping Pascal compiler tests")

    # Tests using asmiigs only
    tests.append(("DC A4 address type", lambda: test_dc_address(cc if cc else None, asm, tmpdir)))
    tests.append(("Multi-PROC INTERSEG", lambda: test_interseg_multi_proc(asm, tmpdir)))

    # Tests that need linkiigs
    if link:
        tests.append(("EXPORT/IMPORT linking", lambda: test_export_import_link(asm, link, tmpdir)))
    else:
        print("WARNING: linkiigs not found, skipping linker tests")

    # Run tests
    passed = 0
    failed = 0
    for i, (name, test_fn) in enumerate(tests, 1):
        print(f"Test {i}: {name}...", end=" ", flush=True)
        try:
            ok, msg = test_fn()
        except Exception as e:
            ok, msg = False, str(e)

        if ok:
            print(f"PASS ({msg})")
            passed += 1
        else:
            print(f"FAIL ({msg})")
            failed += 1

    print(f"\nResults: {passed}/{passed + failed} tests passed")
    # L65-13 previously required a two-failure allowance for GEQU code exports.
    # The positional GLOBAL writer now passes all seven cases; the default
    # allowance remains zero. Explicit allowances support historical comparison.
    if failed > args.max_failures:
        print("SOME TESTS FAILED (%d, ratchet is %d)" % (failed, args.max_failures))
        sys.exit(1)
    elif failed:
        print("%d known failure(s), within the ratchet of %d"
              % (failed, args.max_failures))
    else:
        print("ALL TESTS PASSED")


if __name__ == "__main__":
    main()
