(* Phase 22 -- UNIT as ordinary identifier.

   Pre-fix, pciigs's scanner unconditionally reserved "unit" as the
   PC_TOK_UNIT keyword.  That broke any program that used UNIT as a
   parameter, variable, or field name -- a common UCSD Pascal idiom
   (Wizardry V uses `FUNCTION DISK_FIND_FILE( UNIT: INTEGER; ...)`).

   Post-fix UNIT is contextual: recognized only at the top-level
   compilation-unit-header position via current_text_is.  Everywhere
   else it parses as PC_TOK_IDENT.

   Expected output: "u=7 r=42" plus a trailing carriage return. *)

program main;

function double_unit(unit: integer): integer;
var unit_local: integer;
begin
  unit_local := unit + unit;
  double_unit := unit_local
end;

var
  unit: integer;
  r: integer;

begin
  unit := 7;
  r := double_unit(21);
  write('u=', unit);
  writeln(' r=', r)
end.
