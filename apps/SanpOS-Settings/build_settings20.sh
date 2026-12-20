#!/bin/bash
# builds SanpOS Settings for AROS, puts it on your Desktop and makes an install ISO next to it
cd "$(dirname "$0")"
TC="$HOME/arosbuilds/toolchain-core-x86_64"; export PATH="$HOME/meridian/bin:$TC:$PATH"
CC=$(ls ~/meridian/bin/x86_64-aros-gcc 2>/dev/null || echo x86_64-aros-gcc)
echo "using $CC"
$CC -O2 -I. -Ithird_party -o SanpOS_Settings_v20 SanpOSSettings.c sui_draw.c sui_ui.c logo_img.c fonts/opensans_regular.c fonts/opensans_bold.c -lmui -ldatatypes -lcybergraphics -lm 2>err.txt || { echo "--- compile errors (see err.txt) ---"; head -40 err.txt; exit 1; }
D=${DESKTOP:-$HOME/Desktop}
cp SanpOS_Settings_v20 $D/SanpOS_Settings_v20 && ls -l $D/SanpOS_Settings_v20 && echo "DONE -> Desktop/SanpOS_Settings_v20"
T=$(date +%H%M%S); rm -rf $D/iso_stage && mkdir -p $D/iso_stage
cp SanpOS_Settings_v20 $D/iso_stage/SanpOS_Settings
if [ -f $D/ZuneTheme_v12 ]; then cp $D/ZuneTheme_v12 $D/iso_stage/ZuneTheme; elif [ -f $D/ZuneTheme_v11 ]; then cp $D/ZuneTheme_v11 $D/iso_stage/ZuneTheme; elif [ -f $D/ZuneTheme_v10 ]; then cp $D/ZuneTheme_v10 $D/iso_stage/ZuneTheme; fi
cat > $D/iso_stage/Install <<'EOT'
If EXISTS ZuneTheme
  Copy ZuneTheme C:
EndIf
Copy SanpOS_Settings SYS:Prefs/SanpOS_Settings
Echo "SanpOS Settings installed."
EOT
genisoimage -quiet -J -R -V SANPI$T -o $D/SanpOS_Install_$T.iso $D/iso_stage && echo "ISO: SanpOS_Install_$T.iso  volume SANPI$T"
