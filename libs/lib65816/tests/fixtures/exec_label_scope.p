{ Phase 7 — P7: per-procedure label scoping.
  Two procedures each declare and use `label 100`.  Pre-fix the
  name → codegen-label-ID mapping was global, so both `100`s resolved
  to the SAME ID — `goto 100` in proc2 jumped to proc1's emitted
  label site (different stack frame → corruption / crash).

  Expected: "p1A:p2B:p1A:\r" }

program main;

procedure proc1;
label 100;
begin
  write('p1');
  goto 100;
  write('XX');           { skipped }
100: write('A:')
end;

procedure proc2;
label 100;
begin
  write('p2');
  goto 100;
  write('YY');           { skipped }
100: write('B:')
end;

begin
  proc1;
  proc2;
  proc1;
  writeln
end.
