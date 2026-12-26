{ Pointer to record: dereferenced field access. }
program main;

type
  Node = record
    val:  integer;
    next: integer  { use integer instead of self-ref to avoid the
                     forward-decl gap; we just want p^.val coverage }
  end;

var p: ^Node;
    q: ^Node;

begin
  new(p);
  p^.val  := 100;
  p^.next := 200;

  new(q);
  q^.val  := 300;
  q^.next := 400;

  write('p.v=');  write(p^.val);
  write(',p.n='); write(p^.next);
  write(',q.v='); write(q^.val);
  write(',q.n='); writeln(q^.next);

  { mutate via pointer }
  p^.val := p^.val + 1;
  write('p.v2='); writeln(p^.val);

  dispose(p);
  dispose(q)
end.
