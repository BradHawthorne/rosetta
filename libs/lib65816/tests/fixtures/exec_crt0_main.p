{ exec_crt0_main.p — Pascal fixture for crt0 end-to-end test
  Same logic as exec_pciigs_add.p but the program name is `main`
  (cciigs/pciigs convention) so crt0's `IMPORT main / JSL main`
  resolves at link time. }

program main;
var r : integer;
begin
  r := 5 + 3;
end.
