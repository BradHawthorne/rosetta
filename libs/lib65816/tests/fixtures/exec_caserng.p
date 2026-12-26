{ CASE with range labels: dispatch on integer ranges.
  1..3 → small, 4..7 → medium, 8..10 → large, else → other.
  Expected: "5=medium,9=large,15=other,2=small\r" }

program main;

procedure show(n: integer);
begin
  write(n);
  write('=');
  case n of
    1..3:  write('small');
    4..7:  write('medium');
    8..10: write('large')
  else
    write('other')
  end;
  write(',')
end;

begin
  show(5);
  show(9);
  show(15);
  show(2);
  writeln('')
end.
