{ exec_pciigs_add.p — Iteration 7 Tier 1 end-to-end fixture

  Minimal Pascal program compiled by pciigs, assembled by asmiigs, linked
  with a hand-written wrapper by linkiigs, then loaded into the sim by
  test_exec_omf_bridge.  Validates the full .pas → .omf → sim pipeline
  for compiler output (not just hand-written assembly).

  The main block sets global r to 5 + 3 via stack-machine evaluation.
  Wrapper JSLs to tiny then STPs; sim verifies r contains 8. }

program tiny;
var r : integer;
begin
  r := 5 + 3;
end.
