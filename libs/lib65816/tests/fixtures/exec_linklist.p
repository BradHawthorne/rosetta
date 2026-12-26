{ Singly-linked list test: build 3 nodes, traverse summing values.
  Uses inline `^Node` instead of `NodePtr = ^Node;` alias because the
  cross-decl forward type reference (`NodePtr = ^Node;` followed by
  `Node = record ... next: NodePtr end;`) is not yet supported by
  pciigs.  Expected: "sum=6" (1+2+3). }

program main;

type
  Node = record
    val: integer;
    next: ^Node
  end;

var
  head, p: ^Node;
  sum: integer;

begin
  head := nil;
  new(p); p^.val := 1; p^.next := head; head := p;
  new(p); p^.val := 2; p^.next := head; head := p;
  new(p); p^.val := 3; p^.next := head; head := p;
  sum := 0;
  p := head;
  while p <> nil do
  begin
    sum := sum + p^.val;
    p := p^.next
  end;
  write('sum=');
  writeln(sum)
end.
