{ Pointer types test.
  Allocate two integers via NEW, link them, dispose.
  Expected: "p1=42,p2=99\r" }

program main;

type
  IntPtr = ^integer;

var
  p1, p2: IntPtr;

begin
  new(p1);
  new(p2);
  p1^ := 42;
  p2^ := 99;
  write('p1=');
  write(p1^);
  write(',p2=');
  writeln(p2^);
  dispose(p1);
  dispose(p2)
end.
