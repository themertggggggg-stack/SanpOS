#!/bin/bash
# Host tests (any Linux gcc): text engine, undo, RTF round trip, find/replace, and a rendering of the UI to PPM pictures.
cd "$(dirname "$0")"
gcc -O1 -g -w -I. t_core.c pfont.c pdoc.c play.c ped.c prtf.c gfx_soft.c -lm -o t_core && ./t_core
gcc -O1 -g -w -I. host_ui.c pui.c pfont.c pdoc.c play.c ped.c prtf.c gfx_soft.c -lm -o host_ui && ./host_ui && echo "pictures: ui_*.ppm"
