{ exec_heap.p — exercises Pascal NEW / DISPOSE + pointer dereference.
  Verifies the runtime heap path (~NEW backed by GS/OS NewHandle on the
  IIgs) and that a value can be written through a pointer and read back.
  Expected: "val=42\r". }

program main;

type
  intptr = ^integer;

var
  p: intptr;

begin
  new(p);
  p^ := 42;
  write('val=');
  writeln(p^);
  dispose(p)
end.
