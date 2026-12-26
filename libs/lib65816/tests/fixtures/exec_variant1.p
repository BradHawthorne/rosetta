{ Variant record test: tagged union with int / char branches.
  Expected: "i=42,c=X\r" }
program main;
type
  Kind = (KInt, KChar);
  Var1 = record
    case k: Kind of
      KInt:  (i: integer);
      KChar: (c: char)
  end;

var
  v: Var1;

begin
  v.k := KInt;
  v.i := 42;
  write('i=');
  write(v.i);

  v.k := KChar;
  v.c := 'X';
  write(',c=');
  writeln(v.c)
end.
