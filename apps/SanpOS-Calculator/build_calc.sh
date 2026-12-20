#!/bin/bash
# Builds SanpOS Calculator (one portable executable, icon built in) and an install ISO. Output goes to your Desktop.
cd "$(dirname "$0")"
TC="$HOME/arosbuilds/toolchain-core-x86_64"; export PATH="$HOME/meridian/bin:$TC:$PATH"
CC=$(ls ~/meridian/bin/x86_64-aros-gcc 2>/dev/null || echo x86_64-aros-gcc)
D=${DESKTOP:-$HOME/Desktop}
echo "using $CC"
$CC -O2 -o SanpOS_Calculator SanpOSCalc.c -lmui -lm 2>err.txt || $CC -O2 -o SanpOS_Calculator SanpOSCalc.c -lmui 2>err2.txt || { echo "--- compile errors ---"; head -40 err.txt; head -40 err2.txt; exit 1; }
cp SanpOS_Calculator $D/SanpOS_Calculator && ls -l $D/SanpOS_Calculator && echo "DONE -> Desktop/SanpOS_Calculator"
T=$(date +%H%M%S); S=$(mktemp -d)
cp SanpOS_Calculator $S/
cat > $S/Install <<'EOT'
Copy SanpOS_Calculator SYS:Utilities/SanpOS_Calculator
SYS:Utilities/SanpOS_Calculator --icon
Echo "SanpOS Calculator installed in the SYS:Utilities drawer."
EOT
genisoimage -quiet -J -R -V CALC$T -o $D/SanpOS_Calculator_$T.iso $S && echo "ISO: SanpOS_Calculator_$T.iso  volume CALC$T"
rm -rf $S
