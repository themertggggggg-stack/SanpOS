#!/bin/bash
# Builds SanpOS Calendar (one portable executable, icon built in) and an install ISO. Output goes to your Desktop.
cd "$(dirname "$0")"
TC="$HOME/arosbuilds/toolchain-core-x86_64"; export PATH="$HOME/meridian/bin:$TC:$PATH"
CC=$(ls ~/meridian/bin/x86_64-aros-gcc 2>/dev/null || echo x86_64-aros-gcc)
D=${DESKTOP:-$HOME/Desktop}
echo "using $CC"
$CC -O2 -o SanpOS_Calendar SanpOSCalendar.c -lmui -lm 2>err.txt || $CC -O2 -o SanpOS_Calendar SanpOSCalendar.c -lmui -lm -lmui 2>err2.txt || { echo "--- compile errors ---"; grep -E "error|undefined" err.txt | head -30; grep -E "error|undefined" err2.txt | head -30; exit 1; }
cp SanpOS_Calendar $D/SanpOS_Calendar && ls -l $D/SanpOS_Calendar && echo "DONE -> Desktop/SanpOS_Calendar"
T=$(date +%H%M%S); S=$(mktemp -d)
cp SanpOS_Calendar $S/
gcc -o mkinfo mkinfo.c && ./mkinfo $S/SanpOS_Calendar.info || echo "(no .info made)"
cat > $S/Install <<'EOT'
Copy SanpOS_Calendar SYS:Utilities/SanpOS_Calendar
Copy SanpOS_Calendar.info SYS:Utilities/SanpOS_Calendar.info
SYS:Utilities/SanpOS_Calendar --icon
Echo "SanpOS Calendar installed in the SYS:Utilities drawer (Workbench: Utilities)."
Echo "Your events and tasks are kept in ENVARC:SanpOS/Calendar.dat."
EOT
genisoimage -quiet -J -R -V CALENDAR$T -o $D/SanpOS_Calendar_$T.iso $S && echo "ISO: C:\\Users\\theme\\Desktop\\SanpOS_Calendar_$T.iso"
rm -rf $S
