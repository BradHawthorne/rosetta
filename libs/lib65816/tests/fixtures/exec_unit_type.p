{ Cross-unit TYPE/REC import — validates record type with 3 integer fields
  imported via `uses` resolves field offsets correctly.

  Pre-fix: parser.c's REC handler passed NULL to pc_type_add_field, which
  doesn't accumulate offset when ftype is NULL — all fields landed at
  offset 0, so writes collided and all reads returned the same value.

  Expected: "x=11,y=22,z=33\r" }

program main;
uses TypeUnit;

var
  p: TPoint;

begin
  TypeUnit_init;
  p.x := 11;
  p.y := 22;
  p.z := 33;
  write('x=');  write(p.x);
  write(',y='); write(p.y);
  write(',z='); writeln(p.z)
end.
