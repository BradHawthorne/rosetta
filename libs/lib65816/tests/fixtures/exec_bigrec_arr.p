{ Function returning a record with an array field (24 bytes total). }
program main;

type
  Stats = record
    count: integer;
    items: array[1..10] of integer
  end;

function fillStats(n: integer): Stats;
var s: Stats;
    i: integer;
begin
  s.count := n;
  for i := 1 to n do
    s.items[i] := i * i;
  fillStats := s
end;

var st: Stats;

begin
  st := fillStats(5);
  write('n=');  write(st.count);
  write(',i3='); write(st.items[3]);
  write(',i5='); writeln(st.items[5])
end.
