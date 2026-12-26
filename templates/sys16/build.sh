#!/bin/sh
# Build this project.  Ledger CLI-02: templates used to ship as a bare main.s
# with repo-root-relative includes, so a scaffolded project could not be built
# from its own directory -- there was nothing to run and nothing saying what to
# run.
#
# ROSETTA_HOME is the include root: a rosetta source checkout, or a
# `cmake --install` prefix (where it is <prefix>/share/rosetta).
set -e
: "${ROSETTA_HOME:?set ROSETTA_HOME to a rosetta checkout or <prefix>/share/rosetta}"
ASM="${ASMIIGS:-asmiigs}"
LINK="${LINKIIGS:-linkiigs}"
"$ASM" main.s -o main.omf -I "$ROSETTA_HOME"
"$LINK" main.omf -o sys16.out -t S16   # a load file: no symbol records (ROS-3)
echo "built sys16.out"
