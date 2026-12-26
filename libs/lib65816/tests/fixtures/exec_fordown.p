{ FOR-DOWNTO loop test.  Compute 10! = 3628800 via DOWNTO loop.
  Expected: "fact=3628800\r" }

program main;
var
  i: integer;
  fact: longint;
begin
  fact := 1;
  for i := 10 downto 1 do
    fact := fact * i;
  write('fact=');
  writeln(fact)
end.
