#!/bin/bash
# Builds Quillwork and makes the install ISO next to this drawer.   Usage: bash make_iso.sh
cd "$(dirname "$0")"
sed -i 's/\r$//' *.c *.h *.sh InstallQuillwork 2>/dev/null
bash build.sh || exit 1
[ -f Quillwork_icon_64.png ] && [ -f Quillwork_icon_64_sel.png ] && cat Quillwork_icon_64.png Quillwork_icon_64_sel.png > Quillwork.info
T=$(date +%H%M%S)
rm -rf ../quillwork_out && mkdir ../quillwork_out
cp Quillwork Quillwork.info InstallQuillwork ../quillwork_out/; [ -f README.txt ] && cp README.txt ../quillwork_out/
genisoimage -quiet -V QUILL$T -J -R -o ../SanpOS_Quillwork_$T.iso ../quillwork_out && echo "ISO: SanpOS_Quillwork_$T.iso   volume QUILL$T"
echo "On SanpOS: open the ISO drawer in a Shell and run  Execute InstallQuillwork"
