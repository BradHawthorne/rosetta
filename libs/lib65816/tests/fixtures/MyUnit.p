{ Unit with init block — probe what pciigs currently does. }
unit MyUnit;

interface

var counter: integer;

procedure bump;

implementation

procedure bump;
begin
  counter := counter + 1
end;

begin
  counter := 100  { init block — this should set counter before main }
end.
