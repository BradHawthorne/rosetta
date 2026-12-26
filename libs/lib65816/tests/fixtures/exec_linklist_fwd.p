{ Phase 10 — cross-decl forward type reference (the previously-unsupported
  form).  `NodePtr = ^Node;` references `Node` BEFORE Node is declared.
  Then `Node = record … next: NodePtr end;` closes the cycle.  pciigs
  used to fall back to `^integer` for the forward ref, breaking field
  offsets and pointer arithmetic.

  Post-fix: the parser sees `^Node` (Node not yet a TYPE) and allocates
  a VOID placeholder in the current scope.  When the next TYPE-decl
  iteration parses `Node = record …`, it reuses the placeholder via
  parse_type_decl's lookup_local check and mutates it in place — so
  NodePtr's `^Node` resolves to the record type at link time.

  Same logical content as exec_linklist.p (3-node list, sum its
  values), just exercising the cross-decl form.

  Expected: "sum=6\r" }

program main;

type
  NodePtr = ^Node;
  Node = record
    val:  integer;
    next: NodePtr
  end;

var
  head, p: NodePtr;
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
