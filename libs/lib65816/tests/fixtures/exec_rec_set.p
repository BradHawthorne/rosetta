{ Set inside a record field. }
program main;

type
  Flags = set of 0..15;
  Status = record
    pos: integer;
    f:   Flags
  end;

var st: Status;

begin
  st.pos := 7;
  st.f := [3, 5, 9];

  write('pos=');
  write(st.pos);
  write(',has5=');
  if 5 in st.f then write('Y') else write('N');
  write(',has4=');
  if 4 in st.f then writeln('Y') else writeln('N')
end.
