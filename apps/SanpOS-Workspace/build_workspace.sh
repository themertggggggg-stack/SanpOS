#!/bin/bash
# Builds SanpSave (the Save As window) with the AROS x86_64 cross toolchain (run in WSL).  Log: build_workspace.log
cd "$(dirname "$0")"
CC="${TOOLCHAIN:-$HOME/arosbuilds/toolchain-core-x86_64}/x86_64-aros-gcc"
[ -x "$CC" ] || CC="$(command -v x86_64-aros-gcc)"
[ -x "$CC" ] || { echo "x86_64-aros-gcc not found"; exit 1; }
D="${AROSDEV:-$HOME/arosbuilds/core-pc-x86_64/bin/pc-x86_64/AROS/Development}"
[ -f "$D/include/exec/types.h" ] || { echo "AROS headers not found in $D (set AROSDEV=<.../AROS/Development>)"; exit 1; }
FLAGS="-O2 -Wall -Wno-pointer-sign -Wno-unused-function -B$D/lib/ -I$D/include -I$D/include/aros/stdc -I$D/include/aros/posixc"
rm -f SanpSave
{
for L in "-lmui" ""; do
  echo "== trying libs: $L"
  if "$CC" $FLAGS -o SanpSave src/sanpsave.c $L; then echo "BUILD OK ($L)"; break; fi
done
} 2>&1 | tee build_workspace.log
[ -f SanpSave ] || { echo "BUILD FAILED - see build_workspace.log"; exit 1; }
cp SanpSave SanpWorkspace_Install/SanpSave
ls -l SanpSave
