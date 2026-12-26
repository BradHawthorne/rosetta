{ REPEAT-UNTIL loop with set membership test.
  Skip 1, 4, 7 from i=1..10.
  Compute 2+3+5+6+8+9+10 = 43.
  Expected: "sum=43\r" }

program main;

var
  i, sum: integer;
  skip: set of 0..15;

begin
  skip := [1, 4, 7];
  sum := 0;
  i := 0;
  repeat
    i := i + 1;
    if not (i in skip) then
      sum := sum + i
  until i >= 10;
  write('sum=');
  writeln(sum)
end.
