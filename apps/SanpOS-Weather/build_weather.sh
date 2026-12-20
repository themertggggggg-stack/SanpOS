#!/bin/bash
# Builds SanpOS Weather (one portable executable, icon built in) and an install ISO. Output goes to your Desktop.
cd "$(dirname "$0")"
TC="$HOME/arosbuilds/toolchain-core-x86_64"; export PATH="$HOME/meridian/bin:$TC:$PATH"
CC=$(ls ~/meridian/bin/x86_64-aros-gcc 2>/dev/null || echo x86_64-aros-gcc)
D=${DESKTOP:-$HOME/Desktop}
echo "using $CC"
$CC -O2 -o SanpOS_Weather SanpOSWeather.c -lmui -lm 2>err.txt || $CC -O2 -o SanpOS_Weather SanpOSWeather.c -lmui -lm -lsocket 2>err2.txt || { echo "--- compile errors ---"; grep -E "error|undefined" err.txt | head -30; grep -E "error|undefined" err2.txt | head -30; exit 1; }
cp SanpOS_Weather $D/SanpOS_Weather && ls -l $D/SanpOS_Weather && echo "DONE -> Desktop/SanpOS_Weather"
T=$(date +%H%M%S); S=$(mktemp -d)
cp SanpOS_Weather $S/
gcc -o mkinfo mkinfo.c && ./mkinfo $S/SanpOS_Weather.info || echo "(no .info made)"
cat > $S/Install <<'EOT'
Copy SanpOS_Weather SYS:Utilities/SanpOS_Weather
Copy SanpOS_Weather.info SYS:Utilities/SanpOS_Weather.info
SYS:Utilities/SanpOS_Weather --icon
Echo "SanpOS Weather installed in the SYS:Utilities drawer (Workbench: Utilities)."
Echo "It needs the network stack running; without it you get the saved or sample forecast."
EOT
genisoimage -quiet -J -R -V WEATHER$T -o $D/SanpOS_Weather_$T.iso $S && echo "ISO: C:\\Users\\theme\\Desktop\\SanpOS_Weather_$T.iso"
rm -rf $S
