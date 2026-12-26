{ Phase 6 — P6: proc-typed variable assignment + indirect call.
  `var f: IntFun; f := add; r := apply(1,2,f)` — pre-fix `f := add`
  auto-called add as zero-arg call (storing the result instead of the
  address), and `apply(..., f)` loaded only 2 of f's 4 bytes.

  Expected: "add=7,mul=12\r" }

program main;

type
  IntFun = function(a, b: integer): integer;

var
  f: IntFun;

function add(a, b: integer): integer;
begin
  add := a + b
end;

function mul(a, b: integer): integer;
begin
  mul := a * b
end;

function apply(x, y: integer; op: IntFun): integer;
begin
  apply := op(x, y)
end;

begin
  f := add;
  write('add='); write(apply(3, 4, f));   { 7 }
  f := mul;
  write(',mul='); writeln(apply(3, 4, f)) { 12 }
end.
