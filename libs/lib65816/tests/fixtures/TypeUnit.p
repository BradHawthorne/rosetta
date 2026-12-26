{ Test unit exporting a record type for cross-unit TYPE/REC import.
  Companion to exec_unit_type.p — validates that imported record
  types resolve fields to correct offsets, not all to offset 0. }

unit TypeUnit;

interface

type
  TPoint = record
    x: integer;
    y: integer;
    z: integer
  end;

procedure TypeUnit_init;

implementation

procedure TypeUnit_init;
begin
end;

end.
