{ Function returning a record that contains a string field. }
program main;

type
  Person = record
    age:  integer;
    name: string[10]
  end;

function makePerson(a: integer; n: string): Person;
var p: Person;
begin
  p.age := a;
  p.name := n;
  makePerson := p
end;

var pp: Person;

begin
  pp := makePerson(42, 'alice');
  write('age=');
  write(pp.age);
  write(',name=');
  writeln(pp.name)
end.
