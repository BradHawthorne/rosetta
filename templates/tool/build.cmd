@echo off
rem Build this project.  Ledger CLI-02 -- see build.sh for why this exists.
rem ROSETTA_HOME is the include root: a rosetta checkout, or <prefix>\share\rosetta.
if "%ROSETTA_HOME%"=="" (
  echo set ROSETTA_HOME to a rosetta checkout or ^<prefix^>\share\rosetta
  exit /b 1
)
if "%ASMIIGS%"=="" set ASMIIGS=asmiigs
if "%LINKIIGS%"=="" set LINKIIGS=linkiigs
"%ASMIIGS%" main.s -o main.omf -I "%ROSETTA_HOME%" || exit /b 1
"%LINKIIGS%" main.omf -o tool.out -t TOL || exit /b 1
echo built tool.out
