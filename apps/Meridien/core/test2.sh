#!/bin/sh
# host build + render of the test pages
cd "$(dirname "$0")" || exit 1
QJ=third_party/quickjs
WS=$(ls third_party/libwebp/src/dec/*.c third_party/libwebp/src/dsp/*.c third_party/libwebp/src/utils/*.c | grep -v quant_levels_utils)
gcc -O2 -w -DNDEBUG -I. -I$QJ -Ithird_party -Ithird_party/libwebp -DHAVE_CONFIG_H $WS -o host arena.c bidi.c html.c css.c layout.c forms.c paint.c img.c svgimg.c gradient.c net.c js.c font.c fonts/f_reg.c fonts/f_bold.c fonts/f_fallback.c fonts/f_it.c fonts/f_bi.c fonts/f_se.c fonts/f_seb.c fonts/f_sei.c fonts/f_sebi.c fonts/f_mo.c fonts/f_mob.c fonts/f_moi.c fonts/f_mobi.c host.c woff2.c $(ls third_party/brotli/dec/*.c third_party/brotli/common/*.c) -Ithird_party/brotli -Ithird_party/brotli/include $QJ/quickjs.c $QJ/dtoa.c $QJ/libregexp.c $QJ/libunicode.c -lm -lpthread || exit 1
./host ../test/t1.html ../test/t1.ppm && echo OK
