{ Procedural parameter: function takes a function as argument. }
program main;

function add(a, b: integer): integer;
begin
  add := a + b
end;

function mul(a, b: integer): integer;
begin
  mul := a * b
end;

function apply(x, y: integer; function op(a, b: integer): integer): integer;
begin
  apply := op(x, y)
end;

begin
  write('add='); write(apply(3, 4, add));
  write(',mul='); writeln(apply(3, 4, mul))
end.
