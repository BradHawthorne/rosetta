{ Record with string field, accessed via VAR param.  Wizardry pattern. }
program main;

type
  Person = record
    name: string[20];
    age:  integer
  end;

var p: Person;

procedure init(var rec: Person; n: string; a: integer);
begin
  rec.name := n;
  rec.age := a
end;

procedure show(var rec: Person);
begin
  write(rec.name);
  write('/');
  write(rec.age)
end;

begin
  init(p, 'Fred', 42);
  show(p);
  writeln('')
end.
