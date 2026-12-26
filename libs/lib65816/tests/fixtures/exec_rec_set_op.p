{ Set ops on a set field of a record. }
program main;

type
  Flags = set of 0..15;
  Status = record
    pos:   integer;
    flags: Flags
  end;

var st: Status;

begin
  st.pos := 1;
  st.flags := [3, 5];

  st.flags := st.flags + [9];   { union }
  st.flags := st.flags - [3];   { diff — should remove 3 }

  if 9 in st.flags then write('9Y') else write('9N');
  if 5 in st.flags then write(',5Y') else write(',5N');
  if 3 in st.flags then writeln(',3Y') else writeln(',3N')
end.
