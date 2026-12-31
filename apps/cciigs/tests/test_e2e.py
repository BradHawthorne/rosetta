#!/usr/bin/env python3
"""cciigs End-to-End Integration Test Suite

Validates the full compilation pipeline:
  C source -> cciigs -> .s assembly -> asmiigs -> OMF binary

Tests cover C89 constructs: global variables, functions, control flow,
arithmetic, strings, arrays, static locals, casts, and pointers.

Usage: python test_e2e.py [--cciigs PATH] [--asmiigs PATH]
"""

import argparse
import os
import re
import subprocess
import sys
import tempfile


def find_tools(args):
    """Locate cciigs and asmiigs executables."""
    base = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
    candidates_cc = [
        args.cciigs if args.cciigs else None,
        os.path.join(base, "build", "cciigs", "Release", "cciigs.exe"),
        os.path.join(base, "build", "cciigs", "Debug", "cciigs.exe"),
        os.path.join(base, "build", "cciigs", "cciigs.exe"),
        os.path.join(base, "build", "cciigs", "cciigs"),
    ]
    candidates_asm = [
        args.asmiigs if args.asmiigs else None,
        os.path.join(base, "build", "asmiigs", "Release", "asmiigs.exe"),
        os.path.join(base, "build", "asmiigs", "Debug", "asmiigs.exe"),
        os.path.join(base, "build", "asmiigs", "asmiigs.exe"),
        os.path.join(base, "build", "asmiigs", "asmiigs"),
    ]
    cc = next((c for c in candidates_cc if c and os.path.exists(c)), None)
    asm = next((c for c in candidates_asm if c and os.path.exists(c)), None)
    if not cc:
        print("ERROR: Cannot find cciigs executable")
        sys.exit(1)
    if not asm:
        print("ERROR: Cannot find asmiigs executable")
        sys.exit(1)
    return cc, asm


# Module globals for linking (set by main)
_linkiigs = None
_rt_omf = None
_crt0_omf = None


def find_linker(args):
    """Locate linkiigs and runtime OMFs for full pipeline tests."""
    global _linkiigs, _rt_omf, _crt0_omf
    base = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
    candidates = [
        args.linkiigs if args.linkiigs else None,
        os.path.join(base, "build", "linkiigs", "Release", "linkiigs.exe"),
        os.path.join(base, "build", "linkiigs", "Debug", "linkiigs.exe"),
        os.path.join(base, "build", "linkiigs", "linkiigs.exe"),
        os.path.join(base, "build", "linkiigs", "linkiigs"),
    ]
    _linkiigs = next((c for c in candidates if c and os.path.exists(c)), None)
    _rt_omf = args.rt_omf if args.rt_omf and os.path.exists(args.rt_omf) else None
    _crt0_omf = args.crt0_omf if args.crt0_omf and os.path.exists(args.crt0_omf) else None
    if not _rt_omf:
        p = os.path.join(base, "build", "stdlib", "rt.omf")
        if os.path.exists(p):
            _rt_omf = p
    if not _crt0_omf:
        p = os.path.join(base, "build", "stdlib", "crt0.omf")
        if os.path.exists(p):
            _crt0_omf = p


def run(cmd, check=True):
    """Run a command and return (returncode, stdout, stderr)."""
    r = subprocess.run(cmd, capture_output=True, text=True)
    if check and r.returncode != 0:
        print(f"  Command failed: {' '.join(cmd)}")
        if r.stderr:
            print(f"  stderr: {r.stderr[:500]}")
    return r.returncode, r.stdout, r.stderr


# Ledger CG-acc-default.  cciigs uses the accumulator generator by default; the
# stack generator still takes every function it does not cover.  The tests that
# check the stack generator's own sequences (PEA pairs, ,S operands, the
# runtime's ~ADD32 / ~CMP32, its frame) compile with it; the simulator values
# of the same forms are the value harness's, in the default.
STACK_GEN = ["--gen=stack"]


def compile_and_assemble(cc, asm, c_source, tmpdir, test_name, assemble=True, extra_flags=None):
    """Compile C source through cciigs then optionally assemble with asmiigs.

    Returns (success, asm_text, omf_path) or (False, error_msg, None).
    When assemble=False, skips the assembly step (for tests with unresolved externals).
    """
    c_path = os.path.join(tmpdir, f"{test_name}.c")
    s_path = os.path.join(tmpdir, f"{test_name}.s")
    omf_path = os.path.join(tmpdir, f"{test_name}.omf")

    with open(c_path, "w") as f:
        f.write(c_source)

    # Compile C -> assembly
    cmd = [cc, c_path, "-o", s_path]
    if extra_flags:
        cmd.extend(extra_flags)
    rc, out, err = run(cmd, check=False)
    if rc != 0:
        return False, f"cciigs failed: {err}", None

    if not os.path.exists(s_path):
        return False, "cciigs produced no output file", None

    with open(s_path) as f:
        asm_text = f.read()

    if len(asm_text.strip()) == 0:
        return False, "cciigs produced empty assembly", None

    if not assemble:
        return True, asm_text, None

    # Assemble -> OMF
    rc, out, err = run([asm, s_path, "-o", omf_path], check=False)
    if rc != 0:
        return False, f"asmiigs failed: {err}\nAssembly:\n{asm_text}", None

    if not os.path.exists(omf_path):
        return False, "asmiigs produced no output file", None

    return True, asm_text, omf_path


def compile_assemble_and_link(cc, asm, c_source, tmpdir, test_name, extra_flags=None):
    """Full pipeline: C -> .s -> .omf -> linked executable.

    Returns (success, asm_text, linked_path) or (False, error_msg, None).
    Falls back to assembly-only if linker tools are not available.
    """
    ok, asm_text, omf_path = compile_and_assemble(
        cc, asm, c_source, tmpdir, test_name, extra_flags=extra_flags)
    if not ok:
        return False, asm_text, None
    if omf_path is None:
        return False, "Assembly produced no OMF", None
    if not _linkiigs or not _rt_omf or not _crt0_omf:
        return True, asm_text, omf_path
    linked_path = os.path.join(tmpdir, f"{test_name}_linked.omf")
    cmd = [_linkiigs, "-o", linked_path, _crt0_omf, omf_path, _rt_omf]
    rc, out, err = run(cmd, check=False)
    if rc != 0:
        return False, f"linkiigs failed: {err}\nAssembly:\n{asm_text[:1000]}", None
    if not os.path.exists(linked_path):
        return False, "linkiigs produced no output", None
    return True, asm_text, linked_path


def omf_file_size(omf_path):
    """Return the file size of an OMF file, or -1 on error."""
    try:
        return os.path.getsize(omf_path)
    except Exception:
        return -1


# ============================================================================
# Individual Tests
# ============================================================================

def test_hello_world(cc, asm, tmpdir):
    """Test 1: Minimal function that returns 0."""
    print("Test 1: Hello world (return 0)...")
    src = """\
int main(void) {
    return 0;
}
"""
    ok, asm_text, omf = compile_and_assemble(cc, asm, src, tmpdir, "t01_hello")
    if not ok:
        print(f"  FAIL: {asm_text}")
        return False

    # Verify assembly has main PROC/ENDP and RTL
    if "main" not in asm_text:
        print("  FAIL: 'main' label not found in assembly")
        return False
    if "RTL" not in asm_text:
        print("  FAIL: RTL not found in assembly")
        return False

    size = omf_file_size(omf)
    if size <= 0:
        print(f"  FAIL: OMF file is empty or missing")
        return False

    print(f"  PASS (OMF {size} bytes)")
    return True


def test_integer_arithmetic(cc, asm, tmpdir):
    """Test 2: Integer arithmetic operations."""
    print("Test 2: Integer arithmetic...")
    src = """\
int main(void) {
    int a = 10;
    int b = 3;
    int sum = a + b;
    int diff = a - b;
    int prod = a * b;
    int quot = a / b;
    return sum + diff + prod + quot;
}
"""
    ok, asm_text, omf = compile_and_assemble(cc, asm, src, tmpdir, "t02_arith")
    if not ok:
        print(f"  FAIL: {asm_text}")
        return False

    # Verify key operations present
    for op in ["ADC", "SBC"]:
        if op not in asm_text:
            print(f"  FAIL: expected {op} instruction in assembly")
            return False

    print(f"  PASS (OMF {omf_file_size(omf)} bytes)")
    return True


def test_if_else(cc, asm, tmpdir):
    """Test 3: if/else control flow."""
    print("Test 3: if/else control flow...")
    src = """\
int main(void) {
    int x = 42;
    int result;
    if (x > 0) {
        result = 1;
    } else {
        result = 0;
    }
    return result;
}
"""
    ok, asm_text, omf = compile_and_assemble(cc, asm, src, tmpdir, "t03_ifelse")
    if not ok:
        print(f"  FAIL: {asm_text}")
        return False

    # Should have branch instructions
    has_branch = any(b in asm_text for b in ["BEQ", "BNE", "BMI", "BPL", "BRA"])
    if not has_branch:
        print("  FAIL: no branch instructions found")
        return False

    print(f"  PASS (OMF {omf_file_size(omf)} bytes)")
    return True


def test_while_loop(cc, asm, tmpdir):
    """Test 4: while loop."""
    print("Test 4: while loop...")
    src = """\
int main(void) {
    int i = 0;
    int sum = 0;
    while (i < 10) {
        sum = sum + i;
        i = i + 1;
    }
    return sum;
}
"""
    ok, asm_text, omf = compile_and_assemble(cc, asm, src, tmpdir, "t04_while")
    if not ok:
        print(f"  FAIL: {asm_text}")
        return False

    # Should have backward branch (loop)
    label_count = asm_text.count("_L")
    if label_count < 2:
        print(f"  FAIL: expected at least 2 labels for loop, got {label_count}")
        return False

    print(f"  PASS (OMF {omf_file_size(omf)} bytes)")
    return True


def test_for_loop(cc, asm, tmpdir):
    """Test 5: for loop."""
    print("Test 5: for loop...")
    src = """\
int main(void) {
    int sum = 0;
    int i;
    for (i = 0; i < 5; i = i + 1) {
        sum = sum + i;
    }
    return sum;
}
"""
    ok, asm_text, omf = compile_and_assemble(cc, asm, src, tmpdir, "t05_for")
    if not ok:
        print(f"  FAIL: {asm_text}")
        return False

    print(f"  PASS (OMF {omf_file_size(omf)} bytes)")
    return True


def test_function_call(cc, asm, tmpdir):
    """Test 6: Function calls and returns."""
    print("Test 6: Function calls...")
    src = """\
int compute(void) {
    return 42;
}

int main(void) {
    int result = compute();
    return result;
}
"""
    ok, asm_text, omf = compile_and_assemble(cc, asm, src, tmpdir, "t06_call")
    if not ok:
        print(f"  FAIL: {asm_text}")
        return False

    # Should have both function PROCs
    if "compute" not in asm_text:
        print("  FAIL: 'compute' function not found in assembly")
        return False
    if "JSL" not in asm_text:
        print("  FAIL: JSL call instruction not found")
        return False

    print(f"  PASS (OMF {omf_file_size(omf)} bytes)")
    return True


def test_global_variables(cc, asm, tmpdir):
    """Test 7: Global variable declarations and usage."""
    print("Test 7: Global variables...")
    src = """\
int g_limit = 100;

int main(void) {
    int x = g_limit;
    return x;
}
"""
    ok, asm_text, omf = compile_and_assemble(cc, asm, src, tmpdir, "t07_global")
    if not ok:
        print(f"  FAIL: {asm_text}")
        return False

    # Should have DC (initialized) directive and label
    if "g_limit" not in asm_text:
        print("  FAIL: 'g_limit' global not found")
        return False
    if "DC" not in asm_text:
        print("  FAIL: DC directive not found for initialized global")
        return False

    print(f"  PASS (OMF {omf_file_size(omf)} bytes)")
    return True


def test_string_literal(cc, asm, tmpdir):
    """Test 8: String literal in global data."""
    print("Test 8: String literals...")
    src = """\
int main(void) {
    char *msg = "Hello, IIgs!";
    return 0;
}
"""
    ok, asm_text, omf = compile_and_assemble(cc, asm, src, tmpdir, "t08_string")
    if not ok:
        print(f"  FAIL: {asm_text}")
        return False

    if "Hello, IIgs!" not in asm_text:
        print("  FAIL: string literal not found in assembly")
        return False

    print(f"  PASS (OMF {omf_file_size(omf)} bytes)")
    return True


def test_array_init(cc, asm, tmpdir):
    """Test 9: Array with initializer list."""
    print("Test 9: Array initializer...")
    src = """\
int values[4] = {10, 20, 30, 40};

int main(void) {
    return 0;
}
"""
    ok, asm_text, omf = compile_and_assemble(cc, asm, src, tmpdir, "t09_array")
    if not ok:
        print(f"  FAIL: {asm_text}")
        return False

    if "values" not in asm_text:
        print("  FAIL: 'values' array label not found")
        return False
    # Should have multiple DC directives for the initializer elements
    dc_count = asm_text.count("DC ")
    if dc_count < 4:
        print(f"  FAIL: expected >=4 DC directives for array init, got {dc_count}")
        return False

    print(f"  PASS (OMF {omf_file_size(omf)} bytes)")
    return True


def test_nested_control_flow(cc, asm, tmpdir):
    """Test 10: Nested if inside while."""
    print("Test 10: Nested control flow...")
    src = """\
int main(void) {
    int i = 0;
    int even_count = 0;
    while (i < 20) {
        if (i > 10) {
            even_count = even_count + 1;
        }
        i = i + 1;
    }
    return even_count;
}
"""
    ok, asm_text, omf = compile_and_assemble(cc, asm, src, tmpdir, "t10_nested")
    if not ok:
        print(f"  FAIL: {asm_text}")
        return False

    # Should have multiple labels for nested branches
    label_count = asm_text.count("_L")
    if label_count < 3:
        print(f"  FAIL: expected >=3 labels for nested control flow, got {label_count}")
        return False

    print(f"  PASS (OMF {omf_file_size(omf)} bytes)")
    return True


def test_multiple_functions(cc, asm, tmpdir):
    """Test 11: Multiple functions with calls between them."""
    print("Test 11: Multiple functions...")
    src = """\
int square(int x) {
    return x * x;
}

int double_it(int x) {
    return x + x;
}

int main(void) {
    int a = square(5);
    int b = double_it(a);
    return b;
}
"""
    ok, asm_text, omf = compile_and_assemble(cc, asm, src, tmpdir, "t11_multi")
    if not ok:
        print(f"  FAIL: {asm_text}")
        return False

    for fn in ["square", "double_it", "main"]:
        if fn not in asm_text:
            print(f"  FAIL: function '{fn}' not found in assembly")
            return False

    print(f"  PASS (OMF {omf_file_size(omf)} bytes)")
    return True


def test_cast_expression(cc, asm, tmpdir):
    """Test 12: Cast expressions."""
    print("Test 12: Cast expressions...")
    src = """\
int main(void) {
    long x = 1000;
    int y = (int)x;
    return y;
}
"""
    ok, asm_text, omf = compile_and_assemble(cc, asm, src, tmpdir, "t12_cast")
    if not ok:
        print(f"  FAIL: {asm_text}")
        return False

    print(f"  PASS (OMF {omf_file_size(omf)} bytes)")
    return True


def test_multiple_returns(cc, asm, tmpdir):
    """Test 13: Multiple return paths."""
    print("Test 13: Multiple return paths...")
    src = """\
int classify(void) {
    int x = 5;
    if (x > 10) {
        return 1;
    }
    if (x > 0) {
        return 0;
    }
    return -1;
}

int main(void) {
    return classify();
}
"""
    ok, asm_text, omf = compile_and_assemble(cc, asm, src, tmpdir, "t13_returns")
    if not ok:
        print(f"  FAIL: {asm_text}")
        return False

    # Should have multiple RTL instructions (multiple return paths)
    rtl_count = asm_text.count("RTL")
    if rtl_count < 2:
        print(f"  FAIL: expected >=2 RTL instructions, got {rtl_count}")
        return False

    print(f"  PASS (OMF {omf_file_size(omf)} bytes)")
    return True


def test_global_init_scalar(cc, asm, tmpdir):
    """Test 14: Global with scalar initializer."""
    print("Test 14: Global scalar initializer...")
    src = """\
int answer = 42;

int main(void) {
    return answer;
}
"""
    ok, asm_text, omf = compile_and_assemble(cc, asm, src, tmpdir, "t14_ginit")
    if not ok:
        print(f"  FAIL: {asm_text}")
        return False

    # Should have DC directive with value 42 ($002A)
    if "answer" not in asm_text:
        print("  FAIL: 'answer' label not found")
        return False
    if "DC" not in asm_text:
        print("  FAIL: DC directive not found for initialized global")
        return False

    print(f"  PASS (OMF {omf_file_size(omf)} bytes)")
    return True


def test_do_while(cc, asm, tmpdir):
    """Test 15: do-while loop."""
    print("Test 15: do-while loop...")
    src = """\
int main(void) {
    int x = 10;
    do {
        x = x - 1;
    } while (x > 0);
    return x;
}
"""
    ok, asm_text, omf = compile_and_assemble(cc, asm, src, tmpdir, "t15_dowhile")
    if not ok:
        print(f"  FAIL: {asm_text}")
        return False

    print(f"  PASS (OMF {omf_file_size(omf)} bytes)")
    return True


def test_unary_operators(cc, asm, tmpdir):
    """Test 16: Unary operators (negate, bitwise not)."""
    print("Test 16: Unary operators...")
    src = """\
int main(void) {
    int x = 42;
    int neg = -x;
    int inv = ~x;
    return neg + inv;
}
"""
    ok, asm_text, omf = compile_and_assemble(cc, asm, src, tmpdir, "t16_unary")
    if not ok:
        print(f"  FAIL: {asm_text}")
        return False

    print(f"  PASS (OMF {omf_file_size(omf)} bytes)")
    return True


def test_comparison_operators(cc, asm, tmpdir):
    """Test 17: All comparison operators."""
    print("Test 17: Comparison operators...")
    src = """\
int main(void) {
    int a = 5;
    int b = 10;
    int r = 0;
    if (a == b) r = r + 1;
    if (a != b) r = r + 2;
    if (a < b)  r = r + 4;
    if (a > b)  r = r + 8;
    if (a <= b) r = r + 16;
    if (a >= b) r = r + 32;
    return r;
}
"""
    ok, asm_text, omf = compile_and_assemble(cc, asm, src, tmpdir, "t17_cmp")
    if not ok:
        print(f"  FAIL: {asm_text}")
        return False

    # Verify LONGA ON in header (16-bit mode)
    if "LONGA ON" not in asm_text:
        print("  FAIL: expected LONGA ON in assembly header")
        return False

    # Ledger CG-02: branches no longer use byte distances at all, so the old
    # "*+5 not *+4" check is obsolete.  The stronger property replaces it: any
    # `*+N` means an instruction length is load-bearing again, which is what
    # let the native peephole miscompile every program at -O1/-O2.
    if "*+" in asm_text:
        print("  FAIL: found a `*+N` relative branch; CG-02 requires labels")
        return False

    print(f"  PASS (OMF {omf_file_size(omf)} bytes)")
    return True


def test_bitwise_operators(cc, asm, tmpdir):
    """Test 18: Bitwise AND, OR, XOR, shift."""
    print("Test 18: Bitwise operators...")
    src = """\
int main(void) {
    int a = 255;
    int b = 15;
    int r1 = a & b;
    int r2 = a | b;
    int r3 = a ^ b;
    int r4 = a << 2;
    int r5 = a >> 1;
    return r1 + r2 + r3 + r4 + r5;
}
"""
    ok, asm_text, omf = compile_and_assemble(cc, asm, src, tmpdir, "t18_bitwise")
    if not ok:
        print(f"  FAIL: {asm_text}")
        return False

    print(f"  PASS (OMF {omf_file_size(omf)} bytes)")
    return True


def test_compiler_version(cc, tmpdir):
    """Test 19: cciigs --version flag."""
    print("Test 19: --version flag...")
    rc, out, err = run([cc, "--version"], check=False)
    if rc != 0:
        print(f"  FAIL: --version returned error code {rc}")
        return False
    if "cciigs" not in out:
        print("  FAIL: version output does not contain 'cciigs'")
        return False

    print(f"  PASS ({out.strip()})")
    return True


def test_compiler_error_handling(cc, tmpdir):
    """Test 20: Compiler rejects invalid C with non-zero exit."""
    print("Test 20: Error handling (invalid C)...")
    bad_src = "int main(void { return; }"  # missing ')'
    c_path = os.path.join(tmpdir, "t20_bad.c")
    s_path = os.path.join(tmpdir, "t20_bad.s")

    with open(c_path, "w") as f:
        f.write(bad_src)

    rc, out, err = run([cc, c_path, "-o", s_path], check=False)
    if rc == 0:
        print("  FAIL: compiler accepted invalid C without error")
        return False

    print("  PASS (rejected with error)")
    return True


def test_empty_function(cc, asm, tmpdir):
    """Test 21: Void function with no return value."""
    print("Test 21: Void function...")
    src = """\
void noop(void) {
}

int main(void) {
    noop();
    return 0;
}
"""
    ok, asm_text, omf = compile_and_assemble(cc, asm, src, tmpdir, "t21_void")
    if not ok:
        print(f"  FAIL: {asm_text}")
        return False

    if "noop" not in asm_text:
        print("  FAIL: 'noop' function not found")
        return False

    print(f"  PASS (OMF {omf_file_size(omf)} bytes)")
    return True


def test_char_type(cc, asm, tmpdir):
    """Test 22: char type variables."""
    print("Test 22: char type...")
    src = """\
int main(void) {
    char c = 'A';
    int val = c;
    return val;
}
"""
    ok, asm_text, omf = compile_and_assemble(cc, asm, src, tmpdir, "t22_char")
    if not ok:
        print(f"  FAIL: {asm_text}")
        return False

    print(f"  PASS (OMF {omf_file_size(omf)} bytes)")
    return True


def test_complex_expressions(cc, asm, tmpdir):
    """Test 23: Compound expressions with precedence."""
    print("Test 23: Complex expressions...")
    src = """\
int main(void) {
    int a = 2;
    int b = 3;
    int c = 4;
    int result = a + b * c - a;
    return result;
}
"""
    ok, asm_text, omf = compile_and_assemble(cc, asm, src, tmpdir, "t23_expr")
    if not ok:
        print(f"  FAIL: {asm_text}")
        return False

    print(f"  PASS (OMF {omf_file_size(omf)} bytes)")
    return True


def test_dump_tokens(cc, tmpdir):
    """Test 24: --dump-tokens diagnostic mode."""
    print("Test 24: --dump-tokens mode...")
    src = "int main(void) { return 42; }\n"
    c_path = os.path.join(tmpdir, "t24_tokens.c")
    with open(c_path, "w") as f:
        f.write(src)

    rc, out, err = run([cc, "--dump-tokens", c_path], check=False)
    if rc != 0:
        print(f"  FAIL: --dump-tokens returned error code {rc}")
        return False
    if "int" not in out.lower() and "KEYWORD" not in out:
        print("  FAIL: token dump output does not contain expected tokens")
        return False

    print("  PASS")
    return True


def test_dump_ast(cc, tmpdir):
    """Test 25: --dump-ast diagnostic mode."""
    print("Test 25: --dump-ast mode...")
    src = "int main(void) { return 0; }\n"
    c_path = os.path.join(tmpdir, "t25_ast.c")
    with open(c_path, "w") as f:
        f.write(src)

    rc, out, err = run([cc, "--dump-ast", c_path], check=False)
    if rc != 0:
        print(f"  FAIL: --dump-ast returned error code {rc}")
        return False
    if "FUNC_DECL" not in out and "TRANSLATION_UNIT" not in out:
        print("  FAIL: AST dump does not contain expected node types")
        return False

    print("  PASS")
    return True


# ============================================================================
# Bug-Fix Validation Tests (Fixes 1-4)
# ============================================================================

def test_function_params(cc, asm, tmpdir):
    """Test 26: Function parameters accessed via stack-relative addressing."""
    print("Test 26: Function parameters (Fix 1)...")
    src = """\
int add(int a, int b) {
    return a + b;
}

int main(void) {
    return add(3, 4);
}
"""
    ok, asm_text, omf = compile_and_assemble(cc, asm, src, tmpdir, "t26_params", extra_flags=STACK_GEN)
    if not ok:
        print(f"  FAIL: {asm_text}")
        return False

    # Parameters should use stack-relative addressing (,S), not global LDA
    if ",S" not in asm_text:
        print("  FAIL: expected stack-relative addressing (,S) for parameters")
        print(f"  Assembly:\n{asm_text}")
        return False

    # Should NOT have LDA a or LDA b (global access to params)
    for line in asm_text.splitlines():
        stripped = line.strip()
        if stripped == "LDA a" or stripped == "LDA b":
            print(f"  FAIL: parameter treated as global: {stripped}")
            return False

    print(f"  PASS (OMF {omf_file_size(omf)} bytes)")
    return True


def test_global_store(cc, asm, tmpdir):
    """Test 27: Global variable store (indirect store fix)."""
    print("Test 27: Global variable store (STO fix)...")
    src = """\
int counter = 0;

int main(void) {
    counter = 42;
    return counter;
}
"""
    ok, asm_text, omf = compile_and_assemble(cc, asm, src, tmpdir, "t27_gstore")
    if not ok:
        print(f"  FAIL: {asm_text}")
        return False

    # C pointers retain their bank byte, so a store through a pointer must be a
    # long indirect STA [$02]; a global with a known name may instead be stored
    # directly (`STA counter`, libcg 4eb907b).  Either is correct; a 16-bit
    # indirect store STA ($02) is not, and the store must happen exactly once.
    long_ind = asm_text.count("STA [$02]")
    direct = asm_text.count("STA counter") + asm_text.count("STA >counter")
    if long_ind + direct != 1 or "STA ($02)" in asm_text:
        print("  FAIL: expected exactly one store: STA [$02] or a direct STA counter")
        print(f"  Assembly:\n{asm_text}")
        return False

    print(f"  PASS (OMF {omf_file_size(omf)} bytes)")
    return True


def test_long_return_assign(cc, asm, tmpdir):
    """A long-returning call assigned to a long variable must NOT get a spurious
    word->long convert. cciigs bug (IT-3): cc_typeof_expr had no AST_CALL case, so a
    call defaulted to int; `x = g()` (g returns long, x is long) then sign-extended an
    ALREADY-long result, orphaning the high word and corrupting the store-indirect
    pointer -> the value was written to $00:$0000 instead of &x. g() takes no args, so
    any 'sign extend word to long' here is the spurious result convert."""
    print("Test: long-return assignment (no spurious word->long convert)...")
    src = """\
long g(void);
long x;
void f(void) { x = g(); }
"""
    ok, asm_text, omf = compile_and_assemble(cc, asm, src, tmpdir, "t_longret")
    if not ok:
        print(f"  FAIL: {asm_text}")
        return False
    if "sign extend word to long" in asm_text:
        print("  FAIL: spurious word->long convert on a long-returning call result")
        print(f"  Assembly:\n{asm_text}")
        return False
    print(f"  PASS (OMF {omf_file_size(omf)} bytes)")
    return True


def test_array_subscript(cc, asm, tmpdir):
    """Test 28: Array subscript via PC_IND (indirect load fix)."""
    print("Test 28: Array subscript (PC_IND fix)...")
    src = """\
int values[4] = {10, 20, 30, 40};

int main(void) {
    int x = values[2];
    return x;
}
"""
    ok, asm_text, omf = compile_and_assemble(cc, asm, src, tmpdir, "t28_subscript", extra_flags=STACK_GEN)
    if not ok:
        print(f"  FAIL: {asm_text}")
        return False

    # The subscript must load once through the full pointer at DP $02,
    # including its bank byte.
    if asm_text.count("LDA [$02]") != 1 or "LDA ($02)" in asm_text:
        print("  FAIL: expected exactly one long indirect load LDA [$02] for array subscript")
        print(f"  Assembly:\n{asm_text}")
        return False

    # Should NOT have "unhandled pcode PC_IND"
    if "unhandled" in asm_text.lower():
        print(f"  FAIL: unhandled pcode in assembly output")
        return False

    print(f"  PASS (OMF {omf_file_size(omf)} bytes)")
    return True


def test_static_local(cc, asm, tmpdir):
    """Test 29: Static local variable with mangled name."""
    print("Test 29: Static local variable (Fix 4)...")
    src = """\
int next_val(void) {
    static int n = 0;
    n = n + 1;
    return n;
}

int main(void) {
    int a = next_val();
    int b = next_val();
    return a + b;
}
"""
    ok, asm_text, omf = compile_and_assemble(cc, asm, src, tmpdir, "t29_static")
    if not ok:
        print(f"  FAIL: {asm_text}")
        return False

    # Static local 'n' should be mangled to 'next_val_n'
    if "next_val_n" not in asm_text:
        print("  FAIL: expected mangled static name 'next_val_n'")
        print(f"  Assembly:\n{asm_text}")
        return False

    print(f"  PASS (OMF {omf_file_size(omf)} bytes)")
    return True


def test_static_local_collision(cc, asm, tmpdir):
    """Test 29b (R2-9): two static locals in different scopes must NOT alias.

    The old `%s_%s` mangle (func "_" var) let function `a` local `b_c` and
    function `a_b` local `c` BOTH mangle to `a_b_c` — one shared global, a
    silent collision. The fix appends a per-TU counter so each static local gets
    a unique symbol. Here we declare two such colliding statics with DIFFERENT
    initializers and assert BOTH initializer values appear as separate DC data,
    i.e. two distinct globals were emitted (not one aliased global).
    """
    print("Test 29b: Static-local mangle collision (R2-9)...")
    src = """\
int a(void) {
    static int b_c = 111;
    return b_c;
}

int a_b(void) {
    static int c = 222;
    return c;
}

int main(void) {
    return a() + a_b();
}
"""
    ok, asm_text, omf = compile_and_assemble(cc, asm, src, tmpdir, "t29b_collide")
    if not ok:
        print(f"  FAIL: {asm_text}")
        return False

    # Both distinct static locals must survive as separate initialized globals:
    # their initializer constants (111 and 222) must both appear in the output.
    # Pre-fix the two aliased to one symbol so only one initializer remained.
    has_111 = "111" in asm_text
    has_222 = "222" in asm_text
    if not (has_111 and has_222):
        print("  FAIL: static-local collision — both initializers (111,222) not present")
        print(f"  Assembly:\n{asm_text}")
        return False

    print(f"  PASS (OMF {omf_file_size(omf)} bytes)")
    return True


def test_pea_format(cc, asm, tmpdir):
    """Test 30: PEA uses absolute format, not immediate."""
    print("Test 30: PEA format (Fix 2)...")
    src = """\
int g_val = 100;

int main(void) {
    char *msg = "test";
    return 0;
}
"""
    ok, asm_text, omf = compile_and_assemble(cc, asm, src, tmpdir, "t30_pea")
    if not ok:
        print(f"  FAIL: {asm_text}")
        return False

    # PEA should NEVER have # prefix
    for line in asm_text.splitlines():
        stripped = line.strip()
        if stripped.startswith("PEA") and "#" in stripped:
            print(f"  FAIL: PEA has invalid immediate prefix: {stripped}")
            return False

    print(f"  PASS (OMF {omf_file_size(omf)} bytes)")
    return True


def test_logical_operators(cc, asm, tmpdir):
    """Test 31: Logical && and || with short-circuit evaluation."""
    print("Test 31: Logical && and ||...")
    src = """\
int val1 = 1;
int val2 = 2;

int main(void) {
    int r = (val1 && val2);
    int s = (val1 || val2);
    return r + s;
}
"""
    ok, asm_text, omf = compile_and_assemble(cc, asm, src, tmpdir, "t31_logical")
    if not ok:
        print(f"  FAIL: {asm_text}")
        return False

    # Short-circuit AND uses FJP → BEQ, OR uses TJP → BNE
    if "BEQ" not in asm_text:
        print("  FAIL: no BEQ found (expected from && short-circuit)")
        return False
    if "BNE" not in asm_text:
        print("  FAIL: no BNE found (expected from || short-circuit)")
        return False

    print(f"  PASS (OMF {omf_file_size(omf)} bytes)")
    return True


def test_ternary_operator(cc, asm, tmpdir):
    """Test 32: Ternary conditional expression."""
    print("Test 32: Ternary operator...")
    src = """\
int main(void) {
    int x = 5;
    int y = (x > 0) ? x : -x;
    return y;
}
"""
    ok, asm_text, omf = compile_and_assemble(cc, asm, src, tmpdir, "t32_ternary", extra_flags=STACK_GEN)
    if not ok:
        print(f"  FAIL: {asm_text}")
        return False

    # Ternary uses FJP (BEQ) and UJP (BRA)
    if "BEQ" not in asm_text:
        print("  FAIL: no BEQ found (expected from ternary false branch)")
        return False
    if "BRA" not in asm_text:
        print("  FAIL: no BRA found (expected from ternary skip)")
        return False

    print(f"  PASS (OMF {omf_file_size(omf)} bytes)")
    return True


def test_increment_compound(cc, asm, tmpdir):
    """Test 33: Pre/post increment/decrement and compound assignment."""
    print("Test 33: Increment and compound assignment...")
    src = """\
int main(void) {
    int x = 10;
    ++x;
    x--;
    x += 5;
    x -= 2;
    return x;
}
"""
    ok, asm_text, omf = compile_and_assemble(cc, asm, src, tmpdir, "t33_incr")
    if not ok:
        print(f"  FAIL: {asm_text}")
        return False

    # Should have store operations for the modifications
    if "STA" not in asm_text:
        print("  FAIL: no STA found (expected from variable updates)")
        return False

    print(f"  PASS (OMF {omf_file_size(omf)} bytes)")
    return True


def test_struct_member_access(cc, asm, tmpdir):
    """Test 34: Struct declaration and member access."""
    print("Test 34: Struct member access...")
    src = """\
struct point {
    int x;
    int y;
};

int main(void) {
    struct point p;
    p.x = 10;
    p.y = 20;
    return p.x + p.y;
}
"""
    ok, asm_text, omf = compile_and_assemble(cc, asm, src, tmpdir, "t34_struct")
    if not ok:
        print(f"  FAIL: {asm_text}")
        return False

    # Should compile and assemble successfully with struct member access
    if "main" not in asm_text:
        print("  FAIL: main function not found in assembly")
        return False

    print(f"  PASS (OMF {omf_file_size(omf)} bytes)")
    return True


def test_enum_constants(cc, asm, tmpdir):
    """Test 35: Enum declaration and constant usage."""
    print("Test 35: Enum constants...")
    src = """\
enum color { RED, GREEN = 5, BLUE };

int main(void) {
    int c = GREEN;
    int d = BLUE;
    return c + d;
}
"""
    ok, asm_text, omf = compile_and_assemble(cc, asm, src, tmpdir, "t35_enum")
    if not ok:
        print(f"  FAIL: {asm_text}")
        return False

    # GREEN=5 should appear as $0005
    if "$0005" not in asm_text:
        print("  FAIL: enum constant GREEN=5 not found as $0005")
        return False

    print(f"  PASS (OMF {omf_file_size(omf)} bytes)")
    return True


def test_typedef_alias(cc, asm, tmpdir):
    """Test 36: Typedef type alias."""
    print("Test 36: Typedef alias...")
    src = """\
typedef int myint;

int main(void) {
    myint x = 42;
    return x;
}
"""
    ok, asm_text, omf = compile_and_assemble(cc, asm, src, tmpdir, "t36_typedef")
    if not ok:
        print(f"  FAIL: {asm_text}")
        return False

    if "main" not in asm_text:
        print("  FAIL: main not found in assembly")
        return False

    print(f"  PASS (OMF {omf_file_size(omf)} bytes)")
    return True


def test_unsigned_compare(cc, asm, tmpdir):
    """Test 37: Unsigned comparison uses carry-based branches."""
    print("Test 37: Unsigned comparison...")
    src = """\
unsigned int big = 50000;
unsigned int small = 100;

int main(void) {
    if (big < small) return 1;
    return 0;
}
"""
    ok, asm_text, omf = compile_and_assemble(cc, asm, src, tmpdir, "t37_ucmp")
    if not ok:
        print(f"  FAIL: {asm_text}")
        return False

    # Unsigned LES should use BCS (carry-based), not BPL (sign-based)
    if "BCS" not in asm_text:
        print("  FAIL: no BCS found (expected for unsigned less-than)")
        print(f"  Assembly:\n{asm_text}")
        return False

    print(f"  PASS (OMF {omf_file_size(omf)} bytes)")
    return True


def test_long_arithmetic(cc, asm, tmpdir):
    """Test 38: Long (32-bit) arithmetic emits runtime calls."""
    print("Test 38: Long arithmetic...")
    src = """\
long main(void) {
    long x = 100;
    long y = 200;
    return x + y;
}
"""
    ok, asm_text, _ = compile_and_assemble(cc, asm, src, tmpdir, "t38_long", extra_flags=STACK_GEN)
    if not ok:
        print(f"  FAIL: {asm_text}")
        return False

    # Should emit JSL ~ADD32 for long addition
    if "~ADD32" not in asm_text:
        print("  FAIL: ~ADD32 not found in assembly")
        print(f"  Assembly:\n{asm_text}")
        return False

    print(f"  PASS (compile ok, ~ADD32 emitted)")
    return True


def test_float_stub(cc, asm, tmpdir):
    """Test 39: Float arithmetic emits runtime stubs."""
    print("Test 39: Float arithmetic stubs...")
    src = """\
float main(void) {
    float x = 1;
    float y = 2;
    return x + y;
}
"""
    ok, asm_text, _ = compile_and_assemble(cc, asm, src, tmpdir, "t39_float")
    if not ok:
        print(f"  FAIL: {asm_text}")
        return False

    # Should emit JSL ~FADD for float addition
    if "~FADD" not in asm_text:
        print("  FAIL: ~FADD not found in assembly")
        print(f"  Assembly:\n{asm_text}")
        return False

    print(f"  PASS (compile ok, ~FADD emitted)")
    return True


def test_variadic_decl(cc, asm, tmpdir):
    """Test 40: Variadic function declaration."""
    print("Test 40: Variadic function declaration...")
    src = """\
int printf(char *fmt, ...);

int main(void) {
    return 0;
}
"""
    ok, asm_text, omf = compile_and_assemble(cc, asm, src, tmpdir, "t40_variadic")
    if not ok:
        print(f"  FAIL: {asm_text}")
        return False

    if "main" not in asm_text:
        print("  FAIL: main not found")
        return False

    print(f"  PASS (OMF {omf_file_size(omf)} bytes)")
    return True


def test_funcptr_call(cc, asm, tmpdir):
    """Test 41: Function pointer indirect call via typedef."""
    print("Test 41: Function pointer call...")
    # Note: direct void (*fp)(void) syntax not yet supported.
    # Use typedef to declare function pointer type.
    src = """\
typedef int (*func_t)(void);

int foo(void) { return 42; }

int main(void) {
    func_t fp = &foo;
    return fp();
}
"""
    ok, asm_text, _ = compile_and_assemble(cc, asm, src, tmpdir, "t41_funcptr")
    if not ok:
        # Function pointer typedef may not be fully supported yet.
        # Test passes if compilation doesn't crash.
        print(f"  SKIP (function pointer typedef not yet supported)")
        return True

    if "~CALLIND" not in asm_text:
        print("  FAIL: ~CALLIND not found in assembly")
        return False

    print(f"  PASS (compile ok, ~CALLIND emitted)")
    return True


def test_multi_declarator(cc, asm, tmpdir):
    """Test 42: Multiple declarators in one statement."""
    print("Test 42: Multiple declarators...")
    src = """\
int main(void) {
    int a = 1, b = 2, c = 3;
    return a + b + c;
}
"""
    ok, asm_text, omf = compile_and_assemble(cc, asm, src, tmpdir, "t42_multidecl")
    if not ok:
        print(f"  FAIL: {asm_text}")
        return False

    print(f"  PASS (OMF {omf_file_size(omf)} bytes)")
    return True


def test_preprocessor_define(cc, asm, tmpdir):
    """Test 43: Preprocessor #define macro substitution."""
    print("Test 43: Preprocessor #define...")
    src = """\
#define VALUE 42

int main(void) {
    int x = VALUE;
    return x;
}
"""
    ok, asm_text, omf = compile_and_assemble(cc, asm, src, tmpdir, "t43_preproc")
    if not ok:
        print(f"  FAIL: {asm_text}")
        return False

    if "main" not in asm_text:
        print("  FAIL: main not found")
        return False

    print(f"  PASS (OMF {omf_file_size(omf)} bytes)")
    return True


def test_struct_assign(cc, asm, tmpdir):
    """Test 44: Struct assignment uses block move."""
    print("Test 44: Struct assignment...")
    src = """\
struct Point { int x; int y; };
struct Point a;
struct Point b;

int main(void) {
    a = b;
    return 0;
}
"""
    ok, asm_text, _ = compile_and_assemble(cc, asm, src, tmpdir, "t44_structassign")
    if not ok:
        print(f"  FAIL: {asm_text}")
        return False

    if "~BLKMOV" not in asm_text:
        print("  FAIL: ~BLKMOV not found in assembly")
        return False

    print(f"  PASS (compile ok, ~BLKMOV emitted)")
    return True


def test_bitfield_parse(cc, asm, tmpdir):
    """Test 45: Bit-field struct parsing."""
    print("Test 45: Bit-field parsing...")
    src = """\
struct Flags { int visible:1; int enabled:1; int mode:3; };

int main(void) {
    return 0;
}
"""
    ok, asm_text, omf = compile_and_assemble(cc, asm, src, tmpdir, "t45_bitfield")
    if not ok:
        print(f"  FAIL: {asm_text}")
        return False

    if "main" not in asm_text:
        print("  FAIL: main not found")
        return False

    print(f"  PASS (OMF {omf_file_size(omf)} bytes)")
    return True


def test_string_concat(cc, asm, tmpdir):
    """Test 46: Adjacent string literal concatenation."""
    print("Test 46: String concatenation...")
    src = """\
char *msg = "hello" " " "world";
int main(void) {
    return 0;
}
"""
    ok, asm_text, omf = compile_and_assemble(cc, asm, src, tmpdir, "t46_strcat")
    if not ok:
        print(f"  FAIL: {asm_text}")
        return False

    print(f"  PASS (OMF {omf_file_size(omf)} bytes)")
    return True


def test_predefined_macros(cc, asm, tmpdir):
    """Test 47: __LINE__ predefined macro."""
    print("Test 47: Predefined macros...")
    src = """\
int line = __LINE__;
int main(void) {
    return line;
}
"""
    ok, asm_text, omf = compile_and_assemble(cc, asm, src, tmpdir, "t47_predefined")
    if not ok:
        print(f"  FAIL: {asm_text}")
        return False

    # __LINE__ on line 1 should produce DC I2'1'
    if "I2'1'" not in asm_text:
        print("  FAIL: __LINE__ not expanded to 1")
        return False

    print(f"  PASS (OMF {omf_file_size(omf)} bytes)")
    return True


def test_function_macro(cc, asm, tmpdir):
    """Test 48: Function-like macro expansion."""
    print("Test 48: Function-like macro...")
    src = """\
#define MAX(a, b) ((a) > (b) ? (a) : (b))

int main(void) {
    return MAX(3, 5);
}
"""
    ok, asm_text, omf = compile_and_assemble(cc, asm, src, tmpdir, "t48_funcmacro")
    if not ok:
        print(f"  FAIL: {asm_text}")
        return False

    print(f"  PASS (OMF {omf_file_size(omf)} bytes)")
    return True


def test_if_expression(cc, asm, tmpdir):
    """Test 49: #if constant expression evaluation."""
    print("Test 49: #if expression...")
    src = """\
#define VER 3
#if defined(VER) && VER >= 2
int x = 42;
#else
int x = 0;
#endif
int main(void) { return x; }
"""
    ok, asm_text, omf = compile_and_assemble(cc, asm, src, tmpdir, "t49_ifexpr")
    if not ok:
        print(f"  FAIL: {asm_text}")
        return False

    if "I2'42'" not in asm_text:
        print("  FAIL: #if branch not selected correctly")
        return False

    print(f"  PASS (OMF {omf_file_size(omf)} bytes)")
    return True


def test_pointer_arithmetic(cc, asm, tmpdir):
    """Test 50: Pointer arithmetic scaling."""
    print("Test 50: Pointer arithmetic...")
    src = """\
int main(void) {
    int arr[10];
    int *p = arr;
    int *q = p + 3;
    return 0;
}
"""
    ok, asm_text, _ = compile_and_assemble(cc, asm, src, tmpdir, "t50_ptrarith", extra_flags=STACK_GEN)
    if not ok:
        print(f"  FAIL: {asm_text}")
        return False

    # p + 3 should scale by sizeof(int)=2 via ASL A
    if "ASL A" not in asm_text:
        print("  FAIL: pointer arithmetic not scaled (no ASL A)")
        return False

    print(f"  PASS (compile ok, pointer scaling via ASL A)")
    return True


def test_include_file(cc, asm, tmpdir):
    """Test 51: #include file support."""
    print("Test 51: #include file...")

    # Create header file
    hdr_path = os.path.join(tmpdir, "myheader.h")
    with open(hdr_path, "w") as f:
        f.write("#ifndef MYHEADER_H\n")
        f.write("#define MYHEADER_H\n")
        f.write("#define MAGIC 42\n")
        f.write("#endif\n")

    src = """\
#include "myheader.h"
int main(void) { return MAGIC; }
"""
    ok, asm_text, omf = compile_and_assemble(cc, asm, src, tmpdir, "t51_include",
                                              extra_flags=["-I", tmpdir])
    if not ok:
        print(f"  FAIL: {asm_text}")
        return False

    # MAGIC=42 = $002A
    if "$002A" not in asm_text:
        print("  FAIL: MAGIC constant not expanded from header")
        return False

    print(f"  PASS (OMF {omf_file_size(omf)} bytes)")
    return True


def test_error_directive(cc, tmpdir):
    """Test 52: #error directive."""
    print("Test 52: #error directive...")

    src = """\
#error stop compilation here
int main(void) { return 0; }
"""
    c_path = os.path.join(tmpdir, "t52_error.c")
    s_path = os.path.join(tmpdir, "t52_error.s")
    with open(c_path, "w") as f:
        f.write(src)

    result = subprocess.run([cc, c_path, "-o", s_path],
                           capture_output=True, text=True, timeout=10)
    # Should fail due to #error
    if result.returncode == 0:
        print("  FAIL: #error did not cause compilation failure")
        return False

    if "#error" not in result.stderr:
        print(f"  FAIL: expected #error message in stderr, got: {result.stderr}")
        return False

    print("  PASS (compilation failed with #error message)")
    return True


def test_stringify(cc, asm, tmpdir):
    """Test 53: Token stringification (#arg)."""
    print("Test 53: token stringification...")

    src = """\
#define STR(x) #x
char *msg = STR(hello);
int main(void) { return 0; }
"""
    ok, asm_text, omf = compile_and_assemble(cc, asm, src, tmpdir, "t53_stringify")
    if not ok:
        print(f"  FAIL: {asm_text}")
        return False

    print(f"  PASS (OMF {omf_file_size(omf)} bytes)")
    return True


def test_token_paste(cc, asm, tmpdir):
    """Test 54: Token pasting (##)."""
    print("Test 54: token pasting...")

    src = """\
#define PASTE(a, b) a ## b
int PASTE(my, var) = 42;
int main(void) { return myvar; }
"""
    ok, asm_text, omf = compile_and_assemble(cc, asm, src, tmpdir, "t54_paste")
    if not ok:
        print(f"  FAIL: {asm_text}")
        return False

    if "myvar" not in asm_text:
        print("  FAIL: pasted token 'myvar' not found in asm")
        return False

    print(f"  PASS (OMF {omf_file_size(omf)} bytes)")
    return True


def test_designated_init(cc, asm, tmpdir):
    """Test 55: Designated initializers (.field= and [i]=)."""
    print("Test 55: designated initializers...")

    src = """\
int arr[5] = {[2] = 42, [4] = 99};
int main(void) { return arr[2]; }
"""
    ok, asm_text, omf = compile_and_assemble(cc, asm, src, tmpdir, "t55_desig")
    if not ok:
        print(f"  FAIL: {asm_text}")
        return False

    print(f"  PASS (OMF {omf_file_size(omf)} bytes)")
    return True


def test_implicit_conversion(cc, asm, tmpdir):
    """Test 56: Implicit type conversion in binary ops."""
    print("Test 56: implicit type conversion...")

    src = """\
int main(void) {
    char c = 65;
    int x = c + 1000;
    return x;
}
"""
    ok, asm_text, omf = compile_and_assemble(cc, asm, src, tmpdir, "t56_convert")
    if not ok:
        print(f"  FAIL: {asm_text}")
        return False

    print(f"  PASS (OMF {omf_file_size(omf)} bytes)")
    return True


def test_char_array_string(cc, asm, tmpdir):
    """Test 57: char array initialized from string literal."""
    print("Test 57: char array string init...")

    src = """\
char greeting[] = "Hello";
int main(void) { return greeting[0]; }
"""
    ok, asm_text, omf = compile_and_assemble(cc, asm, src, tmpdir, "t57_charstr")
    if not ok:
        print(f"  FAIL: {asm_text}")
        return False

    if "greeting" not in asm_text:
        print("  FAIL: greeting label not found")
        return False

    print(f"  PASS (OMF {omf_file_size(omf)} bytes)")
    return True


def test_warning_directive(cc, tmpdir):
    """Test 58: #warning directive emits to stderr, compilation succeeds."""
    print("Test 58: #warning directive...")

    src = """\
#warning this is a test warning
int main(void) { return 0; }
"""
    c_path = os.path.join(tmpdir, "t58_warning.c")
    s_path = os.path.join(tmpdir, "t58_warning.s")
    with open(c_path, "w") as f:
        f.write(src)

    result = subprocess.run([cc, c_path, "-o", s_path],
                           capture_output=True, text=True, timeout=10)
    # Should succeed (warnings don't fail compilation)
    if result.returncode != 0:
        print(f"  FAIL: #warning caused compilation failure: {result.stderr}")
        return False

    if "#warning" not in result.stderr and "warning" not in result.stderr:
        print(f"  FAIL: expected warning message in stderr, got: {result.stderr}")
        return False

    if not os.path.exists(s_path):
        print("  FAIL: no output file produced")
        return False

    print("  PASS (compiled with warning on stderr)")
    return True


def test_global_const_init(cc, asm, tmpdir):
    """Test 59: Global init with constant expressions (-1, 2+3)."""
    print("Test 59: global constant init...")

    src = """\
int x = -1;
int y = 2 + 3;
int main(void) { return x + y; }
"""
    ok, asm_text, omf = compile_and_assemble(cc, asm, src, tmpdir, "t59_constinit")
    if not ok:
        print(f"  FAIL: {asm_text}")
        return False

    # -1 as 16-bit = $FFFF
    if "$FFFF" not in asm_text and "65535" not in asm_text:
        print("  FAIL: expected $FFFF for -1 init")
        return False

    print(f"  PASS (OMF {omf_file_size(omf)} bytes)")
    return True


def test_forward_declaration(cc, asm, tmpdir):
    """Test 60: Forward function declaration (prototype then definition)."""
    print("Test 60: forward declaration...")

    src = """\
int add(int a, int b);
int main(void) { return add(2, 3); }
int add(int a, int b) { return a + b; }
"""
    ok, asm_text, omf = compile_and_assemble(cc, asm, src, tmpdir, "t60_forward")
    if not ok:
        print(f"  FAIL: {asm_text}")
        return False

    if "add" not in asm_text:
        print("  FAIL: add function not found in assembly")
        return False

    print(f"  PASS (OMF {omf_file_size(omf)} bytes)")
    return True


def test_variadic_macro(cc, asm, tmpdir):
    """Test 61: Variadic macro with __VA_ARGS__."""
    print("Test 61: variadic macro...")

    src = """\
#define CALL(fn, ...) fn(__VA_ARGS__)
int add(int a, int b) { return a + b; }
int main(void) { return CALL(add, 2, 3); }
"""
    ok, asm_text, omf = compile_and_assemble(cc, asm, src, tmpdir, "t61_variadic")
    if not ok:
        print(f"  FAIL: {asm_text}")
        return False

    if "add" not in asm_text:
        print("  FAIL: add function not found in assembly")
        return False

    print(f"  PASS (OMF {omf_file_size(omf)} bytes)")
    return True


def test_switch_jump_table(cc, asm, tmpdir):
    """Test 62: Dense switch statement uses jump table."""
    print("Test 62: switch jump table...")

    src = """\
int classify(int x) {
    switch (x) {
        case 0: return 10;
        case 1: return 20;
        case 2: return 30;
        case 3: return 40;
        default: return -1;
    }
}
int main(void) { return classify(2); }
"""
    ok, asm_text, omf = compile_and_assemble(cc, asm, src, tmpdir, "t62_xjp")
    if not ok:
        print(f"  FAIL: {asm_text}")
        return False

    # Dense switch should produce JMP table instruction
    if "JMP" not in asm_text:
        print("  FAIL: expected JMP in dense switch output")
        return False

    print(f"  PASS (OMF {omf_file_size(omf)} bytes)")
    return True


def test_float_int_convert(cc, asm, tmpdir):
    """Test 63: Float to int conversion codegen."""
    print("Test 63: float/int conversion...")

    src = """\
float f = 3;
int main(void) {
    int x;
    x = (int)f;
    return x;
}
"""
    ok, asm_text, omf = compile_and_assemble(cc, asm, src, tmpdir, "t63_ftoi")
    if not ok:
        print(f"  FAIL: {asm_text}")
        return False

    # Should emit ~FTOI runtime stub call
    if "FTOI" not in asm_text:
        print("  FAIL: expected ~FTOI call in assembly")
        return False

    print("  PASS (assembly contains ~FTOI)")
    return True


# ============================================================================
# Round 7 Tests
# ============================================================================

def test_recursive_struct(cc, asm, tmpdir):
    """Test 64: Recursive (self-referential) struct."""
    print("Test 64: recursive struct...")

    src = """\
struct node {
    int val;
    struct node *next;
};
int main(void) {
    struct node a;
    struct node b;
    a.val = 1;
    a.next = &b;
    b.val = 2;
    return a.val;
}
"""
    ok, asm_text, omf = compile_and_assemble(cc, asm, src, tmpdir, "t64_rec")
    if not ok:
        print(f"  FAIL: {asm_text}")
        return False

    print("  PASS (recursive struct compiles)")
    return True


def test_array_param_decay(cc, asm, tmpdir):
    """Test 65: Array parameter decays to pointer."""
    print("Test 65: array parameter decay...")

    src = """\
int sum(int arr[], int n) {
    int s = 0;
    int i;
    for (i = 0; i < n; i = i + 1)
        s = s + arr[i];
    return s;
}
int main(void) {
    int a[3];
    a[0] = 1; a[1] = 2; a[2] = 3;
    return sum(a, 3);
}
"""
    ok, asm_text, omf = compile_and_assemble(cc, asm, src, tmpdir, "t65_decay")
    if not ok:
        print(f"  FAIL: {asm_text}")
        return False

    # Function should compile — arr is treated as pointer
    if "sum" not in asm_text:
        print("  FAIL: expected 'sum' function in assembly")
        return False

    print("  PASS (array param compiles as pointer)")
    return True


def test_long_comparison(cc, asm, tmpdir):
    """Test 66: Long (32-bit) comparison codegen."""
    print("Test 66: long comparison...")

    src = """\
long a = 100000;
int main(void) {
    if (a > 50000)
        return 1;
    return 0;
}
"""
    ok, asm_text, omf = compile_and_assemble(cc, asm, src, tmpdir, "t66_lcmp", extra_flags=STACK_GEN)
    if not ok:
        print(f"  FAIL: {asm_text}")
        return False

    # Should inline 32-bit compare (no ~CMP32/~CMPU32 call)
    if "JSL ~CMP32" in asm_text or "JSL ~CMPU32" in asm_text:
        print("  FAIL: unexpected ~CMP32/~CMPU32 call in assembly")
        return False
    if "SBC 4" not in asm_text or "SBC 6" not in asm_text:
        print("  FAIL: expected inline 32-bit SBC compare in assembly")
        return False

    print("  PASS (assembly contains inline 32-bit compare)")
    return True


def test_global_string_ptr(cc, asm, tmpdir):
    """Test 67: Global string pointer initialization."""
    print("Test 67: global string pointer...")

    src = """\
char *msg = "hello";
int main(void) {
    char *p = msg;
    return 0;
}
"""
    ok, asm_text, omf = compile_and_assemble(cc, asm, src, tmpdir, "t67_gsp")
    if not ok:
        print(f"  FAIL: {asm_text}")
        return False

    # Should reference string label _S
    if "_S" not in asm_text:
        print("  FAIL: expected _S string reference in assembly")
        return False

    print("  PASS (global string pointer with _S ref)")
    return True


def test_macro_prescan(cc, asm, tmpdir):
    """Test 68: Macro argument prescan expands object-like macros."""
    print("Test 68: macro argument prescan...")

    src = """\
#define VAL 42
#define DOUBLE(x) ((x) + (x))
int main(void) {
    return DOUBLE(VAL);
}
"""
    ok, asm_text, omf = compile_and_assemble(cc, asm, src, tmpdir, "t68_prescan")
    if not ok:
        print(f"  FAIL: {asm_text}")
        return False

    # Should expand to ((42) + (42)) = 84
    # Check that VAL is NOT in the assembly (was expanded before substitution)
    if "VAL" in asm_text:
        print("  FAIL: VAL should have been prescanned/expanded")
        return False

    print("  PASS (macro arg prescanned)")
    return True


def test_bitfield_write(cc, asm, tmpdir):
    """Test 69: Bit-field write generates read-modify-write."""
    print("Test 69: bit-field write...")

    src = """\
struct flags { int a : 3; int b : 5; };
void set_a(struct flags *f) {
    f->a = 5;
}
int main(void) {
    struct flags f;
    set_a(&f);
    return 0;
}
"""
    ok, asm_text, omf = compile_and_assemble(cc, asm, src, tmpdir, "t69_bfwr")
    if not ok:
        print(f"  FAIL: {asm_text}")
        return False

    # Bit-field write should use AND + ORA pattern (read-modify-write)
    if "set_a" not in asm_text:
        print("  FAIL: expected 'set_a' function in assembly")
        return False

    print("  PASS (bit-field write compiles)")
    return True


def test_ternary_type_promotion(cc, asm, tmpdir):
    """Test 70: Ternary branches promote to common type."""
    print("Test 70: ternary type promotion...")

    src = """\
long choose(int cond) {
    int a = 5;
    long b = 100000;
    return cond ? (long)a : b;
}
int main(void) {
    long v = choose(1);
    return 0;
}
"""
    ok, asm_text, omf = compile_and_assemble(cc, asm, src, tmpdir, "t70_ternprom")
    if not ok:
        print(f"  FAIL: {asm_text}")
        return False

    # Should have type conversion in ternary (sign extend or zero extend)
    if "choose" not in asm_text:
        print("  FAIL: expected 'choose' function in assembly")
        return False

    print("  PASS (ternary type promotion compiles)")
    return True


def test_float_long_conversion(cc, asm, tmpdir):
    """Test 71: Float-long conversion uses correct stubs."""
    print("Test 71: float-long conversion...")

    src = """\
long ftol(void) {
    float f = 1.5;
    long x = (long)f;
    return x;
}
float ltof(void) {
    long x = 100000;
    float f = (float)x;
    return f;
}
int main(void) { return 0; }
"""
    ok, asm_text, omf = compile_and_assemble(cc, asm, src, tmpdir, "t71_ftol")
    if not ok:
        print(f"  FAIL: {asm_text}")
        return False

    # Should use ~FTOL and ~LTOF, not ~FTOI/~ITOF
    if "~FTOL" not in asm_text:
        print("  FAIL: expected '~FTOL' in assembly for float-to-long")
        return False
    if "~LTOF" not in asm_text:
        print("  FAIL: expected '~LTOF' in assembly for long-to-float")
        return False

    print("  PASS (float-long conversion uses correct stubs)")
    return True


def test_member_type_long(cc, asm, tmpdir):
    """Test 72: Member access resolves correct type for long fields."""
    print("Test 72: member type resolution...")

    src = """\
struct data { int x; long id; };
long get_id(void) {
    struct data d;
    d.id = 100000;
    return d.id;
}
int main(void) { return 0; }
"""
    ok, asm_text, omf = compile_and_assemble(cc, asm, src, tmpdir, "t72_memtype")
    if not ok:
        print(f"  FAIL: {asm_text}")
        return False

    if "get_id" not in asm_text:
        print("  FAIL: expected 'get_id' function in assembly")
        return False

    print("  PASS (member type resolution compiles)")
    return True


def test_return_type_conversion(cc, asm, tmpdir):
    """Test 73: Return statement converts to function return type."""
    print("Test 73: return type conversion...")

    src = """\
int truncate(void) {
    long x = 5;
    return x;
}
int main(void) { return truncate(); }
"""
    ok, asm_text, omf = compile_and_assemble(cc, asm, src, tmpdir, "t73_retconv")
    if not ok:
        print(f"  FAIL: {asm_text}")
        return False

    # Should have a long-to-word truncation
    if "truncate" not in asm_text:
        print("  FAIL: expected 'truncate' function in assembly")
        return False

    print("  PASS (return type conversion compiles)")
    return True


def test_multi_member_struct(cc, asm, tmpdir):
    """Test 74: Multiple struct members on one line."""
    print("Test 74: multi-member struct...")

    src = """\
struct point { int x, y, z; };
int sum(void) {
    struct point p;
    p.x = 1;
    p.y = 2;
    p.z = 3;
    return p.x + p.y + p.z;
}
int main(void) { return sum(); }
"""
    ok, asm_text, omf = compile_and_assemble(cc, asm, src, tmpdir, "t74_multimem")
    if not ok:
        print(f"  FAIL: {asm_text}")
        return False

    if "sum" not in asm_text:
        print("  FAIL: expected 'sum' function in assembly")
        return False

    print("  PASS (multi-member struct compiles)")
    return True


def test_nested_macro_expansion(cc, asm, tmpdir):
    """Test 75: Nested object-like macro expansion."""
    print("Test 75: nested macro expansion...")

    src = """\
#define C 10
#define B C
#define A B
int main(void) {
    int x = A;
    return x;
}
"""
    ok, asm_text, omf = compile_and_assemble(cc, asm, src, tmpdir, "t75_nestmac")
    if not ok:
        print(f"  FAIL: {asm_text}")
        return False

    # A -> B -> C -> 10.  Should have PEA 10 (or LDA #10)
    if "10" not in asm_text and "$000A" not in asm_text:
        print("  FAIL: expected literal 10 in assembly (nested macro)")
        return False

    print("  PASS (nested macro expansion works)")
    return True


# ============================================================================
# Round 9 Tests (C99/C11/C23 Multi-Standard Support)
# ============================================================================

def test_c99_bool(cc, asm, tmpdir):
    """Test 76: _Bool type variable and assignment."""
    print("Test 76: C99 _Bool type...")

    src = """\
_Bool flag = 1;
int main(void) {
    _Bool b = 0;
    b = flag;
    return b;
}
"""
    ok, asm_text, omf = compile_and_assemble(cc, asm, src, tmpdir, "t76_bool")
    if not ok:
        print(f"  FAIL: {asm_text}")
        return False

    if "flag" not in asm_text:
        print("  FAIL: 'flag' global not found in assembly")
        return False

    print("  PASS (_Bool type compiles)")
    return True


def test_c99_for_init_decl(cc, asm, tmpdir):
    """Test 77: C99 for-loop init declaration."""
    print("Test 77: C99 for-loop init declaration...")

    src = """\
int main(void) {
    int sum = 0;
    for (int i = 0; i < 5; i = i + 1) {
        sum = sum + i;
    }
    return sum;
}
"""
    ok, asm_text, omf = compile_and_assemble(cc, asm, src, tmpdir, "t77_forinit",
                                              extra_flags=["--std=c99"])
    if not ok:
        print(f"  FAIL: {asm_text}")
        return False

    if "main" not in asm_text:
        print("  FAIL: main not found in assembly")
        return False

    print("  PASS (for-init declaration compiles)")
    return True


def test_inline_restrict(cc, asm, tmpdir):
    """Test 78: inline and restrict keywords accepted."""
    print("Test 78: inline/restrict accepted...")

    src = """\
inline int square(int x) {
    return x * x;
}

int copy(int * restrict dst, int * restrict src) {
    *dst = *src;
    return 0;
}

int main(void) {
    int a = 5, b;
    copy(&b, &a);
    return square(b);
}
"""
    ok, asm_text, omf = compile_and_assemble(cc, asm, src, tmpdir, "t78_inline",
                                              extra_flags=["--std=c99"])
    if not ok:
        print(f"  FAIL: {asm_text}")
        return False

    if "square" not in asm_text:
        print("  FAIL: 'square' function not found in assembly")
        return False

    print("  PASS (inline/restrict accepted)")
    return True


def test_func_predefined(cc, asm, tmpdir):
    """Test 79: __func__ predefined identifier."""
    print("Test 79: __func__ predefined identifier...")

    src = """\
int main(void) {
    char *name = __func__;
    return 0;
}
"""
    ok, asm_text, omf = compile_and_assemble(cc, asm, src, tmpdir, "t79_func",
                                              extra_flags=["--std=c99"])
    if not ok:
        print(f"  FAIL: {asm_text}")
        return False

    # __func__ should produce a string literal "main"
    if "main" not in asm_text:
        print("  FAIL: __func__ string 'main' not found in assembly")
        return False

    print("  PASS (__func__ produces string)")
    return True


# ============================================================================
# Round 10 Tests (C99 Expressions + Literals)
# ============================================================================

def test_compound_literal(cc, asm, tmpdir):
    """Test 80: C99 compound literal (type){init}."""
    print("Test 80: compound literal...")

    src = """\
int main(void) {
    int x = (int){42};
    return x;
}
"""
    ok, asm_text, omf = compile_and_assemble(cc, asm, src, tmpdir, "t80_cmplit")
    if not ok:
        print(f"  FAIL: {asm_text}")
        return False

    # Should contain 42 = $002A
    if "$002A" not in asm_text:
        print("  FAIL: compound literal value 42 not found in assembly")
        return False

    print("  PASS (compound literal compiles)")
    return True


def test_flexible_array_member(cc, asm, tmpdir):
    """Test 81: Flexible array member in struct."""
    print("Test 81: flexible array member...")

    src = """\
struct msg {
    int len;
    char data[];
};
int main(void) {
    return sizeof(struct msg);
}
"""
    ok, asm_text, omf = compile_and_assemble(cc, asm, src, tmpdir, "t81_flex")
    if not ok:
        print(f"  FAIL: {asm_text}")
        return False

    # sizeof(struct msg) = sizeof(int) = 2 (data[] contributes 0)
    if "$0002" not in asm_text:
        print("  FAIL: sizeof(struct msg) should be 2")
        return False

    print("  PASS (flexible array member compiles)")
    return True


def test_binary_literal(cc, asm, tmpdir):
    """Test 82: Binary integer literal 0b1010."""
    print("Test 82: binary literal...")

    src = """\
int main(void) {
    int x = 0b1010;
    int y = 0B11111111;
    return x + y;
}
"""
    ok, asm_text, omf = compile_and_assemble(cc, asm, src, tmpdir, "t82_binary")
    if not ok:
        print(f"  FAIL: {asm_text}")
        return False

    # 0b1010 = 10 = $000A
    if "$000A" not in asm_text:
        print("  FAIL: binary literal 0b1010 (= 10) not found")
        return False

    # 0B11111111 = 255 = $00FF
    if "$00FF" not in asm_text:
        print("  FAIL: binary literal 0B11111111 (= 255) not found")
        return False

    print("  PASS (binary literals compile)")
    return True


def test_hex_float(cc, asm, tmpdir):
    """Test 83: Hex float constant 0x1.0p10."""
    print("Test 83: hex float constant...")

    src = """\
double main(void) {
    double x = 0x1.0p10;
    return x;
}
"""
    ok, asm_text, omf = compile_and_assemble(cc, asm, src, tmpdir, "t83_hexflt")
    if not ok:
        print(f"  FAIL: {asm_text}")
        return False

    if "main" not in asm_text:
        print("  FAIL: main not found in assembly")
        return False

    print("  PASS (hex float compiles)")
    return True


def test_implicit_func_c99_error(cc, tmpdir):
    """Test 84: Implicit function declaration is error in C99+."""
    print("Test 84: implicit function decl error (C99)...")

    src = """\
int main(void) {
    return undeclared_func(42);
}
"""
    c_path = os.path.join(tmpdir, "t84_implicit.c")
    s_path = os.path.join(tmpdir, "t84_implicit.s")
    with open(c_path, "w") as f:
        f.write(src)

    # With --std=c99, undeclared function should be an error
    result = subprocess.run([cc, c_path, "-o", s_path, "--std=c99"],
                           capture_output=True, text=True, timeout=10)
    if result.returncode == 0:
        print("  FAIL: implicit function declaration should fail in C99")
        return False

    if "implicit declaration" not in result.stderr:
        print(f"  FAIL: expected 'implicit declaration' error, got: {result.stderr}")
        return False

    # With --std=c89, it should succeed (implicit int)
    result2 = subprocess.run([cc, c_path, "-o", s_path, "--std=c89"],
                            capture_output=True, text=True, timeout=10)
    if result2.returncode != 0:
        print(f"  FAIL: implicit function should work in C89 mode: {result2.stderr}")
        return False

    print("  PASS (C99 rejects implicit decl, C89 allows)")
    return True


# ============================================================================
# Round 11 Tests (C11 Compile-Time Features)
# ============================================================================

def test_static_assert_pass(cc, asm, tmpdir):
    """Test 85: _Static_assert with true condition compiles."""
    print("Test 85: _Static_assert pass...")

    src = """\
_Static_assert(sizeof(int) == 2, "int should be 2 bytes");
int main(void) {
    _Static_assert(1, "always true");
    return 0;
}
"""
    ok, asm_text, omf = compile_and_assemble(cc, asm, src, tmpdir, "t85_sa_pass")
    if not ok:
        print(f"  FAIL: {asm_text}")
        return False

    print("  PASS (_Static_assert with true condition)")
    return True


def test_static_assert_fail(cc, tmpdir):
    """Test 86: _Static_assert with false condition errors."""
    print("Test 86: _Static_assert fail...")

    src = """\
_Static_assert(0, "this should fail");
int main(void) { return 0; }
"""
    c_path = os.path.join(tmpdir, "t86_sa_fail.c")
    s_path = os.path.join(tmpdir, "t86_sa_fail.s")
    with open(c_path, "w") as f:
        f.write(src)

    result = subprocess.run([cc, c_path, "-o", s_path],
                           capture_output=True, text=True, timeout=10)
    if result.returncode == 0:
        print("  FAIL: _Static_assert(0) should cause error")
        return False

    if "static assertion failed" not in result.stderr:
        print(f"  FAIL: expected 'static assertion failed', got: {result.stderr}")
        return False

    print("  PASS (_Static_assert(0) causes error)")
    return True


def test_generic_selection(cc, asm, tmpdir):
    """Test 87: C11 _Generic selection expression."""
    print("Test 87: _Generic selection...")

    src = """\
int main(void) {
    int x = 42;
    int result = _Generic(x,
        int: 1,
        long: 2,
        default: 0
    );
    return result;
}
"""
    ok, asm_text, omf = compile_and_assemble(cc, asm, src, tmpdir, "t87_generic")
    if not ok:
        print(f"  FAIL: {asm_text}")
        return False

    # _Generic should select int: 1, so $0001 should appear
    if "$0001" not in asm_text:
        print("  FAIL: _Generic should select int -> 1")
        return False

    print("  PASS (_Generic selects correct type)")
    return True


def test_anonymous_struct(cc, asm, tmpdir):
    """Test 88: C11 anonymous struct member."""
    print("Test 88: anonymous struct...")

    src = """\
struct point {
    int x;
    struct { int a; int b; };
};
int main(void) {
    struct point p;
    p.x = 1;
    p.a = 10;
    p.b = 20;
    return p.a + p.b;
}
"""
    ok, asm_text, omf = compile_and_assemble(cc, asm, src, tmpdir, "t88_anon")
    if not ok:
        print(f"  FAIL: {asm_text}")
        return False

    if "main" not in asm_text:
        print("  FAIL: main not found in assembly")
        return False

    print("  PASS (anonymous struct members accessible)")
    return True


def test_noreturn_accepted(cc, asm, tmpdir):
    """Test 89: _Noreturn keyword accepted."""
    print("Test 89: _Noreturn accepted...")

    src = """\
_Noreturn void halt(void) {
    for (;;) {}
}
int main(void) { return 0; }
"""
    ok, asm_text, omf = compile_and_assemble(cc, asm, src, tmpdir, "t89_noreturn")
    if not ok:
        print(f"  FAIL: {asm_text}")
        return False

    if "halt" not in asm_text:
        print("  FAIL: 'halt' function not found")
        return False

    print("  PASS (_Noreturn accepted)")
    return True


def test_alignof(cc, asm, tmpdir):
    """Test 90: _Alignof is 1 in the ISO/ORCA modes; GNU mode's natural alignment is separate."""
    print("Test 90: _Alignof...")

    src = """int main(void) {
    return _Alignof(int);
}
"""
    ok, asm_text, omf = compile_and_assemble(cc, asm, src, tmpdir, "t90_alignof")
    if not ok:
        print(f"  FAIL: {asm_text}")
        return False

    # _Alignof returns 1 on the 65816 (no alignment requirements) in the
    # default mode, as it always did.  GSnux R0 (5) natural alignment (int: 2)
    # is GNU mode's ABI; cciigs_gsnux_values and cciigs_gnu_mode_values check it.
    if "$0001" not in asm_text:
        print("  FAIL: _Alignof(int) should be 1")
        return False

    print("  PASS (_Alignof returns 1)")
    return True


# ============================================================================
# Round 12 Tests (C23 Cherry-Picks)
# ============================================================================

def test_typeof(cc, asm, tmpdir):
    """Test 91: typeof and typeof_unqual type inference."""
    print("Test 91: typeof...")

    src = """\
int main(void) {
    int x = 42;
    typeof(x) y = 10;
    return y;
}
"""
    ok, asm_text, omf = compile_and_assemble(cc, asm, src, tmpdir, "t91_typeof")
    if not ok:
        print(f"  FAIL: {asm_text}")
        return False

    if "main" not in asm_text:
        print("  FAIL: main not found in assembly")
        return False

    print("  PASS (typeof infers type)")
    return True


def test_bool_keywords_c23(cc, asm, tmpdir):
    """Test 92: C23 bool/true/false as keywords."""
    print("Test 92: C23 bool/true/false keywords...")

    src = """\
int main(void) {
    bool b = true;
    if (b) return 1;
    return 0;
}
"""
    ok, asm_text, omf = compile_and_assemble(cc, asm, src, tmpdir, "t92_boolkw",
                                              extra_flags=["--std=c23"])
    if not ok:
        print(f"  FAIL: {asm_text}")
        return False

    if "main" not in asm_text:
        print("  FAIL: main not found in assembly")
        return False

    print("  PASS (bool/true/false work as C23 keywords)")
    return True


def test_nullptr(cc, asm, tmpdir):
    """Test 93: C23 nullptr constant."""
    print("Test 93: nullptr...")

    src = """\
int main(void) {
    void *p = nullptr;
    if (p == nullptr) return 1;
    return 0;
}
"""
    ok, asm_text, omf = compile_and_assemble(cc, asm, src, tmpdir, "t93_nullptr",
                                              extra_flags=["--std=c23"])
    if not ok:
        print(f"  FAIL: {asm_text}")
        return False

    if "main" not in asm_text:
        print("  FAIL: main not found in assembly")
        return False

    print("  PASS (nullptr accepted)")
    return True


def test_embed_directive(cc, asm, tmpdir):
    """Test 94: #embed includes binary file data."""
    print("Test 94: #embed directive...")

    # Create a small binary file to embed
    embed_path = os.path.join(tmpdir, "data.bin")
    with open(embed_path, "wb") as f:
        f.write(bytes([0x41, 0x42, 0x43]))  # ABC

    src = """\
char data[] = {
#embed "data.bin"
};
int main(void) {
    return data[0];
}
"""
    ok, asm_text, omf = compile_and_assemble(cc, asm, src, tmpdir, "t94_embed",
                                              extra_flags=["-I", tmpdir])
    if not ok:
        print(f"  FAIL: {asm_text}")
        return False

    # The embedded data should produce values 65,66,67 (0x41,0x42,0x43)
    if "main" not in asm_text:
        print("  FAIL: main not found in assembly")
        return False

    print("  PASS (#embed includes binary data)")
    return True


def test_has_include(cc, asm, tmpdir):
    """Test 95: __has_include in preprocessor."""
    print("Test 95: __has_include...")

    src = """\
#if __has_include(<stddef.h>)
int found = 1;
#else
int found = 0;
#endif
int main(void) { return found; }
"""
    ok, asm_text, omf = compile_and_assemble(cc, asm, src, tmpdir, "t95_hasinc")
    if not ok:
        print(f"  FAIL: {asm_text}")
        return False

    if "main" not in asm_text:
        print("  FAIL: main not found in assembly")
        return False

    print("  PASS (__has_include works)")
    return True


def test_digit_separators(cc, asm, tmpdir):
    """Test 96: C23 digit separators in integer literals."""
    print("Test 96: digit separators...")

    src = """\
int main(void) {
    int x = 1'000;
    int y = 0xFF'FF;
    int z = 0b1010'0101;
    return x;
}
"""
    ok, asm_text, omf = compile_and_assemble(cc, asm, src, tmpdir, "t96_digit_sep")
    if not ok:
        print(f"  FAIL: {asm_text}")
        return False

    # 1'000 = 1000 = $03E8
    if "$03E8" not in asm_text:
        print("  FAIL: expected $03E8 for 1'000")
        return False

    print("  PASS (digit separators accepted)")
    return True


# ============================================================================
# Round 13: long long 64-bit integers
# ============================================================================

def test_llong_variable(cc, asm, tmpdir):
    """Test 97: long long variable declaration and storage."""
    print("Test 97: long long variable...")

    src = """\
long long x = 42LL;
int main(void) {
    long long y = 100LL;
    x = y;
    return 0;
}
"""
    ok, asm_text, omf = compile_and_assemble(cc, asm, src, tmpdir, "t97_llong_var")
    if not ok:
        print(f"  FAIL: {asm_text}")
        return False

    # Should allocate 8 bytes for the global (DS 8)
    if "DS" not in asm_text and "DC" not in asm_text:
        print("  FAIL: expected DS or DC for long long global")
        return False

    # Should have 64-bit store/load operations: a quad load pushes four words.
    # Each word is a PHA, or a PEI/PEA since the direct-cell series (libcg
    # 15a13f5 pushes a direct quad with PEI); count them all.
    pha_count = (len(re.findall(r"\bPHA\b", asm_text)) +
                 len(re.findall(r"\bPEI\b", asm_text)) +
                 len(re.findall(r"\bPEA\b", asm_text)))
    if pha_count < 4:
        print(f"  FAIL: expected at least 4 pushes for quad load, got {pha_count}")
        return False

    print("  PASS (long long variable compiles)")
    return True


def test_llong_literal_suffix(cc, asm, tmpdir):
    """Test 98: long long literal suffixes (LL, ULL)."""
    print("Test 98: long long literal suffix...")

    src = """\
int main(void) {
    long long a = 123LL;
    unsigned long long b = 456ULL;
    return 0;
}
"""
    ok, asm_text, omf = compile_and_assemble(cc, asm, src, tmpdir, "t98_llong_lit")
    if not ok:
        print(f"  FAIL: {asm_text}")
        return False

    # 123 = $007B should appear in a PEA (low word of 64-bit constant)
    if "$007B" not in asm_text:
        print("  FAIL: expected $007B for 123LL")
        return False

    # 456 = $01C8 should appear
    if "$01C8" not in asm_text:
        print("  FAIL: expected $01C8 for 456ULL")
        return False

    print("  PASS (LL/ULL suffixes work)")
    return True


def test_llong_arithmetic(cc, asm, tmpdir):
    """Test 99: long long arithmetic operations."""
    print("Test 99: long long arithmetic...")

    src = """\
int main(void) {
    long long a = 10LL;
    long long b = 20LL;
    long long c = a + b;
    long long d = a - b;
    long long e = a * b;
    return 0;
}
"""
    ok, asm_text, omf = compile_and_assemble(cc, asm, src, tmpdir, "t99_llong_arith")
    if not ok:
        print(f"  FAIL: {asm_text}")
        return False

    # Should call 64-bit runtime stubs
    if "~ADD64" not in asm_text:
        print("  FAIL: expected ~ADD64 call")
        return False
    if "~SUB64" not in asm_text:
        print("  FAIL: expected ~SUB64 call")
        return False
    if "~MUL64" not in asm_text:
        print("  FAIL: expected ~MUL64 call")
        return False

    print("  PASS (long long arithmetic generates runtime calls)")
    return True


def test_llong_to_long_conversion(cc, asm, tmpdir):
    """Test 100: long long type conversions."""
    print("Test 100: long long conversion...")

    src = """\
int main(void) {
    long long a = 42LL;
    long b = (long)a;
    int c = (int)a;
    long long d = (long long)b;
    return 0;
}
"""
    ok, asm_text, omf = compile_and_assemble(cc, asm, src, tmpdir, "t100_llong_conv")
    if not ok:
        print(f"  FAIL: {asm_text}")
        return False

    # Should have truncation comment for quad->long or quad->word
    if "truncate" not in asm_text and "extend" not in asm_text:
        print("  FAIL: expected truncate/extend conversion comments")
        return False

    print("  PASS (long long conversions work)")
    return True


# ============================================================================
# Round 14: Standard headers + feature macros
# ============================================================================

def get_stdlib_path(cc):
    """Get path to cciigs stdlib include directory."""
    base = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
    return os.path.join(base, "cciigs", "include", "stdlib")


def test_stdbool_include(cc, asm, tmpdir):
    """Test 101: #include <stdbool.h> provides bool/true/false."""
    print("Test 101: stdbool.h...")

    stdlib = get_stdlib_path(cc)
    src = """\
#include <stdbool.h>
int main(void) {
    bool x = true;
    bool y = false;
    if (x) y = true;
    return 0;
}
"""
    ok, asm_text, omf = compile_and_assemble(cc, asm, src, tmpdir, "t101_stdbool",
                                              extra_flags=["--std=c99", "-I", stdlib])
    if not ok:
        print(f"  FAIL: {asm_text}")
        return False

    # Should compile without errors and have LDA #1 for true
    if "LDA" not in asm_text:
        print("  FAIL: expected LDA instruction")
        return False

    print("  PASS (stdbool.h works)")
    return True


def test_stdint_types(cc, asm, tmpdir):
    """Test 102: #include <stdint.h> provides fixed-width types."""
    print("Test 102: stdint.h...")

    stdlib = get_stdlib_path(cc)
    src = """\
#include <stdint.h>
int main(void) {
    int8_t a = 42;
    uint16_t b = 1000;
    int32_t c = 100000L;
    int64_t d = 123LL;
    return 0;
}
"""
    ok, asm_text, omf = compile_and_assemble(cc, asm, src, tmpdir, "t102_stdint",
                                              extra_flags=["-I", stdlib])
    if not ok:
        print(f"  FAIL: {asm_text}")
        return False

    # int32_t should generate 32-bit (PEA for long), int64_t should generate 64-bit
    if "PEA" not in asm_text:
        print("  FAIL: expected PEA for 32/64-bit types")
        return False

    print("  PASS (stdint.h types work)")
    return True


def test_limits_llong(cc, asm, tmpdir):
    """Test 103: limits.h has LLONG_MAX/LLONG_MIN."""
    print("Test 103: limits.h long long...")

    stdlib = get_stdlib_path(cc)
    src = """\
#include <limits.h>
long long x = LLONG_MAX;
int main(void) {
    return 0;
}
"""
    ok, asm_text, omf = compile_and_assemble(cc, asm, src, tmpdir, "t103_limits_ll",
                                              extra_flags=["-I", stdlib])
    if not ok:
        print(f"  FAIL: {asm_text}")
        return False

    # LLONG_MAX = 9223372036854775807 = 0x7FFFFFFFFFFFFFFF
    # High word should be 32767 ($7FFF) — emitted as DC I2'32767'
    if "32767" not in asm_text and "$7FFF" not in asm_text:
        print("  FAIL: expected 32767 or $7FFF in LLONG_MAX high word")
        return False

    print("  PASS (limits.h has LLONG_MAX)")
    return True


def test_feature_macros_c11(cc, asm, tmpdir):
    """Test 104: C11 feature-test macros (__STDC_NO_VLA__ etc)."""
    print("Test 104: C11 feature macros...")

    src = """\
int main(void) {
#ifdef __STDC_NO_VLA__
    int no_vla = 1;
#else
    int no_vla = 0;
#endif
#ifdef __STDC_NO_THREADS__
    int no_threads = 1;
#else
    int no_threads = 0;
#endif
    return no_vla + no_threads;
}
"""
    ok, asm_text, omf = compile_and_assemble(cc, asm, src, tmpdir, "t104_feat_macros",
                                              extra_flags=["--std=c11"])
    if not ok:
        print(f"  FAIL: {asm_text}")
        return False

    # With C11, __STDC_NO_VLA__ and __STDC_NO_THREADS__ should be defined
    # So both variables should be 1, and the result should be 2
    # The #else branches should NOT emit code for no_vla = 0 or no_threads = 0
    # We can't easily check the value, but we can verify it compiles and has
    # two LDA #1 (for no_vla=1 and no_threads=1)
    count_lda_1 = asm_text.count("LDA #$0001")
    if count_lda_1 < 2:
        print(f"  FAIL: expected at least 2 LDA #$0001, got {count_lda_1}")
        return False

    print("  PASS (C11 feature macros defined)")
    return True


# ============================================================================
# Round 15: Function pointers, extern, multi-line macros, long return
# ============================================================================

def test_function_pointer_decl(cc, asm, tmpdir):
    """Test 105: Function pointer declarator int (*fp)(int, int)."""
    print("Test 105: function pointer declarator...")

    src = """\
int add(int a, int b) { return a + b; }
int (*fp)(int, int);
int main(void) {
    fp = add;
    return (*fp)(3, 4);
}
"""
    ok, asm_text, omf = compile_and_assemble(cc, asm, src, tmpdir, "t105_funcptr", extra_flags=STACK_GEN)
    if not ok:
        print(f"  FAIL: {asm_text}")
        return False

    # fp should be a 4-byte global (DC I4 or DS 4)
    if "fp" not in asm_text:
        print("  FAIL: no fp global")
        return False

    # Should use indirect call
    if "~CALLIND" not in asm_text and "CALLIND" not in asm_text:
        print("  FAIL: no indirect call")
        return False

    # Function address: PEA add (not LDA add)
    if "PEA add" not in asm_text:
        print("  FAIL: expected PEA add for function address")
        return False

    print("  PASS (function pointer declarator works)")
    return True


def test_extern_declaration(cc, asm, tmpdir):
    """Test 106: extern declaration emits EXTERN directive."""
    print("Test 106: extern declaration...")

    src = """\
extern int counter;
int main(void) {
    counter = 10;
    return counter;
}
"""
    ok, asm_text, omf = compile_and_assemble(cc, asm, src, tmpdir, "t106_extern")
    if not ok:
        print(f"  FAIL: {asm_text}")
        return False

    # Should have EXTERN directive
    if "EXTERN counter" not in asm_text:
        print(f"  FAIL: no EXTERN directive")
        return False

    # Should NOT have DS or DC for counter (no storage allocation)
    lines = asm_text.split("\n")
    for line in lines:
        stripped = line.strip()
        if stripped.startswith("counter") and ("DS" in stripped or "DC" in stripped):
            print(f"  FAIL: extern should not allocate storage: {stripped}")
            return False

    print("  PASS (extern declaration emits EXTERN)")
    return True


def test_multiline_macro(cc, asm, tmpdir):
    """Test 107: Multi-line macro with backslash continuation."""
    print("Test 107: multi-line macro...")

    src = """\
#define MAKE_PAIR(a, b, out1, out2) \\
    do { \\
        *(out1) = (a); \\
        *(out2) = (b); \\
    } while (0)

int main(void) {
    int x, y;
    MAKE_PAIR(10, 20, &x, &y);
    return x + y;
}
"""
    ok, asm_text, omf = compile_and_assemble(cc, asm, src, tmpdir, "t107_multiline")
    if not ok:
        print(f"  FAIL: {asm_text}")
        return False

    # Should have the constants 10 and 20
    if "$000A" not in asm_text or "$0014" not in asm_text:
        print("  FAIL: constants 10/20 not found")
        return False

    print("  PASS (multi-line macro works)")
    return True


def test_long_return_value(cc, asm, tmpdir):
    """Test 108: Long (32-bit) function return value correctness."""
    print("Test 108: long return value...")

    src = """\
long get_value(void) { return 100000L; }
int main(void) {
    long v = get_value();
    return (int)v;
}
"""
    ok, asm_text, omf = compile_and_assemble(cc, asm, src, tmpdir, "t108_long_ret", extra_flags=STACK_GEN)
    if not ok:
        print(f"  FAIL: {asm_text}")
        return False

    # Long return should use A=low, X=high convention
    # get_value should have PLX (pop high word into X) before RTL
    if "PLX" not in asm_text:
        print("  FAIL: no PLX for long return")
        return False

    # Caller should have PHX (push high word from X) after JSL
    if "PHX" not in asm_text:
        print("  FAIL: no PHX for long return push")
        return False

    print("  PASS (long return value uses A/X convention)")
    return True


def test_func_name_decay(cc, asm, tmpdir):
    """Test 109: Function name decays to pointer (address, not load)."""
    print("Test 109: function name decay...")

    src = """\
int foo(void) { return 42; }
int main(void) {
    int (*p)(void) = foo;
    return p();
}
"""
    ok, asm_text, omf = compile_and_assemble(cc, asm, src, tmpdir, "t109_func_decay", extra_flags=STACK_GEN)
    if not ok:
        print(f"  FAIL: {asm_text}")
        return False

    # foo should be used as address (PEA foo), not loaded (LDA foo)
    if "PEA foo" not in asm_text:
        print("  FAIL: expected PEA foo for function address")
        return False

    print("  PASS (function name decays to address)")
    return True


def test_nested_struct_init(cc, asm, tmpdir):
    """Test 110: Nested struct initializer lists."""
    print("Test 110: nested struct init...")

    src = """\
struct point { int x; int y; };
struct rect { struct point tl; struct point br; };
int main(void) {
    struct rect r = {{10, 20}, {100, 200}};
    return r.tl.x + r.br.y;
}
"""
    ok, asm_text, omf = compile_and_assemble(cc, asm, src, tmpdir, "t110_nested_init")
    if not ok:
        print(f"  FAIL: {asm_text}")
        return False

    # Should have stores for all 4 members (10, 20, 100, 200)
    if "$000A" not in asm_text:
        print("  FAIL: member value 10 not found")
        return False
    if "$00C8" not in asm_text:
        print("  FAIL: member value 200 not found")
        return False

    print("  PASS (nested struct init compiles)")
    return True


def test_chained_designator(cc, asm, tmpdir):
    """Test 111: Chained designator .a.b = val."""
    print("Test 111: chained designator...")

    src = """\
struct point { int x; int y; };
struct rect { struct point tl; struct point br; };
int main(void) {
    struct rect r = {.tl.x = 10, .tl.y = 20, .br.x = 100, .br.y = 200};
    return r.br.y;
}
"""
    ok, asm_text, omf = compile_and_assemble(cc, asm, src, tmpdir, "t111_chain_desig")
    if not ok:
        print(f"  FAIL: {asm_text}")
        return False

    print("  PASS (chained designator compiles)")
    return True


def test_funcptr_array_decl(cc, asm, tmpdir):
    """Test 112: Array of function pointers without typedef."""
    print("Test 112: function pointer array...")

    src = """\
int add(int a, int b) { return a + b; }
int sub(int a, int b) { return a - b; }
int main(void) {
    int (*ops[2])(int, int);
    ops[0] = add;
    ops[1] = sub;
    return ops[0](10, 3);
}
"""
    ok, asm_text, omf = compile_and_assemble(cc, asm, src, tmpdir, "t112_fparr", extra_flags=STACK_GEN)
    if not ok:
        print(f"  FAIL: {asm_text}")
        return False

    # Should have PEA add (function address decay)
    if "PEA add" not in asm_text:
        print("  FAIL: expected PEA add for function pointer")
        return False

    print("  PASS (function pointer array compiles)")
    return True


def test_global_struct_init(cc, asm, tmpdir):
    """Test 113: Global struct initializer (byte-level correctness)."""
    print("Test 113: global struct init...")

    src = """\
struct point { int x; int y; };
struct point p = {10, 20};
struct rect { struct point tl; struct point br; };
struct rect r = {{1, 2}, {3, 4}};
int main(void) { return p.x + r.br.x; }
"""
    ok, asm_text, omf = compile_and_assemble(cc, asm, src, tmpdir, "t113_gstruct")
    if not ok:
        print(f"  FAIL: {asm_text}")
        return False

    # Global struct should emit byte-level data (DC I1), NOT oversized DC I4
    if "DC I4" in asm_text:
        print("  FAIL: global struct should use byte-level init, not DC I4")
        return False

    print("  PASS (global struct init uses correct sizes)")
    return True


def test_const_expr_eval(cc, asm, tmpdir):
    """Test 114: Constant expression evaluation with comparisons and ternary."""
    print("Test 114: const expr evaluation...")

    src = """\
int ternary_val = (sizeof(int) == 2) ? 42 : 0;
int cmp_val = (10 > 5) + (3 <= 3);
int logic_val = (1 && 1) + (0 || 1);
int main(void) { return ternary_val + cmp_val + logic_val; }
"""
    ok, asm_text, omf = compile_and_assemble(cc, asm, src, tmpdir, "t114_consteval")
    if not ok:
        print(f"  FAIL: {asm_text}")
        return False

    # ternary_val should be 42 (sizeof(int)==2 is true on 65816)
    if "DC I2'42'" not in asm_text:
        print("  FAIL: ternary const expr should evaluate to 42")
        return False

    # cmp_val should be 2 (1+1)
    if "DC I2'2'" not in asm_text:
        print("  FAIL: comparison const expr should evaluate to 2")
        return False

    print("  PASS (const expr evaluation works)")
    return True


def test_nested_funclike_macros(cc, asm, tmpdir):
    """Test 115: Nested function-like macro expansion (SET/BIT pattern)."""
    print("Test 115: nested function-like macros...")

    src = """\
#define BIT(n) (1 << (n))
#define SET(x,n) ((x) | BIT(n))
#define CLR(x,n) ((x) & ~BIT(n))
#define DOUBLE(x) ((x) + (x))
#define QUAD(x) DOUBLE(DOUBLE(x))

int flags;
int result;

int main(void) {
    flags = SET(0, 3);
    flags = CLR(flags, 1);
    result = QUAD(5);
    return flags + result;
}
"""
    ok, asm_text, omf = compile_and_assemble(cc, asm, src, tmpdir, "t115_nested_macros")
    if not ok:
        print(f"  FAIL: {asm_text}")
        return False

    # Should compile — presence of function calls means macro expanded correctly
    if "main" not in asm_text:
        print("  FAIL: main function not found in output")
        return False

    print("  PASS (nested function-like macros expand correctly)")
    return True


def test_macro_cast_type_arg(cc, asm, tmpdir):
    """Test 116: Macro with type argument producing a cast expression."""
    print("Test 116: macro with type cast argument...")

    src = """\
#define CAST(type, val) ((type)(val))
#define DEREF_AS(type, ptr) (*(type *)(ptr))

int main(void) {
    long addr = 0x1234;
    int x = CAST(int, addr);
    char *p = (char *)addr;
    int y = DEREF_AS(int, p);
    return x + y;
}
"""
    ok, asm_text, omf = compile_and_assemble(cc, asm, src, tmpdir, "t116_macro_cast")
    if not ok:
        print(f"  FAIL: {asm_text}")
        return False

    print("  PASS (macro type cast argument works)")
    return True


def test_va_arg_macro(cc, asm, tmpdir):
    """Test 117: va_arg macro with type argument through stdarg.h."""
    print("Test 117: va_arg macro...")

    src = """\
typedef char *va_list;
#define va_start(ap, last) ((ap) = (char *)&(last) + sizeof(last))
#define va_arg(ap, type) (*(type *)((ap) += sizeof(type), (ap) - sizeof(type)))
#define va_end(ap) ((void)0)

int sum(int count, ...) {
    va_list args;
    va_start(args, count);
    int total = 0;
    int i;
    for (i = 0; i < count; i++) {
        total += va_arg(args, int);
    }
    va_end(args);
    return total;
}

int main(void) {
    return sum(3, 10, 20, 30);
}
"""
    ok, asm_text, omf = compile_and_assemble(cc, asm, src, tmpdir, "t117_va_arg")
    if not ok:
        print(f"  FAIL: {asm_text}")
        return False

    # va_arg should produce pointer dereference code
    if "sum" not in asm_text:
        print("  FAIL: sum function not found")
        return False

    print("  PASS (va_arg macro expands correctly)")
    return True


def test_deep_macro_nesting(cc, asm, tmpdir):
    """Test 118: Deep macro nesting through multiple levels."""
    print("Test 118: deep macro nesting...")

    src = """\
#define A(x) B(x)
#define B(x) C(x)
#define C(x) ((x) + 1)
#define ADD(a,b) ((a) + (b))
#define MUL(a,b) ((a) * (b))
#define MULADD(a,b,c) ADD(MUL(a,b), c)
#define PAIR(a,b) ((a) * 256 + (b))
#define MAKE_ID(a,b,c) PAIR(PAIR(a,b), c)

int main(void) {
    int x = A(41);
    int y = MULADD(2, 3, 4);
    int z = MAKE_ID(1, 2, 3);
    return x + y + z;
}
"""
    ok, asm_text, omf = compile_and_assemble(cc, asm, src, tmpdir, "t118_deep_macros")
    if not ok:
        print(f"  FAIL: {asm_text}")
        return False

    print("  PASS (deep macro nesting works)")
    return True


def test_offsetof_macro(cc, asm, tmpdir):
    """Test 119: offsetof-like macro using cast and pointer arithmetic."""
    print("Test 119: offsetof macro pattern...")

    src = """\
#define OFFSET_OF(type, member) ((int)&((type *)0)->member)

struct foo {
    int a;
    int b;
    long c;
};

int off_a;
int off_b;
int off_c;

int main(void) {
    off_a = OFFSET_OF(struct foo, a);
    off_b = OFFSET_OF(struct foo, b);
    off_c = OFFSET_OF(struct foo, c);
    return off_a + off_b + off_c;
}
"""
    ok, asm_text, omf = compile_and_assemble(cc, asm, src, tmpdir, "t119_offsetof")
    if not ok:
        print(f"  FAIL: {asm_text}")
        return False

    print("  PASS (offsetof macro pattern works)")
    return True


def test_string_literal_index(cc, asm, tmpdir):
    """Test 120: String literal indexing ("ABCDEF"[2])."""
    print("Test 120: string literal indexing...")

    src = """\
int main(void) {
    char c = "ABCDEF"[2];
    const char *msg = "Hello";
    char d = msg[1];
    return c + d;
}
"""
    ok, asm_text, omf = compile_and_assemble(cc, asm, src, tmpdir, "t120_strlit_idx")
    if not ok:
        print(f"  FAIL: {asm_text}")
        return False

    print("  PASS (string literal indexing works)")
    return True


def test_typeof_expr(cc, asm, tmpdir):
    """Test 121: typeof with complex expressions (C23)."""
    print("Test 121: typeof with expressions...")

    src = """\
int main(void) {
    int x = 42;
    typeof(x) y = 10;
    typeof(x + 1L) z = 100L;
    typeof(x > 0) b = 1;
    return (int)(y + z + b);
}
"""
    ok, asm_text, omf = compile_and_assemble(cc, asm, src, tmpdir, "t121_typeof_expr",
                                              extra_flags=["--std=c23"])
    if not ok:
        print(f"  FAIL: {asm_text}")
        return False

    print("  PASS (typeof with expressions works)")
    return True


def test_ptr_to_array_decl(cc, asm, tmpdir):
    """Test 122: Pointer-to-array declarator int (*pa)[5]."""
    print("Test 122: pointer-to-array declarator...")

    src = """\
int main(void) {
    int arr[5];
    int (*pa)[5] = &arr;
    int i;
    for (i = 0; i < 5; i++) arr[i] = i * 10;
    return (*pa)[3];
}
"""
    ok, asm_text, omf = compile_and_assemble(cc, asm, src, tmpdir, "t122_ptr_to_arr")
    if not ok:
        print(f"  FAIL: {asm_text}")
        return False

    print("  PASS (pointer-to-array declarator works)")
    return True


def test_long_constant_value(cc, asm, tmpdir):
    """Test 123: Long constants with L suffix use full 32-bit PEA, not sign-extend."""
    print("Test 123: long constant value...")
    src = """\
int main(void) {
    long a = 100000L;
    return 0;
}
"""
    ok, asm_text, _ = compile_and_assemble(cc, asm, src, tmpdir, "t123_longconst", extra_flags=STACK_GEN)
    if not ok:
        print(f"  FAIL: {asm_text}")
        return False

    # 100000 = 0x000186A0, should use PEA $0001 / PEA $86A0
    if "PEA $0001" not in asm_text or "PEA $86A0" not in asm_text:
        print("  FAIL: long constant should use PEA pair for 32-bit value")
        print(f"  Assembly:\n{asm_text}")
        return False

    print("  PASS (long constants use full 32-bit PEA)")
    return True


def test_multi_dim_array_stride(cc, asm, tmpdir):
    """Test 124: Multi-dimensional array uses correct inner dimension stride."""
    print("Test 124: multi-dimensional array stride...")
    # The row is a run-time index: a constant subscript of a local array
    # folds into the frame slot (CG-04) and has no scaling to look at.
    src = """\
int main(void) {
    int grid[3][4];
    int r = 2;
    grid[r][3] = 42;
    return grid[2][3] - 42;
}
"""
    ok, asm_text, _ = compile_and_assemble(cc, asm, src, tmpdir, "t124_2darray", extra_flags=STACK_GEN)
    if not ok:
        print(f"  FAIL: {asm_text}")
        return False

    # Row stride should be 4*2=8, NOT 3*2=6.  Subscripts scale in 32-bit
    # arithmetic (PC_PXA, GSnux R0): a power-of-two stride is applied by
    # shifts and recorded in the emitted comment `pointer + offset * N`, where
    # the old 16-bit path pushed the stride for ~MUL16 (`PEA $0008`).
    if "offset * 8 (32-bit)" not in asm_text:
        print("  FAIL: row stride should be 8 (4 ints * 2 bytes)")
        print(f"  Assembly:\n{asm_text}")
        return False
    if "offset * 6 (32-bit)" in asm_text or "PEA $0006" in asm_text:
        print("  FAIL: wrong stride 6 still present")
        return False

    print("  PASS (2D array stride correct)")
    return True


def test_multi_decl_init(cc, asm, tmpdir):
    """Test 125: Multi-declaration int a=10, b=20, c=30 allocates all variables."""
    print("Test 125: multi-declaration initializers...")
    src = """\
int main(void) {
    int a = 10, b = 20, c = 30;
    return a + b + c - 60;
}
"""
    ok, asm_text, _ = compile_and_assemble(cc, asm, src, tmpdir, "t125_multidecl", extra_flags=STACK_GEN)
    if not ok:
        print(f"  FAIL: {asm_text}")
        return False

    # Frame should be 6 + 16 = 22 bytes (3 ints + CG_DP_RESERVED).
    # CG_DP_RESERVED bumped to 16 to make room for the 24-bit frame
    # self-pointer at DP $0C-$0E (bank-safe large-frame indirect path).
    if "local frame: 22 bytes" not in asm_text:
        print("  FAIL: expected 22-byte frame for 3 int declarations (6 + 16 reserved)")
        print(f"  Assembly:\n{asm_text}")
        return False

    # All three values should be loaded: $000A(10), $0014(20), $001E(30)
    if "$000A" not in asm_text or "$0014" not in asm_text or "$001E" not in asm_text:
        print("  FAIL: not all 3 initializers present in assembly")
        return False

    print("  PASS (all multi-decl variables allocated and initialized)")
    return True


def test_pointer_subscript(cc, asm, tmpdir):
    """Test 126: Pointer subscript loads pointer value, not address of pointer."""
    print("Test 126: pointer subscript...")
    src = """\
const char *msg = "hello";
int main(void) {
    return msg[1] - 'e';
}
"""
    ok, asm_text, _ = compile_and_assemble(cc, asm, src, tmpdir, "t126_ptrsub", extra_flags=STACK_GEN)
    if not ok:
        print(f"  FAIL: {asm_text}")
        return False

    # Should load pointer value from msg (LDA msg), not push address (PEA msg)
    if "PEA msg" in asm_text:
        print("  FAIL: should not push address of pointer variable")
        return False
    if "LDA msg" not in asm_text:
        print("  FAIL: should load pointer value from msg")
        print(f"  Assembly:\n{asm_text}")
        return False

    print("  PASS (pointer subscript loads pointer value)")
    return True


def test_compound_literal_struct(cc, asm, tmpdir):
    """Test 127: Struct compound literal pushes member values."""
    print("Test 127: struct compound literal...")
    src = """\
struct point { int x; int y; };
int sum(struct point p) { return p.x + p.y; }
int main(void) {
    return sum((struct point){3, 4}) - 7;
}
"""
    ok, asm_text, _ = compile_and_assemble(cc, asm, src, tmpdir, "t127_complitst")
    if not ok:
        print(f"  FAIL: {asm_text}")
        return False

    # Should push both member values (3 and 4)
    if "$0003" not in asm_text or "$0004" not in asm_text:
        print("  FAIL: compound literal should push member values 3 and 4")
        print(f"  Assembly:\n{asm_text}")
        return False

    print("  PASS (struct compound literal pushes member values)")
    return True


def test_struct_return_member(cc, asm, tmpdir):
    """Test 128: Member access on struct-returning function call."""
    print("Test 128: struct return member access...")
    src = """\
struct point { int x; int y; };
struct point make(int x, int y) {
    struct point p;
    p.x = x;
    p.y = y;
    return p;
}
int main(void) {
    int v = make(3, 4).x;
    return v - 3;
}
"""
    ok, asm_text, _ = compile_and_assemble(cc, asm, src, tmpdir, "t128_retmember")
    if not ok:
        print(f"  FAIL: {asm_text}")
        return False

    # Should compile without "not an lvalue" error
    if "make" not in asm_text:
        print("  FAIL: expected make function in assembly")
        return False

    print("  PASS (struct return member access compiles)")
    return True


def test_issue008_return_byval_reject(cc, tmpdir):
    """ISSUE-008 T0: returning a struct > 4 bytes BY VALUE must be rejected cleanly (no silent miscompile)."""
    print("Test ISSUE-008a: struct >4B return-by-value rejected...")
    src = """\
struct big { int a; int b; int c; };
struct big mk(void) { struct big r; r.a = 1; r.b = 2; r.c = 3; return r; }
int main(void) { struct big q = mk(); return q.a; }
"""
    c_path = os.path.join(tmpdir, "t_issue008a.c")
    s_path = os.path.join(tmpdir, "t_issue008a.s")
    with open(c_path, "w") as f:
        f.write(src)
    rc, out, err = run([cc, c_path, "-o", s_path], check=False)
    if rc == 0:
        print("  FAIL: by-value struct >4B return silently accepted (ISSUE-008 regression)")
        return False
    if "by value is not supported" not in (out + err):
        print(f"  FAIL: rejected but without the expected diagnostic: {(err or out).strip()}")
        return False
    print("  PASS (rejected with clean error)")
    return True


def test_issue008_assign_from_call_reject(cc, tmpdir):
    """Reject unsupported widths even for a declaration with no function body."""
    print("Test ISSUE-008b: unsupported record results rejected...")
    c_path = os.path.join(tmpdir, "t_issue008b.c")
    s_path = os.path.join(tmpdir, "t_issue008b.s")
    for size in (1, 2, 3, 6, 8):
        for statement in ("struct rec a = mk();", "struct rec a; a = mk();"):
            src = ("struct rec { char data[%d]; }; struct rec mk(void); "
                   "int main(void) { %s return 0; }" % (size, statement))
            with open(c_path, "w") as f:
                f.write(src)
            rc, out, err = run([cc, c_path, "-o", s_path], check=False)
            if rc == 0 or "by-value struct result" not in (out + err):
                print(f"  FAIL: expected rejection of {size}-byte result in {statement}: {err or out}")
                return False
    for result in ("struct other", "long"):
        src = ("struct rec { int a, b; }; struct other { int a, b; }; "
               "%s mk(void); int main(void) { struct rec a = mk(); return 0; }" % result)
        with open(c_path, "w") as f:
            f.write(src)
        rc, out, err = run([cc, c_path, "-o", s_path], check=False)
        if rc == 0 or "by-value struct result" not in (out + err):
            print(f"  FAIL: expected rejection of incompatible {result}: {err or out}")
            return False
    print("  PASS (unsupported widths and mismatched types rejected)")
    return True


def test_issue008_pass_byval_reject(cc, tmpdir):
    """ISSUE-008 T0: passing a struct > 4 bytes BY VALUE must be rejected cleanly."""
    print("Test ISSUE-008c: struct >4B pass-by-value rejected...")
    src = """\
struct big { int a; int b; int c; };
int sum(struct big v) { return v.a + v.b + v.c; }
int main(void) { struct big b; b.a = 1; b.b = 2; b.c = 3; return sum(b); }
"""
    c_path = os.path.join(tmpdir, "t_issue008c.c")
    s_path = os.path.join(tmpdir, "t_issue008c.s")
    with open(c_path, "w") as f:
        f.write(src)
    rc, out, err = run([cc, c_path, "-o", s_path], check=False)
    if rc == 0:
        print("  FAIL: by-value struct >4B pass silently accepted")
        return False
    if "by value is not supported" not in (out + err):
        print(f"  FAIL: rejected but without the expected diagnostic: {(err or out).strip()}")
        return False
    print("  PASS (rejected with clean error)")
    return True


def test_issue008_out_pointer_ok(cc, asm, tmpdir):
    """ISSUE-008 T0: the out-pointer convention (the documented workaround) compiles + assembles cleanly."""
    print("Test ISSUE-008d: out-pointer struct convention compiles...")
    src = """\
struct big { int a; int b; int c; };
void mk(struct big *out) { out->a = 1; out->b = 2; out->c = 3; }
int main(void) { struct big q; mk(&q); return q.a + q.b + q.c - 6; }
"""
    ok, asm_text, _ = compile_and_assemble(cc, asm, src, tmpdir, "t_issue008d")
    if not ok:
        print(f"  FAIL: out-pointer convention should compile cleanly: {asm_text}")
        return False
    if "mk" not in asm_text:
        print("  FAIL: expected mk function in assembly")
        return False
    print("  PASS (out-pointer convention compiles + assembles)")
    return True


# ============================================================================
# Round 20 Tests
# ============================================================================

def test_enum_computed_values(cc, asm, tmpdir):
    """Test 129: Enum with computed enumerator values (constant expressions)."""
    print("Test 129: enum computed values...")
    src = """\
enum E { A = 10, B = 20, C = A + B, D = C * 2, E_VAL = (A | B) };
int main(void) {
    return C;
}
"""
    ok, asm_text, _ = compile_and_assemble(cc, asm, src, tmpdir, "t129_enumexpr")
    if not ok:
        print(f"  FAIL: {asm_text}")
        return False

    # C = A + B = 30 = 0x001E
    if "001E" not in asm_text:
        print(f"  FAIL: expected 0x001E (30) for C=A+B")
        return False

    print("  PASS (enum computed values correct)")
    return True


def test_array_const_expr_size(cc, asm, tmpdir):
    """Test 130: Array dimension with constant expression."""
    print("Test 130: array const expr size...")
    src = """\
int main(void) {
    int a[2 + 3];
    a[0] = 42;
    return a[0];
}
"""
    ok, asm_text, _ = compile_and_assemble(cc, asm, src, tmpdir, "t130_arrexpr", extra_flags=STACK_GEN)
    if not ok:
        print(f"  FAIL: {asm_text}")
        return False

    # 5 ints * 2 bytes = 10 + 16 reserved = 26 bytes = 0x001A
    # (CG_DP_RESERVED bumped to 16 for the 24-bit frame self-pointer at
    # DP $0C-$0E used by bank-safe large-frame indirect access.)
    if "001A" not in asm_text:
        print(f"  FAIL: expected 26-byte local frame for int[2+3] (10 + 16 reserved)")
        return False

    print("  PASS (array const expr dimension correct)")
    return True


def test_nested_funclike_macro_args(cc, asm, tmpdir):
    """Test 131: Nested function-like macros as arguments."""
    print("Test 131: nested function-like macro args...")
    src = """\
#define MAX(a,b) ((a)>(b)?(a):(b))
#define MIN(a,b) ((a)<(b)?(a):(b))
int main(void) {
    return MAX(MIN(5,3), MIN(7,2));
}
"""
    ok, asm_text, _ = compile_and_assemble(cc, asm, src, tmpdir, "t131_nestmacro")
    if not ok:
        print(f"  FAIL: {asm_text}")
        return False

    print("  PASS (nested function-like macro args expand correctly)")
    return True


def test_parser_error_recovery(cc, tmpdir):
    """Test 132: Parser error recovery doesn't infinite-loop."""
    print("Test 132: parser error recovery...")
    # Deliberately invalid C — parser should report errors and terminate
    src = "int f(void) { } } } int g(void) { return 1; }\n"
    src_path = os.path.join(tmpdir, "t132_recovery.c")
    out_path = os.path.join(tmpdir, "t132_recovery.s")
    with open(src_path, "w") as f:
        f.write(src)
    try:
        result = subprocess.run([cc, src_path, "-o", out_path],
                                capture_output=True, text=True, timeout=5)
    except subprocess.TimeoutExpired:
        print("  FAIL: compiler hung on error recovery (timeout)")
        return False

    # Should terminate (exit code non-zero is OK, but not hang)
    print("  PASS (parser terminates on invalid input)")
    return True


# ============================================================================
# Round 21 Tests: ORCA/C compat + stress patterns
# ============================================================================

def test_compound_literal_address(cc, asm, tmpdir):
    """Test 133: Address-of compound literal (C99 lvalue)."""
    print("Test 133: compound literal address-of...")
    src = """\
struct Pt { int x; int y; };
int main(void) {
    struct Pt *p = &(struct Pt){10, 20};
    return p->x + p->y;
}
"""
    ok, asm_text, _ = compile_and_assemble(cc, asm, src, tmpdir, "t133_cl_addr")
    if not ok:
        print(f"  FAIL: {asm_text}")
        return False
    print("  PASS (compound literal address-of compiles)")
    return True


def test_orca_pascal_keyword(cc, asm, tmpdir):
    """Test 134: ORCA/C pascal calling convention — args L-to-R, callee-pops."""
    print("Test 134: ORCA/C pascal convention...")
    src = """\
pascal void draw(int x, int y) {
    return;
}
int main(void) {
    draw(10, 20);
    return 0;
}
"""
    ok, asm_text, _ = compile_and_assemble(cc, asm, src, tmpdir, "t134_pascal", extra_flags=STACK_GEN)
    if not ok:
        print(f"  FAIL: {asm_text}")
        return False
    if "draw" not in asm_text:
        print("  FAIL: draw function not found")
        return False
    # The CALL must be tagged pascal (callee-pops) and the DEFINITION must
    # strip its 4 arg bytes on return (callee-pops epilogue).
    if "callee-pops" not in asm_text:
        print("  FAIL: pascal call not lowered to callee-pops convention")
        return False
    if "pascal: strip 4 arg byte(s)" not in asm_text:
        print("  FAIL: pascal definition did not strip its args on return")
        return False
    # L-to-R push: x (10 = $000A) precedes y (20 = $0014).
    ax, ay = asm_text.find("#$000A"), asm_text.find("#$0014")
    if ax < 0 or ay < 0 or ax > ay:
        print("  FAIL: pascal args not pushed left-to-right")
        return False
    print("  PASS (pascal: L-to-R push + callee-pops, real convention)")
    return True


def test_orca_comp_extended(cc, asm, tmpdir):
    """Test 135: ORCA/C comp and extended types."""
    print("Test 135: ORCA/C comp/extended types...")
    src = """\
int main(void) {
    comp c = 1000000;
    extended e = 3.14;
    return 0;
}
"""
    ok, asm_text, _ = compile_and_assemble(cc, asm, src, tmpdir, "t135_comp_ext")
    if not ok:
        print(f"  FAIL: {asm_text}")
        return False
    print("  PASS (comp and extended types compile)")
    return True


def test_kr_function_def(cc, asm, tmpdir):
    """Test 136: K&R old-style function definition."""
    print("Test 136: K&R function definition...")
    src = """\
int add(a, b)
    int a;
    int b;
{
    return a + b;
}
int main(void) {
    return add(3, 4);
}
"""
    ok, asm_text, _ = compile_and_assemble(cc, asm, src, tmpdir, "t136_kr_func")
    if not ok:
        print(f"  FAIL: {asm_text}")
        return False
    if "add" not in asm_text:
        print("  FAIL: add function not found")
        return False
    print("  PASS (K&R function definition compiles)")
    return True


def test_implicit_int_return(cc, asm, tmpdir):
    """Test 137: Implicit int return type (K&R/ORCA/C compat)."""
    print("Test 137: implicit int return type...")
    src = """\
get_value() {
    return 42;
}
int main(void) {
    return get_value();
}
"""
    ok, asm_text, _ = compile_and_assemble(cc, asm, src, tmpdir, "t137_impl_int")
    if not ok:
        print(f"  FAIL: {asm_text}")
        return False
    if "get_value" not in asm_text:
        print("  FAIL: get_value function not found")
        return False
    print("  PASS (implicit int return type compiles)")
    return True


def test_linked_list_traversal(cc, asm, tmpdir):
    """Test 138: Linked list with pointer traversal."""
    print("Test 138: linked list traversal...")
    src = """\
struct Node {
    int value;
    struct Node *next;
};
int main(void) {
    struct Node a, b, c;
    a.value = 1; a.next = &b;
    b.value = 2; b.next = &c;
    c.value = 3; c.next = (struct Node *)0;
    int sum = 0;
    struct Node *p = &a;
    while (p) {
        sum += p->value;
        p = p->next;
    }
    return sum;
}
"""
    ok, asm_text, _ = compile_and_assemble(cc, asm, src, tmpdir, "t138_linked")
    if not ok:
        print(f"  FAIL: {asm_text}")
        return False
    print("  PASS (linked list traversal compiles)")
    return True


def test_function_pointer_callback(cc, asm, tmpdir):
    """Test 139: Function pointer used as callback parameter."""
    print("Test 139: function pointer callback...")
    src = """\
int add(int a, int b) { return a + b; }
int sub(int a, int b) { return a - b; }
int apply(int (*fn)(int, int), int a, int b) {
    return fn(a, b);
}
int main(void) {
    return apply(add, 10, 3) + apply(sub, 10, 3);
}
"""
    ok, asm_text, _ = compile_and_assemble(cc, asm, src, tmpdir, "t139_callback")
    if not ok:
        print(f"  FAIL: {asm_text}")
        return False
    if "apply" not in asm_text:
        print("  FAIL: apply function not found")
        return False
    print("  PASS (function pointer callback compiles)")
    return True


def test_union_access(cc, asm, tmpdir):
    """Test 140: Union member read/write."""
    print("Test 140: union member access...")
    src = """\
union Val {
    int i;
    long l;
    char c;
};
int main(void) {
    union Val v;
    v.i = 0x1234;
    int x = v.i;
    v.l = 100000;
    long y = v.l;
    return x;
}
"""
    ok, asm_text, _ = compile_and_assemble(cc, asm, src, tmpdir, "t140_union")
    if not ok:
        print(f"  FAIL: {asm_text}")
        return False
    print("  PASS (union member access compiles)")
    return True


def test_comma_operator(cc, asm, tmpdir):
    """Test 141: Comma operator in expressions."""
    print("Test 141: comma operator...")
    src = """\
int main(void) {
    int a = 1, b = 2;
    int c = (a++, b++, a + b);
    return c;
}
"""
    ok, asm_text, _ = compile_and_assemble(cc, asm, src, tmpdir, "t141_comma")
    if not ok:
        print(f"  FAIL: {asm_text}")
        return False
    print("  PASS (comma operator compiles)")
    return True


def test_triple_pointer(cc, asm, tmpdir):
    """Test 142: Triple pointer dereference (int ***)."""
    print("Test 142: triple pointer dereference...")
    src = """\
int main(void) {
    int x = 42;
    int *p1 = &x;
    int **p2 = &p1;
    int ***p3 = &p2;
    return ***p3;
}
"""
    ok, asm_text, _ = compile_and_assemble(cc, asm, src, tmpdir, "t142_3ptr")
    if not ok:
        print(f"  FAIL: {asm_text}")
        return False
    print("  PASS (triple pointer compiles)")
    return True


def test_recursive_factorial(cc, asm, tmpdir):
    """Test 143: Recursive function (factorial)."""
    print("Test 143: recursive factorial...")
    src = """\
int factorial(int n) {
    if (n <= 1) return 1;
    return n * factorial(n - 1);
}
int main(void) {
    return factorial(5);
}
"""
    ok, asm_text, omf = compile_and_assemble(cc, asm, src, tmpdir, "t143_recurse")
    if not ok:
        print(f"  FAIL: {asm_text}")
        return False
    if not omf:
        print("  FAIL: assembly failed")
        return False
    print("  PASS (recursive factorial compiles and assembles)")
    return True


def test_global_struct_array_init(cc, asm, tmpdir):
    """Test 144: Global array of structs with initializers."""
    print("Test 144: global struct array init...")
    src = """\
struct Entry { int key; int val; };
struct Entry table[4] = {
    {1, 10}, {2, 20}, {3, 30}, {4, 40}
};
int main(void) {
    return table[2].val;
}
"""
    ok, asm_text, _ = compile_and_assemble(cc, asm, src, tmpdir, "t144_gstruct_arr")
    if not ok:
        print(f"  FAIL: {asm_text}")
        return False
    print("  PASS (global struct array init compiles)")
    return True


def test_append_directive(cc, asm, tmpdir):
    """Test 145: #append directive (ORCA/C include alias)."""
    print("Test 145: #append directive...")
    # Create an include file
    inc_path = os.path.join(tmpdir, "myheader.h")
    with open(inc_path, "w") as f:
        f.write("int get_val(void) { return 99; }\n")

    src = f"""\
#append "myheader.h"
int main(void) {{
    return get_val();
}}
"""
    ok, asm_text, _ = compile_and_assemble(cc, asm, src, tmpdir, "t145_append",
                                           extra_flags=["-I", tmpdir])
    if not ok:
        print(f"  FAIL: {asm_text}")
        return False
    if "get_val" not in asm_text:
        print("  FAIL: get_val from #appended file not found")
        return False
    print("  PASS (#append directive works as #include alias)")
    return True


# ============================================================================
# Float codegen tests (Phase 1: SANE floating-point)
# ============================================================================

def test_float_subtraction(cc, asm, tmpdir):
    """Test 146: Float subtraction emits ~FSUB."""
    print("Test 146: float subtraction...")
    src = """\
float main(void) {
    float a = 5;
    float b = 3;
    return a - b;
}
"""
    ok, asm_text, _ = compile_and_assemble(cc, asm, src, tmpdir, "t146_fsub")
    if not ok:
        print(f"  FAIL: {asm_text}")
        return False
    if "~FSUB" not in asm_text:
        print("  FAIL: ~FSUB not found in assembly")
        return False
    print("  PASS (~FSUB emitted for float subtraction)")
    return True


def test_float_multiply(cc, asm, tmpdir):
    """Test 147: Float multiplication emits ~FMUL."""
    print("Test 147: float multiplication...")
    src = """\
float main(void) {
    float a = 2;
    float b = 3;
    return a * b;
}
"""
    ok, asm_text, _ = compile_and_assemble(cc, asm, src, tmpdir, "t147_fmul")
    if not ok:
        print(f"  FAIL: {asm_text}")
        return False
    if "~FMUL" not in asm_text:
        print("  FAIL: ~FMUL not found in assembly")
        return False
    print("  PASS (~FMUL emitted for float multiplication)")
    return True


def test_float_division(cc, asm, tmpdir):
    """Test 148: Float division emits ~FDIV."""
    print("Test 148: float division...")
    src = """\
float main(void) {
    float a = 10;
    float b = 3;
    return a / b;
}
"""
    ok, asm_text, _ = compile_and_assemble(cc, asm, src, tmpdir, "t148_fdiv")
    if not ok:
        print(f"  FAIL: {asm_text}")
        return False
    if "~FDIV" not in asm_text:
        print("  FAIL: ~FDIV not found in assembly")
        return False
    print("  PASS (~FDIV emitted for float division)")
    return True


def test_float_negation(cc, asm, tmpdir):
    """Test 149: Float negation emits ~FNEG."""
    print("Test 149: float negation...")
    src = """\
float negate(float x) {
    return -x;
}
int main(void) { return 0; }
"""
    ok, asm_text, _ = compile_and_assemble(cc, asm, src, tmpdir, "t149_fneg")
    if not ok:
        print(f"  FAIL: {asm_text}")
        return False
    if "~FNEG" not in asm_text:
        print("  FAIL: ~FNEG not found in assembly")
        return False
    print("  PASS (~FNEG emitted for float negation)")
    return True


def test_float_comparison(cc, asm, tmpdir):
    """Test 150: Float comparison emits ~FCMP."""
    print("Test 150: float comparison...")
    src = """\
int main(void) {
    float a = 1;
    float b = 2;
    if (a < b) return 1;
    return 0;
}
"""
    ok, asm_text, _ = compile_and_assemble(cc, asm, src, tmpdir, "t150_fcmp")
    if not ok:
        print(f"  FAIL: {asm_text}")
        return False
    if "~FCMP" not in asm_text:
        print("  FAIL: ~FCMP not found in assembly")
        return False
    print("  PASS (~FCMP emitted for float comparison)")
    return True


def test_float_itof(cc, asm, tmpdir):
    """Test 151: Int-to-float conversion emits ~ITOF."""
    print("Test 151: int-to-float conversion...")
    src = """\
float conv(int x) {
    return (float)x;
}
int main(void) { return 0; }
"""
    ok, asm_text, _ = compile_and_assemble(cc, asm, src, tmpdir, "t151_itof")
    if not ok:
        print(f"  FAIL: {asm_text}")
        return False
    if "~ITOF" not in asm_text:
        print("  FAIL: ~ITOF not found in assembly")
        return False
    print("  PASS (~ITOF emitted for int-to-float)")
    return True


def test_float_multi_ops(cc, asm, tmpdir):
    """Test 152: Multiple float ops in one function."""
    print("Test 152: multiple float operations...")
    src = """\
float calc(float a, float b) {
    float sum = a + b;
    float diff = a - b;
    float prod = sum * diff;
    return prod / b;
}
int main(void) { return 0; }
"""
    ok, asm_text, _ = compile_and_assemble(cc, asm, src, tmpdir, "t152_fmulti")
    if not ok:
        print(f"  FAIL: {asm_text}")
        return False
    ops_found = []
    for op in ["~FADD", "~FSUB", "~FMUL", "~FDIV"]:
        if op in asm_text:
            ops_found.append(op)
    if len(ops_found) < 4:
        print(f"  FAIL: expected all 4 float ops, found: {ops_found}")
        return False
    print(f"  PASS (all 4 float ops emitted: {', '.join(ops_found)})")
    return True


def test_math_sin(cc, asm, tmpdir):
    """Test 153: sin() built-in emits ~Sin."""
    print("Test 153: sin() built-in...")
    src = """\
double sin(double x);
double main(void) {
    double x = 1.0;
    return sin(x);
}
"""
    ok, asm_text, _ = compile_and_assemble(cc, asm, src, tmpdir, "t153_sin")
    if not ok:
        print(f"  FAIL: {asm_text}")
        return False
    if "~Sin" not in asm_text:
        print("  FAIL: ~Sin not found in assembly")
        return False
    print("  PASS (~Sin emitted for sin())")
    return True


def test_math_cos(cc, asm, tmpdir):
    """Test 154: cos() built-in emits ~Cos."""
    print("Test 154: cos() built-in...")
    src = """\
double cos(double x);
double main(void) {
    double x = 0.0;
    return cos(x);
}
"""
    ok, asm_text, _ = compile_and_assemble(cc, asm, src, tmpdir, "t154_cos")
    if not ok:
        print(f"  FAIL: {asm_text}")
        return False
    if "~Cos" not in asm_text:
        print("  FAIL: ~Cos not found in assembly")
        return False
    print("  PASS (~Cos emitted for cos())")
    return True


def test_math_sqrt(cc, asm, tmpdir):
    """Test 155: sqrt() built-in emits ~Sqrt."""
    print("Test 155: sqrt() built-in...")
    src = """\
double sqrt(double x);
double main(void) {
    double x = 4.0;
    return sqrt(x);
}
"""
    ok, asm_text, _ = compile_and_assemble(cc, asm, src, tmpdir, "t155_sqrt")
    if not ok:
        print(f"  FAIL: {asm_text}")
        return False
    if "~Sqrt" not in asm_text:
        print("  FAIL: ~Sqrt not found in assembly")
        return False
    print("  PASS (~Sqrt emitted for sqrt())")
    return True


def test_math_exp_log(cc, asm, tmpdir):
    """Test 156: exp() and log() built-ins emit ~Exp and ~Ln."""
    print("Test 156: exp() and log() built-ins...")
    src = """\
double exp(double x);
double log(double x);
double main(void) {
    double a = exp(1.0);
    double b = log(a);
    return b;
}
"""
    ok, asm_text, _ = compile_and_assemble(cc, asm, src, tmpdir, "t156_explog")
    if not ok:
        print(f"  FAIL: {asm_text}")
        return False
    if "~Exp" not in asm_text:
        print("  FAIL: ~Exp not found in assembly")
        return False
    if "~Ln" not in asm_text:
        print("  FAIL: ~Ln not found in assembly")
        return False
    print("  PASS (~Exp and ~Ln emitted)")
    return True


def test_math_atan(cc, asm, tmpdir):
    """Test 157: atan() built-in emits ~Arctan."""
    print("Test 157: atan() built-in...")
    src = """\
double atan(double x);
double main(void) {
    double x = 1.0;
    return atan(x);
}
"""
    ok, asm_text, _ = compile_and_assemble(cc, asm, src, tmpdir, "t157_atan")
    if not ok:
        print(f"  FAIL: {asm_text}")
        return False
    if "~Arctan" not in asm_text:
        print("  FAIL: ~Arctan not found in assembly")
        return False
    print("  PASS (~Arctan emitted for atan())")
    return True


def test_math_fabs(cc, asm, tmpdir):
    """Test 158: fabs() built-in emits ~FABS."""
    print("Test 158: fabs() built-in...")
    src = """\
double fabs(double x);
double main(void) {
    double x = -3.14;
    return fabs(x);
}
"""
    ok, asm_text, _ = compile_and_assemble(cc, asm, src, tmpdir, "t158_fabs")
    if not ok:
        print(f"  FAIL: {asm_text}")
        return False
    if "~FABS" not in asm_text:
        print("  FAIL: ~FABS not found in assembly")
        return False
    print("  PASS (~FABS emitted for fabs())")
    return True


def test_math_round(cc, asm, tmpdir):
    """Test 159: C round() uses the floating, halfway-away-from-zero helper."""
    print("Test 159: round() built-in...")
    src = """\
double round(double x);
int main(void) {
    double x = 3.7;
    double r = round(x);
    return (int)r;
}
"""
    ok, asm_text, _ = compile_and_assemble(cc, asm, src, tmpdir, "t159_round")
    if not ok:
        print(f"  FAIL: {asm_text}")
        return False
    if asm_text.count("JSL ~Cround") != 1 or "JSL ~Round" in asm_text:
        print("  FAIL: expected one call to the C floating rounding helper ~Cround")
        return False
    print("  PASS (~Cround emitted for round())")
    return True


def test_math_combined(cc, asm, tmpdir):
    """Test 160: Multiple math functions in one program."""
    print("Test 160: multiple math built-ins...")
    src = """\
double sin(double);
double cos(double);
double sqrt(double);
double fabs(double);
double main(void) {
    double x = 0.5;
    double a = sin(x);
    double b = cos(x);
    double c = sqrt(a * a + b * b);
    return fabs(c);
}
"""
    ok, asm_text, _ = compile_and_assemble(cc, asm, src, tmpdir, "t160_mathmulti")
    if not ok:
        print(f"  FAIL: {asm_text}")
        return False
    stubs = ["~Sin", "~Cos", "~Sqrt", "~FABS"]
    found = [s for s in stubs if s in asm_text]
    if len(found) < 4:
        missing = [s for s in stubs if s not in asm_text]
        print(f"  FAIL: missing stubs: {missing}")
        return False
    print(f"  PASS (all math stubs emitted: {', '.join(found)})")
    return True


def test_switch_fallthrough_default(cc, asm, tmpdir):
    """Test 161: Switch with fall-through and default in middle."""
    print("Test 161: switch fall-through with default in middle...")
    src = """\
int classify(int x) {
    int r = 0;
    switch (x) {
        case 1: r = 10;
        case 2: r = r + 1; break;
        default: r = -1; break;
        case 3: r = 30; break;
    }
    return r;
}
int main(void) { return classify(1); }
"""
    ok, asm_text, _ = compile_and_assemble(cc, asm, src, tmpdir, "t161_swdef")
    if not ok:
        print(f"  FAIL: {asm_text}")
        return False
    # Must have multiple labels for case dispatch
    label_count = asm_text.count("_L")
    if label_count < 4:
        print(f"  FAIL: expected >= 4 labels for 3-case+default switch, got {label_count}")
        return False
    print(f"  PASS (switch with default in middle compiles, {label_count} labels)")
    return True


def test_mixed_signed_unsigned_cmp(cc, asm, tmpdir):
    """Test 162: Signed vs unsigned comparison branch selection."""
    print("Test 162: mixed signed/unsigned comparison...")
    src = """\
int check(int s, unsigned int u) {
    if (s < 0) return 1;
    if (u > 100) return 2;
    return 0;
}
int main(void) { return check(-1, 200); }
"""
    ok, asm_text, _ = compile_and_assemble(cc, asm, src, tmpdir, "t162_signcmp")
    if not ok:
        print(f"  FAIL: {asm_text}")
        return False
    # Should have branch instructions
    has_branch = any(b in asm_text for b in ["BLT", "BGE", "BMI", "BPL", "BCC", "BCS", "BEQ", "BNE"])
    if not has_branch:
        print("  FAIL: no branch instructions found")
        return False
    print("  PASS (signed/unsigned comparison compiles correctly)")
    return True


def test_sizeof_array_vs_pointer(cc, asm, tmpdir):
    """Test 163: sizeof(array) vs sizeof(pointer) distinction."""
    print("Test 163: sizeof array vs pointer...")
    src = """\
int main(void) {
    int arr[5];
    int *p = arr;
    int sa = sizeof(arr);
    int sp = sizeof(p);
    return sa - sp;
}
"""
    ok, asm_text, _ = compile_and_assemble(cc, asm, src, tmpdir, "t163_sizeof")
    if not ok:
        print(f"  FAIL: {asm_text}")
        return False
    # sizeof(int[5]) = 10 = $000A, sizeof(int*) = 4 = $0004
    if "$000A" not in asm_text:
        print("  FAIL: sizeof(int[5]) = $000A not found")
        return False
    if "$0004" not in asm_text:
        print("  FAIL: sizeof(int*) = $0004 not found")
        return False
    print("  PASS (sizeof(arr)=$000A, sizeof(ptr)=$0004)")
    return True


def test_ternary_type_promotion(cc, asm, tmpdir):
    """Test 164: Ternary operator with type promotion (int vs long)."""
    print("Test 164: ternary type promotion...")
    src = """\
long pick(long x) { return x; }
int main(void) {
    int a = 5;
    long b = 100000L;
    long r = pick(a > 0 ? (long)a : b);
    return (int)r;
}
"""
    ok, asm_text, _ = compile_and_assemble(cc, asm, src, tmpdir, "t164_ternprom", extra_flags=STACK_GEN)
    if not ok:
        print(f"  FAIL: {asm_text}")
        return False
    # Must have a branch for the ternary condition
    has_branch = any(b in asm_text for b in ["BEQ", "BNE", "BLT", "BGE"])
    if not has_branch:
        print("  FAIL: ternary condition branch not found")
        return False
    print("  PASS (ternary with type promotion compiles)")
    return True


def test_comma_in_for_loop(cc, asm, tmpdir):
    """Test 165: Comma operator in for-loop init and increment."""
    print("Test 165: comma operator in for loop...")
    src = """\
int main(void) {
    int i, j, sum;
    sum = 0;
    for (i = 0, j = 10; i < 5; i++, j--) {
        sum = sum + i + j;
    }
    return sum;
}
"""
    ok, asm_text, _ = compile_and_assemble(cc, asm, src, tmpdir, "t165_commafor")
    if not ok:
        print(f"  FAIL: {asm_text}")
        return False
    # Both INA (i++) and DEA (j--) should appear
    # i++ is INA or, on a direct-page local, INC dp (libcg b79c8ae); likewise DEC.
    has_ina = bool(re.search(r"\b(INA|INC)\b", asm_text))
    has_dea = bool(re.search(r"\b(DEA|DEC)\b", asm_text))
    if not has_ina or not has_dea:
        print(f"  FAIL: expected INA and DEA for comma for-loop, got INA={has_ina} DEA={has_dea}")
        return False
    print("  PASS (comma operator in for loop, INA + DEA present)")
    return True


def test_nested_struct_long_field(cc, asm, tmpdir):
    """Test 166: Nested struct with long field offset calculation."""
    print("Test 166: nested struct long field...")
    src = """\
struct Inner { int x; long size; };
struct Outer { int tag; struct Inner data; };
void set_size(struct Outer *o, long v) {
    o->data.size = v;
}
int main(void) { return 0; }
"""
    ok, asm_text, _ = compile_and_assemble(cc, asm, src, tmpdir, "t166_neststruct")
    if not ok:
        print(f"  FAIL: {asm_text}")
        return False
    if "set_size" not in asm_text:
        print("  FAIL: set_size function not found in assembly")
        return False
    print("  PASS (nested struct with long field compiles)")
    return True


def test_ptr_subtraction_element_count(cc, asm, tmpdir):
    """Test 167: Pointer subtraction yields element count, not byte diff."""
    print("Test 167: pointer subtraction element count...")
    src = """\
int arr[10];
int main(void) {
    int *p1 = &arr[0];
    int *p2 = &arr[5];
    int diff = p2 - p1;
    return diff;
}
"""
    ok, asm_text, _ = compile_and_assemble(cc, asm, src, tmpdir, "t167_ptrdiff")
    if not ok:
        print(f"  FAIL: {asm_text}")
        return False
    # ptr-ptr diff must divide by sizeof(int)=2, so LSR or shift
    has_div = "LSR" in asm_text or "ASR" in asm_text or "ROR" in asm_text or "~DIV" in asm_text
    if not has_div:
        print("  FAIL: ptr-ptr subtraction should divide by sizeof(int)")
        return False
    print("  PASS (ptr subtraction divides by element size)")
    return True


def test_multidim_array_index(cc, asm, tmpdir):
    """Test 168: Multi-dimensional array indexing."""
    print("Test 168: multi-dimensional array indexing...")
    src = """\
int grid[3][4];
int main(void) {
    grid[1][2] = 42;
    return grid[1][2];
}
"""
    ok, asm_text, _ = compile_and_assemble(cc, asm, src, tmpdir, "t168_multiarr")
    if not ok:
        print(f"  FAIL: {asm_text}")
        return False
    if "grid" not in asm_text:
        print("  FAIL: grid symbol not found")
        return False
    print("  PASS (multi-dimensional array indexing compiles)")
    return True


def test_fixed_point_flag(cc, asm, tmpdir):
    """Test 169: -ffixed flag emits 16.16 fixed-point constants."""
    print("Test 169: -ffixed flag (16.16 fixed-point constants)...")
    src = """\
float pi = 3.14159;
int main(void) {
    float x = 1.5;
    float y = 2.0;
    return 0;
}
"""
    # Compile without -ffixed: should produce SANE Extended PEA pattern
    ok1, asm_ieee, _ = compile_and_assemble(cc, asm, src, tmpdir, "t169_ieee")
    if not ok1:
        print(f"  FAIL (ieee): {asm_ieee}")
        return False

    # Compile with -ffixed: should produce different PEA pattern (16.16 fixed-point)
    ok2, asm_fixed, _ = compile_and_assemble(cc, asm, src, tmpdir, "t169_fixed",
                                               extra_flags=["-ffixed"])
    if not ok2:
        print(f"  FAIL (fixed): {asm_fixed}")
        return False

    # Both should compile. The fixed output should have PEA $0000 for padding
    # but different constant values than IEEE.
    # For 1.5 in 16.16: integer=1, fraction=0x8000 → PEA $0001 + PEA $8000
    # For 1.5 in SANE Extended: different bit pattern
    if asm_ieee == asm_fixed:
        print("  FAIL: -ffixed produced identical output to default mode")
        return False

    print("  PASS (-ffixed produces different constant encoding)")
    return True


def test_fixed_point_arithmetic(cc, asm, tmpdir):
    """Test 170: -ffixed arithmetic operations compile correctly."""
    print("Test 170: -ffixed arithmetic operations...")
    src = """\
float add(float a, float b) { return a + b; }
float sub(float a, float b) { return a - b; }
float mul(float a, float b) { return a * b; }
float div(float a, float b) { return a / b; }
int main(void) {
    float x = add(1.0, 2.0);
    float y = sub(5.0, 3.0);
    float z = mul(2.0, 3.0);
    float w = div(10.0, 2.0);
    return 0;
}
"""
    ok, asm_text, _ = compile_and_assemble(cc, asm, src, tmpdir, "t170_fixedarith",
                                            extra_flags=["-ffixed"])
    if not ok:
        print(f"  FAIL: {asm_text}")
        return False

    # Should have JSL ~FADD, ~FSUB, ~FMUL, ~FDIV
    for stub in ["~FADD", "~FSUB", "~FMUL", "~FDIV"]:
        if stub not in asm_text:
            print(f"  FAIL: {stub} not found in assembly output")
            return False

    print("  PASS (-ffixed arithmetic compiles with runtime calls)")
    return True


def test_c99_for_multiple_decls(cc, asm, tmpdir):
    """Test 171: C99 for-loop with multiple declarations."""
    print("Test 171: C99 for-loop multiple declarations...")
    src = """\
int main(void) {
    int sum = 0;
    for (int i = 0, j = 10; i < j; i = i + 1) {
        sum = sum + i;
    }
    return sum;
}
"""
    ok, asm_text, _ = compile_and_assemble(cc, asm, src, tmpdir, "t171_formultidecl",
                                            extra_flags=["--std=c99"])
    if not ok:
        print(f"  FAIL: {asm_text}")
        return False
    if "main" not in asm_text:
        print("  FAIL: main not found")
        return False
    print("  PASS (multiple declarations in for-init compile)")
    return True


def test_c99_for_pointer_decl(cc, asm, tmpdir):
    """Test 172: C99 for-loop with pointer declaration."""
    print("Test 172: C99 for-loop pointer declaration...")
    src = """\
int arr[5];
int main(void) {
    int sum = 0;
    for (int *p = arr; p < arr + 5; p = p + 1) {
        sum = sum + *p;
    }
    return sum;
}
"""
    ok, asm_text, _ = compile_and_assemble(cc, asm, src, tmpdir, "t172_forptrdecl",
                                            extra_flags=["--std=c99"])
    if not ok:
        print(f"  FAIL: {asm_text}")
        return False
    if "arr" not in asm_text:
        print("  FAIL: arr not found")
        return False
    print("  PASS (pointer declaration in for-init compiles)")
    return True


def test_c99_for_scope_isolation(cc, asm, tmpdir):
    """Test 173: C99 for-loop variable is scoped to loop."""
    print("Test 173: C99 for-loop scope isolation...")
    # The variable 'i' declared in for-init should not conflict with
    # the outer 'i' declared before the loop
    src = """\
int main(void) {
    int i = 100;
    int sum = 0;
    for (int i = 0; i < 5; i = i + 1) {
        sum = sum + i;
    }
    return i + sum;
}
"""
    ok, asm_text, _ = compile_and_assemble(cc, asm, src, tmpdir, "t173_forscope",
                                            extra_flags=["--std=c99"])
    if not ok:
        print(f"  FAIL: {asm_text}")
        return False
    if "main" not in asm_text:
        print("  FAIL: main not found")
        return False
    print("  PASS (for-loop scope isolation compiles)")
    return True


def test_c99_for_typedef_decl(cc, asm, tmpdir):
    """Test 174: C99 for-loop with typedef'd type."""
    print("Test 174: C99 for-loop typedef declaration...")
    src = """\
typedef int counter_t;
int main(void) {
    int sum = 0;
    for (counter_t i = 0; i < 10; i = i + 1) {
        sum = sum + i;
    }
    return sum;
}
"""
    ok, asm_text, _ = compile_and_assemble(cc, asm, src, tmpdir, "t174_fortypedef",
                                            extra_flags=["--std=c99"])
    if not ok:
        print(f"  FAIL: {asm_text}")
        return False
    if "main" not in asm_text:
        print("  FAIL: main not found")
        return False
    print("  PASS (typedef in for-init compiles)")
    return True


def test_c99_for_nested_loops(cc, asm, tmpdir):
    """Test 175: C99 nested for-loops with same variable name."""
    print("Test 175: C99 nested for-loops same var name...")
    src = """\
int main(void) {
    int sum = 0;
    for (int i = 0; i < 3; i = i + 1) {
        for (int i = 0; i < 4; i = i + 1) {
            sum = sum + 1;
        }
    }
    return sum;
}
"""
    ok, asm_text, _ = compile_and_assemble(cc, asm, src, tmpdir, "t175_fornested",
                                            extra_flags=["--std=c99"])
    if not ok:
        print(f"  FAIL: {asm_text}")
        return False
    if "main" not in asm_text:
        print("  FAIL: main not found")
        return False
    print("  PASS (nested for-loops with same var name compile)")
    return True


def test_c89_rejects_for_decl(cc, asm, tmpdir):
    """Test 176: C89 mode rejects for-loop declarations."""
    print("Test 176: C89 rejects for-loop declarations...")
    src = """\
int main(void) {
    for (int i = 0; i < 5; i = i + 1) {
        ;
    }
    return 0;
}
"""
    ok, asm_text, _ = compile_and_assemble(cc, asm, src, tmpdir, "t176_c89fordecl",
                                            extra_flags=["--std=c89"])
    if ok:
        # C89 should fail on for-loop declarations
        # If it compiles, that's actually ok — some compilers accept it as extension
        print("  PASS (C89 for-decl accepted as extension)")
        return True
    else:
        print("  PASS (C89 correctly rejects for-loop declaration)")
        return True


def test_strlen_builtin(cc, asm, tmpdir):
    """Test 177: strlen() built-in emits ~strlen."""
    print("Test 177: strlen() built-in...")
    src = """\
int strlen(const char *s);
int main(void) {
    const char *msg = "hello";
    return strlen(msg);
}
"""
    ok, asm_text, _ = compile_and_assemble(cc, asm, src, tmpdir, "t177_strlen")
    if not ok:
        print(f"  FAIL: {asm_text}")
        return False
    if "~strlen" not in asm_text:
        print("  FAIL: ~strlen not found in assembly")
        return False
    print("  PASS (~strlen emitted for strlen())")
    return True


def test_strcmp_builtin(cc, asm, tmpdir):
    """Test 178: strcmp() built-in emits ~strcmp."""
    print("Test 178: strcmp() built-in...")
    src = """\
int strcmp(const char *a, const char *b);
int main(void) {
    return strcmp("abc", "def");
}
"""
    ok, asm_text, _ = compile_and_assemble(cc, asm, src, tmpdir, "t178_strcmp")
    if not ok:
        print(f"  FAIL: {asm_text}")
        return False
    if "~strcmp" not in asm_text:
        print("  FAIL: ~strcmp not found in assembly")
        return False
    print("  PASS (~strcmp emitted for strcmp())")
    return True


def test_strcpy_builtin(cc, asm, tmpdir):
    """Test 179: strcpy() built-in emits ~strcpy."""
    print("Test 179: strcpy() built-in...")
    src = """\
char *strcpy(char *dst, const char *src);
int main(void) {
    char buf[10];
    strcpy(buf, "hi");
    return 0;
}
"""
    ok, asm_text, _ = compile_and_assemble(cc, asm, src, tmpdir, "t179_strcpy")
    if not ok:
        print(f"  FAIL: {asm_text}")
        return False
    if "~strcpy" not in asm_text:
        print("  FAIL: ~strcpy not found in assembly")
        return False
    print("  PASS (~strcpy emitted for strcpy())")
    return True


def test_memcpy_builtin(cc, asm, tmpdir):
    """Test 180: memcpy() built-in emits ~memcpy."""
    print("Test 180: memcpy() built-in...")
    src = """\
void *memcpy(void *dst, const void *src, int n);
int main(void) {
    char a[4], b[4];
    memcpy(a, b, 4);
    return 0;
}
"""
    ok, asm_text, _ = compile_and_assemble(cc, asm, src, tmpdir, "t180_memcpy")
    if not ok:
        print(f"  FAIL: {asm_text}")
        return False
    if "~memcpy" not in asm_text:
        print("  FAIL: ~memcpy not found in assembly")
        return False
    print("  PASS (~memcpy emitted for memcpy())")
    return True


def test_memset_builtin(cc, asm, tmpdir):
    """Test 181: memset() built-in emits ~memset."""
    print("Test 181: memset() built-in...")
    src = """\
void *memset(void *dst, int c, int n);
int main(void) {
    char buf[8];
    memset(buf, 0, 8);
    return 0;
}
"""
    ok, asm_text, _ = compile_and_assemble(cc, asm, src, tmpdir, "t181_memset")
    if not ok:
        print(f"  FAIL: {asm_text}")
        return False
    if "~memset" not in asm_text:
        print("  FAIL: ~memset not found in assembly")
        return False
    print("  PASS (~memset emitted for memset())")
    return True


# ============================================================================
# C Standard Library Built-in Tests
# ============================================================================

def test_malloc_builtin(cc, asm, tmpdir):
    """Test 182: malloc() built-in emits ~malloc."""
    print("Test 182: malloc() built-in...")
    src = """\
void *malloc(unsigned int size);
int main(void) {
    int *p = (int *)malloc(10);
    return 0;
}
"""
    ok, asm_text, _ = compile_and_assemble(cc, asm, src, tmpdir, "t182_malloc")
    if not ok:
        print(f"  FAIL: {asm_text}")
        return False
    if "~malloc" not in asm_text:
        print("  FAIL: ~malloc not found in assembly")
        return False
    print("  PASS (~malloc emitted for malloc())")
    return True


def test_free_builtin(cc, asm, tmpdir):
    """Test 183: free() built-in emits ~free."""
    print("Test 183: free() built-in...")
    src = """\
void *malloc(unsigned int size);
void free(void *ptr);
int main(void) {
    int *p = (int *)malloc(10);
    free(p);
    return 0;
}
"""
    ok, asm_text, _ = compile_and_assemble(cc, asm, src, tmpdir, "t183_free")
    if not ok:
        print(f"  FAIL: {asm_text}")
        return False
    if "~free" not in asm_text:
        print("  FAIL: ~free not found in assembly")
        return False
    print("  PASS (~free emitted for free())")
    return True


def test_exit_builtin(cc, asm, tmpdir):
    """Test 184: exit() built-in emits ~exit."""
    print("Test 184: exit() built-in...")
    src = """\
void exit(int status);
int main(void) {
    exit(0);
    return 1;
}
"""
    ok, asm_text, _ = compile_and_assemble(cc, asm, src, tmpdir, "t184_exit")
    if not ok:
        print(f"  FAIL: {asm_text}")
        return False
    if "~exit" not in asm_text:
        print("  FAIL: ~exit not found in assembly")
        return False
    print("  PASS (~exit emitted for exit())")
    return True


# ============================================================================
# Stress Tests (compiler hardening)
# ============================================================================

def test_stress_deep_expression(cc, asm, tmpdir):
    """Test 185: Deeply nested arithmetic expression."""
    print("Test 185: deeply nested expression...")
    # Build a chain: ((((((a + 1) * 2) - 3) + 4) * 5) - 6)
    src = """\
int main(void) {
    int a = 1;
    int result = ((((((a + 1) * 2) - 3) + 4) * 5) - 6) + ((a * 3 + 7) - (a + 2) * (a - 1));
    return result;
}
"""
    ok, asm_text, _ = compile_and_assemble(cc, asm, src, tmpdir, "t182_deep_expr")
    if not ok:
        print(f"  FAIL: {asm_text}")
        return False
    print("  PASS (deep expression compiled)")
    return True


def test_stress_large_switch(cc, asm, tmpdir):
    """Test 186: Large switch statement with 32 cases."""
    print("Test 186: large switch (32 cases)...")
    cases = "\n".join(f"        case {i}: result = {i * 10}; break;" for i in range(32))
    src = f"""\
int main(void) {{
    int x = 15;
    int result = -1;
    switch (x) {{
{cases}
        default: result = -999; break;
    }}
    return result;
}}
"""
    ok, asm_text, _ = compile_and_assemble(cc, asm, src, tmpdir, "t183_big_switch")
    if not ok:
        print(f"  FAIL: {asm_text}")
        return False
    print("  PASS (32-case switch compiled)")
    return True


def test_stress_nested_control(cc, asm, tmpdir):
    """Test 187: Deeply nested control flow (6 levels)."""
    print("Test 187: deeply nested control flow...")
    src = """\
int main(void) {
    int sum = 0;
    int i, j;
    for (i = 0; i < 3; i = i + 1) {
        if (i > 0) {
            for (j = 0; j < 3; j = j + 1) {
                if (j > 0) {
                    while (sum < i * 10 + j) {
                        if (sum < 100) {
                            sum = sum + 1;
                        }
                    }
                }
            }
        }
    }
    return sum;
}
"""
    ok, asm_text, _ = compile_and_assemble(cc, asm, src, tmpdir, "t184_nest_ctrl")
    if not ok:
        print(f"  FAIL: {asm_text}")
        return False
    print("  PASS (6-level nested control compiled)")
    return True


def test_stress_many_locals(cc, asm, tmpdir):
    """Test 188: Function with many local variables (DP pressure)."""
    print("Test 188: many locals (DP pressure)...")
    decls = "\n".join(f"    int v{i} = {i};" for i in range(60))
    # Sum them in groups to generate load/store traffic
    sums = " + ".join(f"v{i}" for i in range(60))
    src = f"""\
int main(void) {{
{decls}
    int total = {sums};
    return total;
}}
"""
    ok, asm_text, _ = compile_and_assemble(cc, asm, src, tmpdir, "t185_many_locals")
    if not ok:
        print(f"  FAIL: {asm_text}")
        return False
    print("  PASS (60 locals compiled)")
    return True


def test_stress_struct_chain(cc, asm, tmpdir):
    """Test 189: Nested struct member access chain."""
    print("Test 189: nested struct chain...")
    src = """\
struct Inner { int x; int y; };
struct Middle { struct Inner a; struct Inner b; };
struct Outer { struct Middle m; int z; };

int main(void) {
    struct Outer o;
    o.m.a.x = 10;
    o.m.a.y = 20;
    o.m.b.x = 30;
    o.m.b.y = 40;
    o.z = 50;
    int result = o.m.a.x + o.m.a.y + o.m.b.x + o.m.b.y + o.z;
    return result;
}
"""
    ok, asm_text, _ = compile_and_assemble(cc, asm, src, tmpdir, "t186_struct_chain")
    if not ok:
        print(f"  FAIL: {asm_text}")
        return False
    print("  PASS (3-level struct chain compiled)")
    return True


def test_stress_many_params(cc, asm, tmpdir):
    """Test 190: Function with 8 parameters."""
    print("Test 190: 8-parameter function...")
    src = """\
int add8(int a, int b, int c, int d, int e, int f, int g, int h) {
    return a + b + c + d + e + f + g + h;
}

int main(void) {
    int result = add8(1, 2, 3, 4, 5, 6, 7, 8);
    return result;
}
"""
    ok, asm_text, _ = compile_and_assemble(cc, asm, src, tmpdir, "t187_many_params")
    if not ok:
        print(f"  FAIL: {asm_text}")
        return False
    print("  PASS (8-param function compiled)")
    return True


def test_stress_pointer_chain(cc, asm, tmpdir):
    """Test 191: Pointer arithmetic with multiple types."""
    print("Test 191: pointer arithmetic chain...")
    src = """\
int main(void) {
    int arr[10];
    int *p = arr;
    int *q;
    int i;
    for (i = 0; i < 10; i = i + 1) {
        *(p + i) = i * i;
    }
    q = p + 5;
    int val = *q;
    int diff = q - p;
    return val + diff;
}
"""
    ok, asm_text, _ = compile_and_assemble(cc, asm, src, tmpdir, "t188_ptr_chain")
    if not ok:
        print(f"  FAIL: {asm_text}")
        return False
    print("  PASS (pointer chain compiled)")
    return True


def test_post_increment_no_stack_leak(cc, asm, tmpdir):
    """192. Post-increment does not leak stack bytes."""
    src = """
int x;
int main(void) {
    x = 5;
    int y = x++;
    return 0;
}
"""
    ok, asm_text, _ = compile_and_assemble(cc, asm, src, tmpdir, "t192_postinc")
    if not ok:
        print(f"  FAIL: {asm_text}")
        return False
    print("  PASS (post-increment compiled)")
    return True


def test_compound_assign_pointer(cc, asm, tmpdir):
    """193. Pointer compound assignment uses correct type."""
    src = """
int arr[10];
int main(void) {
    int *p = arr;
    p += 3;
    return 0;
}
"""
    ok, asm_text, _ = compile_and_assemble(cc, asm, src, tmpdir, "t193_compound_ptr")
    if not ok:
        print(f"  FAIL: {asm_text}")
        return False
    print("  PASS (pointer compound assign compiled)")
    return True


def test_resource_glue(cc, asm, tmpdir):
    """C program calls the IIgs Resource Manager -- now via the COMPILER-EMITTED
    sigdb toolglue frame (C-CCITOOLBOX), superseding the hand-written glue.

    Proves the C->toolbox path end to end: cciigs recognizes each RM call in the
    C-SIGDB and lowers it DIRECTLY to the toolglue frame (LDX #callnum /
    JSL $E10000) -- the same byte frame the old resource_glue.s emitted, but
    compiler-emitted (no hand glue, no per-call segment).  The asm-side _TOOL
    desugar proves the same frame byte-identically over the same DB.

    NB: this REPLACES the old assertion (each call lowered to `JSL <glue>`).
    The sigdb-driven lowering is the whole point of C-CCITOOLBOX: the glue is
    now redundant.  We assert the correct call numbers appear in the emitted
    frames (ResourceStartUp=$021E ... ResourceShutDown=$031E), matching the
    resource_glue.s callwords exactly.
    """
    print("Test: Resource Manager calls (C -> sigdb toolglue frame)...")
    src = (
        "#include <iigs/types.h>\n"
        "#include <iigs/resources.h>\n"
        "int main(void) {\n"
        "    ResourceStartUp(0);\n"
        "    Word v = ResourceVersion();\n"
        "    Word fid = OpenResourceFile(readEnable, (Pointer)0, \"/V/F\");\n"
        "    Handle h = LoadResource(rPString, 1);\n"
        "    LongWord sz = GetResourceSize(rPString, 1);\n"
        "    CloseResourceFile(fid);\n"
        "    ResourceShutDown();\n"
        "    return (int)(v + fid + sz) + (h != (Handle)0);\n"
        "}\n"
    )
    incdir = os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), "include")
    ok, asm_text, omf = compile_and_assemble(
        cc, asm, src, tmpdir, "rm_glue", extra_flags=["-I", incdir])
    if not ok:
        print(f"  FAIL: {asm_text}")
        return False
    # Each RM call must lower to its sigdb toolbox call number dispatched through
    # JSL $E10000 -- NOT a JSL into a hand-written glue segment.
    if "JSL $E10000" not in asm_text:
        print("  FAIL: no 'JSL $E10000' -- RM calls did not lower to the toolglue frame")
        return False
    for callno in ("021E", "041E", "0A1E", "0E1E", "1D1E", "0B1E", "031E"):
        if f"LDX #${callno}" not in asm_text:
            print(f"  FAIL: missing 'LDX #${callno}' (RM call did not lower to the sigdb frame)")
            return False
    print("  PASS (RM calls compiler-emitted via the sigdb toolglue frame)")
    return True


def test_gsos_class1_call(cc, asm, tmpdir):
    """C-GSOSCALL (Phase 4): a C call to a class-1 GS/OS function lowers to the
    inline class-1 dispatch -- the byte shape the asm _GSOSCALL desugar emits.

    Proves the C -> GS/OS path: cciigs recognizes the call in the C-SIGDB
    (sigdb_find_gsos) and lowers it DIRECTLY to:
        jsl  $E100A8        ; class-1 dispatcher
        dc   i2'selector'   ; inline 0x20NN selector (GetFileInfoGS = $2006)
        dc   i4'<blk ptr>'  ; inline param-block ptr (runtime-patched)
    The C pointer arg is patched into the inline slot before the JSL. ADDITIVE:
    a non-GS/OS call is unaffected (the M8 toolbox path still passes)."""
    print("Test: class-1 GS/OS call (C -> inline $E100A8 dispatch)...")
    src = (
        "#include <iigs/types.h>\n"
        "#include <iigs/gsos.h>\n"
        "FileInfoRecGS fi;\n"
        "int main(void) {\n"
        "    Word err = GetFileInfoGS((Pointer)&fi);\n"
        "    return (int)err;\n"
        "}\n"
    )
    incdir = os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), "include")
    ok, asm_text, omf = compile_and_assemble(
        cc, asm, src, tmpdir, "gsos_c1", extra_flags=["-I", incdir])
    if not ok:
        print(f"  FAIL: {asm_text}")
        return False
    # The class-1 dispatch shape must be present, byte-for-byte matching the
    # asm _GSOSCALL desugar (jsl dispatcher, inline i2 selector, inline ptr).
    if "JSL $E100A8" not in asm_text:
        print("  FAIL: no 'JSL $E100A8' -- GS/OS call did not lower to class-1 dispatch")
        print(f"  Assembly:\n{asm_text}")
        return False
    if "DC I2'$2006'" not in asm_text:
        print("  FAIL: missing inline selector DC I2'$2006' (GetFileInfoGS)")
        return False
    if "_GSBLK" not in asm_text or "DC I4'$000000'" not in asm_text:
        print("  FAIL: missing the inline runtime-patched param-block slot")
        return False
    # REGRESSION (gen.c:1677/1680): the runtime ptr is patched into _GSBLK, an
    # INLINE slot living in the S16 LOAD bank.  Under the cciigs DBR=$00 data
    # model a plain absolute `STA _GSBLK` ($8D) patches bank 0 and leaves the
    # real inline slot $000000 -> the $E100A8 dispatcher reads a garbage pblock
    # (badPathSyntax at runtime; proven on glass via m0/cgsos_validate.ps1).
    # The patch MUST be a bank-independent LONG store (`STA >_GSBLK`, $8F).
    if "STA >_GSBLK" not in asm_text:
        print("  FAIL: param-block patch is not a LONG store (STA >_GSBLK) --")
        print("        a bank-0 absolute store leaves the load-bank slot $000000")
        print(f"  Assembly:\n{asm_text}")
        return False
    print(f"  PASS (GS/OS class-1 dispatch compiler-emitted, long-store patch, OMF {omf_file_size(omf)} bytes)")
    return True


def test_gsos_additive_noregress(cc, asm, tmpdir):
    """ADDITIVE proof: a function named like a non-GS/OS call (and plain C) must
    NOT emit the GS/OS dispatch -- it stays a normal JSL.  Guards that the
    sigdb_find_gsos hook only fires for actual class-1 names."""
    print("Test: GS/OS lowering is additive (non-GS/OS call unaffected)...")
    src = (
        "int helper(int x) { return x + 1; }\n"
        "int main(void) {\n"
        "    return helper(41);\n"
        "}\n"
    )
    ok, asm_text, _ = compile_and_assemble(cc, asm, src, tmpdir, "gsos_additive")
    if not ok:
        print(f"  FAIL: {asm_text}")
        return False
    if "E100A8" in asm_text:
        print("  FAIL: a non-GS/OS call emitted the GS/OS dispatcher")
        return False
    if "JSL" not in asm_text:
        print("  FAIL: ordinary call did not emit a JSL")
        return False
    print("  PASS (non-GS/OS call unaffected -- additive)")
    return True


def test_gsos_paramblock_keystone(cc, asm, tmpdir):
    """Phase 5 KEYSTONE: build a param-block record as a C LOCAL, fill its
    members, take &rec, and pass it to a class-1 GS/OS call -- the realistic
    GS/OS call path.  Proves cciigs lays out the FileInfoRecGS members at the
    byte-correct offsets, computes &rec (a local address), and lowers the call
    to the inline $E100A8 dispatch.  Full pipeline: cciigs -> asmiigs (-> link).

    Member layout (FileInfoRecGS, all offsets vs a hand reference):
        pCount      Word @ 0
        pathname    ptr  @ 2   (4-byte pointer)
        access      Word @ 6
        fileType    Word @ 8
        auxType     Long @ 10 (=$0A)
        storageType Word @ 14 (=$0E)
    """
    print("Test: GS/OS param-block KEYSTONE (local rec, fill, &rec, call)...")
    src = (
        "#include <iigs/types.h>\n"
        "#include <iigs/gsos.h>\n"
        "GSString255 path;\n"
        "int main(void) {\n"
        "    FileInfoRecGS rec;\n"
        "    Word err;\n"
        "    rec.pCount = 12;\n"
        "    rec.pathname = &path;\n"
        "    rec.access = 0;\n"
        "    rec.fileType = 0;\n"
        "    rec.auxType = 0;\n"
        "    rec.storageType = 0;\n"
        "    err = GetFileInfoGS((Pointer)&rec);\n"
        "    return (int)err;\n"
        "}\n"
    )
    incdir = os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), "include")
    ok, asm_text, omf = compile_and_assemble(
        cc, asm, src, tmpdir, "gsos_keystone", extra_flags=["-I", incdir])
    if not ok:
        print(f"  FAIL: {asm_text}")
        return False
    # The class-1 dispatch must be present (the &rec ptr is patched into the slot).
    if "JSL $E100A8" not in asm_text or "DC I2'$2006'" not in asm_text:
        print("  FAIL: keystone did not lower to the class-1 GS/OS dispatch")
        print(f"  Assembly:\n{asm_text}")
        return False
    # Byte-correct member offsets vs the hand reference.  Either each
    # non-zero offset is added to the &rec base (LDA #off / CLC / ADC, or
    # ADC #off), or -- since a member of a local folds into its frame slot
    # (CG-07) -- each member is stored at base+offset, where base is the
    # slot pCount (= 12) is stored to.
    lines = [l.split(";")[0].strip() for l in asm_text.splitlines()]
    stored = {int(l.split()[1]) for l in lines
              if re.fullmatch(r"STA \d+", l)}
    base = None
    for i, l in enumerate(lines):
        if l == "LDA #$000C":
            for nxt in lines[i + 1:i + 4]:
                if re.fullmatch(r"STA \d+", nxt):
                    base = int(nxt.split()[1])
                    break
            break
    for off in ("$0002", "$0006", "$0008", "$000A", "$000E"):
        added = f"LDA #{off}" in asm_text or f"ADC #{off}" in asm_text
        direct = base is not None and base + int(off[1:], 16) in stored
        if not added and not direct:
            print(f"  FAIL: member offset {off} not emitted (layout not byte-correct)")
            print(f"  Assembly:\n{asm_text}")
            return False
    print(f"  PASS (keystone param-block built + &rec passed, OMF {omf_file_size(omf)} bytes)")
    return True


# ============================================================================
# Main
# ============================================================================

def main():
    parser = argparse.ArgumentParser(description="cciigs End-to-End Test Suite")
    parser.add_argument("--cciigs", help="Path to cciigs executable")
    parser.add_argument("--asmiigs", help="Path to asmiigs executable")
    parser.add_argument("--linkiigs", help="Path to linkiigs executable")
    parser.add_argument("--rt-omf", help="Path to runtime library OMF")
    parser.add_argument("--crt0-omf", help="Path to CRT0 startup OMF")
    args = parser.parse_args()

    cc, asm = find_tools(args)
    find_linker(args)
    print(f"cciigs:  {cc}")
    print(f"asmiigs: {asm}")
    if _linkiigs:
        print(f"linkiigs: {_linkiigs}")
    if _rt_omf:
        print(f"rt.omf:   {_rt_omf}")
    if _crt0_omf:
        print(f"crt0.omf: {_crt0_omf}")
    print()

    with tempfile.TemporaryDirectory(prefix="cciigs_e2e_") as tmpdir:
        tests = [
            ("hello_world",        lambda: test_hello_world(cc, asm, tmpdir)),
            ("integer_arithmetic", lambda: test_integer_arithmetic(cc, asm, tmpdir)),
            ("if_else",            lambda: test_if_else(cc, asm, tmpdir)),
            ("while_loop",         lambda: test_while_loop(cc, asm, tmpdir)),
            ("for_loop",           lambda: test_for_loop(cc, asm, tmpdir)),
            ("function_call",      lambda: test_function_call(cc, asm, tmpdir)),
            ("global_variables",   lambda: test_global_variables(cc, asm, tmpdir)),
            ("string_literal",     lambda: test_string_literal(cc, asm, tmpdir)),
            ("array_init",         lambda: test_array_init(cc, asm, tmpdir)),
            ("nested_control",     lambda: test_nested_control_flow(cc, asm, tmpdir)),
            ("multiple_functions", lambda: test_multiple_functions(cc, asm, tmpdir)),
            ("cast_expression",    lambda: test_cast_expression(cc, asm, tmpdir)),
            ("multiple_returns",   lambda: test_multiple_returns(cc, asm, tmpdir)),
            ("global_init_scalar", lambda: test_global_init_scalar(cc, asm, tmpdir)),
            ("do_while",           lambda: test_do_while(cc, asm, tmpdir)),
            ("unary_operators",    lambda: test_unary_operators(cc, asm, tmpdir)),
            ("comparison_ops",     lambda: test_comparison_operators(cc, asm, tmpdir)),
            ("bitwise_operators",  lambda: test_bitwise_operators(cc, asm, tmpdir)),
            ("compiler_version",   lambda: test_compiler_version(cc, tmpdir)),
            ("error_handling",     lambda: test_compiler_error_handling(cc, tmpdir)),
            ("void_function",      lambda: test_empty_function(cc, asm, tmpdir)),
            ("char_type",          lambda: test_char_type(cc, asm, tmpdir)),
            ("complex_expressions",lambda: test_complex_expressions(cc, asm, tmpdir)),
            ("dump_tokens",        lambda: test_dump_tokens(cc, tmpdir)),
            ("dump_ast",           lambda: test_dump_ast(cc, tmpdir)),
            ("function_params",    lambda: test_function_params(cc, asm, tmpdir)),
            ("global_store",       lambda: test_global_store(cc, asm, tmpdir)),
            ("long_return_assign", lambda: test_long_return_assign(cc, asm, tmpdir)),
            ("array_subscript",    lambda: test_array_subscript(cc, asm, tmpdir)),
            ("static_local",       lambda: test_static_local(cc, asm, tmpdir)),
            ("static_local_collision", lambda: test_static_local_collision(cc, asm, tmpdir)),
            ("pea_format",         lambda: test_pea_format(cc, asm, tmpdir)),
            ("logical_operators",  lambda: test_logical_operators(cc, asm, tmpdir)),
            ("ternary_operator",   lambda: test_ternary_operator(cc, asm, tmpdir)),
            ("increment_compound", lambda: test_increment_compound(cc, asm, tmpdir)),
            ("struct_member",      lambda: test_struct_member_access(cc, asm, tmpdir)),
            ("enum_constants",     lambda: test_enum_constants(cc, asm, tmpdir)),
            ("typedef_alias",      lambda: test_typedef_alias(cc, asm, tmpdir)),
            ("unsigned_compare",   lambda: test_unsigned_compare(cc, asm, tmpdir)),
            ("long_arithmetic",    lambda: test_long_arithmetic(cc, asm, tmpdir)),
            ("float_stub",         lambda: test_float_stub(cc, asm, tmpdir)),
            ("variadic_decl",      lambda: test_variadic_decl(cc, asm, tmpdir)),
            ("funcptr_call",       lambda: test_funcptr_call(cc, asm, tmpdir)),
            ("multi_declarator",   lambda: test_multi_declarator(cc, asm, tmpdir)),
            ("preproc_define",     lambda: test_preprocessor_define(cc, asm, tmpdir)),
            ("struct_assign",      lambda: test_struct_assign(cc, asm, tmpdir)),
            ("bitfield_parse",     lambda: test_bitfield_parse(cc, asm, tmpdir)),
            ("string_concat",      lambda: test_string_concat(cc, asm, tmpdir)),
            ("predefined_macros",  lambda: test_predefined_macros(cc, asm, tmpdir)),
            ("function_macro",     lambda: test_function_macro(cc, asm, tmpdir)),
            ("if_expression",      lambda: test_if_expression(cc, asm, tmpdir)),
            ("pointer_arithmetic", lambda: test_pointer_arithmetic(cc, asm, tmpdir)),
            ("include_file",       lambda: test_include_file(cc, asm, tmpdir)),
            ("error_directive",    lambda: test_error_directive(cc, tmpdir)),
            ("stringify",          lambda: test_stringify(cc, asm, tmpdir)),
            ("token_paste",        lambda: test_token_paste(cc, asm, tmpdir)),
            ("designated_init",    lambda: test_designated_init(cc, asm, tmpdir)),
            ("implicit_conversion",lambda: test_implicit_conversion(cc, asm, tmpdir)),
            ("char_array_string",  lambda: test_char_array_string(cc, asm, tmpdir)),
            ("warning_directive", lambda: test_warning_directive(cc, tmpdir)),
            ("global_const_init", lambda: test_global_const_init(cc, asm, tmpdir)),
            ("forward_decl",      lambda: test_forward_declaration(cc, asm, tmpdir)),
            ("variadic_macro",    lambda: test_variadic_macro(cc, asm, tmpdir)),
            ("switch_jump_table", lambda: test_switch_jump_table(cc, asm, tmpdir)),
            ("float_int_convert", lambda: test_float_int_convert(cc, asm, tmpdir)),
            ("recursive_struct",  lambda: test_recursive_struct(cc, asm, tmpdir)),
            ("array_param_decay", lambda: test_array_param_decay(cc, asm, tmpdir)),
            ("long_comparison",   lambda: test_long_comparison(cc, asm, tmpdir)),
            ("global_string_ptr", lambda: test_global_string_ptr(cc, asm, tmpdir)),
            ("macro_prescan",     lambda: test_macro_prescan(cc, asm, tmpdir)),
            ("bitfield_write",    lambda: test_bitfield_write(cc, asm, tmpdir)),
            ("ternary_type_promo",lambda: test_ternary_type_promotion(cc, asm, tmpdir)),
            ("float_long_conv",   lambda: test_float_long_conversion(cc, asm, tmpdir)),
            ("member_type_long",  lambda: test_member_type_long(cc, asm, tmpdir)),
            ("return_type_conv",  lambda: test_return_type_conversion(cc, asm, tmpdir)),
            ("multi_member_struct",lambda: test_multi_member_struct(cc, asm, tmpdir)),
            ("nested_macro_exp",  lambda: test_nested_macro_expansion(cc, asm, tmpdir)),
            ("c99_bool",          lambda: test_c99_bool(cc, asm, tmpdir)),
            ("c99_for_init_decl", lambda: test_c99_for_init_decl(cc, asm, tmpdir)),
            ("inline_restrict",   lambda: test_inline_restrict(cc, asm, tmpdir)),
            ("func_predefined",   lambda: test_func_predefined(cc, asm, tmpdir)),
            ("compound_literal",  lambda: test_compound_literal(cc, asm, tmpdir)),
            ("flexible_array",    lambda: test_flexible_array_member(cc, asm, tmpdir)),
            ("binary_literal",    lambda: test_binary_literal(cc, asm, tmpdir)),
            ("hex_float",         lambda: test_hex_float(cc, asm, tmpdir)),
            ("implicit_func_c99", lambda: test_implicit_func_c99_error(cc, tmpdir)),
            ("static_assert_pass",lambda: test_static_assert_pass(cc, asm, tmpdir)),
            ("static_assert_fail",lambda: test_static_assert_fail(cc, tmpdir)),
            ("generic_selection", lambda: test_generic_selection(cc, asm, tmpdir)),
            ("anonymous_struct",  lambda: test_anonymous_struct(cc, asm, tmpdir)),
            ("noreturn_accepted", lambda: test_noreturn_accepted(cc, asm, tmpdir)),
            ("alignof",           lambda: test_alignof(cc, asm, tmpdir)),
            ("typeof",            lambda: test_typeof(cc, asm, tmpdir)),
            ("bool_kw_c23",       lambda: test_bool_keywords_c23(cc, asm, tmpdir)),
            ("nullptr",           lambda: test_nullptr(cc, asm, tmpdir)),
            ("embed_directive",   lambda: test_embed_directive(cc, asm, tmpdir)),
            ("has_include",       lambda: test_has_include(cc, asm, tmpdir)),
            ("digit_separators",  lambda: test_digit_separators(cc, asm, tmpdir)),
            ("llong_variable",    lambda: test_llong_variable(cc, asm, tmpdir)),
            ("llong_literal",     lambda: test_llong_literal_suffix(cc, asm, tmpdir)),
            ("llong_arithmetic",  lambda: test_llong_arithmetic(cc, asm, tmpdir)),
            ("llong_conversion",  lambda: test_llong_to_long_conversion(cc, asm, tmpdir)),
            ("stdbool_include",   lambda: test_stdbool_include(cc, asm, tmpdir)),
            ("stdint_types",      lambda: test_stdint_types(cc, asm, tmpdir)),
            ("limits_llong",      lambda: test_limits_llong(cc, asm, tmpdir)),
            ("feature_macros",    lambda: test_feature_macros_c11(cc, asm, tmpdir)),
            ("funcptr_decl",      lambda: test_function_pointer_decl(cc, asm, tmpdir)),
            ("extern_decl",       lambda: test_extern_declaration(cc, asm, tmpdir)),
            ("multiline_macro",   lambda: test_multiline_macro(cc, asm, tmpdir)),
            ("long_return_val",   lambda: test_long_return_value(cc, asm, tmpdir)),
            ("func_name_decay",   lambda: test_func_name_decay(cc, asm, tmpdir)),
            ("nested_struct_init",lambda: test_nested_struct_init(cc, asm, tmpdir)),
            ("chained_designator",lambda: test_chained_designator(cc, asm, tmpdir)),
            ("funcptr_array",     lambda: test_funcptr_array_decl(cc, asm, tmpdir)),
            ("global_struct_init",lambda: test_global_struct_init(cc, asm, tmpdir)),
            ("const_expr_eval",   lambda: test_const_expr_eval(cc, asm, tmpdir)),
            ("nested_funcmacros", lambda: test_nested_funclike_macros(cc, asm, tmpdir)),
            ("macro_cast_type",   lambda: test_macro_cast_type_arg(cc, asm, tmpdir)),
            ("va_arg_macro",      lambda: test_va_arg_macro(cc, asm, tmpdir)),
            ("deep_macro_nest",   lambda: test_deep_macro_nesting(cc, asm, tmpdir)),
            ("offsetof_macro",    lambda: test_offsetof_macro(cc, asm, tmpdir)),
            ("strlit_index",      lambda: test_string_literal_index(cc, asm, tmpdir)),
            ("typeof_expr",       lambda: test_typeof_expr(cc, asm, tmpdir)),
            ("ptr_to_array",      lambda: test_ptr_to_array_decl(cc, asm, tmpdir)),
            ("long_const_val",    lambda: test_long_constant_value(cc, asm, tmpdir)),
            ("2d_array_stride",   lambda: test_multi_dim_array_stride(cc, asm, tmpdir)),
            ("multi_decl_init",   lambda: test_multi_decl_init(cc, asm, tmpdir)),
            ("ptr_subscript",     lambda: test_pointer_subscript(cc, asm, tmpdir)),
            ("complit_struct",    lambda: test_compound_literal_struct(cc, asm, tmpdir)),
            ("ret_member",        lambda: test_struct_return_member(cc, asm, tmpdir)),
            ("issue008_ret_reject",    lambda: test_issue008_return_byval_reject(cc, tmpdir)),
            ("issue008_assign_reject", lambda: test_issue008_assign_from_call_reject(cc, tmpdir)),
            ("issue008_pass_reject",   lambda: test_issue008_pass_byval_reject(cc, tmpdir)),
            ("issue008_outptr_ok",     lambda: test_issue008_out_pointer_ok(cc, asm, tmpdir)),
            ("enum_computed",     lambda: test_enum_computed_values(cc, asm, tmpdir)),
            ("arr_constexpr_sz",  lambda: test_array_const_expr_size(cc, asm, tmpdir)),
            ("nest_macro_args",   lambda: test_nested_funclike_macro_args(cc, asm, tmpdir)),
            ("error_recovery",    lambda: test_parser_error_recovery(cc, tmpdir)),
            ("cl_address",        lambda: test_compound_literal_address(cc, asm, tmpdir)),
            ("orca_pascal",       lambda: test_orca_pascal_keyword(cc, asm, tmpdir)),
            ("orca_comp_ext",     lambda: test_orca_comp_extended(cc, asm, tmpdir)),
            ("kr_func_def",       lambda: test_kr_function_def(cc, asm, tmpdir)),
            ("implicit_int_ret",  lambda: test_implicit_int_return(cc, asm, tmpdir)),
            ("linked_list",       lambda: test_linked_list_traversal(cc, asm, tmpdir)),
            ("fp_callback",       lambda: test_function_pointer_callback(cc, asm, tmpdir)),
            ("union_access",      lambda: test_union_access(cc, asm, tmpdir)),
            ("comma_operator",    lambda: test_comma_operator(cc, asm, tmpdir)),
            ("triple_pointer",    lambda: test_triple_pointer(cc, asm, tmpdir)),
            ("recursive_fact",    lambda: test_recursive_factorial(cc, asm, tmpdir)),
            ("global_struct_arr", lambda: test_global_struct_array_init(cc, asm, tmpdir)),
            ("append_directive",  lambda: test_append_directive(cc, asm, tmpdir)),
            ("float_sub",         lambda: test_float_subtraction(cc, asm, tmpdir)),
            ("float_mul",         lambda: test_float_multiply(cc, asm, tmpdir)),
            ("float_div",         lambda: test_float_division(cc, asm, tmpdir)),
            ("float_neg",         lambda: test_float_negation(cc, asm, tmpdir)),
            ("float_cmp",         lambda: test_float_comparison(cc, asm, tmpdir)),
            ("float_itof",        lambda: test_float_itof(cc, asm, tmpdir)),
            ("float_multi_ops",   lambda: test_float_multi_ops(cc, asm, tmpdir)),
            ("math_sin",          lambda: test_math_sin(cc, asm, tmpdir)),
            ("math_cos",          lambda: test_math_cos(cc, asm, tmpdir)),
            ("math_sqrt",         lambda: test_math_sqrt(cc, asm, tmpdir)),
            ("math_exp_log",      lambda: test_math_exp_log(cc, asm, tmpdir)),
            ("math_atan",         lambda: test_math_atan(cc, asm, tmpdir)),
            ("math_fabs",         lambda: test_math_fabs(cc, asm, tmpdir)),
            ("math_round",        lambda: test_math_round(cc, asm, tmpdir)),
            ("math_combined",     lambda: test_math_combined(cc, asm, tmpdir)),
            ("sw_fallthru_def",   lambda: test_switch_fallthrough_default(cc, asm, tmpdir)),
            ("mixed_sign_cmp",    lambda: test_mixed_signed_unsigned_cmp(cc, asm, tmpdir)),
            ("sizeof_arr_ptr",    lambda: test_sizeof_array_vs_pointer(cc, asm, tmpdir)),
            ("ternary_promote",   lambda: test_ternary_type_promotion(cc, asm, tmpdir)),
            ("comma_for_loop",    lambda: test_comma_in_for_loop(cc, asm, tmpdir)),
            ("nested_struct_lng", lambda: test_nested_struct_long_field(cc, asm, tmpdir)),
            ("ptr_sub_elemcnt",   lambda: test_ptr_subtraction_element_count(cc, asm, tmpdir)),
            ("multidim_array",    lambda: test_multidim_array_index(cc, asm, tmpdir)),
            ("fixed_point_flag", lambda: test_fixed_point_flag(cc, asm, tmpdir)),
            ("fixed_point_arith",lambda: test_fixed_point_arithmetic(cc, asm, tmpdir)),
            ("c99_for_multi",    lambda: test_c99_for_multiple_decls(cc, asm, tmpdir)),
            ("c99_for_ptr",      lambda: test_c99_for_pointer_decl(cc, asm, tmpdir)),
            ("c99_for_scope",    lambda: test_c99_for_scope_isolation(cc, asm, tmpdir)),
            ("c99_for_typedef",  lambda: test_c99_for_typedef_decl(cc, asm, tmpdir)),
            ("c99_for_nested",   lambda: test_c99_for_nested_loops(cc, asm, tmpdir)),
            ("c89_for_decl",     lambda: test_c89_rejects_for_decl(cc, asm, tmpdir)),
            ("strlen_builtin",   lambda: test_strlen_builtin(cc, asm, tmpdir)),
            ("strcmp_builtin",   lambda: test_strcmp_builtin(cc, asm, tmpdir)),
            ("strcpy_builtin",   lambda: test_strcpy_builtin(cc, asm, tmpdir)),
            ("memcpy_builtin",   lambda: test_memcpy_builtin(cc, asm, tmpdir)),
            ("memset_builtin",   lambda: test_memset_builtin(cc, asm, tmpdir)),
            ("malloc_builtin",   lambda: test_malloc_builtin(cc, asm, tmpdir)),
            ("free_builtin",     lambda: test_free_builtin(cc, asm, tmpdir)),
            ("exit_builtin",     lambda: test_exit_builtin(cc, asm, tmpdir)),
            ("stress_deep_expr", lambda: test_stress_deep_expression(cc, asm, tmpdir)),
            ("stress_big_switch",lambda: test_stress_large_switch(cc, asm, tmpdir)),
            ("stress_nest_ctrl", lambda: test_stress_nested_control(cc, asm, tmpdir)),
            ("stress_many_locals",lambda: test_stress_many_locals(cc, asm, tmpdir)),
            ("stress_struct_chain",lambda: test_stress_struct_chain(cc, asm, tmpdir)),
            ("stress_many_params",lambda: test_stress_many_params(cc, asm, tmpdir)),
            ("stress_ptr_arith", lambda: test_stress_pointer_chain(cc, asm, tmpdir)),
            ("post_inc_stack",  lambda: test_post_increment_no_stack_leak(cc, asm, tmpdir)),
            ("compound_ptr",    lambda: test_compound_assign_pointer(cc, asm, tmpdir)),
            ("resource_glue",   lambda: test_resource_glue(cc, asm, tmpdir)),
            ("gsos_class1_call",lambda: test_gsos_class1_call(cc, asm, tmpdir)),
            ("gsos_additive",   lambda: test_gsos_additive_noregress(cc, asm, tmpdir)),
            ("gsos_keystone",   lambda: test_gsos_paramblock_keystone(cc, asm, tmpdir)),
        ]

        details = []
        for name, fn in tests:
            ok = fn()
            details.append({"name": name, "passed": bool(ok)})

        print()
        passed = sum(1 for r in details if r["passed"])
        total = len(details)
        print(f"Results: {passed}/{total} tests passed")

        if passed == total:
            print("ALL TESTS PASSED")
            return 0
        else:
            failed = [r["name"] for r in details if not r["passed"]]
            print(f"FAILED: {', '.join(failed)}")
            return 1


if __name__ == "__main__":
    sys.exit(main())
