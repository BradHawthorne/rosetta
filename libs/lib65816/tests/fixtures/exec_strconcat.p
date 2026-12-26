{ exec_strconcat.p — exercises ~COPY + ~CONCAT (string concatenation).
  pciigs lowers `c := a + b` for strings to: ~COPY(a, 1, 255) returns a
  static-buffer copy of a; ~CONCAT(b, copy) appends b in-place.  Then
  the result is BLKMOV'd to c.  Expected: "hello, world!\r". }

program main;
var a, b, c: string[20];
begin
  a := 'hello, ';
  b := 'world!';
  c := a + b;
  writeln(c)
end.
