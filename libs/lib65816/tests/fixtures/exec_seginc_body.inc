{ Included body for exec_seginc.p — exercises SEGMENT PROCEDURE
  keyword.  Apple/UCSD Pascal marks overlay-loadable procedures with
  SEGMENT PROCEDURE / SEGMENT FUNCTION; pciigs accepts the modifier as
  a contextual no-op (the linker handles segmentation, not the
  compiler).  See parser.c parse_block / parse_unit_implementation
  for the SEGMENT recognition; parse_var_decl breaks when it sees
  SEGMENT IDENT followed by PROCEDURE/FUNCTION (UCSD nested case). }

segment procedure greet;
begin
  write('incOK')
end;

segment function addsegf(x: integer): integer;
begin
  addsegf := x + 35
end;
