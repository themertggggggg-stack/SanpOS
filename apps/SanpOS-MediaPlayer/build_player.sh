#!/bin/bash
# Builds SanpOS Media Player (run in WSL).  Log: build_player.log
cd "$(dirname "$0")"
CC="${TOOLCHAIN:-$HOME/arosbuilds/toolchain-core-x86_64}/x86_64-aros-gcc"
[ -x "$CC" ] || CC="$(command -v x86_64-aros-gcc)"
[ -x "$CC" ] || { echo "x86_64-aros-gcc not found"; exit 1; }
D="${AROSDEV:-$HOME/arosbuilds/core-pc-x86_64/bin/pc-x86_64/AROS/Development}"
C="${CONTRIB:-${DESKTOP:-$HOME/Desktop}/Ndev/SANPRANTA source code/AROS-202609-any-x86_64-contrib/Development}"
ln -sfn "$C" "$HOME/.sanp_contrib"; C="$HOME/.sanp_contrib"
[ -f "$D/include/exec/types.h" ] || { echo "AROS headers not found in $D (set AROSDEV=<.../AROS/Development>)"; exit 1; }
[ -f "$C/include/SDL2/SDL.h" ] || { echo "Contrib (SDL2/FFmpeg) not found in $C (set CONTRIB=<.../contrib/Development>)"; exit 1; }
FLAGS="-std=gnu99 -O2 -Wall -Wno-pointer-sign -Wno-unused-function -Wno-misleading-indentation -Wno-deprecated-declarations -D_GNU_SOURCE=1 -B$D/lib/ -I$D/include -I$D/include/aros/stdc -I$D/include/aros/posixc -I$C/include -I$C/include/SDL2 -L$C/lib"
rm -f SanpOSMediaPlayer
{
for L in \
 "-lSDL2_ttf -lSDL2_image -lSDL2 -lavformat -lavcodec -lswscale -lswresample -lavutil -lfreetype2 -ltiff -lpng -ljpeg -llzma -lbz2 -lz -liconv -latomic -lpthread -lGL -lnet -lm" \
 "-lSDL2_ttf -lSDL2_image -lSDL2 -lavformat -lavcodec -lswscale -lswresample -lavutil -lfreetype2 -ltiff -lpng -ljpeg -llzma -lbz2 -lz -liconv -lpthread -lGL -lnet -lm" \
 "-lSDL2_ttf -lSDL2_image -lSDL2 -lavformat -lavcodec -lswscale -lswresample -lavutil -lfreetype2 -lpng -ljpeg -lz -lm -lpthread -lGL" \
 "-lSDL2_ttf -lSDL2_image -lSDL2 -lavformat -lavcodec -lswscale -lswresample -lavutil -lfreetype2 -lpng -ljpeg -lz -lm -lpthread"; do
  echo "== trying libs: $L"
  if "$CC" $FLAGS -o SanpOSMediaPlayer src/engine.c src/main.c $L; then echo "BUILD OK"; break; fi
done
} 2>&1 | tee build_player.log
[ -f SanpOSMediaPlayer ] || { echo "BUILD FAILED - see build_player.log"; exit 1; }
cp SanpOSMediaPlayer SanpOSMediaPlayer_Install/SanpOSMediaPlayer
ls -l SanpOSMediaPlayer
