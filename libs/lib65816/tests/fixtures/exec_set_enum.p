{ Phase 6 — P3: set-of-enum constructor with IDENT-of-constant elements.
  Pre-fix: SET_CTOR only inspected INT_LIT / CHAR_LIT / DOTDOT-of-literals.
  Enum members come as PC_AST_IDENT with sym->kind = PC_SYM_ENUM_CONST —
  silently skipped, bitmap all zero, `Mon in s` always false.

  Expected: "MonY,TueN,WedY,ThuN,FriY\r" }

program main;

type
  Day = (Mon, Tue, Wed, Thu, Fri, Sat, Sun);

var
  s: set of Day;

begin
  s := [Mon, Wed, Fri];
  if Mon in s then write('MonY,') else write('MonN,');
  if Tue in s then write('TueY,') else write('TueN,');
  if Wed in s then write('WedY,') else write('WedN,');
  if Thu in s then write('ThuY,') else write('ThuN,');
  if Fri in s then writeln('FriY') else writeln('FriN')
end.
