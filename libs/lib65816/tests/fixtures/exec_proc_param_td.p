{ Procedural parameter — typedef form.  Validates that
  `type IntFun = function(...): integer` is accepted by parse_type
  and that the alias resolves identically to the inline form. }
program main;

type
  IntFun = function(a, b: integer): integer;

function add(a, b: integer): integer;
begin
  add := a + b
end;

function sub(a, b: integer): integer;
begin
  sub := a - b
end;

function apply(x, y: integer; op: IntFun): integer;
begin
  apply := op(x, y)
end;

begin
  write('add='); write(apply(10, 4, add));
  write(',sub='); writeln(apply(10, 4, sub))
end.
