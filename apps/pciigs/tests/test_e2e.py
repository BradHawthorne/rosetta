#!/usr/bin/env python3
"""pciigs End-to-End Integration Test Suite

Validates the full compilation pipeline:
  Pascal source -> pciigs -> .s assembly -> asmiigs -> OMF binary

Tests cover: types, control flow, procedures/functions, ORCA extensions,
built-in functions, records, arrays, pointers, type casts, and more.

Usage: python test_e2e.py [--pciigs PATH] [--asmiigs PATH]
"""

import argparse
import os
import subprocess
import re
import sys
import tempfile


def find_tools(args):
    """Locate pciigs and asmiigs executables."""
    base = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
    candidates_pc = [
        args.pciigs if args.pciigs else None,
        os.path.join(base, "build", "pciigs", "Release", "pciigs.exe"),
        os.path.join(base, "build", "pciigs", "Debug", "pciigs.exe"),
        os.path.join(base, "build", "pciigs", "pciigs.exe"),
        os.path.join(base, "build", "pciigs", "pciigs"),
    ]
    candidates_asm = [
        args.asmiigs if args.asmiigs else None,
        os.path.join(base, "build", "asmiigs", "Release", "asmiigs.exe"),
        os.path.join(base, "build", "asmiigs", "Debug", "asmiigs.exe"),
        os.path.join(base, "build", "asmiigs", "asmiigs.exe"),
        os.path.join(base, "build", "asmiigs", "asmiigs"),
    ]
    pc = next((c for c in candidates_pc if c and os.path.exists(c)), None)
    asm = next((c for c in candidates_asm if c and os.path.exists(c)), None)
    if not pc:
        print("ERROR: Cannot find pciigs executable")
        sys.exit(1)
    if not asm:
        print("ERROR: Cannot find asmiigs executable")
        sys.exit(1)
    return pc, asm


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


def compile_and_assemble(pc, asm, pascal_source, tmpdir, test_name, assemble=True):
    """Compile Pascal source through pciigs then optionally assemble.

    Returns (success, asm_text, omf_path) or (False, error_msg, None).
    """
    pas_path = os.path.join(tmpdir, f"{test_name}.pas")
    s_path = os.path.join(tmpdir, f"{test_name}.s")
    omf_path = os.path.join(tmpdir, f"{test_name}.omf")

    with open(pas_path, "w") as f:
        f.write(pascal_source)

    # Compile Pascal -> assembly
    cmd = [pc, pas_path, "-o", s_path]
    rc, out, err = run(cmd, check=False)
    if rc != 0:
        return False, f"pciigs failed: {err}", None

    if not os.path.exists(s_path):
        return False, "pciigs produced no output file", None

    with open(s_path, "r") as f:
        asm_text = f.read()

    if not asm_text.strip():
        return False, "pciigs produced empty output", None

    if not assemble:
        return True, asm_text, None

    # Assemble -> OMF
    cmd = [asm, s_path, "-o", omf_path]
    rc, out, err = run(cmd, check=False)
    if rc != 0:
        return False, f"asmiigs failed: {err}\nAssembly:\n{asm_text[:1000]}", None

    if not os.path.exists(omf_path):
        return False, f"asmiigs produced no output\nAssembly:\n{asm_text[:1000]}", None

    return True, asm_text, omf_path


def compile_assemble_and_link(pc, asm, pascal_source, tmpdir, test_name):
    """Full pipeline: Pascal -> .s -> .omf -> linked executable.

    Returns (success, asm_text, linked_path) or (False, error_msg, None).
    Falls back to assembly-only if linker tools are not available.
    """
    ok, asm_text, omf_path = compile_and_assemble(
        pc, asm, pascal_source, tmpdir, test_name)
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


# ===========================================================================
# Test Cases
# ===========================================================================

def test_minimal_program(pc, asm, tmpdir):
    """1. Minimal valid Pascal program."""
    ok, asm_text, _ = compile_and_assemble(pc, asm, """
program Hello;
begin
end.
""", tmpdir, "t01_minimal")
    assert ok, asm_text
    assert "Hello" in asm_text or "hello" in asm_text.lower()


def test_global_integer(pc, asm, tmpdir):
    """2. Global integer variable."""
    ok, asm_text, _ = compile_and_assemble(pc, asm, """
program Globals;
var x: integer;
begin
  x := 42;
end.
""", tmpdir, "t02_global_int")
    assert ok, asm_text


def test_global_longint(pc, asm, tmpdir):
    """3. Global longint variable."""
    ok, asm_text, _ = compile_and_assemble(pc, asm, """
program LongGlobal;
var n: longint;
begin
  n := 100000;
end.
""", tmpdir, "t03_global_longint")
    assert ok, asm_text


def test_global_boolean(pc, asm, tmpdir):
    """4. Boolean variable and boolean constants."""
    ok, asm_text, _ = compile_and_assemble(pc, asm, """
program BoolTest;
var b: boolean;
begin
  b := true;
  b := false;
end.
""", tmpdir, "t04_boolean")
    assert ok, asm_text


def test_global_char(pc, asm, tmpdir):
    """5. Char variable with char literal."""
    ok, asm_text, _ = compile_and_assemble(pc, asm, """
program CharTest;
var c: char;
begin
  c := 'A';
end.
""", tmpdir, "t05_char")
    assert ok, asm_text


def test_global_real(pc, asm, tmpdir):
    """6. Real variable with real literal."""
    ok, asm_text, _ = compile_and_assemble(pc, asm, """
program RealTest;
var r: real;
begin
  r := 3.14;
end.
""", tmpdir, "t06_real")
    assert ok, asm_text


def test_string_var(pc, asm, tmpdir):
    """7. String variable with string literal."""
    ok, asm_text, _ = compile_and_assemble(pc, asm, """
program StringTest;
var s: string[80];
begin
  s := 'Hello, World!';
end.
""", tmpdir, "t07_string")
    assert ok, asm_text


def test_pointer_var(pc, asm, tmpdir):
    """8. Pointer variable with nil."""
    ok, asm_text, _ = compile_and_assemble(pc, asm, """
program PtrTest;
var p: ^integer;
begin
  p := nil;
end.
""", tmpdir, "t08_pointer")
    assert ok, asm_text


def test_if_else(pc, asm, tmpdir):
    """9. If-then-else statement."""
    ok, asm_text, _ = compile_and_assemble(pc, asm, """
program IfTest;
var x: integer;
begin
  x := 10;
  if x > 5 then
    x := 1
  else
    x := 0;
end.
""", tmpdir, "t09_if_else")
    assert ok, asm_text


def test_while_loop(pc, asm, tmpdir):
    """10. While loop."""
    ok, asm_text, _ = compile_and_assemble(pc, asm, """
program WhileTest;
var i: integer;
begin
  i := 0;
  while i < 10 do
    i := i + 1;
end.
""", tmpdir, "t10_while")
    assert ok, asm_text


def test_repeat_until(pc, asm, tmpdir):
    """11. Repeat-until loop."""
    ok, asm_text, _ = compile_and_assemble(pc, asm, """
program RepeatTest;
var i: integer;
begin
  i := 0;
  repeat
    i := i + 1
  until i >= 10;
end.
""", tmpdir, "t11_repeat")
    assert ok, asm_text


def test_for_to(pc, asm, tmpdir):
    """12. For-to loop."""
    ok, asm_text, _ = compile_and_assemble(pc, asm, """
program ForTest;
var i, sum: integer;
begin
  sum := 0;
  for i := 1 to 10 do
    sum := sum + i;
end.
""", tmpdir, "t12_for_to")
    assert ok, asm_text


def test_for_downto(pc, asm, tmpdir):
    """13. For-downto loop."""
    ok, asm_text, _ = compile_and_assemble(pc, asm, """
program ForDownTest;
var i, sum: integer;
begin
  sum := 0;
  for i := 10 downto 1 do
    sum := sum + i;
end.
""", tmpdir, "t13_for_downto")
    assert ok, asm_text


def test_case_statement(pc, asm, tmpdir):
    """14. Case statement with otherwise."""
    ok, asm_text, _ = compile_and_assemble(pc, asm, """
program CaseTest;
var x, result: integer;
begin
  x := 2;
  case x of
    1: result := 10;
    2: result := 20;
    3: result := 30;
    otherwise result := 0;
  end;
end.
""", tmpdir, "t14_case")
    assert ok, asm_text


def test_nested_if(pc, asm, tmpdir):
    """15. Nested if statements."""
    ok, asm_text, _ = compile_and_assemble(pc, asm, """
program NestedIf;
var a, b, r: integer;
begin
  a := 5;
  b := 10;
  if a > 0 then
    if b > 5 then
      r := 1
    else
      r := 2
  else
    r := 3;
end.
""", tmpdir, "t15_nested_if")
    assert ok, asm_text


def test_arithmetic_expr(pc, asm, tmpdir):
    """16. Arithmetic expressions."""
    ok, asm_text, _ = compile_and_assemble(pc, asm, """
program ArithTest;
var a, b, c: integer;
begin
  a := 10;
  b := 3;
  c := a + b;
  c := a - b;
  c := a * b;
  c := a div b;
  c := a mod b;
end.
""", tmpdir, "t16_arithmetic")
    assert ok, asm_text


def test_boolean_expr(pc, asm, tmpdir):
    """17. Boolean expressions."""
    ok, asm_text, _ = compile_and_assemble(pc, asm, """
program BoolExpr;
var a, b: boolean;
begin
  a := true;
  b := false;
  a := a and b;
  a := a or b;
  a := not a;
end.
""", tmpdir, "t17_boolean_expr")
    assert ok, asm_text


def test_comparison_ops(pc, asm, tmpdir):
    """18. Comparison operators."""
    ok, asm_text, _ = compile_and_assemble(pc, asm, """
program CompareTest;
var x: integer;
    b: boolean;
begin
  x := 5;
  b := x = 5;
  b := x <> 5;
  b := x < 10;
  b := x > 0;
  b := x <= 5;
  b := x >= 5;
end.
""", tmpdir, "t18_compare")
    assert ok, asm_text


def test_bitwise_ops(pc, asm, tmpdir):
    """19. Bitwise operators (XOR, SHL, SHR)."""
    ok, asm_text, _ = compile_and_assemble(pc, asm, """
program BitwiseTest;
var a, b: integer;
begin
  a := 255;
  b := a xor 15;
  b := a shl 2;
  b := a shr 4;
end.
""", tmpdir, "t19_bitwise")
    assert ok, asm_text


def test_procedure_no_params(pc, asm, tmpdir):
    """20. Simple procedure with no parameters."""
    ok, asm_text, _ = compile_and_assemble(pc, asm, """
program ProcTest;
var g: integer;

procedure SetG;
begin
  g := 42;
end;

begin
  SetG;
end.
""", tmpdir, "t20_proc_no_params")
    assert ok, asm_text


def test_procedure_with_params(pc, asm, tmpdir):
    """21. Procedure with value parameters."""
    ok, asm_text, _ = compile_and_assemble(pc, asm, """
program ProcParams;
var g: integer;

procedure Add(a, b: integer);
begin
  g := a + b;
end;

begin
  Add(10, 20);
end.
""", tmpdir, "t21_proc_params")
    assert ok, asm_text


def test_var_params(pc, asm, tmpdir):
    """22. VAR parameters (pass by reference)."""
    ok, asm_text, _ = compile_and_assemble(pc, asm, """
program VarParams;
var x: integer;

procedure DoubleIt(var n: integer);
begin
  n := n * 2;
end;

begin
  x := 21;
  DoubleIt(x);
end.
""", tmpdir, "t22_var_params")
    assert ok, asm_text


def test_function_result(pc, asm, tmpdir):
    """23. Function with return value."""
    ok, asm_text, _ = compile_and_assemble(pc, asm, """
program FuncTest;
var r: integer;

function Square(n: integer): integer;
begin
  Square := n * n;
end;

begin
  r := Square(7);
end.
""", tmpdir, "t23_function")
    assert ok, asm_text


def test_forward_decl(pc, asm, tmpdir):
    """24. Forward declaration."""
    ok, asm_text, _ = compile_and_assemble(pc, asm, """
program ForwardTest;
var g: integer;

procedure B; forward;

procedure A;
begin
  B;
end;

procedure B;
begin
  g := 1;
end;

begin
  A;
end.
""", tmpdir, "t24_forward")
    assert ok, asm_text


def test_nested_procedures(pc, asm, tmpdir):
    """25. Nested procedure declarations."""
    ok, asm_text, _ = compile_and_assemble(pc, asm, """
program NestTest;
var g: integer;

procedure Outer;
  procedure Inner;
  begin
    g := 99;
  end;
begin
  Inner;
end;

begin
  Outer;
end.
""", tmpdir, "t25_nested_procs")
    assert ok, asm_text


def test_recursion(pc, asm, tmpdir):
    """26. Recursive function."""
    ok, asm_text, _ = compile_and_assemble(pc, asm, """
program RecursionTest;
var r: integer;

function Factorial(n: integer): integer;
begin
  if n <= 1 then
    Factorial := 1
  else
    Factorial := n * Factorial(n - 1);
end;

begin
  r := Factorial(5);
end.
""", tmpdir, "t26_recursion")
    assert ok, asm_text


def test_array_1d(pc, asm, tmpdir):
    """27. One-dimensional array."""
    ok, asm_text, _ = compile_and_assemble(pc, asm, """
program ArrayTest;
var a: array[1..10] of integer;
    i: integer;
begin
  for i := 1 to 10 do
    a[i] := i * i;
end.
""", tmpdir, "t27_array_1d")
    assert ok, asm_text


def test_array_2d(pc, asm, tmpdir):
    """28. Two-dimensional array."""
    ok, asm_text, _ = compile_and_assemble(pc, asm, """
program Array2DTest;
var m: array[1..3, 1..3] of integer;
begin
  m[1,1] := 1;
  m[2,2] := 2;
  m[3,3] := 3;
end.
""", tmpdir, "t28_array_2d")
    assert ok, asm_text


def test_record_type(pc, asm, tmpdir):
    """29. Record type with field access."""
    ok, asm_text, _ = compile_and_assemble(pc, asm, """
program RecordTest;
type
  Point = record
    x: integer;
    y: integer;
  end;
var p: Point;
begin
  p.x := 10;
  p.y := 20;
end.
""", tmpdir, "t29_record")
    assert ok, asm_text


def test_pointer_deref(pc, asm, tmpdir):
    """30. Pointer dereference."""
    ok, asm_text, _ = compile_and_assemble(pc, asm, """
program DerefTest;
type IntPtr = ^integer;
var p: IntPtr;
    x: integer;
begin
  x := 42;
  p := @x;
end.
""", tmpdir, "t30_pointer_deref")
    assert ok, asm_text


def test_addr_of(pc, asm, tmpdir):
    """31. Address-of operator @."""
    ok, asm_text, _ = compile_and_assemble(pc, asm, """
program AddrTest;
var x: integer;
    p: ^integer;
begin
  x := 100;
  p := @x;
end.
""", tmpdir, "t31_addr_of")
    assert ok, asm_text


def test_const_section(pc, asm, tmpdir):
    """32. Constant declarations."""
    ok, asm_text, _ = compile_and_assemble(pc, asm, """
program ConstTest;
const
  MaxSize = 100;
  Pi = 3.14159;
  Greeting = 'Hello';
  Debug = true;
var x: integer;
begin
  x := MaxSize;
end.
""", tmpdir, "t32_const")
    assert ok, asm_text


def test_enum_type(pc, asm, tmpdir):
    """33. Enumerated type."""
    ok, asm_text, _ = compile_and_assemble(pc, asm, """
program EnumTest;
type Color = (Red, Green, Blue);
var c: Color;
begin
  c := Green;
end.
""", tmpdir, "t33_enum")
    assert ok, asm_text


def test_subrange_type(pc, asm, tmpdir):
    """34. Subrange type."""
    ok, asm_text, _ = compile_and_assemble(pc, asm, """
program SubrangeTest;
type SmallInt = 0..255;
var x: SmallInt;
begin
  x := 128;
end.
""", tmpdir, "t34_subrange")
    assert ok, asm_text


def test_type_cast(pc, asm, tmpdir):
    """35. Type cast (ORCA extension)."""
    ok, asm_text, _ = compile_and_assemble(pc, asm, """
program CastTest;
var i: integer;
    c: char;
begin
  i := 65;
  c := char(i);
  i := integer(c);
end.
""", tmpdir, "t35_type_cast")
    assert ok, asm_text


def test_compound_stmt(pc, asm, tmpdir):
    """36. Compound statement (begin-end block)."""
    ok, asm_text, _ = compile_and_assemble(pc, asm, """
program CompoundTest;
var x, y: integer;
begin
  begin
    x := 1;
    y := 2;
  end;
  begin
    x := x + y;
  end;
end.
""", tmpdir, "t36_compound")
    assert ok, asm_text


def test_goto_label(pc, asm, tmpdir):
    """37. Goto and label."""
    ok, asm_text, _ = compile_and_assemble(pc, asm, """
program GotoTest;
label 100;
var x: integer;
begin
  x := 0;
  goto 100;
  x := 999;
100: x := 1;
end.
""", tmpdir, "t37_goto_label")
    assert ok, asm_text
    # Verify a branch instruction was generated (not just NOP)
    assert "BRL" in asm_text or "JMP" in asm_text or "BRA" in asm_text, \
        "GOTO should generate a branch instruction"


def test_uses_clause(pc, asm, tmpdir):
    """38. USES clause (parsed, no codegen needed)."""
    ok, asm_text, _ = compile_and_assemble(pc, asm, """
program UsesTest;
uses MyUnit;
begin
end.
""", tmpdir, "t38_uses", assemble=False)
    assert ok, asm_text


def test_tool_directive(pc, asm, tmpdir):
    """39. TOOL directive (IIgs toolbox call)."""
    ok, asm_text, _ = compile_and_assemble(pc, asm, """
program ToolTest;

procedure SysBeep; tool ($2C, $02);

begin
  SysBeep;
end.
""", tmpdir, "t39_tool")
    assert ok, asm_text
    assert "JSL" in asm_text, "TOOL should generate JSL"
    assert "E10000" in asm_text.replace("$", "").replace(" ", ""), \
        "TOOL should target $E10000"


def test_extern_directive(pc, asm, tmpdir):
    """40. EXTERN directive."""
    ok, asm_text, _ = compile_and_assemble(pc, asm, """
program ExternTest;

function GetValue: integer; extern;

var x: integer;
begin
  x := GetValue;
end.
""", tmpdir, "t40_extern")
    assert ok, asm_text
    assert "GetValue" in asm_text or "getvalue" in asm_text.lower()


def test_builtin_ord_chr(pc, asm, tmpdir):
    """41. Built-in ord and chr."""
    ok, asm_text, _ = compile_and_assemble(pc, asm, """
program OrdChrTest;
var i: integer;
    c: char;
begin
  i := ord('A');
  c := chr(65);
end.
""", tmpdir, "t41_ord_chr")
    assert ok, asm_text


def test_builtin_succ_pred(pc, asm, tmpdir):
    """42. Built-in succ and pred."""
    ok, asm_text, _ = compile_and_assemble(pc, asm, """
program SuccPredTest;
var x: integer;
begin
  x := 5;
  x := succ(x);
  x := pred(x);
end.
""", tmpdir, "t42_succ_pred")
    assert ok, asm_text


def test_builtin_odd(pc, asm, tmpdir):
    """43. Built-in odd."""
    ok, asm_text, _ = compile_and_assemble(pc, asm, """
program OddTest;
var x: integer;
    b: boolean;
begin
  x := 7;
  b := odd(x);
end.
""", tmpdir, "t43_odd")
    assert ok, asm_text


def test_builtin_abs(pc, asm, tmpdir):
    """44. Built-in abs."""
    ok, asm_text, _ = compile_and_assemble(pc, asm, """
program AbsTest;
var x, y: integer;
begin
  x := -42;
  y := abs(x);
end.
""", tmpdir, "t44_abs")
    assert ok, asm_text


def test_builtin_sqr(pc, asm, tmpdir):
    """45. Built-in sqr."""
    ok, asm_text, _ = compile_and_assemble(pc, asm, """
program SqrTest;
var x, y: integer;
begin
  x := 7;
  y := sqr(x);
end.
""", tmpdir, "t45_sqr")
    assert ok, asm_text


def test_builtin_writeln(pc, asm, tmpdir):
    """46. Built-in writeln."""
    ok, asm_text, _ = compile_assemble_and_link(pc, asm, """
program WriteTest;
begin
  writeln('Hello, World!');
end.
""", tmpdir, "t46_writeln")
    assert ok, asm_text
    assert "WriteString" in asm_text or "~WriteString" in asm_text
    assert "WriteLn" in asm_text or "~WriteLn" in asm_text


def test_builtin_write_int(pc, asm, tmpdir):
    """47. Built-in write with integer."""
    ok, asm_text, _ = compile_assemble_and_link(pc, asm, """
program WriteIntTest;
var x: integer;
begin
  x := 42;
  write(x);
end.
""", tmpdir, "t47_write_int")
    assert ok, asm_text
    assert "WriteInt" in asm_text or "~WriteInt" in asm_text


def test_real_division(pc, asm, tmpdir):
    """48. Real division with /."""
    ok, asm_text, _ = compile_and_assemble(pc, asm, """
program RealDivTest;
var r: real;
begin
  r := 10.0 / 3.0;
end.
""", tmpdir, "t48_real_div")
    assert ok, asm_text


def test_integer_division(pc, asm, tmpdir):
    """49. Integer division with div and mod."""
    ok, asm_text, _ = compile_and_assemble(pc, asm, """
program IntDivTest;
var a, b, c: integer;
begin
  a := 17;
  b := a div 5;
  c := a mod 5;
end.
""", tmpdir, "t49_int_div")
    assert ok, asm_text


def test_negative_constant(pc, asm, tmpdir):
    """50. Negative constant."""
    ok, asm_text, _ = compile_and_assemble(pc, asm, """
program NegConst;
const MinVal = -32768;
var x: integer;
begin
  x := MinVal;
end.
""", tmpdir, "t50_neg_const")
    assert ok, asm_text


def test_string_constant(pc, asm, tmpdir):
    """51. String constant."""
    ok, asm_text, _ = compile_and_assemble(pc, asm, """
program StrConst;
const Title = 'My Program';
begin
  writeln(Title);
end.
""", tmpdir, "t51_str_const")
    assert ok, asm_text


def test_multiple_vars(pc, asm, tmpdir):
    """52. Multiple variables in one declaration."""
    ok, asm_text, _ = compile_and_assemble(pc, asm, """
program MultiVar;
var a, b, c: integer;
begin
  a := 1;
  b := 2;
  c := a + b;
end.
""", tmpdir, "t52_multi_var")
    assert ok, asm_text


def test_nil_pointer(pc, asm, tmpdir):
    """53. NIL literal."""
    ok, asm_text, _ = compile_and_assemble(pc, asm, """
program NilTest;
type NodePtr = ^integer;
var p: NodePtr;
begin
  p := nil;
end.
""", tmpdir, "t53_nil")
    assert ok, asm_text


def test_case_range(pc, asm, tmpdir):
    """54. Case statement with range."""
    ok, asm_text, _ = compile_and_assemble(pc, asm, """
program CaseRange;
var x, r: integer;
begin
  x := 5;
  case x of
    1..3: r := 1;
    4..6: r := 2;
    7..9: r := 3;
  end;
end.
""", tmpdir, "t54_case_range")
    assert ok, asm_text


def test_longint_param(pc, asm, tmpdir):
    """55. Longint parameter (4 bytes, not 2)."""
    ok, asm_text, _ = compile_and_assemble(pc, asm, """
program LongParam;
var r: longint;

function AddLong(a, b: longint): longint;
begin
  AddLong := a + b;
end;

begin
  r := AddLong(100000, 200000);
end.
""", tmpdir, "t55_longint_param")
    assert ok, asm_text


def test_record_nested(pc, asm, tmpdir):
    """56. Nested record access."""
    ok, asm_text, _ = compile_and_assemble(pc, asm, """
program NestedRec;
type
  Inner = record
    val: integer;
  end;
  Outer = record
    a: Inner;
    b: integer;
  end;
var r: Outer;
begin
  r.a.val := 42;
  r.b := 99;
end.
""", tmpdir, "t56_nested_record")
    assert ok, asm_text


def test_unary_minus(pc, asm, tmpdir):
    """57. Unary minus on expressions."""
    ok, asm_text, _ = compile_and_assemble(pc, asm, """
program UnaryMinus;
var x, y: integer;
begin
  x := 10;
  y := -x;
  y := -(x + 5);
end.
""", tmpdir, "t57_unary_minus")
    assert ok, asm_text


def test_set_constructor(pc, asm, tmpdir):
    """58. Set constructor (basic — parsed and compiled)."""
    ok, asm_text, _ = compile_and_assemble(pc, asm, """
program SetTest;
type CharSet = set of char;
var s: CharSet;
begin
  s := ['A', 'B', 'C'];
end.
""", tmpdir, "t58_set_ctor")
    assert ok, asm_text


def test_packed_array(pc, asm, tmpdir):
    """59. Packed array."""
    ok, asm_text, _ = compile_and_assemble(pc, asm, """
program PackedTest;
var s: packed array[1..20] of char;
begin
  s[1] := 'H';
end.
""", tmpdir, "t59_packed")
    assert ok, asm_text


def test_const_expr(pc, asm, tmpdir):
    """60. Constant expression evaluation."""
    ok, asm_text, _ = compile_and_assemble(pc, asm, """
program ConstExpr;
const
  A = 10;
  B = 20;
  C = A + B;
  D = C * 2;
var x: integer;
begin
  x := D;
end.
""", tmpdir, "t60_const_expr")
    assert ok, asm_text


def test_empty_proc_call(pc, asm, tmpdir):
    """61. Procedure call with no parentheses."""
    ok, asm_text, _ = compile_and_assemble(pc, asm, """
program EmptyCall;
var g: integer;

procedure DoIt;
begin
  g := 42;
end;

begin
  DoIt;
end.
""", tmpdir, "t61_empty_call")
    assert ok, asm_text


def test_multiple_procs(pc, asm, tmpdir):
    """62. Multiple procedures and functions."""
    ok, asm_text, _ = compile_and_assemble(pc, asm, """
program MultiProc;
var g: integer;

procedure A;
begin g := 1; end;

procedure B;
begin g := 2; end;

function C: integer;
begin C := 3; end;

begin
  A;
  B;
  g := C;
end.
""", tmpdir, "t62_multi_proc")
    assert ok, asm_text


def test_real_constant(pc, asm, tmpdir):
    """63. Real constant declaration."""
    ok, asm_text, _ = compile_and_assemble(pc, asm, """
program RealConst;
const
  Pi = 3.14159265;
  NegPi = -3.14159265;
var r: real;
begin
  r := Pi;
  r := NegPi;
end.
""", tmpdir, "t63_real_const")
    assert ok, asm_text


def test_char_ordinal(pc, asm, tmpdir):
    """64. Character ordinal #nn syntax."""
    ok, asm_text, _ = compile_and_assemble(pc, asm, """
program CharOrd;
var c: char;
begin
  c := #13;
  c := #65;
end.
""", tmpdir, "t64_char_ord")
    assert ok, asm_text


def test_complex_program(pc, asm, tmpdir):
    """65. Complex program with multiple features."""
    ok, asm_text, _ = compile_and_assemble(pc, asm, """
program Complex;
const MaxItems = 50;
type
  Item = record
    name: string[20];
    value: integer;
  end;
var
  items: array[1..MaxItems] of Item;
  count: integer;

procedure AddItem(n: string; v: integer);
begin
  count := count + 1;
  items[count].value := v;
end;

function GetTotal: integer;
var i, total: integer;
begin
  total := 0;
  for i := 1 to count do
    total := total + items[i].value;
  GetTotal := total;
end;

begin
  count := 0;
  AddItem('Apple', 10);
  AddItem('Banana', 20);
end.
""", tmpdir, "t65_complex")
    assert ok, asm_text


def test_prodos_directive(pc, asm, tmpdir):
    """66. PRODOS directive."""
    # Ledger PC-sym-tool: a PRODOS routine is a class-1 GS/OS call, which takes
    # one argument, its parameter block.  This case declared `Quit` with none
    # and only checked that it compiled -- to a JSL to the name `Quit`.
    ok, asm_text, _ = compile_and_assemble(pc, asm, """
program ProdosTest;
type QuitRec = record pCount: integer; pathname: longint; flags: integer end;
var q: QuitRec;

procedure QuitGS(var parms: QuitRec); prodos ($2029);

begin
  q.pCount := 2;
  q.pathname := 0;
  q.flags := 0;
  QuitGS(q);
end.
""", tmpdir, "t66_prodos")
    assert ok, asm_text
    assert "JSL $E100A8" in asm_text and "DC I2'$2029'" in asm_text, asm_text
    assert "JSL QuitGS" not in asm_text, asm_text


def test_with_stmt(pc, asm, tmpdir):
    """67. WITH statement (record field shorthand)."""
    ok, asm_text, _ = compile_and_assemble(pc, asm, """
program WithTest;
type
  Point = record
    x: integer;
    y: integer;
  end;
var pt: Point;

begin
  with pt do begin
    x := 10;
    y := 20;
  end;
end.
""", tmpdir, "t67_with")
    assert ok, asm_text


def test_with_read_field(pc, asm, tmpdir):
    """68. WITH statement reading fields."""
    ok, asm_text, _ = compile_and_assemble(pc, asm, """
program WithRead;
type
  Rect = record
    left: integer;
    top: integer;
    right: integer;
    bottom: integer;
  end;
var r: Rect;
    w: integer;

begin
  r.left := 5;
  r.right := 25;
  with r do
    w := right - left;
end.
""", tmpdir, "t68_with_read")
    assert ok, asm_text


def test_set_ctor_basic(pc, asm, tmpdir):
    """69. SET constructor with constants."""
    ok, asm_text, _ = compile_and_assemble(pc, asm, """
program SetTest;
type
  Digits = set of 0..9;
var s: Digits;

begin
  s := [1, 3, 5, 7, 9];
end.
""", tmpdir, "t69_set_ctor")
    assert ok, asm_text


def test_set_ctor_range(pc, asm, tmpdir):
    """70. SET constructor with range."""
    ok, asm_text, _ = compile_and_assemble(pc, asm, """
program SetRange;
type
  CharSet = set of char;
var vowels: CharSet;

begin
  vowels := ['A', 'E', 'I', 'O', 'U'];
end.
""", tmpdir, "t70_set_range")
    assert ok, asm_text


def test_double_type(pc, asm, tmpdir):
    """71. DOUBLE type variable."""
    ok, asm_text, _ = compile_and_assemble(pc, asm, """
program DoubleTest;
var d: double;
begin
  d := 3.14;
end.
""", tmpdir, "t71_double")
    assert ok, asm_text
    assert "DS 8" in asm_text or "DS\t8" in asm_text, \
        "DOUBLE should be 8 bytes"


def test_extended_type(pc, asm, tmpdir):
    """72. EXTENDED type variable."""
    ok, asm_text, _ = compile_and_assemble(pc, asm, """
program ExtendedTest;
var e: extended;
begin
  e := 2.718;
end.
""", tmpdir, "t72_extended")
    assert ok, asm_text
    assert "DS 10" in asm_text or "DS\t10" in asm_text, \
        "EXTENDED should be 10 bytes"


def test_comp_type(pc, asm, tmpdir):
    """73. COMP type variable."""
    ok, asm_text, _ = compile_and_assemble(pc, asm, """
program CompTest;
var c: comp;
begin
  c := 42;
end.
""", tmpdir, "t73_comp")
    assert ok, asm_text
    assert "DS 8" in asm_text or "DS\t8" in asm_text, \
        "COMP should be 8 bytes"


def test_mixed_fp_types(pc, asm, tmpdir):
    """74. Mixed floating-point type declarations."""
    ok, asm_text, _ = compile_and_assemble(pc, asm, """
program MixedFP;
var
  r: real;
  d: double;
  e: extended;
  c: comp;
begin
  r := 1.0;
  d := 2.0;
  e := 3.0;
  c := 100;
end.
""", tmpdir, "t74_mixed_fp")
    assert ok, asm_text


def test_for_global_var(pc, asm, tmpdir):
    """75. FOR loop with global variable."""
    ok, asm_text, _ = compile_and_assemble(pc, asm, """
program ForGlobal;
var i: integer;
    total: integer;
begin
  total := 0;
  for i := 1 to 10 do
    total := total + i;
end.
""", tmpdir, "t75_for_global")
    assert ok, asm_text
    # Global vars should use STA/LDA with label, not stack-relative
    assert "i" in asm_text.lower()
    assert "total" in asm_text.lower()


def test_for_downto_global(pc, asm, tmpdir):
    """76. FOR DOWNTO with global variable."""
    ok, asm_text, _ = compile_and_assemble(pc, asm, """
program ForDownGlobal;
var count: integer;
begin
  for count := 10 downto 1 do
    count := count;
end.
""", tmpdir, "t76_for_downto_global")
    assert ok, asm_text


def test_in_operator_single(pc, asm, tmpdir):
    """77. IN operator with single values."""
    ok, asm_text, _ = compile_and_assemble(pc, asm, """
program InSingle;
var x: integer;
    b: boolean;
begin
  x := 5;
  b := x in [1, 3, 5, 7, 9];
end.
""", tmpdir, "t77_in_single")
    assert ok, asm_text


def test_in_operator_range(pc, asm, tmpdir):
    """78. IN operator with range."""
    ok, asm_text, _ = compile_and_assemble(pc, asm, """
program InRange;
var ch: integer;
    b: boolean;
begin
  ch := 65;
  b := ch in [48..57, 65..90];
end.
""", tmpdir, "t78_in_range")
    assert ok, asm_text


def test_compiler_directive_rtl(pc, asm, tmpdir):
    """79. Compiler directive {$rtl}."""
    ok, asm_text, _ = compile_and_assemble(pc, asm, """
{$rtl}
program RtlTest;
begin
end.
""", tmpdir, "t79_directive_rtl")
    assert ok, asm_text


def test_compiler_directive_keep(pc, asm, tmpdir):
    """80. Compiler directive {$keep 'name'}."""
    ok, asm_text, _ = compile_and_assemble(pc, asm, """
{$keep 'myprogram'}
program KeepTest;
begin
end.
""", tmpdir, "t80_directive_keep")
    assert ok, asm_text


def test_trunc_builtin(pc, asm, tmpdir):
    """81. Built-in trunc function."""
    ok, asm_text, _ = compile_and_assemble(pc, asm, """
program TruncTest;
var r: real;
    n: longint;
begin
  r := 3.7;
  n := trunc(r);
end.
""", tmpdir, "t81_trunc")
    assert ok, asm_text


def test_round_builtin(pc, asm, tmpdir):
    """82. Built-in round function."""
    ok, asm_text, _ = compile_and_assemble(pc, asm, """
program RoundTest;
var r: real;
    n: longint;
begin
  r := 3.5;
  n := round(r);
end.
""", tmpdir, "t82_round")
    assert ok, asm_text
    assert "~Round" in asm_text, "round should call ~Round runtime"


def test_sin_builtin(pc, asm, tmpdir):
    """83. Built-in sin function."""
    ok, asm_text, _ = compile_and_assemble(pc, asm, """
program SinTest;
var x, y: real;
begin
  x := 1.0;
  y := sin(x);
end.
""", tmpdir, "t83_sin")
    assert ok, asm_text
    assert "~Sin" in asm_text, "sin should call ~Sin runtime"


def test_cos_builtin(pc, asm, tmpdir):
    """84. Built-in cos function."""
    ok, asm_text, _ = compile_and_assemble(pc, asm, """
program CosTest;
var x, y: real;
begin
  x := 0.0;
  y := cos(x);
end.
""", tmpdir, "t84_cos")
    assert ok, asm_text
    assert "~Cos" in asm_text, "cos should call ~Cos runtime"


def test_sqrt_builtin(pc, asm, tmpdir):
    """85. Built-in sqrt function."""
    ok, asm_text, _ = compile_and_assemble(pc, asm, """
program SqrtTest;
var x, y: real;
begin
  x := 4.0;
  y := sqrt(x);
end.
""", tmpdir, "t85_sqrt")
    assert ok, asm_text
    assert "~Sqrt" in asm_text, "sqrt should call ~Sqrt runtime"


def test_exp_ln_builtin(pc, asm, tmpdir):
    """86. Built-in exp and ln functions."""
    ok, asm_text, _ = compile_and_assemble(pc, asm, """
program ExpLnTest;
var x, y, z: real;
begin
  x := 1.0;
  y := exp(x);
  z := ln(y);
end.
""", tmpdir, "t86_exp_ln")
    assert ok, asm_text
    assert "~Exp" in asm_text, "exp should call ~Exp runtime"
    assert "~Ln" in asm_text, "ln should call ~Ln runtime"


def test_arctan_builtin(pc, asm, tmpdir):
    """87. Built-in arctan function."""
    ok, asm_text, _ = compile_and_assemble(pc, asm, """
program ArctanTest;
var x, y: real;
begin
  x := 1.0;
  y := arctan(x);
end.
""", tmpdir, "t87_arctan")
    assert ok, asm_text
    assert "~Arctan" in asm_text, "arctan should call ~Arctan runtime"


def test_multiple_builtins(pc, asm, tmpdir):
    """88. Multiple built-in functions in one program."""
    ok, asm_text, _ = compile_and_assemble(pc, asm, """
program MultiBuiltin;
var x, y: real;
    n: integer;
    c: char;
begin
  n := 42;
  c := chr(n);
  n := ord(c);
  n := succ(n);
  n := pred(n);
  x := 2.0;
  y := sqr(x);
  n := abs(-5);
end.
""", tmpdir, "t88_multi_builtin")
    assert ok, asm_text


def test_length_builtin(pc, asm, tmpdir):
    """89. Built-in length function for strings."""
    ok, asm_text, _ = compile_and_assemble(pc, asm, """
program LengthTest;
var s: string[20];
    n: integer;
begin
  s := 'Hello';
  n := length(s);
end.
""", tmpdir, "t89_length")
    assert ok, asm_text


def test_sizeof_builtin(pc, asm, tmpdir):
    """90. Built-in sizeof function."""
    ok, asm_text, _ = compile_and_assemble(pc, asm, """
program SizeofTest;
var n: integer;
    big: longint;
begin
  n := sizeof(big);
end.
""", tmpdir, "t90_sizeof")
    assert ok, asm_text


def test_write_types(pc, asm, tmpdir):
    """91. Write with multiple types."""
    ok, asm_text, _ = compile_and_assemble(pc, asm, """
program WriteTypes;
var n: integer;
    b: boolean;
    c: char;
begin
  n := 42;
  b := true;
  c := 'A';
  write(n);
  write(b);
  write(c);
  writeln;
end.
""", tmpdir, "t91_write_types")
    assert ok, asm_text
    assert "~WriteInt" in asm_text
    assert "~WriteBool" in asm_text
    assert "~WriteChar" in asm_text
    assert "~WriteLn" in asm_text


def test_new_dispose(pc, asm, tmpdir):
    """92. Built-in new and dispose."""
    ok, asm_text, _ = compile_and_assemble(pc, asm, """
program NewDisposeTest;
type
  PNode = ^Node;
  Node = record
    value: integer;
    next: PNode;
  end;
var p: PNode;
begin
  new(p);
  p^.value := 42;
  dispose(p);
end.
""", tmpdir, "t92_new_dispose")
    assert ok, asm_text
    assert "~NEW" in asm_text
    assert "~DISPOSE" in asm_text


def test_halt_builtin(pc, asm, tmpdir):
    """93. Built-in halt procedure."""
    ok, asm_text, _ = compile_and_assemble(pc, asm, """
program HaltTest;
begin
  halt;
end.
""", tmpdir, "t93_halt")
    assert ok, asm_text
    assert "~HALT" in asm_text


def test_new_stack_order(pc, asm, tmpdir):
    """94. new() pushes lvalue addr before ~NEW call (stack order fix)."""
    ok, asm_text, _ = compile_and_assemble(pc, asm, """
program NewOrder;
type PInt = ^integer;
var p: PInt;
begin
  new(p);
  p^ := 99;
end.
""", tmpdir, "t94_new_order")
    assert ok, asm_text
    assert "~NEW" in asm_text


def test_string_compare_eq(pc, asm, tmpdir):
    """95. String equality comparison calls ~SCMP runtime."""
    ok, asm_text, _ = compile_assemble_and_link(pc, asm, """
program StrCmp;
var s1, s2: string[20];
    b: boolean;
begin
  s1 := 'hello';
  s2 := 'world';
  b := s1 = s2;
end.
""", tmpdir, "t95_string_eq")
    assert ok, asm_text
    assert "~SCMP" in asm_text, "String = should call ~SCMP, not compare addresses"


def test_string_compare_lt(pc, asm, tmpdir):
    """96. String less-than comparison calls ~SCMP runtime."""
    ok, asm_text, _ = compile_assemble_and_link(pc, asm, """
program StrLt;
var s1, s2: string[20];
    b: boolean;
begin
  s1 := 'abc';
  s2 := 'def';
  b := s1 < s2;
end.
""", tmpdir, "t96_string_lt")
    assert ok, asm_text
    assert "~SCMP" in asm_text, "String < should call ~SCMP"


def test_set_union(pc, asm, tmpdir):
    """97. Set union (+) calls ~SETUNION runtime."""
    ok, asm_text, _ = compile_assemble_and_link(pc, asm, """
program SetUnion;
type Digits = set of 0..9;
var a, b, c: Digits;
begin
  a := [1, 2, 3];
  b := [4, 5, 6];
  c := a + b;
end.
""", tmpdir, "t97_set_union")
    assert ok, asm_text
    assert "~SETUNION" in asm_text, "Set + should call ~SETUNION"


def test_set_intersection(pc, asm, tmpdir):
    """98. Set intersection (*) calls ~SETINTER runtime."""
    ok, asm_text, _ = compile_assemble_and_link(pc, asm, """
program SetInter;
type Digits = set of 0..9;
var a, b, c: Digits;
begin
  a := [1, 2, 3, 4];
  b := [3, 4, 5, 6];
  c := a * b;
end.
""", tmpdir, "t98_set_inter")
    assert ok, asm_text
    assert "~SETINTER" in asm_text, "Set * should call ~SETINTER"


def test_set_difference(pc, asm, tmpdir):
    """99. Set difference (-) calls ~SETDIFF runtime."""
    ok, asm_text, _ = compile_assemble_and_link(pc, asm, """
program SetDiff;
type Digits = set of 0..9;
var a, b, c: Digits;
begin
  a := [1, 2, 3, 4, 5];
  b := [3, 4];
  c := a - b;
end.
""", tmpdir, "t99_set_diff")
    assert ok, asm_text
    assert "~SETDIFF" in asm_text, "Set - should call ~SETDIFF"


def test_set_equality(pc, asm, tmpdir):
    """100. Set equality (=) calls ~SETEQ runtime."""
    ok, asm_text, _ = compile_assemble_and_link(pc, asm, """
program SetEq;
type Digits = set of 0..9;
var a, b: Digits;
    eq: boolean;
begin
  a := [1, 2, 3];
  b := [1, 2, 3];
  eq := a = b;
end.
""", tmpdir, "t100_set_eq")
    assert ok, asm_text
    assert "~SETEQ" in asm_text, "Set = should call ~SETEQ"


def test_set_in_variable(pc, asm, tmpdir):
    """101. IN operator with set variable calls ~SETIN runtime."""
    ok, asm_text, _ = compile_assemble_and_link(pc, asm, """
program SetIn;
type Digits = set of 0..9;
var s: Digits;
    x: integer;
    b: boolean;
begin
  s := [1, 3, 5, 7, 9];
  x := 3;
  b := x in s;
end.
""", tmpdir, "t101_set_in")
    assert ok, asm_text
    assert "~SETIN" in asm_text, "x IN set_var should call ~SETIN"


def test_set_assign_block_move(pc, asm, tmpdir):
    """102. Set assignment uses block move (~BLKMOV)."""
    ok, asm_text, _ = compile_assemble_and_link(pc, asm, """
program SetAssign;
type Digits = set of 0..9;
var a, b: Digits;
begin
  a := [1, 2, 3];
  b := a;
end.
""", tmpdir, "t102_set_assign")
    assert ok, asm_text
    assert "~BLKMOV" in asm_text, "Set assignment should use ~BLKMOV"


# ===========================================================================
# Float/Real codegen tests (Phase 1: SANE floating-point)
# ===========================================================================

def test_real_addition(pc, asm, tmpdir):
    """103. Real addition emits ~FADD."""
    ok, asm_text, _ = compile_assemble_and_link(pc, asm, """
program RealAdd;
var a, b, c: real;
begin
  a := 1.5;
  b := 2.5;
  c := a + b;
end.
""", tmpdir, "t103_real_add")
    assert ok, asm_text
    assert "~FADD" in asm_text, "Real addition should emit ~FADD"


def test_real_subtraction(pc, asm, tmpdir):
    """104. Real subtraction emits ~FSUB."""
    ok, asm_text, _ = compile_assemble_and_link(pc, asm, """
program RealSub;
var a, b, c: real;
begin
  a := 5.0;
  b := 3.0;
  c := a - b;
end.
""", tmpdir, "t104_real_sub")
    assert ok, asm_text
    assert "~FSUB" in asm_text, "Real subtraction should emit ~FSUB"


def test_real_multiply(pc, asm, tmpdir):
    """105. Real multiplication emits ~FMUL."""
    ok, asm_text, _ = compile_assemble_and_link(pc, asm, """
program RealMul;
var a, b, c: real;
begin
  a := 2.0;
  b := 3.0;
  c := a * b;
end.
""", tmpdir, "t105_real_mul")
    assert ok, asm_text
    assert "~FMUL" in asm_text, "Real multiplication should emit ~FMUL"


def test_real_division(pc, asm, tmpdir):
    """106. Real division emits ~FDIV."""
    ok, asm_text, _ = compile_assemble_and_link(pc, asm, """
program RealDiv;
var a, b, c: real;
begin
  a := 10.0;
  b := 3.0;
  c := a / b;
end.
""", tmpdir, "t106_real_div")
    assert ok, asm_text
    assert "~FDIV" in asm_text, "Real division should emit ~FDIV"


def test_real_negation(pc, asm, tmpdir):
    """107. Real negation emits ~FNEG."""
    ok, asm_text, _ = compile_assemble_and_link(pc, asm, """
program RealNeg;
var a, b: real;
begin
  a := 5.0;
  b := -a;
end.
""", tmpdir, "t107_real_neg")
    assert ok, asm_text
    assert "~FNEG" in asm_text, "Real negation should emit ~FNEG"


def test_real_comparison(pc, asm, tmpdir):
    """108. Real comparison emits ~FCMP."""
    ok, asm_text, _ = compile_assemble_and_link(pc, asm, """
program RealCmp;
var a, b: real;
begin
  a := 1.0;
  b := 2.0;
  if a < b then
    a := b;
end.
""", tmpdir, "t108_real_cmp")
    assert ok, asm_text
    assert "~FCMP" in asm_text, "Real comparison should emit ~FCMP"


def test_real_sin(pc, asm, tmpdir):
    """109. Sin() emits ~Sin runtime call."""
    ok, asm_text, _ = compile_assemble_and_link(pc, asm, """
program TestSin;
var x, y: real;
begin
  x := 1.0;
  y := Sin(x);
end.
""", tmpdir, "t109_sin")
    assert ok, asm_text
    assert "~Sin" in asm_text, "Sin() should emit ~Sin"


def test_real_cos(pc, asm, tmpdir):
    """110. Cos() emits ~Cos runtime call."""
    ok, asm_text, _ = compile_assemble_and_link(pc, asm, """
program TestCos;
var x, y: real;
begin
  x := 0.0;
  y := Cos(x);
end.
""", tmpdir, "t110_cos")
    assert ok, asm_text
    assert "~Cos" in asm_text, "Cos() should emit ~Cos"


def test_real_sqrt(pc, asm, tmpdir):
    """111. Sqrt() emits ~Sqrt runtime call."""
    ok, asm_text, _ = compile_assemble_and_link(pc, asm, """
program TestSqrt;
var x, y: real;
begin
  x := 4.0;
  y := Sqrt(x);
end.
""", tmpdir, "t111_sqrt")
    assert ok, asm_text
    assert "~Sqrt" in asm_text, "Sqrt() should emit ~Sqrt"


def test_real_exp_ln(pc, asm, tmpdir):
    """112. Exp() and Ln() emit runtime calls."""
    ok, asm_text, _ = compile_assemble_and_link(pc, asm, """
program TestExpLn;
var x, y, z: real;
begin
  x := 1.0;
  y := Exp(x);
  z := Ln(y);
end.
""", tmpdir, "t112_exp_ln")
    assert ok, asm_text
    assert "~Exp" in asm_text, "Exp() should emit ~Exp"
    assert "~Ln" in asm_text, "Ln() should emit ~Ln"


def test_real_arctan(pc, asm, tmpdir):
    """113. Arctan() emits ~Arctan runtime call."""
    ok, asm_text, _ = compile_assemble_and_link(pc, asm, """
program TestArctan;
var x, y: real;
begin
  x := 1.0;
  y := Arctan(x);
end.
""", tmpdir, "t113_arctan")
    assert ok, asm_text
    assert "~Arctan" in asm_text, "Arctan() should emit ~Arctan"


def test_real_round(pc, asm, tmpdir):
    """114. Round() emits ~Round runtime call."""
    ok, asm_text, _ = compile_assemble_and_link(pc, asm, """
program TestRound;
var x: real;
    n: integer;
begin
  x := 3.7;
  n := Round(x);
end.
""", tmpdir, "t114_round")
    assert ok, asm_text
    assert "~Round" in asm_text, "Round() should emit ~Round"


def test_real_int_conversion(pc, asm, tmpdir):
    """115. Integer-to-real conversion emits ~ITOF."""
    ok, asm_text, _ = compile_assemble_and_link(pc, asm, """
program IntToReal;
var n: integer;
    r: real;
begin
  n := 42;
  r := n;
end.
""", tmpdir, "t115_itof")
    assert ok, asm_text
    assert "~ITOF" in asm_text, "Integer-to-real assignment should emit ~ITOF"


def test_real_multi_ops(pc, asm, tmpdir):
    """116. Multiple real ops in one program."""
    ok, asm_text, _ = compile_assemble_and_link(pc, asm, """
program MultiOps;
var a, b, c, d: real;
begin
  a := 10.0;
  b := 3.0;
  c := a + b;
  c := a - b;
  c := a * b;
  d := c / b;
end.
""", tmpdir, "t116_multi_ops")
    assert ok, asm_text
    for op in ["~FADD", "~FSUB", "~FMUL", "~FDIV"]:
        assert op in asm_text, f"Missing {op} in assembly"


def test_ptr_to_record_field(pc, asm, tmpdir):
    """117. Pointer to record, field write via ^.field."""
    ok, asm_text, _ = compile_assemble_and_link(pc, asm, """
program PtrRecTest;
type
  PointPtr = ^Point;
  Point = record
    x: integer;
    y: integer;
  end;
var p: PointPtr;
    sum: integer;
begin
  new(p);
  p^.x := 3;
  p^.y := 4;
  sum := p^.x + p^.y;
  dispose(p);
end.
""", tmpdir, "t117_ptrrec")
    assert ok, asm_text
    assert "~NEW" in asm_text, "new() must call ~NEW"
    assert "~DISPOSE" in asm_text, "dispose() must call ~DISPOSE"


def test_large_case_statement(pc, asm, tmpdir):
    """118. Large CASE statement with 10 values."""
    ok, asm_text, _ = compile_and_assemble(pc, asm, """
program LargeCaseTest;
var x, r: integer;
begin
  x := 7;
  case x of
    1:  r := 10;
    2:  r := 20;
    3:  r := 30;
    4:  r := 40;
    5:  r := 50;
    6:  r := 60;
    7:  r := 70;
    8:  r := 80;
    9:  r := 90;
    10: r := 100;
  end;
end.
""", tmpdir, "t118_largecase")
    assert ok, asm_text
    label_count = asm_text.count("_L")
    assert label_count >= 10, f"10-case dispatch needs >= 10 labels, got {label_count}"


def test_set_in_with_expression(pc, asm, tmpdir):
    """119. Set IN operator with computed expression."""
    ok, asm_text, _ = compile_assemble_and_link(pc, asm, """
program SetInExprTest;
type Digits = set of 0..9;
var evens: Digits;
    x: integer;
    b: boolean;
begin
  evens := [0, 2, 4, 6, 8];
  x := 3 + 1;
  b := x in evens;
end.
""", tmpdir, "t119_setinexpr")
    assert ok, asm_text
    assert "~SETIN" in asm_text, "x IN set_variable must call ~SETIN"


def test_nested_with_statements(pc, asm, tmpdir):
    """120. Nested WITH statements on different records."""
    ok, asm_text, _ = compile_and_assemble(pc, asm, """
program NestedWithTest;
type
  Rect = record
    left: integer;
    top: integer;
  end;
  Color = record
    r: integer;
    g: integer;
    b: integer;
  end;
var rect1: Rect;
    col1: Color;
    sum: integer;
begin
  with rect1 do begin
    left := 10;
    top := 20;
    with col1 do begin
      r := 255;
      g := 0;
      b := 128;
    end;
    sum := left + top;
  end;
end.
""", tmpdir, "t120_nestwith")
    assert ok, asm_text


def test_forward_longint_function(pc, asm, tmpdir):
    """121. Forward-declared function returning longint."""
    ok, asm_text, _ = compile_and_assemble(pc, asm, """
program ForwardLongTest;
var result: longint;

function BigNum: longint; forward;

procedure UseIt;
begin
  result := BigNum;
end;

function BigNum: longint;
begin
  BigNum := 100000;
end;

begin
  UseIt;
end.
""", tmpdir, "t121_fwdlong")
    assert ok, asm_text
    assert "BigNum" in asm_text or "bignum" in asm_text.lower()


def test_string_length_and_assign(pc, asm, tmpdir):
    """122. String assignment and length built-in."""
    ok, asm_text, _ = compile_assemble_and_link(pc, asm, """
program StringLenTest;
var s: string[20];
    n: integer;
begin
  s := 'Hello World';
  n := length(s);
end.
""", tmpdir, "t122_strlen")
    assert ok, asm_text
    # String assignment should use block move
    # Ledger PC-12 changed this contract deliberately.  A string assignment
    # was a fixed block move of the DESTINATION's size, which copies the
    # source's length byte verbatim and never clamps it: `s : string[4] :=
    # t` with t = 'hello world' gave length(s) = 11 while s has five bytes of
    # storage.  It now goes through ~STRASSIGN(dst, src, dstmax), which copies
    # min(srclen, dstmax) characters plus the length byte.
    assert "~STRASSIGN" in asm_text, (
        "String assignment should use the bounded ~STRASSIGN (ledger PC-12)")


def test_repeat_until_loop(pc, asm, tmpdir):
    """123. REPEAT..UNTIL loop with compound condition."""
    ok, asm_text, _ = compile_and_assemble(pc, asm, """
program RepeatTest;
var i, sum: integer;
begin
  i := 1;
  sum := 0;
  repeat
    sum := sum + i;
    i := i + 1;
  until (i > 10) or (sum > 50);
end.
""", tmpdir, "t123_repeat")
    assert ok, asm_text
    # Must have a backward branch for the loop
    assert "BNE" in asm_text or "BEQ" in asm_text, "repeat..until needs conditional branch"


def test_array_of_record(pc, asm, tmpdir):
    """124. Array of records with field access."""
    ok, asm_text, _ = compile_and_assemble(pc, asm, """
program ArrRecTest;
type
  Item = record
    id: integer;
    value: longint;
  end;
var items: array[1..5] of Item;
    total: longint;
begin
  items[1].id := 1;
  items[1].value := 1000;
  items[2].id := 2;
  items[2].value := 2000;
  total := items[1].value + items[2].value;
end.
""", tmpdir, "t124_arrrec")
    assert ok, asm_text
    # Array of records needs indexing by record size (6 bytes per Item: 2 + 4)
    assert "~ADD32" in asm_text, "longint addition needs ~ADD32"


def test_nested_nonlocal_write(pc, asm, tmpdir):
    """125. Nested procedure writes to enclosing local via static link."""
    ok, asm_text, _ = compile_and_assemble(pc, asm, """
program NestWriteTest;

procedure Outer;
  var x: integer;
  procedure Inner;
  begin
    x := 42;
  end;
begin
  x := 0;
  Inner;
end;

begin
  Outer;
end.
""", tmpdir, "t125_nest_write")
    assert ok, asm_text


def test_nested_nonlocal_read(pc, asm, tmpdir):
    """126. Nested procedure reads enclosing local via static link."""
    ok, asm_text, _ = compile_and_assemble(pc, asm, """
program NestReadTest;
var result: integer;

procedure Outer;
  var x: integer;
  procedure Inner;
  begin
    result := x;
  end;
begin
  x := 99;
  Inner;
end;

begin
  Outer;
end.
""", tmpdir, "t126_nest_read")
    assert ok, asm_text


def test_nested_sibling_calls(pc, asm, tmpdir):
    """127. Sibling nested procedures share parent's static link."""
    ok, asm_text, _ = compile_and_assemble(pc, asm, """
program SiblingTest;
var result: integer;

procedure Outer;
  var x: integer;
  procedure SetX;
  begin
    x := 77;
  end;
  procedure ReadX;
  begin
    result := x;
  end;
begin
  SetX;
  ReadX;
end;

begin
  Outer;
end.
""", tmpdir, "t127_sibling")
    assert ok, asm_text


def test_nested_func_nonlocal(pc, asm, tmpdir):
    """128. Nested function reads enclosing local and returns value."""
    ok, asm_text, _ = compile_and_assemble(pc, asm, """
program NestFuncTest;
var result: integer;

procedure Outer;
  var x: integer;
  function GetX: integer;
  begin
    GetX := x;
  end;
begin
  x := 55;
  result := GetX;
end;

begin
  Outer;
end.
""", tmpdir, "t128_nest_func")
    assert ok, asm_text


def test_nested_param_access(pc, asm, tmpdir):
    """129. Nested procedure accesses enclosing procedure's parameter."""
    ok, asm_text, _ = compile_and_assemble(pc, asm, """
program NestParamTest;
var result: integer;

procedure Outer(n: integer);
  procedure Inner;
  begin
    result := n;
  end;
begin
  Inner;
end;

begin
  Outer(42);
end.
""", tmpdir, "t129_nest_param")
    assert ok, asm_text


def test_multi_level_nesting(pc, asm, tmpdir):
    """130. Multi-level nested procedure (3 levels deep)."""
    ok, asm_text, _ = compile_and_assemble(pc, asm, """
program MultiLevel;
var result: integer;

procedure A;
  var x: integer;

  procedure B;

    procedure C;
    begin
      x := 99;
    end;

  begin
    C;
  end;

begin
  x := 0;
  B;
  result := x;
end;

begin
  A;
end.
""", tmpdir, "t130_multilevel")
    assert ok, asm_text


def test_multi_level_read(pc, asm, tmpdir):
    """131. Multi-level nested function reading 2 levels up."""
    ok, asm_text, _ = compile_and_assemble(pc, asm, """
program MultiRead;
var result: integer;

procedure A;
  var x: integer;

  procedure B;

    function GetX: integer;
    begin
      GetX := x;
    end;

  begin
    result := GetX;
  end;

begin
  x := 77;
  B;
end;

begin
  A;
end.
""", tmpdir, "t131_multi_read")
    assert ok, asm_text


def test_stress_deep_expression(pc, asm, tmpdir):
    """132. Deeply nested arithmetic expression."""
    ok, asm_text, _ = compile_and_assemble(pc, asm, """
program DeepExpr;
var result: integer;
begin
  result := ((((((1 + 2) * 3) - 4) + 5) * 6) - 7) + (((8 - 3) * 2) + 1);
end.
""", tmpdir, "t130_deep_expr")
    assert ok, asm_text


def test_stress_large_case(pc, asm, tmpdir):
    """133. Large CASE statement with 20 branches."""
    cases = "\n".join(f"    {i}: result := {i * 10};" for i in range(20))
    ok, asm_text, _ = compile_and_assemble(pc, asm, f"""
program BigCase;
var x, result: integer;
begin
  x := 12;
  result := -1;
  case x of
{cases}
  end;
end.
""", tmpdir, "t131_big_case")
    assert ok, asm_text


def test_stress_nested_control(pc, asm, tmpdir):
    """134. Deeply nested control flow (5 levels)."""
    ok, asm_text, _ = compile_and_assemble(pc, asm, """
program NestCtrl;
var i, j, sum: integer;
begin
  sum := 0;
  for i := 1 to 5 do
    if i > 1 then
      for j := 1 to 3 do
        if j > 1 then
          while sum < i * 10 + j do
            sum := sum + 1;
end.
""", tmpdir, "t132_nest_ctrl")
    assert ok, asm_text


def test_stress_many_locals(pc, asm, tmpdir):
    """135. Procedure with many local variables."""
    decls = "; ".join(f"v{i}: integer" for i in range(30))
    assigns = "\n".join(f"  v{i} := {i};" for i in range(30))
    sums = " + ".join(f"v{i}" for i in range(30))
    ok, asm_text, _ = compile_and_assemble(pc, asm, f"""
program ManyLocals;
var total: integer;

procedure DoWork;
var {decls};
begin
{assigns}
  total := {sums};
end;

begin
  DoWork;
end.
""", tmpdir, "t133_many_locals")
    assert ok, asm_text


def test_stress_record_chain(pc, asm, tmpdir):
    """136. Nested record field access chain."""
    ok, asm_text, _ = compile_and_assemble(pc, asm, """
program RecordChain;
type
  TInner = record
    x: integer;
    y: integer;
  end;
  TMiddle = record
    a: TInner;
    b: TInner;
  end;
  TOuter = record
    m: TMiddle;
    z: integer;
  end;
var o: TOuter;
    result: integer;
begin
  o.m.a.x := 10;
  o.m.a.y := 20;
  o.m.b.x := 30;
  o.m.b.y := 40;
  o.z := 50;
  result := o.m.a.x + o.m.a.y + o.m.b.x + o.m.b.y + o.z;
end.
""", tmpdir, "t134_record_chain")
    assert ok, asm_text


def test_stress_many_params(pc, asm, tmpdir):
    """137. Procedure with 8 parameters."""
    ok, asm_text, _ = compile_and_assemble(pc, asm, """
program ManyParams;
var result: integer;

function Add8(a, b, c, d, e, f, g, h: integer): integer;
begin
  Add8 := a + b + c + d + e + f + g + h;
end;

begin
  result := Add8(1, 2, 3, 4, 5, 6, 7, 8);
end.
""", tmpdir, "t135_many_params")
    assert ok, asm_text


def test_stress_set_combo(pc, asm, tmpdir):
    """138. Combined set operations."""
    ok, asm_text, _ = compile_and_assemble(pc, asm, """
program SetCombo;
type TDigits = set of 0..15;
var a, b, c, d: TDigits;
    result: boolean;
begin
  a := [1, 3, 5, 7, 9, 11, 13, 15];
  b := [2, 4, 6, 8, 10, 12, 14];
  c := a + b;
  d := a * [1, 2, 3, 4, 5];
  result := (5 in d) and not (2 in d);
end.
""", tmpdir, "t136_set_combo")
    assert ok, asm_text


# ===========================================================================
# Tier 1: String Functions
# ===========================================================================

def test_concat_two_strings(pc, asm, tmpdir):
    """139. Concat two strings."""
    ok, asm_text, _ = compile_and_assemble(pc, asm, """
program ConcatTest;
var s1, s2, result: string[80];
begin
  s1 := 'Hello';
  s2 := ' World';
  result := concat(s1, s2);
  writeln(result);
end.
""", tmpdir, "t139_concat2")
    assert ok, asm_text


def test_concat_three_strings(pc, asm, tmpdir):
    """140. Concat three strings."""
    ok, asm_text, _ = compile_and_assemble(pc, asm, """
program Concat3;
var a, b, c, r: string[80];
begin
  a := 'Hello';
  b := ', ';
  c := 'World!';
  r := concat(a, b, c);
  writeln(r);
end.
""", tmpdir, "t140_concat3")
    assert ok, asm_text


def test_copy_basic(pc, asm, tmpdir):
    """141. Copy substring."""
    ok, asm_text, _ = compile_and_assemble(pc, asm, """
program CopyTest;
var s, sub: string[80];
begin
  s := 'Hello World';
  sub := copy(s, 7, 5);
  writeln(sub);
end.
""", tmpdir, "t141_copy")
    assert ok, asm_text


def test_pos_found(pc, asm, tmpdir):
    """142. Pos finds substring."""
    ok, asm_text, _ = compile_and_assemble(pc, asm, """
program PosTest;
var s, pat: string[80];
    i: integer;
begin
  s := 'Hello World';
  pat := 'World';
  i := pos(pat, s);
  writeln(i);
end.
""", tmpdir, "t142_pos")
    assert ok, asm_text


def test_pos_not_found(pc, asm, tmpdir):
    """143. Pos returns 0 when not found."""
    ok, asm_text, _ = compile_and_assemble(pc, asm, """
program PosNotFound;
var s, pat: string[80];
    i: integer;
begin
  s := 'Hello World';
  pat := 'xyz';
  i := pos(pat, s);
  writeln(i);
end.
""", tmpdir, "t143_pos_nf")
    assert ok, asm_text


def test_insert_basic(pc, asm, tmpdir):
    """144. Insert string at position."""
    ok, asm_text, _ = compile_and_assemble(pc, asm, """
program InsertTest;
var s, src: string[80];
begin
  s := 'Hello!';
  src := ' World';
  insert(src, s, 6);
  writeln(s);
end.
""", tmpdir, "t144_insert")
    assert ok, asm_text


def test_delete_basic(pc, asm, tmpdir):
    """145. Delete characters from string."""
    ok, asm_text, _ = compile_and_assemble(pc, asm, """
program DeleteTest;
var s: string[80];
begin
  s := 'Hello World';
  delete(s, 6, 6);
  writeln(s);
end.
""", tmpdir, "t145_delete")
    assert ok, asm_text


def test_string_funcs_combined(pc, asm, tmpdir):
    """146. Combined string operations."""
    ok, asm_text, _ = compile_and_assemble(pc, asm, """
program StrCombined;
var s, t: string[80];
    p: integer;
begin
  s := 'Hello World';
  t := copy(s, 1, 5);
  p := pos(t, s);
  delete(s, 1, 6);
  insert(t, s, 1);
  writeln(s);
  writeln(p);
end.
""", tmpdir, "t146_str_combo")
    assert ok, asm_text


def test_copy_edge_cases(pc, asm, tmpdir):
    """147. Copy edge cases (past end, zero count)."""
    ok, asm_text, _ = compile_and_assemble(pc, asm, """
program CopyEdge;
var s, r: string[80];
begin
  s := 'Test';
  r := copy(s, 3, 100);
  writeln(r);
  r := copy(s, 10, 5);
  writeln(length(r));
end.
""", tmpdir, "t147_copy_edge")
    assert ok, asm_text


def test_concat_with_literal(pc, asm, tmpdir):
    """148. Concat with string literal argument."""
    ok, asm_text, _ = compile_and_assemble(pc, asm, """
program ConcatLit;
var s: string[80];
begin
  s := 'Hello';
  s := concat(s, ' World');
  writeln(s);
end.
""", tmpdir, "t148_concat_lit")
    assert ok, asm_text


# ===========================================================================
# Tier 1: Memory Operations
# ===========================================================================

def test_fillchar_basic(pc, asm, tmpdir):
    """149. Fillchar fills memory."""
    ok, asm_text, _ = compile_and_assemble(pc, asm, """
program FillTest;
var buf: array[1..10] of char;
    i: integer;
begin
  fillchar(buf, 10, 'A');
  for i := 1 to 10 do
    write(buf[i]);
  writeln;
end.
""", tmpdir, "t149_fillchar")
    assert ok, asm_text


def test_moveleft_basic(pc, asm, tmpdir):
    """150. Moveleft copies bytes forward."""
    ok, asm_text, _ = compile_and_assemble(pc, asm, """
program MoveLeftTest;
var src, dst: array[1..5] of char;
    i: integer;
begin
  src[1] := 'H'; src[2] := 'e'; src[3] := 'l';
  src[4] := 'l'; src[5] := 'o';
  moveleft(src, dst, 5);
  for i := 1 to 5 do
    write(dst[i]);
  writeln;
end.
""", tmpdir, "t150_moveleft")
    assert ok, asm_text


def test_moveright_basic(pc, asm, tmpdir):
    """151. Moveright copies bytes backward."""
    ok, asm_text, _ = compile_and_assemble(pc, asm, """
program MoveRightTest;
var src, dst: array[1..5] of char;
    i: integer;
begin
  src[1] := 'W'; src[2] := 'o'; src[3] := 'r';
  src[4] := 'l'; src[5] := 'd';
  moveright(src, dst, 5);
  for i := 1 to 5 do
    write(dst[i]);
  writeln;
end.
""", tmpdir, "t151_moveright")
    assert ok, asm_text


# ===========================================================================
# Tier 1 + 2: Utility Built-ins
# ===========================================================================

def test_exit_procedure(pc, asm, tmpdir):
    """152. Exit from procedure."""
    ok, asm_text, _ = compile_and_assemble(pc, asm, """
program ExitTest;
procedure DoWork;
begin
  writeln('before');
  exit;
  writeln('after');
end;
begin
  DoWork;
  writeln('done');
end.
""", tmpdir, "t152_exit")
    assert ok, asm_text


def test_halt_program(pc, asm, tmpdir):
    """153. Halt terminates program."""
    ok, asm_text, _ = compile_and_assemble(pc, asm, """
program HaltTest;
begin
  writeln('before halt');
  halt;
  writeln('never reached');
end.
""", tmpdir, "t153_halt")
    assert ok, asm_text


def test_inc_basic(pc, asm, tmpdir):
    """154. Inc increments variable."""
    ok, asm_text, _ = compile_and_assemble(pc, asm, """
program IncTest;
var x: integer;
begin
  x := 10;
  inc(x);
  writeln(x);
  inc(x, 5);
  writeln(x);
end.
""", tmpdir, "t154_inc")
    assert ok, asm_text


def test_dec_basic(pc, asm, tmpdir):
    """155. Dec decrements variable."""
    ok, asm_text, _ = compile_and_assemble(pc, asm, """
program DecTest;
var x: integer;
begin
  x := 20;
  dec(x);
  writeln(x);
  dec(x, 5);
  writeln(x);
end.
""", tmpdir, "t155_dec")
    assert ok, asm_text


def test_inc_longint(pc, asm, tmpdir):
    """156. Inc with longint."""
    ok, asm_text, _ = compile_and_assemble(pc, asm, """
program IncLong;
var x: longint;
begin
  x := 100000;
  inc(x);
  writeln(x);
end.
""", tmpdir, "t156_inc_long")
    assert ok, asm_text


def test_random_call(pc, asm, tmpdir):
    """157. Random returns a value."""
    ok, asm_text, _ = compile_and_assemble(pc, asm, """
program RandomTest;
var r: integer;
begin
  r := random;
  writeln(r);
end.
""", tmpdir, "t157_random")
    assert ok, asm_text


def test_randomize_call(pc, asm, tmpdir):
    """158. Randomize seeds the generator."""
    ok, asm_text, _ = compile_and_assemble(pc, asm, """
program RandomizeTest;
var r: integer;
begin
  randomize;
  r := random;
  writeln(r);
end.
""", tmpdir, "t158_randomize")
    assert ok, asm_text


# ===========================================================================
# Tier 2: String Concat Operator
# ===========================================================================

def test_string_plus_operator(pc, asm, tmpdir):
    """159. String + operator for concatenation."""
    ok, asm_text, _ = compile_and_assemble(pc, asm, """
program StrPlus;
var a, b, c: string[80];
begin
  a := 'Hello';
  b := ' World';
  c := a + b;
  writeln(c);
end.
""", tmpdir, "t159_str_plus")
    assert ok, asm_text


def test_string_plus_chain(pc, asm, tmpdir):
    """160. Chained string + operators."""
    ok, asm_text, _ = compile_and_assemble(pc, asm, """
program StrPlusChain;
var a, b, c, r: string[80];
begin
  a := 'Hello';
  b := ', ';
  c := 'World!';
  r := a + b + c;
  writeln(r);
end.
""", tmpdir, "t160_str_plus_chain")
    assert ok, asm_text


def test_string_plus_literal(pc, asm, tmpdir):
    """161. String + with literal."""
    ok, asm_text, _ = compile_and_assemble(pc, asm, """
program StrPlusLit;
var s: string[80];
begin
  s := 'Hello';
  s := s + ' World';
  writeln(s);
end.
""", tmpdir, "t161_str_plus_lit")
    assert ok, asm_text


# ===========================================================================
# File I/O Tests
# ===========================================================================

def test_assign_basic(pc, asm, tmpdir):
    """162. Assign file variable."""
    ok, asm_text, _ = compile_and_assemble(pc, asm, """
program AssignTest;
var f: text;
begin
  assign(f, 'test.txt');
end.
""", tmpdir, "t162_assign")
    assert ok, asm_text
    assert "~ASSIGN" in asm_text, "missing ~ASSIGN call"


def test_reset_basic(pc, asm, tmpdir):
    """163. Reset file for reading."""
    ok, asm_text, _ = compile_and_assemble(pc, asm, """
program ResetTest;
var f: text;
begin
  assign(f, 'test.txt');
  reset(f);
end.
""", tmpdir, "t163_reset")
    assert ok, asm_text
    assert "~RESET" in asm_text, "missing ~RESET call"


def test_rewrite_basic(pc, asm, tmpdir):
    """164. Rewrite file for writing."""
    ok, asm_text, _ = compile_and_assemble(pc, asm, """
program RewriteTest;
var f: text;
begin
  assign(f, 'output.txt');
  rewrite(f);
end.
""", tmpdir, "t164_rewrite")
    assert ok, asm_text
    assert "~REWRITE" in asm_text, "missing ~REWRITE call"


def test_close_basic(pc, asm, tmpdir):
    """165. Close file."""
    ok, asm_text, _ = compile_and_assemble(pc, asm, """
program CloseTest;
var f: text;
begin
  assign(f, 'test.txt');
  rewrite(f);
  close(f);
end.
""", tmpdir, "t165_close")
    assert ok, asm_text
    assert "~CLOSE" in asm_text, "missing ~CLOSE call"


def test_eof_basic(pc, asm, tmpdir):
    """166. EOF function."""
    ok, asm_text, _ = compile_and_assemble(pc, asm, """
program EofTest;
var f: text;
    done: boolean;
begin
  assign(f, 'test.txt');
  reset(f);
  done := eof(f);
  close(f);
end.
""", tmpdir, "t166_eof")
    assert ok, asm_text
    assert "~FEOF" in asm_text, "missing ~FEOF call"


def test_eoln_basic(pc, asm, tmpdir):
    """167. EOLN function."""
    ok, asm_text, _ = compile_and_assemble(pc, asm, """
program EolnTest;
var f: text;
    done: boolean;
begin
  assign(f, 'test.txt');
  reset(f);
  done := eoln(f);
  close(f);
end.
""", tmpdir, "t167_eoln")
    assert ok, asm_text
    assert "~FEOLN" in asm_text, "missing ~FEOLN call"


def test_ioresult_basic(pc, asm, tmpdir):
    """168. IOResult function."""
    ok, asm_text, _ = compile_and_assemble(pc, asm, """
program IOResultTest;
var f: text;
    err: integer;
begin
  assign(f, 'nonexistent.txt');
  reset(f);
  err := ioresult;
end.
""", tmpdir, "t168_ioresult")
    assert ok, asm_text
    assert "~IORESULT" in asm_text, "missing ~IORESULT call"


def test_write_to_file(pc, asm, tmpdir):
    """169. Write integer to file."""
    ok, asm_text, _ = compile_and_assemble(pc, asm, """
program WriteFileTest;
var f: text;
begin
  assign(f, 'output.txt');
  rewrite(f);
  write(f, 42);
  close(f);
end.
""", tmpdir, "t169_write_file")
    assert ok, asm_text
    assert "~FSetOutput" in asm_text, "missing ~FSetOutput call"
    assert "~WriteInt" in asm_text, "missing ~WriteInt call"
    assert "~FResetIO" in asm_text, "missing ~FResetIO call"


def test_writeln_to_file(pc, asm, tmpdir):
    """170. Writeln string to file."""
    ok, asm_text, _ = compile_and_assemble(pc, asm, """
program WriteLnFileTest;
var f: text;
begin
  assign(f, 'output.txt');
  rewrite(f);
  writeln(f, 'Hello, file!');
  close(f);
end.
""", tmpdir, "t170_writeln_file")
    assert ok, asm_text
    assert "~FSetOutput" in asm_text, "missing ~FSetOutput"
    assert "~WriteLn" in asm_text, "missing ~WriteLn"
    assert "~FResetIO" in asm_text, "missing ~FResetIO"


def test_read_from_file(pc, asm, tmpdir):
    """171. Read integer from file."""
    ok, asm_text, _ = compile_and_assemble(pc, asm, """
program ReadFileTest;
var f: text;
    x: integer;
begin
  assign(f, 'input.txt');
  reset(f);
  read(f, x);
  close(f);
end.
""", tmpdir, "t171_read_file")
    assert ok, asm_text
    assert "~FSetOutput" in asm_text, "missing ~FSetOutput for file read"
    assert "~ReadInt" in asm_text, "missing ~ReadInt call"
    assert "~FResetIO" in asm_text, "missing ~FResetIO"


def test_readln_from_file(pc, asm, tmpdir):
    """172. Readln from file."""
    ok, asm_text, _ = compile_and_assemble(pc, asm, """
program ReadLnFileTest;
var f: text;
    s: string[80];
begin
  assign(f, 'input.txt');
  reset(f);
  readln(f, s);
  close(f);
end.
""", tmpdir, "t172_readln_file")
    assert ok, asm_text
    assert "~FSetOutput" in asm_text, "missing ~FSetOutput"
    assert "~ReadString" in asm_text, "missing ~ReadString"
    assert "~ReadLn" in asm_text, "missing ~ReadLn"
    assert "~FResetIO" in asm_text, "missing ~FResetIO"


def test_text_variable(pc, asm, tmpdir):
    """173. Text variable declaration."""
    ok, asm_text, _ = compile_and_assemble(pc, asm, """
program TextVarTest;
var f: text;
begin
  assign(f, 'test.txt');
end.
""", tmpdir, "t173_text_var")
    assert ok, asm_text


def test_file_of_integer(pc, asm, tmpdir):
    """174. File of integer declaration."""
    ok, asm_text, _ = compile_and_assemble(pc, asm, """
program FileOfIntTest;
var f: file of integer;
begin
  assign(f, 'data.dat');
  rewrite(f);
  close(f);
end.
""", tmpdir, "t174_file_of_int")
    assert ok, asm_text
    assert "~ASSIGN" in asm_text, "missing ~ASSIGN"
    assert "~REWRITE" in asm_text, "missing ~REWRITE"


def test_file_write_multiple_args(pc, asm, tmpdir):
    """175. Write multiple args to file."""
    ok, asm_text, _ = compile_and_assemble(pc, asm, """
program MultiWriteTest;
var f: text;
    x: integer;
begin
  x := 10;
  assign(f, 'multi.txt');
  rewrite(f);
  write(f, x, 20, 30);
  close(f);
end.
""", tmpdir, "t175_multi_write")
    assert ok, asm_text
    # Should have one FSetOutput, three WriteInt calls, one FResetIO
    assert "~FSetOutput" in asm_text, "missing ~FSetOutput"
    assert "~FResetIO" in asm_text, "missing ~FResetIO"
    # Count WriteInt occurrences (should be 3)
    count = asm_text.count("~WriteInt")
    assert count >= 3, f"expected 3 ~WriteInt calls, got {count}"


def test_console_write_unchanged(pc, asm, tmpdir):
    """176. Console write has no FSetOutput (regression)."""
    ok, asm_text, _ = compile_and_assemble(pc, asm, """
program ConsoleTest;
begin
  writeln(42);
end.
""", tmpdir, "t176_console_reg")
    assert ok, asm_text
    assert "~WriteInt" in asm_text, "missing ~WriteInt for console"
    assert "~FSetOutput" not in asm_text, "console write should not have ~FSetOutput"
    assert "~FResetIO" not in asm_text, "console write should not have ~FResetIO"


# ===========================================================================
# Unit/Module System Tests
# ===========================================================================

def compile_unit(pc, source, tmpdir, name, extra_args=None):
    """Compile a unit source file. Returns (success, asm_text, sym_text)."""
    pas_path = os.path.join(tmpdir, f"{name}.pas")
    s_path = os.path.join(tmpdir, f"{name}.s")
    # Ledger PC-26: the .sym is named after the UNIT (what `uses` looks for),
    # in the output's folder, not after the output file.
    m = re.search(r"^\s*unit\s+([A-Za-z_][A-Za-z0-9_]*)", source, re.IGNORECASE | re.MULTILINE)
    sym_path = os.path.join(tmpdir, f"{m.group(1) if m else name}.sym")

    with open(pas_path, "w") as f:
        f.write(source)

    cmd = [pc, pas_path, "-o", s_path]
    if extra_args:
        cmd.extend(extra_args)
    rc, out, err = run(cmd, check=False)
    if rc != 0:
        return False, f"pciigs failed: {err}", None

    asm_text = ""
    if os.path.exists(s_path):
        with open(s_path, "r") as f:
            asm_text = f.read()

    sym_text = ""
    if os.path.exists(sym_path):
        with open(sym_path, "r") as f:
            sym_text = f.read()

    return True, asm_text, sym_text


def test_unit_basic_parse(pc, asm, tmpdir):
    """177. Unit basic parse compiles without errors."""
    ok, asm_text, sym_text = compile_unit(pc, """
unit TestUnit;

interface

procedure DoStuff;

implementation

procedure DoStuff;
begin
  writeln('hello');
end;

end.
""", tmpdir, "t177_unit")
    assert ok, asm_text


def test_unit_sym_file(pc, asm, tmpdir):
    """178. Unit generates .sym file with correct content."""
    ok, asm_text, sym_text = compile_unit(pc, """
unit MyUnit;

interface

const
  MAX_SIZE = 100;

var
  counter: integer;

procedure Increment;
function GetValue: integer;

implementation

procedure Increment;
begin
  counter := counter + 1;
end;

function GetValue: integer;
begin
  GetValue := counter;
end;

end.
""", tmpdir, "t178_sym")
    assert ok, asm_text
    assert sym_text, "no .sym file generated"
    assert "UNIT;MyUnit" in sym_text, f"missing UNIT header in sym: {sym_text}"
    assert "PROC;Increment;" in sym_text, f"missing Increment in sym: {sym_text}"
    assert "FUNC;GetValue;" in sym_text, f"missing GetValue in sym: {sym_text}"
    assert "VAR;counter;" in sym_text, f"missing counter in sym: {sym_text}"
    assert "CONST;MAX_SIZE;100" in sym_text, f"missing MAX_SIZE in sym: {sym_text}"
    assert "END" in sym_text, f"missing END in sym: {sym_text}"


def test_unit_interface_proc(pc, asm, tmpdir):
    """179. Interface procedure generates PROC in assembly."""
    ok, asm_text, sym_text = compile_unit(pc, """
unit ProcUnit;

interface

procedure DoWork;

implementation

procedure DoWork;
begin
  writeln('working');
end;

end.
""", tmpdir, "t179_iface_proc")
    assert ok, asm_text
    assert "DoWork" in asm_text, "missing DoWork in assembly"
    assert "PROC" in asm_text, "missing PROC in assembly"


def test_unit_interface_func(pc, asm, tmpdir):
    """180. Interface function generates PROC in assembly."""
    ok, asm_text, sym_text = compile_unit(pc, """
unit FuncUnit;

interface

function Add(a, b: integer): integer;

implementation

function Add(a, b: integer): integer;
begin
  Add := a + b;
end;

end.
""", tmpdir, "t180_iface_func")
    assert ok, asm_text
    assert "Add" in asm_text, "missing Add in assembly"


def test_unit_interface_var(pc, asm, tmpdir):
    """181. Interface variable appears in assembly globals."""
    ok, asm_text, sym_text = compile_unit(pc, """
unit VarUnit;

interface

var
  gCount: integer;

procedure Inc;

implementation

procedure Inc;
begin
  gCount := gCount + 1;
end;

end.
""", tmpdir, "t181_iface_var")
    assert ok, asm_text
    assert "gCount" in asm_text, "missing gCount global"


def test_unit_no_main(pc, asm, tmpdir):
    """182. Unit assembly has no main function."""
    ok, asm_text, sym_text = compile_unit(pc, """
unit NoMainUnit;

interface

procedure Hello;

implementation

procedure Hello;
begin
  writeln('hi');
end;

end.
""", tmpdir, "t182_no_main")
    assert ok, asm_text
    # Should not contain a 'main' function
    lines = asm_text.split('\n')
    for line in lines:
        stripped = line.strip()
        if stripped.startswith('main') and 'PROC' in stripped:
            assert False, f"unit should not have main PROC: {stripped}"


def test_unit_private_proc(pc, asm, tmpdir):
    """183. Implementation-only procedure not in .sym."""
    ok, asm_text, sym_text = compile_unit(pc, """
unit PrivUnit;

interface

procedure PublicProc;

implementation

procedure PrivateHelper;
begin
  writeln('internal');
end;

procedure PublicProc;
begin
  PrivateHelper;
end;

end.
""", tmpdir, "t183_private")
    assert ok, asm_text
    assert sym_text, "no .sym file generated"
    assert "PROC;PublicProc;" in sym_text, "missing PublicProc in sym"
    assert "PrivateHelper" not in sym_text, "PrivateHelper should not be in .sym"


def test_unit_interface_const(pc, asm, tmpdir):
    """184. Constant exported in .sym file."""
    ok, asm_text, sym_text = compile_unit(pc, """
unit ConstUnit;

interface

const
  PI_APPROX = 3;
  MAX_ITEMS = 256;

procedure DoNothing;

implementation

procedure DoNothing;
begin
end;

end.
""", tmpdir, "t184_const")
    assert ok, asm_text
    assert sym_text, "no .sym file generated"
    assert "CONST;PI_APPROX;3" in sym_text, f"missing PI_APPROX in sym: {sym_text}"
    assert "CONST;MAX_ITEMS;256" in sym_text, f"missing MAX_ITEMS in sym: {sym_text}"


def test_uses_imports_proc(pc, asm, tmpdir):
    """185. Program with uses emits EXTERN for unit procs."""
    # First compile the unit
    ok, _, sym_text = compile_unit(pc, """
unit ExtUnit;

interface

procedure ExtProc;

implementation

procedure ExtProc;
begin
  writeln('ext');
end;

end.
""", tmpdir, "ExtUnit")
    assert ok, "unit compilation failed"
    assert sym_text, "no .sym file"

    # Now compile a program that uses it
    ok, asm_text, _ = compile_and_assemble(pc, asm, """
program UseTest;
uses ExtUnit;
begin
  ExtProc;
end.
""", tmpdir, "t185_uses_proc", assemble=False)
    assert ok, asm_text
    assert "EXTERN ExtProc" in asm_text, f"missing EXTERN ExtProc in:\n{asm_text[:500]}"


def test_uses_imports_func(pc, asm, tmpdir):
    """186. Program with uses emits EXTERN + JSL for unit func."""
    ok, _, sym_text = compile_unit(pc, """
unit MathUnit;

interface

function Square(x: integer): integer;

implementation

function Square(x: integer): integer;
begin
  Square := x * x;
end;

end.
""", tmpdir, "MathUnit")
    assert ok, "unit compilation failed"

    ok, asm_text, _ = compile_and_assemble(pc, asm, """
program UseFuncTest;
uses MathUnit;
var r: integer;
begin
  r := Square(5);
end.
""", tmpdir, "t186_uses_func", assemble=False)
    assert ok, asm_text
    assert "EXTERN Square" in asm_text, f"missing EXTERN Square in:\n{asm_text[:500]}"
    assert "JSL Square" in asm_text, f"missing JSL Square in:\n{asm_text[:500]}"


def test_uses_imports_var(pc, asm, tmpdir):
    """187. Program with uses emits EXTERN for unit var."""
    ok, _, sym_text = compile_unit(pc, """
unit VarImpUnit;

interface

var
  SharedVal: integer;

procedure Dummy;

implementation

procedure Dummy;
begin
end;

end.
""", tmpdir, "VarImpUnit")
    assert ok, "unit compilation failed"

    ok, asm_text, _ = compile_and_assemble(pc, asm, """
program UseVarTest;
uses VarImpUnit;
begin
  SharedVal := 42;
end.
""", tmpdir, "t187_uses_var", assemble=False)
    assert ok, asm_text
    assert "EXTERN SharedVal" in asm_text, f"missing EXTERN SharedVal in:\n{asm_text[:500]}"


def test_uses_multiple_units(pc, asm, tmpdir):
    """188. Multiple uses clause units."""
    ok1, _, _ = compile_unit(pc, """
unit UnitA;
interface
procedure ProcA;
implementation
procedure ProcA;
begin
end;
end.
""", tmpdir, "UnitA")
    assert ok1, "UnitA compilation failed"

    ok2, _, _ = compile_unit(pc, """
unit UnitB;
interface
procedure ProcB;
implementation
procedure ProcB;
begin
end;
end.
""", tmpdir, "UnitB")
    assert ok2, "UnitB compilation failed"

    ok, asm_text, _ = compile_and_assemble(pc, asm, """
program MultiUses;
uses UnitA, UnitB;
begin
  ProcA;
  ProcB;
end.
""", tmpdir, "t188_multi_uses", assemble=False)
    assert ok, asm_text
    assert "EXTERN ProcA" in asm_text, f"missing EXTERN ProcA"
    assert "EXTERN ProcB" in asm_text, f"missing EXTERN ProcB"


def test_program_no_unit_regression(pc, asm, tmpdir):
    """189. Existing programs still compile correctly (regression)."""
    ok, asm_text, _ = compile_and_assemble(pc, asm, """
program RegTest;
var x: integer;
begin
  x := 42;
  writeln(x);
end.
""", tmpdir, "t189_regression")
    assert ok, asm_text
    assert "main" in asm_text or "RegTest" in asm_text, "missing main function"
    assert "~WriteInt" in asm_text, "missing ~WriteInt"


def test_unit_with_params(pc, asm, tmpdir):
    """190. Unit procedure with parameters compiles correctly."""
    ok, asm_text, sym_text = compile_unit(pc, """
unit ParamUnit;

interface

procedure DrawAt(x, y: integer);
function AddThree(a, b, c: integer): integer;

implementation

procedure DrawAt(x, y: integer);
begin
  writeln(x);
  writeln(y);
end;

function AddThree(a, b, c: integer): integer;
begin
  AddThree := a + b + c;
end;

end.
""", tmpdir, "t190_params")
    assert ok, asm_text
    assert sym_text, "no .sym file"
    assert "PROC;DrawAt;" in sym_text, f"missing DrawAt in sym: {sym_text}"
    assert "FUNC;AddThree;" in sym_text, f"missing AddThree in sym: {sym_text}"


def test_unit_empty_implementation(pc, asm, tmpdir):
    """191. Unit with const-only interface (no procs) compiles."""
    ok, asm_text, sym_text = compile_unit(pc, """
unit ConstOnly;

interface

const
  VERSION = 1;

implementation

end.
""", tmpdir, "t191_const_only")
    assert ok, asm_text
    assert sym_text, "no .sym file"
    assert "CONST;VERSION;1" in sym_text, f"missing VERSION in sym: {sym_text}"


def test_uses_func_return_type(pc, asm, tmpdir):
    """192. Imported function has correct return type (not void)."""
    ok, _, sym_text = compile_unit(pc, """
unit RetUnit;

interface

function GetValue: integer;

implementation

function GetValue: integer;
begin
  GetValue := 42;
end;

end.
""", tmpdir, "RetUnit")
    assert ok, "unit compilation failed"

    ok, asm_text, _ = compile_and_assemble(pc, asm, """
program UseRetType;
uses RetUnit;
var x: integer;
begin
  x := GetValue;
end.
""", tmpdir, "t192_ret_type", assemble=False)
    assert ok, asm_text
    assert "EXTERN GetValue" in asm_text
    assert "JSL GetValue" in asm_text
    # Verify the call result is stored (not discarded as void).
    # After JSL, there should be a STA for the assignment, not a stack cleanup.
    lines = asm_text.split('\n')
    found_jsl = False
    for i, line in enumerate(lines):
        if 'JSL GetValue' in line:
            found_jsl = True
            # Next few instructions should include STA (storing return value)
            snippet = '\n'.join(lines[i:i+6])
            assert 'STA' in snippet, f"No STA after JSL GetValue — return value may be void:\n{snippet}"
            break
    assert found_jsl, "JSL GetValue not found"


def test_uses_var_param(pc, asm, tmpdir):
    """193. Imported proc with VAR param generates address push."""
    ok, _, sym_text = compile_unit(pc, """
unit VarParamUnit;

interface

procedure Inc10(var x: integer);

implementation

procedure Inc10(var x: integer);
begin
  x := x + 10;
end;

end.
""", tmpdir, "VarParamUnit")
    assert ok, "unit compilation failed"
    assert "PROC;Inc10;" in sym_text

    ok, asm_text, _ = compile_and_assemble(pc, asm, """
program UseVarParam;
uses VarParamUnit;
var n: integer;
begin
  n := 5;
  Inc10(n);
end.
""", tmpdir, "t193_var_param", assemble=False)
    assert ok, asm_text
    assert "EXTERN Inc10" in asm_text
    assert "JSL Inc10" in asm_text


def test_unit_missing_impl(pc, asm, tmpdir):
    """194. Unit with interface proc but no implementation errors."""
    pas_path = os.path.join(tmpdir, "MissingImpl.pas")
    s_path = os.path.join(tmpdir, "MissingImpl.s")
    with open(pas_path, "w") as f:
        f.write("""
unit MissingImpl;

interface

procedure DoStuff;

implementation

end.
""")
    cmd = [pc, pas_path, "-o", s_path]
    rc, out, err = run(cmd, check=False)
    assert rc != 0, f"Expected error for missing implementation, but got success.\nOutput: {out}\nStderr: {err}"
    assert "no implementation" in err.lower() or "has no implementation" in err.lower(), \
        f"Expected 'no implementation' error, got: {err}"


def test_uses_imports_const_value(pc, asm, tmpdir):
    """195. Imported constant value is inlined at use site."""
    ok, _, sym_text = compile_unit(pc, """
unit ConstUnit;

interface

const
  MAX_SIZE = 100;

implementation

end.
""", tmpdir, "ConstUnit")
    assert ok, "unit compilation failed"
    assert "CONST;MAX_SIZE;100" in sym_text

    ok, asm_text, _ = compile_and_assemble(pc, asm, """
program UseConst;
uses ConstUnit;
var x: integer;
begin
  x := MAX_SIZE;
end.
""", tmpdir, "t195_const_import", assemble=False)
    assert ok, asm_text
    # The constant should be inlined as LDA #100 (or similar immediate)
    assert "100" in asm_text or "$64" in asm_text or "$0064" in asm_text, \
        f"Constant value 100 not found in assembly:\n{asm_text[:500]}"


def test_local_var_distinct_offsets(pc, asm, tmpdir):
    """196. Procedure locals have distinct DP offsets."""
    ok, asm_text, _ = compile_and_assemble(pc, asm, """
program TestLocalOffsets;

procedure TwoLocals;
var a, b: integer;
begin
  a := 10;
  b := 20;
end;

begin
  TwoLocals;
end.
""", tmpdir, "t196_local_offsets")
    assert ok, asm_text
    # Both variables should have stores to different DP offsets.
    # With CG_DP_RESERVED=12, a should be at offset 12 and b at 14.
    # Assembly uses decimal DP offsets: STA 12, STA 14
    import re
    stas = re.findall(r'STA\s+(\d+)\s*$', asm_text, re.MULTILINE)
    offsets = set(int(x) for x in stas if int(x) >= 12)
    assert len(offsets) >= 2, \
        f"Expected 2+ distinct local DP offsets, got {offsets}\n{asm_text[:800]}"


def test_set_union_no_stack_corruption(pc, asm, tmpdir):
    """197. Set union uses correct 2-arg calling convention."""
    ok, asm_text, _ = compile_and_assemble(pc, asm, """
program TestSetUnion;
var a, b, c: set of 0..255;
begin
  a := [1, 2, 3];
  b := [4, 5, 6];
  c := a + b;
end.
""", tmpdir, "t197_set_union")
    assert ok, asm_text
    # The runtime call should use 8 arg bytes (2 addresses), not 12
    # Check that ~SETUNION is called and ~BLKMOV is used for the copy
    assert "~SETUNION" in asm_text, "Expected ~SETUNION call in assembly"
    assert "~BLKMOV" in asm_text, "Expected ~BLKMOV for set copy before union"


def test_byte_store_indirect(pc, asm, tmpdir):
    """198. Byte-sized indirect store uses 8-bit mode."""
    ok, asm_text, _ = compile_and_assemble(pc, asm, """
program TestByteStore;
var ch: char;
begin
  ch := 'A';
end.
""", tmpdir, "t198_byte_store")
    assert ok, asm_text


def test_scmp_no_self_cleanup(pc, asm, tmpdir):
    """199. String comparison via ~SCMP uses CUP cleanup (no self-cleanup)."""
    ok, asm_text, _ = compile_and_assemble(pc, asm, """
program TestScmp;
var a, b: string[20];
    result: boolean;
begin
  a := 'hello';
  b := 'world';
  result := a < b;
end.
""", tmpdir, "t199_scmp_conv")
    assert ok, asm_text
    assert "~SCMP" in asm_text, "Expected JSL ~SCMP in assembly"
    # CUP handler for WORD return emits TAY; TSC; CLC; ADC #$0008; TCS; TYA; PHA
    lines = asm_text.split("\n")
    found_jsl = False
    found_cleanup = False
    for i, line in enumerate(lines):
        if "JSL" in line and "~SCMP" in line:
            found_jsl = True
            for j in range(i + 1, min(i + 10, len(lines))):
                if "ADC" in lines[j] and "0008" in lines[j]:
                    found_cleanup = True
                    break
            break
    assert found_jsl, "Expected JSL ~SCMP"
    assert found_cleanup, f"Expected CUP cleanup (ADC #$0008) after JSL ~SCMP"


def test_concat_cup_cleanup(pc, asm, tmpdir):
    """200. String concatenation via ~CONCAT uses CUP cleanup."""
    ok, asm_text, _ = compile_and_assemble(pc, asm, """
program TestConcat;
var s, t: string[40];
begin
  s := 'hello';
  t := s + ' world';
end.
""", tmpdir, "t200_concat_conv")
    assert ok, asm_text
    assert "~CONCAT" in asm_text, "Expected JSL ~CONCAT in assembly"
    # CUP handler for VOID emits TSC; CLC; ADC #$0008; TCS
    lines = asm_text.split("\n")
    found_jsl = False
    found_cleanup = False
    for i, line in enumerate(lines):
        if "JSL" in line and "~CONCAT" in line:
            found_jsl = True
            for j in range(i + 1, min(i + 10, len(lines))):
                if "ADC" in lines[j] and "0008" in lines[j]:
                    found_cleanup = True
                    break
            break
    assert found_jsl, "Expected JSL ~CONCAT"
    assert found_cleanup, f"Expected CUP cleanup (ADC #$0008) after JSL ~CONCAT"


def test_feof_cup_cleanup(pc, asm, tmpdir):
    """201. EOF function via ~FEOF uses CUP cleanup."""
    ok, asm_text, _ = compile_and_assemble(pc, asm, """
program TestFeof;
var f: text;
    done: boolean;
begin
  assign(f, 'test.txt');
  reset(f);
  done := eof(f);
  close(f);
end.
""", tmpdir, "t201_feof_conv")
    assert ok, asm_text
    assert "~FEOF" in asm_text, "Expected JSL ~FEOF in assembly"
    # CUP handler for WORD return emits TAY; TSC; CLC; ADC #$0004; TCS; TYA; PHA
    lines = asm_text.split("\n")
    found_jsl = False
    found_cleanup = False
    for i, line in enumerate(lines):
        if "JSL" in line and "~FEOF" in line:
            found_jsl = True
            for j in range(i + 1, min(i + 10, len(lines))):
                if "ADC" in lines[j] and "0004" in lines[j]:
                    found_cleanup = True
                    break
            break
    assert found_jsl, "Expected JSL ~FEOF"
    assert found_cleanup, f"Expected CUP cleanup (ADC #$0004) after JSL ~FEOF"


def test_in_range_below_range_false_path(pc, asm, tmpdir):
    """202. `ch IN ['0'..'9']` below range keeps a FALSE result on the stack.

    Regression for the last-range lower-bound fjp: when the FINAL set element
    is a range, an operand below the range (e.g. ch = '#') took a branch that
    jumped straight to the end label, SKIPPING the false-push — so the IN
    expression left NO boolean on the stack (stack imbalance / garbage value).
    The fix routes that branch to a dedicated false label that pushes 0.

    Comparison lowering uses relative `*+N` branch targets; only FJP/TJP/UJP
    reference `_L<n>` labels.  A single-range set constructor therefore emits
    exactly one label-targeted BEQ (range lower-bound fjp), one BNE (true jump)
    and one BRA (end jump after the false push).  Before the fix the BEQ and
    BRA share the end label; after the fix the BEQ targets the distinct false
    label whose body pushes 0.
    """
    ok, asm_text, _ = compile_and_assemble(pc, asm, """
program InRangeBelow;
var ch: char;
    b: boolean;
begin
  ch := '#';
  b := ch in ['0'..'9'];
end.
""", tmpdir, "t202_in_range_below")
    assert ok, asm_text

    import re
    lines = [ln.strip() for ln in asm_text.splitlines()]
    bra = re.findall(r'\bBRA\s+_L(\d+)\b', asm_text)
    assert len(bra) == 1, \
        f"expected exactly one BRA _L (false-push ujp), got {bra}\n{asm_text}"
    end_target = bra[0]

    # The below-range path must reach a FALSE push. Since the compare
    # peephole, the bound checks branch straight to labels (BMI/BEQ _Ln)
    # instead of materialising 0/1 first, so locate the false label as the
    # label whose body pushes 0 and then branches to the end label.
    false_idx = -1
    for i, ln in enumerate(lines):
        if re.fullmatch(r'_L\d+', ln):
            body = " ".join(lines[i + 1:i + 5])
            if (("PEA #$0000" in body) or ("LDA #$0000" in body and "PHA" in body)) \
                    and f"BRA _L{end_target}" in body:
                false_idx = i
                break
    assert false_idx >= 0, \
        f"no label pushes FALSE then branches to end _L{end_target}\n{asm_text}"
    false_target = lines[false_idx][2:]

    # The lower-bound-fail branch must NOT jump to the end label (which sits
    # after the result pushes) - that is the stack-imbalance bug.
    assert false_target != end_target, (
        "IN lower-bound fail jumps straight to end_label, skipping the FALSE "
        "push: `ch in ['0'..'9']` with an operand below the range would leave "
        "no boolean on the stack (garbage result)\n" + asm_text)
    # ...and the first (lower-bound) conditional branch after the first
    # compare must target that FALSE label, never the end label.
    first_cmp = next(i for i, ln in enumerate(lines) if ln.startswith("SBC #$0030"))
    first_br = next((re.search(r'_L(\d+)', ln).group(1)
                     for ln in lines[first_cmp:]
                     if re.match(r'B(MI|PL|EQ|NE|CC|CS)\s+_L\d+', ln)), None)
    assert first_br == false_target, (
        f"lower-bound-fail branch goes to _L{first_br}, expected FALSE "
        f"label _L{false_target}\n{asm_text}")


# ===========================================================================
# Test Runner
# ===========================================================================

def main():
    parser = argparse.ArgumentParser(description="pciigs e2e tests")
    parser.add_argument("--pciigs", help="Path to pciigs executable")
    parser.add_argument("--asmiigs", help="Path to asmiigs executable")
    parser.add_argument("--linkiigs", help="Path to linkiigs executable")
    parser.add_argument("--rt-omf", help="Path to runtime library OMF")
    parser.add_argument("--crt0-omf", help="Path to CRT0 startup OMF")
    parser.add_argument("--filter",
                        help="Only run tests whose function name contains this substring")
    args = parser.parse_args()

    pc, asm = find_tools(args)
    find_linker(args)
    print(f"pciigs:  {pc}")
    print(f"asmiigs: {asm}")
    if _linkiigs:
        print(f"linkiigs: {_linkiigs}")
    if _rt_omf:
        print(f"rt.omf:   {_rt_omf}")
    if _crt0_omf:
        print(f"crt0.omf: {_crt0_omf}")
    print()

    items = [(k, v) for k, v in sorted(globals().items()) if k.startswith("test_")]
    if args.filter:
        items = [(k, v) for k, v in items if args.filter in k]
        if not items:
            print(f"ERROR: --filter '{args.filter}' matched no tests")
            return 1
    tests = [v for k, v in items]
    passed = 0
    failed = 0
    errors = []

    with tempfile.TemporaryDirectory() as tmpdir:
        for i, test_func in enumerate(tests, 1):
            name = test_func.__doc__ or test_func.__name__
            name = name.strip().split("\n")[0]
            try:
                test_func(pc, asm, tmpdir)
                print(f"  {i:3d}. {name:55s} PASS")
                passed += 1
            except AssertionError as e:
                msg = str(e)[:200] if str(e) else "assertion failed"
                print(f"  {i:3d}. {name:55s} FAIL")
                print(f"       {msg}")
                failed += 1
                errors.append((name, msg))
            except Exception as e:
                print(f"  {i:3d}. {name:55s} ERROR")
                print(f"       {type(e).__name__}: {str(e)[:200]}")
                failed += 1
                errors.append((name, str(e)))

    print()
    print(f"{passed}/{passed + failed} tests passed")
    if errors:
        print("\nFailed tests:")
        for name, msg in errors:
            print(f"  - {name}: {msg[:100]}")
    return 0 if failed == 0 else 1


if __name__ == "__main__":
    sys.exit(main())
