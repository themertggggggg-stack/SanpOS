/* writes SanpOS_Weather.info = the app icon PNG followed by the selected-state PNG (what an AROS PNG icon is) */
#include <stdio.h>
#include "weather_icon.h"
int main(int c, char **v) { FILE *f = fopen(v[1], "wb"); if (!f) return 1; fwrite(icon_png, 1, icon_png_len, f); fwrite(icon_sel_png, 1, icon_sel_png_len, f); fclose(f); return 0; }
