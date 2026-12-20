#!/bin/bash
# Builds SanpOS Cleaner + an ISO that installs it.   Usage: bash build_cleaner.sh clean1
# The newest-AROS file list comes from your current build (core-pc-x86_64), so run your update/build first.
N=${1:?give an iso name, e.g. clean1}
cd "$(dirname "$0")"
LC_ALL=C sed -i 's/\r$//' *.c *.sh
A=$HOME/arosbuilds; B=$A/core-pc-x86_64
R=$(find $B/bin -maxdepth 3 -type d -name AROS | head -1)
[ -d "$R" ] || { echo "no build folder found under $B/bin"; exit 1; }
TC=$A/toolchain-core-x86_64/x86_64-aros-gcc; D=$B/bin/pc-x86_64/AROS/Development
rm -f SanpCleaner
$TC -O2 -Wall -Wno-pointer-sign -B$D/lib/ -I$D/include -I$D/include/aros/stdc -I$D/include/aros/posixc SanpCleaner.c -o SanpCleaner -L$D/lib 2> build.log
[ -f SanpCleaner ] || { echo "BUILD FAILED:"; grep -E "error|undefined" build.log | head -20; exit 1; }
rm -rf /tmp/cl_iso && mkdir -p /tmp/cl_iso
cd $R
for X in Libs Devs Classes C L Tools Utilities System Rexxc Contrib Extras; do [ -d "$X" ] && find ./$X -type f ! -name "*.o" ! -name "*.a" -printf '%s|%P\n' | sed "s|^\([0-9]*\)|\1|; s#|#|$X/#"; done > /tmp/cl_iso/Manifest.txt
echo "newest-AROS file list: $(wc -l < /tmp/cl_iso/Manifest.txt) files"
cd - >/dev/null
cp SanpCleaner /tmp/cl_iso/
cat > /tmp/cl_iso/Install <<EOS
; SanpOS Cleaner: installs itself in SYS:System and opens
Copy $N:SanpCleaner SYS:System/SanpCleaner CLONE QUIET
Copy $N:Manifest.txt SYS:System/SanpCleaner.manifest QUIET
Protect SYS:System/SanpCleaner +e
SYS:System/SanpCleaner
EOS
genisoimage -quiet -V "$N" -iso-level 3 -J -R -allow-lowercase -o ${DESKTOP:-$HOME/Desktop}/$N.iso /tmp/cl_iso && echo "ISO on your Desktop: $N.iso  -> in the VM: Execute $N:Install"
