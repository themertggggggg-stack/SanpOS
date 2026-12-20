#!/bin/bash
# One command (WSL): patches SanpPad + SanpNote to use the new Save As window, builds all three, makes an ISO on the Desktop.
cd "$(dirname "$0")"; H="$PWD"; DESK="$(dirname "$H")"
python3 apply_workspace.py "$DESK/SanpPad/SanpPad" "$DESK/SanpNote" || exit 1
bash build_workspace.sh || exit 1
( cd "$DESK/SanpPad/SanpPad" && bash build_pad.sh ) || echo "!! SanpPad build failed - see its build_pad.log"
( cd "$DESK/SanpNote" && bash build_sanpnote.sh ) || echo "!! SanpNote build failed - see its build_sanpnote.log"
ST="$(mktemp -d)"
cp -r "$H/SanpWorkspace_Install" "$ST/SanpWorkspace"
[ -d "$DESK/SanpPad/SanpPad/SanpPad_Install" ] && cp -r "$DESK/SanpPad/SanpPad/SanpPad_Install" "$ST/SanpPad"
[ -d "$DESK/SanpNote/SanpNote_Install" ] && cp -r "$DESK/SanpNote/SanpNote_Install" "$ST/SanpNote"
OUT="$DESK/SanpWorkspace_$(date +%H%M%S).iso"
xorriso -as mkisofs -V SANPWORKSPACE -J -r -o "$OUT" "$ST" 2>&1 | tail -2
rm -rf "$ST"; echo "ISO: $OUT"
