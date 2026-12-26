{ exec_multidim.p — exercises multi-dimensional array codegen.
  2D array filled by nested for-loops; reads grid[2,3] which should
  equal 2*10 + 3 = 23.  Expected: "grid[2,3]=23\r". }

program main;
var grid: array[1..3, 1..3] of integer;
    i, j: integer;
begin
  for i := 1 to 3 do
    for j := 1 to 3 do
      grid[i,j] := i * 10 + j;
  write('grid[2,3]=');
  writeln(grid[2,3])
end.
