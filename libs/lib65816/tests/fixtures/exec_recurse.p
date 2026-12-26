{ Recursion test: factorial via recursive function.
  factorial(5) = 120.
  Expected: "f=120\r" }

program main;
var result: integer;

function factorial(n: integer): integer;
begin
  if n <= 1 then
    factorial := 1
  else
    factorial := n * factorial(n - 1)
end;

begin
  result := factorial(5);
  write('f=');
  writeln(result)
end.
