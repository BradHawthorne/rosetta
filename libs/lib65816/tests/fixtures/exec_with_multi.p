{ Phase 7 — P2: WITH-multi-designator field resolution.
  `with rec1, rec2 do begin a := X; b := Y end` — `a` belongs to rec1,
  `b` belongs to rec2.  Pre-fix BOTH writes used rec1's address as the
  base, so writing `b` wrote past rec1 (corrupting rec2 or worse) and
  reading `b` got garbage.

  Expected: "rec1.a=10,rec2.b=20\r" }

program main;

type
  R1 = record a: integer end;
  R2 = record b: integer end;

var
  rec1: R1;
  rec2: R2;

begin
  with rec1, rec2 do begin
    a := 10;
    b := 20
  end;
  write('rec1.a='); write(rec1.a);
  write(',rec2.b='); writeln(rec2.b)
end.
