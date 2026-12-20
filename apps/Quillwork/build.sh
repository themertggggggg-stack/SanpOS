#!/bin/bash
# Build Quillwork in Ubuntu WSL (run from this folder)
TC=$HOME/arosbuilds/toolchain-core-x86_64/x86_64-aros-gcc
D=$HOME/arosbuilds/core-pc-x86_64/bin/pc-x86_64/AROS/Development
FLAGS="-std=gnu99 -O2 -Wall -Wno-pointer-sign -Wno-unused -Wno-misleading-indentation -B$D/lib/ -I. -I$D/include -I$D/include/aros/stdc -I$D/include/aros/posixc"
cd "$(dirname "$0")"
mkdir -p obj
sed -i 's/\r$//' *.c *.h 2>/dev/null
fail=0
for f in pfont pdoc play prtf ped pui gfx_soft gfx_aros main_aros; do
  if ! $TC $FLAGS -c $f.c -o obj/$f.o 2>obj/$f.err; then echo "FAILED: $f.c"; cat obj/$f.err; fail=1; fi
done
[ $fail = 1 ] && { echo "Compile errors above."; exit 1; }
for L in "-lm" "-lm -liffparse -lasl" "-lm -licon -ldiskfont -lkeymap -liffparse -lasl" "-lm -licon -ldiskfont -lkeymap -liffparse -lasl -lcybergraphics" "-lm -licon -ldiskfont -lkeymap -liffparse -lasl -lmui"; do
  if $TC $FLAGS obj/*.o $L -o Quillwork 2>obj/link.err; then echo "OK -> Quillwork (libs: $L)"; exit 0; fi
done
echo "LINK FAILED:"; cat obj/link.err; exit 1
