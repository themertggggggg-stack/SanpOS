/* wx_core.h - SanpOS Weather: pure C core (software renderer, weather data parser, layout).
   No AROS calls in here, so it also builds on any PC for testing. All code is original. */
#ifndef WX_CORE_H
#define WX_CORE_H
#include <math.h>
#include <string.h>
#include <stdio.h>
#include <stdlib.h>
typedef unsigned int u32;
typedef struct { u32 *p; int w, h; } Img;

/* ---------------------------------------------------------------- small maths */
static float wx_sat(float x) { return x < 0 ? 0 : (x > 1 ? 1 : x); }
static float wx_ss(float a, float b, float x) { float t = wx_sat((x - a) / (b - a)); return t * t * (3 - 2 * t); }
static u32 wx_mix(u32 a, u32 b, float t)
{
    int ar = (a >> 16) & 255, ag = (a >> 8) & 255, ab = a & 255, br = (b >> 16) & 255, bg = (b >> 8) & 255, bb = b & 255;
    t = wx_sat(t);
    return ((u32)(ar + (br - ar) * t) << 16) | ((u32)(ag + (bg - ag) * t) << 8) | (u32)(ab + (bb - ab) * t);
}
static void wx_px(Img *im, int x, int y, u32 c, float a)
{
    u32 *d; if (x < 0 || y < 0 || x >= im->w || y >= im->h || a <= 0.003f) return;
    d = &im->p[y * im->w + x]; *d = (a >= 0.997f) ? c : wx_mix(*d, c, a);
}
static u32 wx_rnd(u32 *s) { *s = *s * 1664525u + 1013904223u; return *s >> 8; }
static float wx_rf(u32 *s) { return (wx_rnd(s) & 0xFFFF) / 65535.0f; }

/* ---------------------------------------------------------------- primitives */
static void wx_gradient(Img *im, int y0, int y1, u32 top, u32 bot)
{
    int x, y; if (y1 <= y0) return;
    for (y = y0; y < y1 && y < im->h; y++)
    {
        u32 c; if (y < 0) continue;
        c = wx_mix(top, bot, (float)(y - y0) / (float)(y1 - y0));
        for (x = 0; x < im->w; x++) im->p[y * im->w + x] = c;
    }
}
static void wx_disc(Img *im, float cx, float cy, float r, u32 c, float alpha, float soft)
{
    int x, y, x0 = (int)(cx - r - soft - 2), x1 = (int)(cx + r + soft + 2), y0 = (int)(cy - r - soft - 2), y1 = (int)(cy + r + soft + 2);
    if (soft < 1.0f) soft = 1.0f;
    for (y = y0; y <= y1; y++) for (x = x0; x <= x1; x++)
    {
        float dx = x + 0.5f - cx, dy = y + 0.5f - cy, d = sqrtf(dx * dx + dy * dy) - r;
        wx_px(im, x, y, c, alpha * (1.0f - wx_ss(-soft * 0.5f, soft * 0.5f, d)));
    }
}
static void wx_glow(Img *im, float cx, float cy, float r, u32 c, float alpha)
{
    int x, y, x0 = (int)(cx - r), x1 = (int)(cx + r), y0 = (int)(cy - r), y1 = (int)(cy + r);
    for (y = y0; y <= y1; y++) for (x = x0; x <= x1; x++)
    {
        float dx = x - cx, dy = y - cy, t = sqrtf(dx * dx + dy * dy) / r;
        if (t < 1) { float k = (1 - t); wx_px(im, x, y, c, alpha * k * k * k); }
    }
}
static void wx_line(Img *im, float x0, float y0, float x1, float y1, float wd, u32 c, float alpha)
{
    int x, y, bx0 = (int)(fminf(x0, x1) - wd - 2), bx1 = (int)(fmaxf(x0, x1) + wd + 2), by0 = (int)(fminf(y0, y1) - wd - 2), by1 = (int)(fmaxf(y0, y1) + wd + 2);
    float vx = x1 - x0, vy = y1 - y0, l2 = vx * vx + vy * vy, hw = wd * 0.5f;
    for (y = by0; y <= by1; y++) for (x = bx0; x <= bx1; x++)
    {
        float px = x + 0.5f - x0, py = y + 0.5f - y0, t = l2 > 0 ? (px * vx + py * vy) / l2 : 0, dx, dy, d;
        t = wx_sat(t); dx = px - vx * t; dy = py - vy * t; d = sqrtf(dx * dx + dy * dy) - hw;
        if (d < 1.0f) wx_px(im, x, y, c, alpha * wx_sat(0.5f - d));
    }
}
static float wx_rrd(float px, float py, float hw, float hh, float r)
{
    float qx = fabsf(px) - hw + r, qy = fabsf(py) - hh + r, ox = qx > 0 ? qx : 0, oy = qy > 0 ? qy : 0;
    return sqrtf(ox * ox + oy * oy) + fminf(fmaxf(qx, qy), 0) - r;
}
static void wx_rrect(Img *im, float x, float y, float w, float h, float r, u32 c, float alpha, u32 bc, float balpha)
{
    int ix, iy; float hw = w / 2, hh = h / 2, cx = x + hw, cy = y + hh;
    if (r > hh) r = hh; if (r > hw) r = hw;
    for (iy = (int)y - 1; iy <= (int)(y + h) + 1; iy++) for (ix = (int)x - 1; ix <= (int)(x + w) + 1; ix++)
    {
        float d = wx_rrd(ix + 0.5f - cx, iy + 0.5f - cy, hw, hh, r), cov = wx_sat(0.5f - d);
        if (cov <= 0) continue;
        wx_px(im, ix, iy, c, alpha * cov);
        if (balpha > 0) { float edge = wx_sat(1.2f + d) * cov; wx_px(im, ix, iy, bc, balpha * edge); }
    }
}
/* ---------------------------------------------------------------- SanpOS glass: soft shadow, translucent body lighter on top, bright rim */
static u32 wx_acc = 0x4DA3FF;            /* the Zune accent colour; the program sets it from the screen */
static u32 wx_on(u32 c) { int l = (int)(((c >> 16) & 255) * 30 + ((c >> 8) & 255) * 59 + (c & 255) * 11) / 100; return l > 150 ? 0x101418 : 0xFFFFFF; }
static void wx_glass(Img *im, float x, float y, float w, float h, float r, int dark, u32 tint, float ta, float k, int shadow)
{
    int ix, iy, i; float hw = w / 2, hh = h / 2, cx = x + hw, cy = y + hh;
    if (r > hh) r = hh; if (r > hw) r = hw;
    if (shadow) for (i = 5; i >= 1; i--) { float g = i * 2.2f; wx_rrect(im, x - g + 1, y - g + 5, w + 2 * g - 2, h + 2 * g - 2, r + g, 0x000000, (dark ? 0.035f : 0.018f) * k, 0, 0); }
    for (iy = (int)y - 1; iy <= (int)(y + h) + 1; iy++) for (ix = (int)x - 1; ix <= (int)(x + w) + 1; ix++)
    {
        float d = wx_rrd(ix + 0.5f - cx, iy + 0.5f - cy, hw, hh, r), cov = wx_sat(0.5f - d), t, a, edge;
        if (cov <= 0) continue;
        t = wx_sat((iy + 0.5f - y) / h);
        a = (dark ? 0.075f - 0.020f * t : 0.55f - 0.10f * t) * k;
        wx_px(im, ix, iy, 0xFFFFFF, a * cov);
        if (ta > 0) wx_px(im, ix, iy, tint, ta * cov * (1.0f - 0.15f * t));
        edge = wx_sat(1.3f + d) * cov;
        if (dark) wx_px(im, ix, iy, 0xFFFFFF, (0.13f - 0.08f * t) * k * edge);
        else { wx_px(im, ix, iy, 0x000000, 0.07f * k * edge); wx_px(im, ix, iy, 0xFFFFFF, (0.35f - 0.30f * t) * k * edge * (1.0f - wx_sat(-d - 0.6f))); }
    }
}
static void wx_glassbg(Img *im, u32 bg, u32 acc, int dark)
{
    u32 top = wx_mix(bg, acc, dark ? 0.07f : 0.04f), bot = wx_mix(bg, dark ? 0x000000 : 0xFFFFFF, 0.28f), c2 = wx_mix(acc, 0xD0307F, 0.55f);
    wx_gradient(im, 0, im->h, top, bot);
    wx_glow(im, im->w * 0.06f, -im->h * 0.10f, im->h * 0.80f, acc, dark ? 0.09f : 0.05f);
    (void)c2;
}
/* soft cloud: union of blobs, shaded top (light) to bottom (dark) */
static void wx_cloud(Img *im, float cx, float cy, float s, u32 ctop, u32 cbot, float alpha)
{
    static const float B[6][3] = { {-1.0f, 0.15f, 0.55f}, {-0.45f, -0.18f, 0.72f}, {0.25f, -0.28f, 0.80f}, {0.95f, 0.02f, 0.62f}, {0.3f, 0.25f, 0.60f}, {-0.4f, 0.28f, 0.55f} };
    int x, y, x0 = (int)(cx - 1.8f * s), x1 = (int)(cx + 1.8f * s), y0 = (int)(cy - 1.1f * s), y1 = (int)(cy + 0.9f * s), k;
    for (y = y0; y <= y1; y++) for (x = x0; x <= x1; x++)
    {
        float cov = 0;
        for (k = 0; k < 6; k++)
        {
            float dx = x - (cx + B[k][0] * s), dy = y - (cy + B[k][1] * s), d = sqrtf(dx * dx + dy * dy) - B[k][2] * s;
            float c2 = 1.0f - wx_ss(-s * 0.06f, s * 0.14f, d);
            if (c2 > cov) cov = c2;
        }
        if (cov > 0.004f) wx_px(im, x, y, wx_mix(ctop, cbot, wx_sat((y - (cy - 0.8f * s)) / (1.6f * s))), alpha * cov);
    }
}

/* ---------------------------------------------------------------- stroke font for the big temperature */
static void wx_arc(Img *im, float ox, float oy, float sc, float cx, float cy, float rx, float ry, float a0, float a1, float wd, u32 c, float al)
{
    int i, n = 28; float px = 0, py = 0;
    for (i = 0; i <= n; i++)
    {
        float a = (a0 + (a1 - a0) * i / n) * 3.14159265f / 180.0f, x = ox + (cx + rx * cosf(a)) * sc, y = oy + (cy + ry * sinf(a)) * sc;
        if (i) wx_line(im, px, py, x, y, wd, c, al);
        px = x; py = y;
    }
}
#define WXL(x0,y0,x1,y1) wx_line(im, ox + (x0) * sc, oy + (y0) * sc, ox + (x1) * sc, oy + (y1) * sc, wd, c, al)
#define WXA(cx,cy,rx,ry,a0,a1) wx_arc(im, ox, oy, sc, cx, cy, rx, ry, a0, a1, wd, c, al)
/* draws one glyph with its top-left at (ox,oy), height sc, returns advance */
static float wx_glyph(Img *im, char ch, float ox, float oy, float sc, float wd, u32 c, float al)
{
    switch (ch)
    {
    case '0': WXA(0.31f, 0.5f, 0.29f, 0.5f, 0, 360); return 0.78f * sc;
    case '1': WXL(0.12f, 0.2f, 0.4f, 0.0f); WXL(0.4f, 0.0f, 0.4f, 1.0f); return 0.62f * sc;
    case '2': WXA(0.31f, 0.28f, 0.28f, 0.28f, 180, 405); WXL(0.508f, 0.478f, 0.03f, 1.0f); WXL(0.03f, 1.0f, 0.6f, 1.0f); return 0.78f * sc;
    case '3': WXA(0.31f, 0.26f, 0.24f, 0.26f, 200, 450); WXA(0.31f, 0.74f, 0.27f, 0.26f, 270, 520); return 0.78f * sc;
    case '4': WXL(0.5f, 1.0f, 0.5f, 0.0f); WXL(0.5f, 0.0f, 0.0f, 0.68f); WXL(0.0f, 0.68f, 0.62f, 0.68f); return 0.78f * sc;
    case '5': WXL(0.55f, 0.0f, 0.1f, 0.0f); WXL(0.1f, 0.0f, 0.07f, 0.45f); WXA(0.31f, 0.72f, 0.29f, 0.28f, 235, 485); return 0.78f * sc;
    case '6': WXA(0.52f, 0.7f, 0.49f, 0.7f, 270, 180); WXA(0.31f, 0.7f, 0.29f, 0.3f, 0, 360); return 0.78f * sc;
    case '7': WXL(0.02f, 0.0f, 0.6f, 0.0f); WXL(0.6f, 0.0f, 0.2f, 1.0f); return 0.78f * sc;
    case '8': WXA(0.31f, 0.25f, 0.24f, 0.25f, 0, 360); WXA(0.31f, 0.74f, 0.29f, 0.26f, 0, 360); return 0.78f * sc;
    case '9': WXA(0.31f, 0.3f, 0.29f, 0.3f, 0, 360); WXA(0.1f, 0.3f, 0.49f, 0.7f, 0, 90); return 0.78f * sc;
    case '-': WXL(0.05f, 0.5f, 0.55f, 0.5f); return 0.7f * sc;
    case 'o': WXA(0.14f, 0.14f, 0.13f, 0.13f, 0, 360); return 0.34f * sc;
    default: return 0.4f * sc;
    }
}
/* draws a number string like "-12o" ('o' = degree ring) ; returns total width */
static float wx_bigtext(Img *im, const char *s, float x, float y, float h, u32 c, float al)
{
    float wd = h * 0.092f, adv; float sx = x;
    for (; *s; s++) { adv = wx_glyph(im, *s, x, y, h, wd, c, al); x += adv + h * 0.06f; }
    return x - sx;
}
static float wx_bigwidth(const char *s, float h)
{
    float w = 0, d = 0; Img nul = { NULL, 0, 0 };
    (void)d; (void)nul;
    for (; *s; s++) { switch (*s) { case '1': w += 0.62f; break; case '-': w += 0.7f; break; case 'o': w += 0.34f; break; default: w += 0.78f; } w += 0.06f; }
    return w * h;
}

/* ---------------------------------------------------------------- weather data */
enum { K_CLEAR, K_PARTLY, K_CLOUDY, K_OVERCAST, K_FOG, K_DRIZZLE, K_RAIN, K_HEAVY, K_SNOW, K_SLEET, K_STORM };
typedef struct { int hour, tC, tF, code, chance, wind; } WxHr;
typedef struct { char date[16]; int hiC, hiF, loC, loF, code, chance; char sunrise[12], sunset[12]; int nh; WxHr h[8]; } WxDay;
#define WX_DAYS 7
typedef struct
{
    int valid, demo, offline;
    char city[64], country[64], desc[64], obs[40], updated[40];
    int tC, tF, fC, fF, hum, press, vis, wind, uv, code, cloud, nd;
    float precip; char wdir[8]; float lat, lon; WxDay d[WX_DAYS];
} WX;

static int wx_kind(int code)
{
    switch (code)
    {
    case 113: return K_CLEAR; case 116: return K_PARTLY; case 119: return K_CLOUDY; case 122: return K_OVERCAST;
    case 143: case 248: case 260: return K_FOG;
    case 176: case 263: case 266: case 293: case 296: case 353: return K_DRIZZLE;
    case 299: case 302: case 305: case 308: case 356: case 359: return K_RAIN;
    case 179: case 227: case 230: case 323: case 326: case 329: case 332: case 335: case 338: case 368: case 371: case 392: case 395: return K_SNOW;
    case 182: case 185: case 281: case 284: case 311: case 314: case 317: case 320: case 350: case 362: case 365: case 374: case 377: return K_SLEET;
    case 200: case 386: case 389: return K_STORM;
    }
    return code >= 300 ? K_RAIN : K_CLOUDY;
}
static const char *wx_kindname(int k)
{
    static const char *N[] = { "Clear", "Partly cloudy", "Cloudy", "Overcast", "Fog", "Drizzle", "Rain", "Heavy rain", "Snow", "Sleet", "Thunderstorm" };
    return N[k];
}

#include "wx_isoicons.h"
/* draw one of the SanpOS isometric icons (premultiplied RGBA, bilinear) centred at cx,cy, size s px */
static void wx_isoicon(Img *im, int idx, float cx, float cy, float s, float al)
{
    int x0 = (int)(cx - s * 0.5f), y0 = (int)(cy - s * 0.5f), x1 = x0 + (int)s + 1, y1 = y0 + (int)s + 1, x, y;
    const unsigned char *src; float k = (float)WXI_SZ / s;
    if (idx < 0 || idx >= WXI_N || s < 4) return;
    src = wxi_data[idx];
    for (y = y0; y < y1; y++)
    {
        float v = (y + 0.5f - (cy - s * 0.5f)) * k - 0.5f; int vy = (int)(v < 0 ? -1 : v), vy1; float fy;
        if (y < 0 || y >= im->h) continue;
        if (v < -0.5f || v > WXI_SZ - 0.5f) continue;
        fy = v - vy; vy1 = vy + 1; if (vy < 0) vy = 0; if (vy1 > WXI_SZ - 1) vy1 = WXI_SZ - 1;
        for (x = x0; x < x1; x++)
        {
            float u = (x + 0.5f - (cx - s * 0.5f)) * k - 0.5f; int ux = (int)(u < 0 ? -1 : u), ux1; float fx, c[4]; int j;
            const unsigned char *a, *b, *c2, *d2; u32 *dp; float ia;
            if (x < 0 || x >= im->w) continue;
            if (u < -0.5f || u > WXI_SZ - 0.5f) continue;
            fx = u - ux; ux1 = ux + 1; if (ux < 0) ux = 0; if (ux1 > WXI_SZ - 1) ux1 = WXI_SZ - 1;
            a = src + (vy * WXI_SZ + ux) * 4; b = src + (vy * WXI_SZ + ux1) * 4; c2 = src + (vy1 * WXI_SZ + ux) * 4; d2 = src + (vy1 * WXI_SZ + ux1) * 4;
            for (j = 0; j < 4; j++) c[j] = (a[j] * (1 - fx) + b[j] * fx) * (1 - fy) + (c2[j] * (1 - fx) + d2[j] * fx) * fy;
            if (c[3] < 1.0f) continue;
            dp = &im->p[y * im->w + x]; ia = 1.0f - al * c[3] / 255.0f;
            { float r = al * c[0] + ((*dp >> 16) & 255) * ia, g = al * c[1] + ((*dp >> 8) & 255) * ia, bl = al * c[2] + (*dp & 255) * ia;
              if (r > 255) r = 255; if (g > 255) g = 255; if (bl > 255) bl = 255;
              *dp = ((u32)(r + 0.5f) << 16) | ((u32)(g + 0.5f) << 8) | (u32)(bl + 0.5f); }
        }
    }
}
static int wx_iso_for(int kind, int day)      /* weather kind -> icon index */
{
    switch (kind)
    {
    case K_CLEAR: return day ? WXI_CLEAR : WXI_NIGHT;
    case K_PARTLY: return day ? WXI_PARTLY : WXI_PARTLYN;
    case K_CLOUDY: return WXI_CLOUDY; case K_OVERCAST: return WXI_OVERCAST; case K_FOG: return WXI_FOG;
    case K_DRIZZLE: return WXI_DRIZZLE; case K_RAIN: return WXI_RAIN; case K_HEAVY: return WXI_HEAVY;
    case K_SNOW: return WXI_SNOW; case K_SLEET: return WXI_SLEET; case K_STORM: return WXI_STORM;
    }
    return WXI_CLOUDY;
}

/* tiny JSON helpers: keys are found by text search inside a bounded range */
static const char *wx_key(const char *s, const char *e, const char *key)
{
    char pat[48]; size_t n; const char *p = s;
    snprintf(pat, sizeof pat, "\"%s\"", key); n = strlen(pat);
    while (p && p + n < e) { p = strstr(p, pat); if (!p || p + n >= e) return NULL; { const char *q = p + n; while (q < e && (*q == ' ' || *q == '\t' || *q == '\n' || *q == '\r')) q++; if (q < e && *q == ':') { q++; while (q < e && (*q == ' ' || *q == '\t' || *q == '\n' || *q == '\r')) q++; return q; } } p += n; }
    return NULL;
}
static int wx_str(const char *s, const char *e, const char *key, char *out, int max)
{
    const char *p = wx_key(s, e, key); int n = 0; out[0] = 0;
    if (!p || *p != '"') return 0; p++;
    while (p < e && *p && *p != '"' && n < max - 1) { if (*p == '\\' && p + 1 < e) p++; out[n++] = *p++; }
    out[n] = 0; return 1;
}
static int wx_int(const char *s, const char *e, const char *key, int def)
{
    char b[24]; if (!wx_str(s, e, key, b, sizeof b)) { const char *p = wx_key(s, e, key); if (p && (*p == '-' || (*p >= '0' && *p <= '9'))) return atoi(p); return def; }
    return b[0] ? atoi(b) : def;
}
static const char *wx_objend(const char *p, const char *e)      /* p at '{' or '[' ; returns just after the matching close */
{
    int depth = 0, str = 0;
    for (; p < e && *p; p++)
    {
        if (str) { if (*p == '\\') p++; else if (*p == '"') str = 0; continue; }
        if (*p == '"') str = 1; else if (*p == '{' || *p == '[') depth++; else if (*p == '}' || *p == ']') { depth--; if (depth == 0) return p + 1; }
    }
    return e;
}
static const char *wx_nextobj(const char *p, const char *e)     /* next '{' at depth 0 inside an array body */
{
    while (p < e && *p && *p != '{') p++;
    return (p < e && *p == '{') ? p : NULL;
}
static int wx_clock(const char *s, int *mins)                    /* finds "hh:mm AM/PM" in s */
{
    const char *p = s; int h, m;
    while (*p) { if (p[0] >= '0' && p[0] <= '9' && ((p[1] == ':') || (p[1] >= '0' && p[1] <= '9' && p[2] == ':'))) break; p++; }
    if (!*p) return 0;
    h = atoi(p); while (*p && *p != ':') p++; if (*p == ':') p++; m = atoi(p);
    while (*p && *p != 'A' && *p != 'P' && *p != 'a' && *p != 'p') { if (*p == ',' ) break; p++; if (p - s > 40) break; }
    if (*p == 'P' || *p == 'p') { if (h < 12) h += 12; } else if (*p == 'A' || *p == 'a') { if (h == 12) h = 0; }
    *mins = h * 60 + m; return 1;
}
static int wx_isday(const WX *w)
{
    int now = 12 * 60, sr = 6 * 60, ss = 18 * 60;
    if (w->obs[0]) { const char *t = strchr(w->obs, ' '); wx_clock(t ? t : w->obs, &now); }
    if (w->nd) { wx_clock(w->d[0].sunrise, &sr); wx_clock(w->d[0].sunset, &ss); }
    return now >= sr && now < ss;
}
/* Open-Meteo "daily" block (days 4..7): arrays of numbers / strings */
static int wx_arr_num(const char *p, const char *e, float *out, int max)
{
    int n = 0; if (!p || *p != '[') return 0; p++;
    while (p < e && *p && *p != ']' && n < max)
    {
        while (p < e && (*p == ' ' || *p == ',' || *p == '\n' || *p == '\r' || *p == '\t')) p++;
        if (*p == ']') break;
        if (*p == 'n') { out[n++] = 0; while (p < e && *p != ',' && *p != ']') p++; }
        else { out[n++] = (float)atof(p); while (p < e && *p != ',' && *p != ']') p++; }
    }
    return n;
}
static int wx_arr_str(const char *p, const char *e, char out[][16], int max)
{
    int n = 0; if (!p || *p != '[') return 0; p++;
    while (p < e && *p && *p != ']' && n < max)
    {
        while (p < e && *p != '"' && *p != ']') p++;
        if (*p != '"') break; p++; { int k = 0; while (p < e && *p != '"' && k < 15) out[n][k++] = *p++; out[n][k] = 0; n++; }
        while (p < e && *p != '"' && *p != ',' && *p != ']') p++; if (*p == '"') p++;
    }
    return n;
}
static int wx_wmo(int c)       /* WMO weather code -> a matching wttr code */
{
    if (c <= 1) return 113; if (c == 2) return 116; if (c == 3) return 122; if (c == 45 || c == 48) return 248;
    if (c >= 51 && c <= 55) return 266; if (c == 56 || c == 57 || c == 66 || c == 67) return 317;
    if (c == 61) return 296; if (c == 63 || c == 80 || c == 81) return 299; if (c == 65 || c == 82) return 308;
    if ((c >= 71 && c <= 77) || c == 85 || c == 86) return 332; if (c >= 95) return 389;
    return 119;
}
static void wx_parse_daily(const char *js, const char *e, WX *w)
{
    const char *a = wx_key(js, e, "daily"), *ae; static char dt[WX_DAYS][16]; float code[WX_DAYS], hi[WX_DAYS], lo[WX_DAYS], pr[WX_DAYS]; int n, i, m;
    if (!a || *a != '{') return;
    ae = wx_objend(a, e);
    n = wx_arr_str(wx_key(a, ae, "time"), ae, dt, WX_DAYS);
    { const char *k = wx_key(a, ae, "weather_code"); if (!k) k = wx_key(a, ae, "weathercode"); m = wx_arr_num(k, ae, code, WX_DAYS); if (m < n) n = m; }
    m = wx_arr_num(wx_key(a, ae, "temperature_2m_max"), ae, hi, WX_DAYS); if (m < n) n = m;
    m = wx_arr_num(wx_key(a, ae, "temperature_2m_min"), ae, lo, WX_DAYS); if (m < n) n = m;
    if (wx_arr_num(wx_key(a, ae, "precipitation_probability_max"), ae, pr, WX_DAYS) < n) for (i = 0; i < WX_DAYS; i++) pr[i] = 0;
    for (i = 0; i < n && w->nd < WX_DAYS; i++)
    {
        int j, have = 0; WxDay *d;
        for (j = 0; j < w->nd; j++) if (!strcmp(w->d[j].date, dt[i])) have = 1;
        if (have) continue;
        d = &w->d[w->nd++]; memset(d, 0, sizeof *d); strcpy(d->date, dt[i]);
        d->hiC = (int)(hi[i] + (hi[i] < 0 ? -0.5f : 0.5f)); d->loC = (int)(lo[i] + (lo[i] < 0 ? -0.5f : 0.5f));
        d->hiF = (int)(hi[i] * 1.8f + 32.5f); d->loF = (int)(lo[i] * 1.8f + 32.5f);
        d->code = wx_wmo((int)code[i]); d->chance = (int)pr[i];
    }
}
static int wx_parse(const char *js, WX *w)
{
    const char *e = js + strlen(js), *a, *o, *oe, *dday, *wend;
    int i;
    memset(w, 0, sizeof *w);
    a = wx_key(js, e, "current_condition"); if (!a) return 0;
    o = wx_nextobj(a, e); if (!o) return 0; oe = wx_objend(o, e);
    w->tC = wx_int(o, oe, "temp_C", 0); w->tF = wx_int(o, oe, "temp_F", 32);
    w->fC = wx_int(o, oe, "FeelsLikeC", w->tC); w->fF = wx_int(o, oe, "FeelsLikeF", w->tF);
    w->hum = wx_int(o, oe, "humidity", 0); w->press = wx_int(o, oe, "pressure", 1013); w->vis = wx_int(o, oe, "visibility", 10);
    w->wind = wx_int(o, oe, "windspeedKmph", 0); w->uv = wx_int(o, oe, "uvIndex", 0); w->code = wx_int(o, oe, "weatherCode", 113);
    w->cloud = wx_int(o, oe, "cloudcover", 0);
    { char b[16]; if (wx_str(o, oe, "precipMM", b, sizeof b)) w->precip = (float)atof(b); }
    wx_str(o, oe, "winddir16Point", w->wdir, sizeof w->wdir);
    wx_str(o, oe, "localObsDateTime", w->obs, sizeof w->obs);
    { const char *wd = wx_key(o, oe, "weatherDesc"); if (wd) wx_str(wd, oe, "value", w->desc, sizeof w->desc); }
    a = wx_key(js, e, "nearest_area");
    if (a) { const char *ao = wx_nextobj(a, e), *ae = ao ? wx_objend(ao, e) : e; if (ao) { const char *k;
        k = wx_key(ao, ae, "areaName"); if (k) wx_str(k, ae, "value", w->city, sizeof w->city);
        k = wx_key(ao, ae, "country"); if (k) wx_str(k, ae, "value", w->country, sizeof w->country);
        { char b2[24]; if (wx_str(ao, ae, "latitude", b2, sizeof b2)) w->lat = (float)atof(b2); if (wx_str(ao, ae, "longitude", b2, sizeof b2)) w->lon = (float)atof(b2); } } }
    a = wx_key(js, e, "weather");
    if (a) for (dday = wx_nextobj(a, e); dday && w->nd < 3; dday = wx_nextobj(wx_objend(dday, e), e))
    {
        WxDay *d = &w->d[w->nd]; const char *de = wx_objend(dday, e), *hh, *ho;
        wx_str(dday, de, "date", d->date, sizeof d->date);
        d->hiC = wx_int(dday, de, "maxtempC", 0); d->hiF = wx_int(dday, de, "maxtempF", 32);
        d->loC = wx_int(dday, de, "mintempC", 0); d->loF = wx_int(dday, de, "mintempF", 32);
        wx_str(dday, de, "sunrise", d->sunrise, sizeof d->sunrise); wx_str(dday, de, "sunset", d->sunset, sizeof d->sunset);
        hh = wx_key(dday, de, "hourly");
        if (hh) for (ho = wx_nextobj(hh, de); ho && d->nh < 8; ho = wx_nextobj(wx_objend(ho, de), de))
        {
            const char *he = wx_objend(ho, de); WxHr *h = &d->h[d->nh++];
            h->hour = wx_int(ho, he, "time", 0) / 100; h->tC = wx_int(ho, he, "tempC", 0); h->tF = wx_int(ho, he, "tempF", 32);
            h->code = wx_int(ho, he, "weatherCode", 113); h->wind = wx_int(ho, he, "windspeedKmph", 0);
            { int r = wx_int(ho, he, "chanceofrain", 0), s2 = wx_int(ho, he, "chanceofsnow", 0); h->chance = r > s2 ? r : s2; }
            if (d->nh == 5 || (d->nh && d->code == 0)) d->code = h->code;
            if (h->chance > d->chance) d->chance = h->chance;
        }
        if (d->nh >= 5) d->code = d->h[4].code;
        w->nd++;
    }
    (void)i; (void)wend;
    wx_parse_daily(js, e, w);
    w->valid = 1; return 1;
}
static void wx_demo(WX *w, int kind)       /* sample data (offline / preview) */
{
    static const int code[] = { 113, 116, 119, 122, 248, 266, 299, 308, 332, 317, 389 };
    static const char *desc[] = { "Sunny", "Partly cloudy", "Cloudy", "Overcast", "Fog", "Light drizzle", "Moderate rain", "Heavy rain", "Moderate snow", "Light sleet", "Thundery outbreaks" };
    static const int base[] = { 22, 17, 14, 12, 9, 11, 10, 9, -2, 1, 16 };
    int i, j;
    memset(w, 0, sizeof *w); w->valid = 1; w->demo = 1; w->nd = WX_DAYS;
    strcpy(w->city, "San Francisco"); strcpy(w->country, "United States of America");
    w->code = code[kind]; strcpy(w->desc, desc[kind]); w->tC = base[kind]; w->tF = (int)(base[kind] * 1.8f + 32.5f);
    w->fC = w->tC - 2; w->fF = w->tF - 3; w->hum = 40 + kind * 5; w->press = 1016; w->vis = kind == K_FOG ? 1 : 10; w->wind = 8 + kind * 3; w->uv = kind < 2 ? 6 : 1;
    w->cloud = kind * 9; w->precip = kind >= K_DRIZZLE ? 1.2f : 0; strcpy(w->wdir, "WSW"); strcpy(w->obs, "2026-11-15 12:00 PM");
    for (i = 0; i < WX_DAYS; i++)
    {
        WxDay *d = &w->d[i]; snprintf(d->date, sizeof d->date, "2026-11-%02d", 15 + i);
        d->hiC = w->tC + 3 - (i % 3); d->loC = w->tC - 5 + (i % 2); d->hiF = (int)(d->hiC * 1.8f + 32.5f); d->loF = (int)(d->loC * 1.8f + 32.5f);
        d->code = code[(kind + i * 3) % 11]; d->chance = d->code >= 266 ? 60 : 5; strcpy(d->sunrise, "06:52 AM"); strcpy(d->sunset, "05:04 PM"); d->nh = i < 3 ? 8 : 0;
        for (j = 0; j < d->nh; j++)
        {
            WxHr *h = &d->h[j]; float f = sinf((j - 2.0f) * 0.55f);
            h->hour = j * 3; h->tC = (int)(w->tC - 3 + 4 * f + i); h->tF = (int)(h->tC * 1.8f + 32.5f);
            h->code = (j == 4 || i == 0) ? w->code : code[(kind + j) % 11]; h->chance = h->code >= 266 ? 40 + j * 4 : 5; h->wind = 10;
        }
    }
}

/* ---------------------------------------------------------------- text items for the host to draw */
enum { TF_NORMAL, TF_BIG, TF_SMALL, TF_HUGE };
enum { TA_LEFT, TA_CENTER, TA_RIGHT };
typedef struct { int x, y, font, align; u32 col; int shadow, clip; char s[72]; } TItem;
#ifndef WX_TLMAX
#define WX_TLMAX 160
#endif
typedef struct { TItem t[WX_TLMAX]; int n; } TList;
static void wx_text(TList *L, int x, int y, int font, int align, u32 col, int shadow, const char *s)
{
    TItem *t; if (L->n >= WX_TLMAX) return; t = &L->t[L->n++];
    t->x = x; t->y = y; t->font = font; t->align = align; t->col = col; t->shadow = shadow; t->clip = 0; snprintf(t->s, sizeof t->s, "%s", s);
}
static void wx_clip(TList *L, int px) { if (L->n) L->t[L->n - 1].clip = px; }

/* ---------------------------------------------------------------- animated hero scene */
#define MAXCL 9
#define MAXDROP 260
#define MAXFLK 170
#define MAXSTAR 110
typedef struct
{
    int kind, day, w, h; float t, flash, nextbolt, boltx, boltt; u32 seed;
    struct { float x, y, s, v, a; } cl[MAXCL]; int ncl;
    struct { float x, y, v, l; } dr[MAXDROP]; int ndr;
    struct { float x, y, v, r, ph; } fl[MAXFLK]; int nfl;
    struct { float x, y, r, ph; } st[MAXSTAR];
} Scene;

static void sc_init(Scene *s, int w, int h, int kind, int day)
{
    int i; u32 sd = 12345;
    memset(s, 0, sizeof *s); s->w = w; s->h = h; s->kind = kind; s->day = day; s->seed = 987654u;
    switch (kind) { case K_CLEAR: s->ncl = 0; break; case K_PARTLY: s->ncl = 4; break; case K_CLOUDY: s->ncl = 6; break; case K_OVERCAST: s->ncl = 9; break; case K_FOG: s->ncl = 5; break; default: s->ncl = 8; }
    for (i = 0; i < s->ncl; i++) { s->cl[i].x = wx_rf(&sd) * w * 1.3f - w * 0.15f; s->cl[i].y = h * (0.10f + 0.5f * wx_rf(&sd)); s->cl[i].s = h * (0.12f + 0.12f * wx_rf(&sd)); s->cl[i].v = 4 + 10 * wx_rf(&sd); s->cl[i].a = 0.55f + 0.4f * wx_rf(&sd); }
    s->ndr = kind == K_DRIZZLE ? 70 : kind == K_RAIN ? 130 : kind == K_HEAVY ? 230 : kind == K_STORM ? 240 : kind == K_SLEET ? 110 : 0;
    for (i = 0; i < s->ndr; i++) { s->dr[i].x = wx_rf(&sd) * w; s->dr[i].y = wx_rf(&sd) * h; s->dr[i].v = 520 + 380 * wx_rf(&sd); s->dr[i].l = 10 + 14 * wx_rf(&sd); }
    s->nfl = (kind == K_SNOW) ? 170 : (kind == K_SLEET ? 50 : 0);
    for (i = 0; i < s->nfl; i++) { s->fl[i].x = wx_rf(&sd) * w; s->fl[i].y = wx_rf(&sd) * h; s->fl[i].v = 30 + 50 * wx_rf(&sd); s->fl[i].r = 1.2f + 2.6f * wx_rf(&sd); s->fl[i].ph = wx_rf(&sd) * 6.28f; }
    for (i = 0; i < MAXSTAR; i++) { s->st[i].x = wx_rf(&sd) * w; s->st[i].y = wx_rf(&sd) * h * 0.8f; s->st[i].r = 0.6f + 1.3f * wx_rf(&sd); s->st[i].ph = wx_rf(&sd) * 6.28f; }
    s->nextbolt = 2.0f;
}
static void sc_step(Scene *s, float dt)
{
    int i;
    s->t += dt;
    for (i = 0; i < s->ncl; i++) { s->cl[i].x += s->cl[i].v * dt * (s->kind >= K_RAIN ? 1.6f : 1.0f); if (s->cl[i].x > s->w + s->cl[i].s * 2) s->cl[i].x = -s->cl[i].s * 2; }
    for (i = 0; i < s->ndr; i++) { s->dr[i].y += s->dr[i].v * dt; s->dr[i].x -= s->dr[i].v * dt * 0.18f; if (s->dr[i].y > s->h) { s->dr[i].y = -20; s->dr[i].x = wx_rf(&s->seed) * (s->w + 100); } if (s->dr[i].x < -20) s->dr[i].x += s->w + 40; }
    for (i = 0; i < s->nfl; i++) { s->fl[i].y += s->fl[i].v * dt; s->fl[i].x += sinf(s->t * 0.9f + s->fl[i].ph) * 18 * dt; if (s->fl[i].y > s->h + 6) { s->fl[i].y = -6; s->fl[i].x = wx_rf(&s->seed) * s->w; } }
    if (s->kind == K_STORM)
    {
        s->nextbolt -= dt;
        if (s->nextbolt <= 0) { s->flash = 1; s->boltt = 0.35f; s->boltx = s->w * (0.2f + 0.6f * wx_rf(&s->seed)); s->nextbolt = 2.5f + 4.0f * wx_rf(&s->seed); }
    }
    if (s->flash > 0) { s->flash -= dt * 3.2f; if (s->flash < 0) s->flash = 0; }
    if (s->boltt > 0) s->boltt -= dt;
}
static void sc_sky(int kind, int day, u32 *top, u32 *bot)
{
    static const u32 T[] = { 0x1A64D2, 0x2E78CC, 0x4F6F8E, 0x46515E, 0x7E8A96, 0x45566A, 0x34465A, 0x222B38, 0x607890, 0x54677C, 0x1B2230 };
    static const u32 B[] = { 0x7FC8FF, 0x93C3EC, 0xA3B4C6, 0x8794A2, 0xC0C8CE, 0x7A8CA0, 0x65788C, 0x3F4A5A, 0xC4D0DC, 0x9DAFC0, 0x434E60 };
    *top = T[kind]; *bot = B[kind];
    if (!day) { u32 nt = kind == K_CLEAR ? 0x040A22 : 0x0A1030; *top = wx_mix(*top, nt, kind == K_CLEAR ? 1.0f : 0.78f); *bot = wx_mix(*bot, kind == K_CLEAR ? 0x1D2C66 : 0x1A2448, kind == K_CLEAR ? 1.0f : 0.72f); }
}
static void sc_sun(Img *im, float cx, float cy, float r, float t, float strength)
{
    int i; wx_glow(im, cx, cy, r * 6.0f, 0xFFD27A, 0.55f * strength);
    wx_glow(im, cx, cy, r * 3.2f, 0xFFF0B8, 0.55f * strength);
    for (i = 0; i < 12; i++)
    {
        float a = t * 0.12f + i * 0.5236f, l0 = r * 1.35f, l1 = r * (1.9f + 0.25f * sinf(t * 1.3f + i));
        wx_line(im, cx + cosf(a) * l0, cy + sinf(a) * l0, cx + cosf(a) * l1, cy + sinf(a) * l1, r * 0.09f + 1.2f, 0xFFE9A0, 0.55f * strength);
    }
    wx_disc(im, cx, cy, r * 1.08f, 0xFFB347, 0.55f * strength, 3);
    wx_disc(im, cx, cy, r, 0xFFE27A, 1.0f * strength, 2.2f);
    wx_disc(im, cx - r * 0.2f, cy - r * 0.25f, r * 0.62f, 0xFFF6CC, 0.7f * strength, r * 0.5f);
}
static void sc_moon(Img *im, float cx, float cy, float r, float t)
{
    int x, y;
    wx_glow(im, cx, cy, r * 5, 0x9DB6FF, 0.35f);
    for (y = (int)(cy - r - 2); y <= (int)(cy + r + 2); y++) for (x = (int)(cx - r - 2); x <= (int)(cx + r + 2); x++)
    {
        float d1 = sqrtf((x - cx) * (x - cx) + (y - cy) * (y - cy)) - r, d2 = sqrtf((x - cx - r * 0.52f) * (x - cx - r * 0.52f) + (y - cy + r * 0.22f) * (y - cy + r * 0.22f)) - r * 0.92f;
        float cov = wx_sat(0.5f - d1) * wx_sat(0.5f + d2);
        if (cov > 0) wx_px(im, x, y, wx_mix(0xF4F1E2, 0xD4D8EC, wx_sat((y - cy) / r * 0.5f + 0.5f)), cov);
    }
    (void)t;
}
static float wx_bigtemp(Img *im, const char *s, int x, int y, float h);
/* the whole hero image, plus the text laid over it */
static void sc_render(Scene *s, Img *im, const WX *wxd, int useF, TList *L)
{
    u32 top, bot; int i, w = im->w, h = im->h, day = s->day, k = s->kind;
    float vis;
    sc_sky(k, day, &top, &bot); wx_gradient(im, 0, h, top, bot);
    /* stars */
    if (!day && (k == K_CLEAR || k == K_PARTLY || k == K_CLOUDY))
        for (i = 0; i < MAXSTAR; i++) { float tw = 0.5f + 0.5f * sinf(s->t * 1.7f + s->st[i].ph); wx_disc(im, s->st[i].x, s->st[i].y, s->st[i].r, 0xFFFFFF, 0.35f + 0.55f * tw, 1.5f); }
    /* sun / moon */
    vis = (k == K_CLEAR) ? 1.0f : (k == K_PARTLY ? 0.95f : (k == K_CLOUDY ? 0.35f : 0.0f));
    if (day && vis > 0) sc_sun(im, w * 0.30f + sinf(s->t * 0.2f) * 6, h * 0.30f + sinf(s->t * 0.3f) * 4, h * 0.085f, s->t, vis);
    if (!day && (k == K_CLEAR || k == K_PARTLY)) sc_moon(im, w * 0.30f, h * 0.28f, h * 0.075f, s->t);
    /* fog bands */
    if (k == K_FOG) for (i = 0; i < 7; i++)
    {
        float y = h * (0.25f + 0.1f * i) + sinf(s->t * 0.4f + i) * 8, xo = fmodf(s->t * (6 + i * 3), (float)w);
        int xx; for (xx = -1; xx < 2; xx++) wx_rrect(im, -w * 0.2f + xo + xx * w, y, w * 0.8f, h * 0.07f, h * 0.035f, 0xE6ECF0, 0.22f, 0, 0);
    }
    /* clouds */
    for (i = 0; i < s->ncl; i++)
    {
        u32 ct, cb;
        if (k >= K_RAIN) { ct = day ? 0x8E9BAA : 0x39445A; cb = day ? 0x5C6878 : 0x1E2638; if (k == K_STORM) { ct = day ? 0x59636F : 0x2A3244; cb = day ? 0x333B47 : 0x141A26; } }
        else if (k == K_OVERCAST) { ct = day ? 0xB8C0C9 : 0x4A5670; cb = day ? 0x808B98 : 0x2A3350; }
        else { ct = day ? 0xFFFFFF : 0x7B88A8; cb = day ? 0xC6D2E0 : 0x3D4766; }
        wx_cloud(im, s->cl[i].x, s->cl[i].y, s->cl[i].s, ct, cb, s->cl[i].a);
    }
    /* rain / snow */
    for (i = 0; i < s->ndr; i++)
    {
        float dx = -s->dr[i].l * 0.18f, dy = s->dr[i].l;
        wx_line(im, s->dr[i].x, s->dr[i].y, s->dr[i].x + dx, s->dr[i].y - dy, 1.4f, k == K_SLEET ? 0xDDEBFF : 0xBFD8F5, 0.55f);
    }
    for (i = 0; i < s->nfl; i++) wx_disc(im, s->fl[i].x, s->fl[i].y, s->fl[i].r, 0xFFFFFF, 0.9f, 1.6f);
    /* lightning */
    if (s->boltt > 0)
    {
        float x = s->boltx, y = 0; u32 sd = (u32)(s->boltx * 7);
        while (y < h * 0.8f) { float nx = x + (wx_rf(&sd) - 0.5f) * 46, ny = y + 22 + wx_rf(&sd) * 28; wx_line(im, x, y, nx, ny, 5, 0xBFD0FF, 0.35f); wx_line(im, x, y, nx, ny, 2.2f, 0xFFFFFF, 0.95f); x = nx; y = ny; }
    }
    if (s->flash > 0) { int n = w * h; u32 *p = im->p; float a = s->flash * 0.55f; for (i = 0; i < n; i++) p[i] = wx_mix(p[i], 0xDCE6FF, a); }
    /* darker vignette at the bottom to carry the text */
    { int y, x; for (y = h * 2 / 3; y < h; y++) { float a = 0.28f * (y - h * 2.0f / 3.0f) / (h / 3.0f); for (x = 0; x < w; x++) im->p[y * w + x] = wx_mix(im->p[y * w + x], 0x000000, a); } }

    /* ---- text and big temperature ---- */
    {
        char b[96]; float bh = h * 0.30f, bw; int tx = 36, ty = (int)(h * 0.36f), tc = useF ? wxd->tF : wxd->tC;
        snprintf(b, sizeof b, "%s", wxd->city[0] ? wxd->city : "Weather");
        wx_text(L, tx, 18, TF_HUGE, TA_LEFT, 0xFFFFFF, 3, b);
        snprintf(b, sizeof b, "%s", wxd->country);
        if (wxd->country[0]) wx_text(L, tx, 18 + 48, TF_NORMAL, TA_LEFT, 0xE6EEF8, 1, b);
        snprintf(b, sizeof b, "%d\xB0", tc);
        bw = wx_bigtemp(im, b, tx, ty, bh);
        wx_text(L, tx + (int)bw + 12, ty + 10, TF_HUGE, TA_LEFT, 0xFFFFFF, 3, useF ? "F" : "C");
        wx_text(L, tx, ty + (int)bh + 10, TF_HUGE, TA_LEFT, 0xFFFFFF, 3, wxd->desc[0] ? wxd->desc : wx_kindname(k));
        snprintf(b, sizeof b, "Feels like %d\xB0   High %d\xB0   Low %d\xB0", useF ? wxd->fF : wxd->fC, wxd->nd ? (useF ? wxd->d[0].hiF : wxd->d[0].hiC) : tc, wxd->nd ? (useF ? wxd->d[0].loF : wxd->d[0].loC) : tc);
        wx_text(L, tx, ty + (int)bh + 10 + 52, TF_NORMAL, TA_LEFT, 0xEAF1F8, 1, b);
    }
    /* stat tiles */
    {
        float x0 = w * 0.52f, y0 = 24, tw, th; int c, r; char v[40];
        const char *lab[6] = { "Wind", "Humidity", "Pressure", "Visibility", "UV index", "Precipitation" };
        char val[6][32]; int cols = 3, rows = 2;
        if (w < 700) { x0 = w * 0.46f; }
        snprintf(val[0], 32, "%d %s", useF ? (int)(wxd->wind * 0.621f + 0.5f) : wxd->wind, useF ? "mph" : "km/h");
        snprintf(val[1], 32, "%d%%", wxd->hum);
        snprintf(val[2], 32, "%d hPa", wxd->press);
        snprintf(val[3], 32, "%d %s", useF ? (int)(wxd->vis * 0.621f + 0.5f) : wxd->vis, useF ? "mi" : "km");
        snprintf(val[4], 32, "%d", wxd->uv);
        snprintf(val[5], 32, useF ? "%.2f in" : "%.1f mm", useF ? wxd->precip * 0.03937f : wxd->precip);
        tw = (w - 30 - x0 - (cols - 1) * 12) / cols; th = (h - 48 - (rows - 1) * 12) / rows; if (th > 130) th = 130;
        for (r = 0; r < rows; r++) for (c = 0; c < cols; c++)
        {
            int idx = r * cols + c; float x = x0 + c * (tw + 12), y = y0 + r * (th + 12);
            wx_rrect(im, x, y, tw, th, 14, 0xFFFFFF, 0.16f, 0xFFFFFF, 0.30f);
            wx_isoicon(im, WXI_WIND + idx, x + tw - th * 0.27f - 6, y + th * 0.55f, th * 0.52f, 1.0f);
            wx_text(L, (int)(x + 14), (int)(y + 10), TF_NORMAL, TA_LEFT, 0xE3ECF6, 1, lab[idx]);
            wx_text(L, (int)(x + 14), (int)(y + th - 44), TF_BIG, TA_LEFT, 0xFFFFFF, 3, val[idx]);
            if (idx == 0 && wxd->wdir[0]) { snprintf(v, sizeof v, "from %s", wxd->wdir); wx_text(L, (int)(x + 14), (int)(y + th - 70), TF_SMALL, TA_LEFT, 0xDCE6F2, 1, v); }
        }
    }
}

/* ---------------------------------------------------------------- small weather icons (also used in the panel) */
static void wx_bolt(Img *im, float cx, float cy, float s, float al)
{
    wx_line(im, cx + s * 0.1f, cy - s * 0.2f, cx - s * 0.12f, cy + s * 0.12f, s * 0.14f, 0xFFD23C, al);
    wx_line(im, cx - s * 0.12f, cy + s * 0.12f, cx + s * 0.1f, cy + s * 0.12f, s * 0.14f, 0xFFD23C, al);
    wx_line(im, cx + s * 0.1f, cy + s * 0.12f, cx - s * 0.1f, cy + s * 0.5f, s * 0.14f, 0xFFD23C, al);
}
static void wx_icon(Img *im, int kind, int day, float cx, float cy, float s, float t)
{
    u32 cl1 = 0xF3F7FB, cl2 = 0xAFC0D2, dk1 = 0xA8B4C2, dk2 = 0x6D7B8C;
    switch (kind)
    {
    case K_CLEAR: if (day) { sc_sun(im, cx, cy, s * 0.26f, t, 0.9f); } else { sc_moon(im, cx, cy, s * 0.30f, t); } break;
    case K_PARTLY:
        if (day) sc_sun(im, cx - s * 0.16f, cy - s * 0.14f, s * 0.2f, t, 0.9f); else sc_moon(im, cx - s * 0.16f, cy - s * 0.14f, s * 0.22f, t);
        wx_cloud(im, cx + s * 0.06f, cy + s * 0.1f, s * 0.3f, cl1, cl2, 1.0f); break;
    case K_CLOUDY: wx_cloud(im, cx, cy, s * 0.32f, cl1, cl2, 1.0f); break;
    case K_OVERCAST: wx_cloud(im, cx - s * 0.1f, cy - s * 0.08f, s * 0.22f, dk1, dk2, 1.0f); wx_cloud(im, cx + s * 0.05f, cy + s * 0.06f, s * 0.3f, cl1, cl2, 1.0f); break;
    case K_FOG: { int i; wx_cloud(im, cx, cy - s * 0.12f, s * 0.26f, cl1, cl2, 0.85f); for (i = 0; i < 3; i++) wx_line(im, cx - s * 0.3f + (i & 1) * s * 0.08f, cy + s * (0.16f + 0.1f * i), cx + s * 0.3f - (i & 1) * s * 0.06f, cy + s * (0.16f + 0.1f * i), s * 0.06f, 0xDDE6EE, 0.85f); } break;
    case K_DRIZZLE: case K_RAIN: case K_HEAVY: case K_STORM: case K_SLEET: case K_SNOW:
    {
        int i, n = (kind == K_DRIZZLE) ? 2 : 3;
        wx_cloud(im, cx, cy - s * 0.1f, s * 0.28f, kind >= K_STORM ? dk1 : cl1, kind >= K_STORM ? dk2 : cl2, 1.0f);
        if (kind == K_STORM) { wx_bolt(im, cx, cy + s * 0.22f, s * 0.5f, 1.0f); break; }
        for (i = 0; i < n; i++)
        {
            float x = cx - s * 0.2f + i * s * 0.2f, y = cy + s * (0.2f + 0.04f * ((i + (int)(t * 4)) & 1));
            if (kind == K_SNOW || (kind == K_SLEET && i == 1)) wx_disc(im, x, y + s * 0.06f, s * 0.045f, 0xFFFFFF, 1, 1.5f);
            else wx_line(im, x + s * 0.03f, y - s * 0.03f, x - s * 0.03f, y + s * 0.1f, s * 0.05f, 0x5AA9FF, 1);
        }
    } break;
    }
}

/* ---------------------------------------------------------------- text renderer (embedded anti-aliased font) */
#include "wx_font.h"
#include "wx_font_t.h"
static const WxFace *wx_faces = WXFACES;            /* a program may point this at a bigger set */
static const WxFace *wx_face(int font, int bold) { int i = (bold && font != TF_HUGE) ? font + 4 : font; if (i < 0 || i > 6) i = 0; return &wx_faces[i]; }
static int wx_cp(const char **ps)
{
    const unsigned char *p = (const unsigned char *)*ps; unsigned c = p[0];
    if (c < 0x80) { *ps += 1; return (int)c; }
    if (c >= 0xC2 && c < 0xE0 && (p[1] & 0xC0) == 0x80) { *ps += 2; return (int)(((c & 0x1F) << 6) | (p[1] & 0x3F)); }
    if (c >= 0xE0 && c < 0xF0 && (p[1] & 0xC0) == 0x80 && (p[2] & 0xC0) == 0x80) { *ps += 3; return '?'; }
    if (c >= 0xF0 && (p[1] & 0xC0) == 0x80) { *ps += 4; return '?'; }
    *ps += 1; return (int)c;              /* a lone byte: Latin-1 */
}
static const WxGlyph *wx_gl(const WxFace *f, int cp) { if (cp >= 32 && cp < 127) return &f->g[cp - 32]; if (cp >= 160 && cp < 256) return &f->g[95 + cp - 160]; return &f->g['?' - 32]; }
static int wx_tw(const WxFace *f, const char *s) { int a = 0; while (*s) { int cp = wx_cp(&s); a += wx_gl(f, cp)->adv16; } return (a + 8) / 16; }
static void wx_run(Img *im, const WxFace *f, const char *s, int x, int base, u32 col, float al)
{
    int a16 = x * 16;
    while (*s)
    {
        const WxGlyph *g = wx_gl(f, wx_cp(&s)); int gx, gy, px = (a16 + 8) / 16;
        for (gy = 0; gy < g->h; gy++) for (gx = 0; gx < g->w; gx++)
        { unsigned a = f->bits[g->off + gy * g->w + gx]; if (a) wx_px(im, px + g->bx + gx, base + g->by + gy, col, al * a / 255.0f); }
        a16 += g->adv16;
    }
}
static void wx_draw_item(Img *im, const TItem *t, int ox, int oy)
{
    const WxFace *f = wx_face(t->font, (t->shadow & 2) != 0); char b[80]; int tw, x, base;
    snprintf(b, sizeof b, "%s", t->s); tw = wx_tw(f, b);
    if (t->clip > 0 && tw > t->clip)
    {
        int n = (int)strlen(b); const WxGlyph *dg = wx_gl(f, '.'); int dw = (dg->adv16 * 2 + 8) / 16;
        while (n > 1 && tw + dw > t->clip) { n--; while (n > 1 && ((unsigned char)b[n] & 0xC0) == 0x80) n--; b[n] = 0; tw = wx_tw(f, b); }
        strcat(b, ".."); tw += dw;
    }
    x = ox + t->x; if (t->align == TA_CENTER) x -= tw / 2; else if (t->align == TA_RIGHT) x -= tw;
    base = oy + t->y + f->ascent;
    if (t->shadow & 1) { wx_run(im, f, b, x + 2, base + 2, 0x000000, 0.22f); wx_run(im, f, b, x + 1, base + 1, 0x000000, 0.55f); }
    wx_run(im, f, b, x, base, t->col, 1.0f);
}

/* big temperature number: Open Sans Light digits, picked to fit height h; returns the width */
static float wx_bigtemp(Img *im, const char *s, int x, int y, float h)
{
    int fi = h < 90 ? 0 : (h < 110 ? 1 : 2), a16 = 0; const WxFace *f = &WXFACES_T[fi]; const char *p; int base;
    const WxGlyph *g0 = wx_gl(f, '0'); base = y - g0->by;                  /* top of the digits sits at y */
    for (p = s; *p;) a16 += wx_gl(f, wx_cp(&p))->adv16;
    wx_run(im, f, s, x + 3, base + 3, 0x000000, 0.22f);
    wx_run(im, f, s, x, base, 0xFFFFFF, 1.0f);
    return (float)((a16 + 8) / 16);
}
static void wx_draw_list(Img *im, const TList *L, int ox, int oy) { int i; for (i = 0; i < L->n; i++) wx_draw_item(im, &L->t[i], ox, oy); }
/* same, but the layout coordinates are scaled by S (used with the bigger face set) */
static void wx_draw_list_s(Img *im, const TList *L, float S)
{
    int i; for (i = 0; i < L->n; i++) { TItem t = L->t[i]; t.x = (int)(t.x * S + 0.5f); t.y = (int)(t.y * S + 0.5f); t.clip = (int)(t.clip * S + 0.5f); wx_draw_item(im, &t, 0, 0); }
}
#endif
