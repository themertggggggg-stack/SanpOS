#!/bin/bash
# Builds the Meridien Web Browser for SanpOS and makes an install ISO.   Ubuntu WSL, one command:
#   bash "${DESKTOP:-$HOME/Desktop}/Ndev/SANPRANTA source code/build_meridien.sh"
SRC="${DESKTOP:-$HOME/Desktop}/Ndev/SANPRANTA source code"
W=$HOME/meridien_build
TC="$HOME/arosbuilds/toolchain-core-x86_64"; export PATH="$HOME/meridien/bin:$TC:$PATH"
CC=$(ls ~/meridien/bin/x86_64-aros-gcc 2>/dev/null || echo x86_64-aros-gcc); echo "using $CC"
AR="${CC%gcc}ar"; command -v "$AR" >/dev/null 2>&1 || AR=x86_64-aros-ar
DEV=$HOME/arosbuilds/core-pc-x86_64/bin/pc-x86_64/AROS/Development
INC="-I$DEV/include -I$DEV/include/aros/stdc -I$DEV/include/aros/posixc"
[ -f "$SRC/Meridien_Web_Browser.zip" ] || { echo "Meridien_Web_Browser.zip is not in the SANPRANTA source code drawer"; exit 1; }
[ -f "$SRC/sanptls_src.zip" ] || { echo "sanptls_src.zip is not in the SANPRANTA source code drawer"; exit 1; }
rm -rf "$W/m" && mkdir -p "$W/m" && unzip -q "$SRC/Meridien_Web_Browser.zip" -d "$W/m" || { echo "unzip failed"; exit 1; }
# --- HTTPS library (mbedTLS): built once, reused on later runs
T=$W/tls
if [ ! -f "$T/libmbed.a" ] || [ ! -f "$T/gentle_v2" ]; then
  echo "building HTTPS library (first run only, a few minutes)..."
  rm -rf "$T" && mkdir -p "$T" && unzip -q "$SRC/sanptls_src.zip" -d "$T" || { echo "tls unzip failed"; exit 1; }
  cd "$T/sanptls" && sed -i 's/\r$//' *.c *.h 2>/dev/null; mkdir -p obj
  # Meridien: small TCP receive window (switchable in the Diagnose menu) so one page cannot flood the network card with packets
  sed -i 's|^static int SendFn|int Https_Gentle = 1;\nstatic int SendFn|' https.c
  sed -i 's|setsockopt(s, SOL_SOCKET, SO_SNDTIMEO, (char \*)&tv, sizeof tv);|&\n    if (Https_Gentle) { long rb = 16384; setsockopt(s, SOL_SOCKET, SO_RCVBUF, (char *)\&rb, sizeof rb); }|' https.c
  sed -i -f "$W/m/core/https_trace.sed" https.c
  grep -q Https_Trace https.c || { echo "could not patch https.c (trace)"; exit 1; }
  grep -q Https_Gentle https.c || { echo "could not patch https.c"; exit 1; }
  export TCF="-O2 -w -fno-stack-protector -Wno-pointer-sign -B$DEV/lib/ $INC -std=gnu99 -DMBEDTLS_CONFIG_FILE=\"sanp_mbedtls_config.h\" -DMBEDTLS_TEST_SW_INET_PTON -I. -Imbedtls/include -Imbedtls/library"
  export CC
  ls mbedtls/library/*.c sanptls.c sanpglue_common.c arosglue.c https.c | xargs -P 4 -I{} sh -c 'b=$(basename {} .c); $CC $TCF -c {} -o obj/$b.o 2>obj/$b.err || echo "FAILED: {}"' 
  ls obj/*.o | wc -l | xargs echo "objects:"
  rm -f "$T/libmbed.a"; $AR rcs "$T/libmbed.a" obj/*.o || exit 1
  [ -f "$T/libmbed.a" ] || { echo "HTTPS library failed - send me obj/*.err"; exit 1; }
  touch "$T/gentle_v2"
  cd "$W"
fi
# --- Meridien (engine + QuickJS + GUI)
cd "$W/m" || exit 1
QJ=core/third_party/quickjs
FLAGS="-O2 -w -DNDEBUG -D__STDC_NO_ATOMICS__=1 -D_GNU_SOURCE -fno-stack-protector -B$DEV/lib/ $INC -Icore -I$QJ -Icore/third_party/libwebp -Icore/third_party/brotli -Icore/third_party/brotli/include -DHAVE_CONFIG_H -Igui -I$T/sanptls"
ENG=""; for f in arena html css layout forms paint img svgimg gradient net js font woff2 bidi; do ENG="$ENG core/$f.c"; done
BROTLI=$(ls core/third_party/brotli/dec/*.c core/third_party/brotli/common/*.c); ENG="$ENG $BROTLI"
WEBP=$(ls core/third_party/libwebp/src/dec/*.c core/third_party/libwebp/src/dsp/*.c core/third_party/libwebp/src/utils/*.c | grep -v quant_levels_utils)
ENG="$ENG $WEBP core/fonts/f_reg.c core/fonts/f_bold.c core/fonts/f_fallback.c core/fonts/f_it.c core/fonts/f_bi.c core/fonts/f_se.c core/fonts/f_seb.c core/fonts/f_sei.c core/fonts/f_sebi.c core/fonts/f_mo.c core/fonts/f_mob.c core/fonts/f_moi.c core/fonts/f_mobi.c $QJ/quickjs.c $QJ/dtoa.c $QJ/libregexp.c $QJ/libunicode.c"
echo "compiling Meridien..."
$CC $FLAGS -o Meridien gui/meridien.c $ENG "$T/libmbed.a" -lmui -lcybergraphics -lm 2>err.txt || { echo "--- compile errors (see err.txt) ---"; head -40 err.txt; exit 1; }
ls -l Meridien
D=${DESKTOP:-$HOME/Desktop}; S=$(date +%H%M%S); rm -rf $D/iso_stage && mkdir -p $D/iso_stage
cp Meridien $D/iso_stage/Meridien; cp gui/icon/Meridien.info $D/iso_stage/Meridien.info || { echo "Meridien.info (the icon) is missing from the source"; exit 1; }; cp "$T/sanptls/cacert.pem" $D/iso_stage/cacert.pem; cp core/fonts/wqy-microhei.ttc $D/iso_stage/cjk.ttc
cat > $D/iso_stage/Install <<'EOT'
Copy Meridien SYS:Utilities/Meridien CLONE QUIET
Copy Meridien.info SYS:Utilities/Meridien.info CLONE QUIET
MakeDir ENVARC:SanpOS
Copy cacert.pem ENVARC:SanpOS/cacert.pem QUIET
Copy cjk.ttc ENVARC:SanpOS/cjk.ttc QUIET
Echo "Meridien Web Browser installed in SYS:Utilities (drawer). Open it from Workbench."
EOT
if command -v xorriso >/dev/null; then xorriso -as mkisofs -quiet -V SANPM$S -J -R -o "$D/Meridien Web Browser.iso" $D/iso_stage 2>&1 | tail -1; else genisoimage -quiet -V SANPM$S -J -R -o "$D/Meridien Web Browser.iso" $D/iso_stage; fi
echo "DONE: Desktop\\Meridien Web Browser.iso   in AROS:  Execute SANPM$S:Install   (the program and its icon are also in Desktop\\iso_stage:  Meridien  and  Meridien.info)"
