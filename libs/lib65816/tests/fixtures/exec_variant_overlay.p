{ Phase 5 — variant record overlay regression.

  Writes a 16-bit integer field, then reads back via the two CHAR arm
  fields, verifying they alias the SAME memory (true variant overlay).

  Pre-fix: variant arms stacked sequentially, so `i` was at offset 2
  and `(c1, c2)` were at offsets 4 and 5 — distinct memory, no aliasing.
  The two reads returned uninitialized garbage.

  Post-fix: both arms start at offset 2 (after the common `which` field).
  Writing `r.i := $4241` puts $41 in the low byte (c1) and $42 in the
  high byte (c2).  Reading r.c1 = 'A' (=$41), r.c2 = 'B' (=$42).

  Expected: "AB\r" }

program main;

type
  Rec = record
    which: integer;
    case kind: integer of
      1: (i: integer);
      2: (c1, c2: char)
  end;

var
  r: Rec;

begin
  r.i := $4241;          { little-endian: low='A'($41), high='B'($42) }
  write(r.c1);
  writeln(r.c2)
end.
