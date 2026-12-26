{ Array of record-with-nested-record. arr[i].sub.field. }
program main;

type
  Inner = record
    a: integer;
    b: integer
  end;

  Outer = record
    tag:  integer;
    sub:  Inner
  end;

  BagType = array[1..3] of Outer;

var bag: BagType;
    i:   integer;

begin
  for i := 1 to 3 do begin
    bag[i].tag   := i * 10;
    bag[i].sub.a := i * 100;
    bag[i].sub.b := i * 1000
  end;

  write('t2='); write(bag[2].tag);
  write(',a3='); write(bag[3].sub.a);
  write(',b1='); writeln(bag[1].sub.b)
end.
