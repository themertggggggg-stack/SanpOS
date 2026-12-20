/* sui_draw.c - software renderer: anti-aliased shapes, shadows, blur, Inter text, vector icons */
#include "sui.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#define STB_TRUETYPE_IMPLEMENTATION
#define STBTT_STATIC
#include "third_party/stb_truetype.h"
#define NANOSVG_IMPLEMENTATION
#define NANOSVGRAST_IMPLEMENTATION
#include "third_party/nanosvg.h"
#include "third_party/nanosvgrast.h"

extern const unsigned char opensans_regular_data[], opensans_bold_data[];

/* ---------------------------------------------------------------- colour helpers */
u32 col_mix(u32 a, u32 b, float t)
{
    int i; u32 o = 0; if (t < 0) t = 0; if (t > 1) t = 1;
    for (i = 0; i < 4; i++) { int sh = i * 8; float v = ((a >> sh) & 255) * (1 - t) + ((b >> sh) & 255) * t; o |= (u32)(v + 0.5f) << sh; }
    return o;
}
static inline u32 blend_a(u32 d, u32 s, int a)    /* a = 0..255 total coverage*alpha */
{
    int ia;
    if (a <= 0) return d; if (a >= 255) return 0xFF000000u | (s & 0xFFFFFFu);
    ia = 255 - a;
    return 0xFF000000u | ((((s >> 16 & 255) * a + (d >> 16 & 255) * ia + 127) / 255) << 16) | ((((s >> 8 & 255) * a + (d >> 8 & 255) * ia + 127) / 255) << 8) | (((s & 255) * a + (d & 255) * ia + 127) / 255);
}
static inline int imin(int a, int b) { return a < b ? a : b; }
static inline int imax(int a, int b) { return a > b ? a : b; }
static inline float fclampf(float v, float lo, float hi) { return v < lo ? lo : v > hi ? hi : v; }

void s_init(Surf *s, u32 *px, int w, int h) { s->px = px; s->w = w; s->h = h; s->cx0 = 0; s->cy0 = 0; s->cx1 = w; s->cy1 = h; }
void s_clip(Surf *s, int x, int y, int w, int h) { s->cx0 = imax(s->cx0, x); s->cy0 = imax(s->cy0, y); s->cx1 = imin(s->cx1, x + w); s->cy1 = imin(s->cy1, y + h); }
void s_clip_reset(Surf *s) { s->cx0 = 0; s->cy0 = 0; s->cx1 = s->w; s->cy1 = s->h; }
void s_blendpx(Surf *s, int x, int y, u32 c)
{ if (x < s->cx0 || y < s->cy0 || x >= s->cx1 || y >= s->cy1) return; { u32 *p = &s->px[(size_t)y * s->w + x]; *p = blend_a(*p, c, (int)(c >> 24)); } }
void s_fill_rect(Surf *s, int x, int y, int w, int h, u32 c)
{
    int x0 = imax(x, s->cx0), y0 = imax(y, s->cy0), x1 = imin(x + w, s->cx1), y1 = imin(y + h, s->cy1), i, j, a = (int)(c >> 24);
    if (a == 0) return;
    for (j = y0; j < y1; j++) { u32 *p = &s->px[(size_t)j * s->w]; for (i = x0; i < x1; i++) p[i] = a == 255 ? (c | 0xFF000000u) : blend_a(p[i], c, a); }
}

/* ---------------------------------------------------------------- paints: what colours a shape with */
typedef struct { int kind; u32 c0, c1; float gx, gy, gl, ox, oy;              /* gradient: direction, half length, origin */
                 const u32 *img; int iw, ih; float isx, isy, iox, ioy; int ialpha;   /* image: dst->src transform */
                 const Surf *bd; u32 tint; } Paint;
static u32 paint_at(const Paint *p, int ix, int iy)
{
    if (p->kind == 0) return p->c0;
    if (p->kind == 1) { float t = ((ix + 0.5f - p->ox) * p->gx + (iy + 0.5f - p->oy) * p->gy) / (2 * p->gl) + 0.5f; return col_mix(p->c0, p->c1, t); }
    if (p->kind == 2)
    {   float fx = (ix + 0.5f) * p->isx + p->iox - 0.5f, fy = (iy + 0.5f) * p->isy + p->ioy - 0.5f; int x0 = (int)floorf(fx), y0 = (int)floorf(fy); float tx = fx - x0, ty = fy - y0; int x1, y1, k; u32 o = 0;
        x1 = x0 + 1; y1 = y0 + 1; x0 = imax(0, imin(p->iw - 1, x0)); x1 = imax(0, imin(p->iw - 1, x1)); y0 = imax(0, imin(p->ih - 1, y0)); y1 = imax(0, imin(p->ih - 1, y1));
        for (k = 0; k < 3; k++) { int sh = k * 8; float a = (p->img[y0 * p->iw + x0] >> sh & 255) * (1 - tx) + (p->img[y0 * p->iw + x1] >> sh & 255) * tx, b = (p->img[y1 * p->iw + x0] >> sh & 255) * (1 - tx) + (p->img[y1 * p->iw + x1] >> sh & 255) * tx; o |= (u32)(a * (1 - ty) + b * ty + 0.5f) << sh; }
        return (o & 0xFFFFFFu) | ((u32)p->ialpha << 24);
    }
    { u32 b = (ix >= 0 && iy >= 0 && ix < p->bd->w && iy < p->bd->h) ? p->bd->px[(size_t)iy * p->bd->w + ix] : 0xFF808080u;   /* glass */
      return col_mix(b | 0xFF000000u, p->tint | 0xFF000000u, (p->tint >> 24) / 255.0f); }
}
static void shape_fill(Surf *s, float x, float y, float w, float h, float r, const Paint *pt)
{
    float cx = x + w * 0.5f, cy = y + h * 0.5f, hw = w * 0.5f, hh = h * 0.5f; int iy, ix, y0, y1, x0, x1;
    if (w <= 0 || h <= 0) return;
    if (r > hw) r = hw; if (r > hh) r = hh; if (r < 0) r = 0;
    y0 = imax((int)floorf(y), s->cy0); y1 = imin((int)ceilf(y + h), s->cy1);
    for (iy = y0; iy < y1; iy++)
    {
        float py = iy + 0.5f; u32 *row = &s->px[(size_t)iy * s->w]; int a0, a1, L, R;
        float dy = fabsf(py - cy) - (hh - r), inset = 0;
        if (py < y + 1 || py > y + h - 1) { L = (int)floorf(x); R = (int)ceilf(x + w); a0 = L; a1 = R; }
        else { if (dy > 0) inset = r - sqrtf(fmaxf(0, r * r - dy * dy)); L = (int)ceilf(x + inset) + 1; R = (int)floorf(x + w - inset) - 1; a0 = (int)floorf(x + inset) - 1; a1 = (int)ceilf(x + w - inset) + 1; }
        x0 = imax(a0, s->cx0); x1 = imin(a1 + 1, s->cx1);
        for (ix = x0; ix < x1; ix++)
        {
            int a; u32 col;
            if (ix >= L && ix <= R && !(py < y + 1 || py > y + h - 1)) { col = paint_at(pt, ix, iy); a = (int)(col >> 24); if (a == 255) row[ix] = col; else row[ix] = blend_a(row[ix], col, a); continue; }
            {   float qx = fabsf(ix + 0.5f - cx) - (hw - r), qy = fabsf(py - cy) - (hh - r), d;
                d = (qx > 0 && qy > 0) ? sqrtf(qx * qx + qy * qy) - r : fmaxf(qx, qy) - r;
                if (qx > 0 && qy <= 0) d = qx - r; else if (qy > 0 && qx <= 0) d = qy - r;
                { float cv = fclampf(0.5f - d, 0, 1); if (cv <= 0) continue; col = paint_at(pt, ix, iy); a = (int)((col >> 24) * cv + 0.5f); row[ix] = blend_a(row[ix], col, a); }
            }
        }
        /* solid span between the AA edges */
        if (L <= R && !(py < y + 1 || py > y + h - 1)) {}
        (void)a1;
    }
}
void s_rrect(Surf *s, float x, float y, float w, float h, float r, u32 c) { Paint p; memset(&p, 0, sizeof p); p.kind = 0; p.c0 = c; if ((c >> 24) == 0) return; shape_fill(s, x, y, w, h, r, &p); }
void s_rrect_grad(Surf *s, float x, float y, float w, float h, float r, u32 c0, u32 c1, float ang)
{
    Paint p; float a = ang * 3.14159265f / 180.0f; memset(&p, 0, sizeof p); p.kind = 1; p.c0 = c0; p.c1 = c1; p.gx = sinf(a); p.gy = -cosf(a);   /* 0 = bottom->top, 90 = left->right, 180 = top->bottom */
    p.gl = (fabsf(p.gx) * w + fabsf(p.gy) * h) * 0.5f; p.ox = x + w * 0.5f; p.oy = y + h * 0.5f; if (p.gl < 1) p.gl = 1; shape_fill(s, x, y, w, h, r, &p);
}
void s_rrect_image(Surf *s, float x, float y, float w, float h, float r, const u32 *img, int iw, int ih, int alpha)
{
    Paint p; float sc; if (!img || iw < 1 || ih < 1 || w < 1 || h < 1) return;
    memset(&p, 0, sizeof p); p.kind = 2; p.img = img; p.iw = iw; p.ih = ih; p.ialpha = alpha;
    sc = fmaxf(w / iw, h / ih); p.isx = p.isy = 1.0f / sc; p.iox = iw * 0.5f - (x + w * 0.5f) / sc; p.ioy = ih * 0.5f - (y + h * 0.5f) / sc;
    shape_fill(s, x, y, w, h, r, &p);
}
void s_rrect_glass(Surf *s, const Surf *bl, float x, float y, float w, float h, float r, u32 tint)
{ Paint p; memset(&p, 0, sizeof p); p.kind = 3; p.bd = bl; p.tint = tint; shape_fill(s, x, y, w, h, r, &p); }
void s_circle(Surf *s, float cx, float cy, float r, u32 c) { s_rrect(s, cx - r, cy - r, 2 * r, 2 * r, r, c); }
void s_rrect_stroke(Surf *s, float x, float y, float w, float h, float r, float t, u32 c)
{   /* the band between an rrect and the same rrect inset by t: distance field, only the pixels near the border are visited */
    float cx = x + w * 0.5f, cy = y + h * 0.5f, hw = w * 0.5f, hh = h * 0.5f; int iy, ix, y0 = imax((int)floorf(y) - 1, s->cy0), y1 = imin((int)ceilf(y + h) + 1, s->cy1);
    if (r > hw) r = hw; if (r > hh) r = hh;
    for (iy = y0; iy < y1; iy++)
    {
        float py = iy + 0.5f, qy = fabsf(py - cy) - (hh - r); int xa = (int)floorf(x) - 1, xb = (int)ceilf(x + w) + 1, skip0 = 0, skip1 = 0;
        if (qy <= 0 && py > y + t + 1 && py < y + h - t - 1) { skip0 = (int)ceilf(x + t) + 1; skip1 = (int)floorf(x + w - t) - 1; }   /* the middle of a tall box is empty */
        for (ix = imax(xa, s->cx0); ix < imin(xb, s->cx1); ix++)
        {
            float qx, d, cv;
            if (skip0 && ix >= skip0 && ix <= skip1) { ix = skip1; continue; }
            qx = fabsf(ix + 0.5f - cx) - (hw - r);
            d = (qx > 0 && qy > 0) ? sqrtf(qx * qx + qy * qy) - r : (qx > 0 ? qx - r : (qy > 0 ? qy - r : fmaxf(qx, qy) - r));
            cv = fclampf(0.5f - d, 0, 1) - fclampf(0.5f - (d + t), 0, 1); if (cv <= 0) continue;
            { u32 *p = &s->px[(size_t)iy * s->w + ix]; *p = blend_a(*p, c, (int)((c >> 24) * cv + 0.5f)); }
        }
    }
}
void s_ring(Surf *s, float cx, float cy, float r, float t, u32 c) { s_rrect_stroke(s, cx - r, cy - r, 2 * r, 2 * r, r, t, c); }
void s_arc(Surf *s, float cx, float cy, float r, float t, float a0, float a1, u32 c)
{
    int iy, ix, y0 = imax((int)floorf(cy - r - 1), s->cy0), y1 = imin((int)ceilf(cy + r + 1), s->cy1), x0 = imax((int)floorf(cx - r - 1), s->cx0), x1 = imin((int)ceilf(cx + r + 1), s->cx1);
    float rm = r - t * 0.5f; float ca0 = a0 * 3.14159265f / 180, ca1 = a1 * 3.14159265f / 180;
    float ex0 = cx + sinf(ca0) * rm, ey0 = cy - cosf(ca0) * rm, ex1 = cx + sinf(ca1) * rm, ey1 = cy - cosf(ca1) * rm;
    for (iy = y0; iy < y1; iy++) for (ix = x0; ix < x1; ix++)
    {
        float dx = ix + 0.5f - cx, dy = iy + 0.5f - cy, d = sqrtf(dx * dx + dy * dy), cv, ang;
        if (d > r + 1 || d < r - t - 1) continue;
        cv = fclampf(0.5f - (d - r), 0, 1) - fclampf(0.5f - (d - (r - t)), 0, 1); if (cv <= 0) continue;
        ang = atan2f(dx, -dy) * 180.0f / 3.14159265f; if (ang < 0) ang += 360;
        { float lo = a0, hi = a1; int inside; while (hi < lo) hi += 360; inside = (ang >= lo && ang <= hi) || (ang + 360 >= lo && ang + 360 <= hi);
          if (!inside)
          {   /* round caps */
              float d0 = sqrtf((ix + 0.5f - ex0) * (ix + 0.5f - ex0) + (iy + 0.5f - ey0) * (iy + 0.5f - ey0)), d1 = sqrtf((ix + 0.5f - ex1) * (ix + 0.5f - ex1) + (iy + 0.5f - ey1) * (iy + 0.5f - ey1)), dm = fminf(d0, d1);
              cv = fminf(cv, fclampf(t * 0.5f + 0.5f - dm, 0, 1)); if (cv <= 0) continue; }
        }
        { u32 *p = &s->px[(size_t)iy * s->w + ix]; *p = blend_a(*p, c, (int)((c >> 24) * cv + 0.5f)); }
    }
}

/* ---------------------------------------------------------------- blur + soft shadows (cached) */
static void box_blur_u8(unsigned char *a, int w, int h, int rad)
{
    unsigned char *t; int x, y, k; if (rad < 1) return; t = (unsigned char *)malloc((size_t)w * h); if (!t) return;
    for (y = 0; y < h; y++) { int sum = 0, n = 0; for (k = -rad; k <= rad; k++) { int xx = k; if (xx >= 0 && xx < w) { sum += a[y * w + xx]; } n++; } for (x = 0; x < w; x++) { t[y * w + x] = (unsigned char)(sum / n); { int xo = x - rad, xi = x + rad + 1; if (xo >= 0) sum -= a[y * w + xo]; if (xi < w) sum += a[y * w + xi]; } } }
    for (x = 0; x < w; x++) { int sum = 0, n = 0; for (k = -rad; k <= rad; k++) { if (k >= 0 && k < h) sum += t[k * w + x]; n++; } for (y = 0; y < h; y++) { a[y * w + x] = (unsigned char)(sum / n); { int yo = y - rad, yi = y + rad + 1; if (yo >= 0) sum -= t[yo * w + x]; if (yi < h) sum += t[yi * w + x]; } } }
    free(t);
}
typedef struct { int w, h, r, blur; unsigned char *a; int pad; } ShCache;
#define NSH 48
static ShCache shc[NSH]; static int shn;
void s_shadow(Surf *s, float x, float y, float w, float h, float r, float blur, float ox, float oy, u32 c)
{
    int pad, mw, mh, i, found = -1, iw = (int)(w + 0.5f), ih = (int)(h + 0.5f), br = (int)(blur * 0.5f + 0.5f); ShCache *e; int gx, gy, j;
    if (blur < 1 || iw < 2 || ih < 2 || (c >> 24) == 0) return;
    pad = (int)(blur * 1.6f) + 2; mw = iw + 2 * pad; mh = ih + 2 * pad;
    for (i = 0; i < shn; i++) if (shc[i].w == iw && shc[i].h == ih && shc[i].r == (int)r && shc[i].blur == (int)blur) { found = i; break; }
    if (found < 0)
    {
        unsigned char *a = (unsigned char *)calloc((size_t)mw * mh, 1); Surf tmp; u32 *px; if (!a) return;
        px = (u32 *)calloc((size_t)mw * mh, 4); if (!px) { free(a); return; }
        s_init(&tmp, px, mw, mh); s_rrect(&tmp, (float)pad, (float)pad, (float)iw, (float)ih, r, 0xFFFFFFFFu);
        for (i = 0; i < mw * mh; i++) a[i] = (unsigned char)(px[i] & 255);
        free(px); box_blur_u8(a, mw, mh, br > 0 ? br : 1); box_blur_u8(a, mw, mh, br > 0 ? br : 1); box_blur_u8(a, mw, mh, br > 0 ? br : 1);
        if (shn == NSH) { free(shc[0].a); memmove(&shc[0], &shc[1], sizeof(ShCache) * (NSH - 1)); shn--; }
        e = &shc[shn++]; e->w = iw; e->h = ih; e->r = (int)r; e->blur = (int)blur; e->a = a; e->pad = pad; found = shn - 1;
    }
    e = &shc[found]; gx = (int)floorf(x + ox) - e->pad; gy = (int)floorf(y + oy) - e->pad; mw = e->w + 2 * e->pad; mh = e->h + 2 * e->pad;
    for (j = 0; j < mh; j++)
    {
        int yy = gy + j; if (yy < s->cy0 || yy >= s->cy1) continue;
        for (i = 0; i < mw; i++) { int xx = gx + i, al = e->a[j * mw + i]; if (xx < s->cx0 || xx >= s->cx1 || !al) continue; { u32 *p = &s->px[(size_t)yy * s->w + xx]; *p = blend_a(*p, c, (int)((c >> 24) * al / 255)); } }
    }
}
void s_blur_into(Surf *dst, const Surf *src, int radius)
{   /* blur by shrinking (box average), blurring small, and enlarging bilinearly: a very wide blur at a tiny cost */
    int f = radius < 2 ? 1 : radius, sw = imax(2, src->w / f), sh = imax(2, src->h / f), x, y, c; unsigned char *ch[3]; u32 *small;
    small = (u32 *)malloc((size_t)sw * sh * 4); if (!small) return;
    for (y = 0; y < sh; y++) for (x = 0; x < sw; x++)
    {
        int x0 = x * src->w / sw, x1 = imax(x0 + 1, (x + 1) * src->w / sw), y0 = y * src->h / sh, y1 = imax(y0 + 1, (y + 1) * src->h / sh), xx, yy, n = 0; unsigned r = 0, g = 0, b = 0;
        int sxs = imax(1, (x1 - x0) / 4), sys = imax(1, (y1 - y0) / 4);
        for (yy = y0; yy < y1; yy += sys) for (xx = x0; xx < x1; xx += sxs) { u32 p = src->px[(size_t)yy * src->w + xx]; r += p >> 16 & 255; g += p >> 8 & 255; b += p & 255; n++; }
        small[y * sw + x] = ARGB(255, r / n, g / n, b / n);
    }
    for (c = 0; c < 3; c++) { ch[c] = (unsigned char *)malloc((size_t)sw * sh); for (x = 0; x < sw * sh; x++) ch[c][x] = (unsigned char)(small[x] >> (16 - 8 * c) & 255); box_blur_u8(ch[c], sw, sh, 2); box_blur_u8(ch[c], sw, sh, 2); }
    for (x = 0; x < sw * sh; x++) small[x] = ARGB(255, ch[0][x], ch[1][x], ch[2][x]);
    for (c = 0; c < 3; c++) free(ch[c]);
    s_scale_cover(dst, small, sw, sh); free(small);
}
void s_scale_cover(Surf *dst, const u32 *img, int iw, int ih)
{
    Paint p; float sc; int y, x; if (!img || iw < 1 || ih < 1 || dst->w < 1) return;
    memset(&p, 0, sizeof p); p.kind = 2; p.img = img; p.iw = iw; p.ih = ih; p.ialpha = 255;
    sc = fmaxf((float)dst->w / iw, (float)dst->h / ih); p.isx = p.isy = 1.0f / sc; p.iox = iw * 0.5f - dst->w * 0.5f / sc; p.ioy = ih * 0.5f - dst->h * 0.5f / sc;
    for (y = 0; y < dst->h; y++) for (x = 0; x < dst->w; x++) dst->px[(size_t)y * dst->w + x] = 0xFF000000u | paint_at(&p, x, y);
}

/* ---------------------------------------------------------------- text: Inter via stb_truetype, subpixel-positioned glyph cache */
static stbtt_fontinfo FI[4]; static int finit;
typedef struct { unsigned key; unsigned char w, wt; unsigned short px; unsigned cp; int bw, bh, xo, yo; unsigned char *bm; int used; } Gl;
#define GH 2048
static Gl gtab[GH];
static void fonts_init(void)
{
    const unsigned char *d[4]; int i; if (finit) return; finit = 1;
    d[0] = opensans_bold_data; d[1] = opensans_bold_data; d[2] = opensans_bold_data; d[3] = opensans_bold_data;   /* Open Sans: bold everywhere */
    for (i = 0; i < 4; i++) stbtt_InitFont(&FI[i], d[i], 0);
}
static unsigned u8next(const char *s, int *i)
{
    unsigned char c = (unsigned char)s[*i]; unsigned cp; int k;
    if (!c) return 0; if (c < 0x80) { (*i)++; return c; }
    if (c >= 0xF0) { cp = c & 7; k = 3; } else if (c >= 0xE0) { cp = c & 15; k = 2; } else if (c >= 0xC0) { cp = c & 31; k = 1; } else { (*i)++; return 0xFFFD; }
    (*i)++; while (k-- && s[*i]) cp = (cp << 6) | ((unsigned char)s[(*i)++] & 63);
    return cp;
}
static Gl *glyph(int wt, int pxsz, unsigned cp, int sub, float *adv)
{
    unsigned key = (cp * 2654435761u) ^ ((unsigned)pxsz * 97u) ^ ((unsigned)wt * 40503u) ^ ((unsigned)sub * 7919u); unsigned h = key & (GH - 1), pr; Gl *g; float sc; int gi, x0, y0, x1, y1;
    fonts_init(); sc = stbtt_ScaleForPixelHeight(&FI[wt], (float)pxsz);
    gi = stbtt_FindGlyphIndex(&FI[wt], (int)cp); if (adv) { int a, l; stbtt_GetGlyphHMetrics(&FI[wt], gi, &a, &l); *adv = a * sc; }
    for (pr = 0; pr < 24; pr++)
    {   g = &gtab[(h + pr) & (GH - 1)]; if (g->used && g->wt == wt && g->px == pxsz && g->cp == cp && g->w == sub) return g; if (!g->used) break; }
    if (pr == 24) { g = &gtab[h]; free(g->bm); memset(g, 0, sizeof *g); }
    stbtt_GetGlyphBitmapBoxSubpixel(&FI[wt], gi, sc, sc, sub / 4.0f, 0, &x0, &y0, &x1, &y1);
    g->used = 1; g->wt = (unsigned char)wt; g->px = (unsigned short)pxsz; g->cp = cp; g->w = (unsigned char)sub; g->bw = x1 - x0; g->bh = y1 - y0; g->xo = x0; g->yo = y0; g->bm = NULL;
    if (g->bw > 0 && g->bh > 0) { g->bm = (unsigned char *)calloc(1, (size_t)g->bw * g->bh); if (g->bm) stbtt_MakeGlyphBitmapSubpixel(&FI[wt], g->bm, g->bw, g->bh, g->bw, sc, sc, sub / 4.0f, 0, gi); }
    return g;
}
int s_text_w(const char *t, float px, int wt)
{
    int i = 0; float w = 0; int ipx = (int)(px + 0.5f); if (wt < 0 || wt > 3) wt = 0; if (ipx < 4) ipx = 4;
    while (t[i]) { unsigned cp = u8next(t, &i); float adv; glyph(wt, ipx, cp, 0, &adv); w += adv; }
    return (int)(w + 0.5f);
}
int s_text(Surf *s, int x, int yb, const char *t, float px, int wt, u32 c)
{
    int i = 0, ipx = (int)(px + 0.5f); float pen = (float)x; if (wt < 0 || wt > 3) wt = 0; if (ipx < 4) ipx = 4;
    while (t[i])
    {
        unsigned cp = u8next(t, &i); float adv; int sub = (int)((pen - floorf(pen)) * 4) & 3; Gl *g = glyph(wt, ipx, cp, sub, &adv);
        if (g->bm)
        {
            int gx = (int)floorf(pen) + g->xo, gy = yb + g->yo, a = (int)(c >> 24), j, k;
            for (j = 0; j < g->bh; j++) { int yy = gy + j; if (yy < s->cy0 || yy >= s->cy1) continue; for (k = 0; k < g->bw; k++) { int xx = gx + k, cv = g->bm[j * g->bw + k]; if (!cv || xx < s->cx0 || xx >= s->cx1) continue; { u32 *p = &s->px[(size_t)yy * s->w + xx]; *p = blend_a(*p, c, cv * a / 255); } } }
        }
        pen += adv;
    }
    return (int)(pen - x + 0.5f);
}
int s_text_fit(char *out, int osz, const char *t, float px, int wt, int maxw)
{
    int n = (int)strlen(t), i; if (s_text_w(t, px, wt) <= maxw) { snprintf(out, osz, "%s", t); return 0; }
    for (i = n; i > 0; i--) { if (((unsigned char)t[i] & 0xC0) == 0x80) continue; snprintf(out, osz, "%.*s\xE2\x80\xA6", i, t); if (s_text_w(out, px, wt) <= maxw) return 1; }
    snprintf(out, osz, "\xE2\x80\xA6"); return 1;
}
void s_text_c(Surf *s, Rect r, const char *t, float px, int wt, u32 c, int align)
{
    int tw = s_text_w(t, px, wt), x = r.x, yb = (int)(r.y + r.h * 0.5f + px * 0.36f + 0.5f);
    if (align == 1) x = r.x + (r.w - tw) / 2; else if (align == 2) x = r.x + r.w - tw;
    s_text(s, x, yb, t, px, wt, c);
}

/* ---------------------------------------------------------------- icons: original stroke drawings on a 24 grid, rasterised once per size */
static const char *ICONS[I_COUNT] = {
 /* HOME */ "M3.5 11 12 4l8.5 7M6 9.5V19a1 1 0 0 0 1 1h3.5v-5.5h3V20H17a1 1 0 0 0 1-1V9.5",
 /* PALETTE */ "M12 3.2C7.2 3.2 3.4 6.8 3.4 11.4c0 4.6 3.8 8.4 8.4 8.4 1.3 0 2-.8 2-1.7 0-1.4-1.3-1.7-1.3-3 0-1 .8-1.7 1.8-1.7h2.6c2 0 3.7-1.5 3.7-3.5C20.6 6.3 16.8 3.2 12 3.2ZM7.8 11.2h.01M10.2 7.6h.01M14.4 7.6h.01",
 /* IMAGE */ "M5 4.5h14a1.5 1.5 0 0 1 1.5 1.5v12a1.5 1.5 0 0 1-1.5 1.5H5A1.5 1.5 0 0 1 3.5 18V6A1.5 1.5 0 0 1 5 4.5ZM3.8 17l5-5 4 4 2.6-2.6L20.2 18M15.5 9.5h.01",
 /* POINTER */ "M3.8 3.5 12.1 20.5 14.1 16.3 17.4 19.9 20.2 16.9 16.6 13.3 19.4 11 3.8 3.5Z",   /* the outline of the SanpOS pointer */
 /* GEAR */ "M12 8.6a3.4 3.4 0 1 0 0 6.8 3.4 3.4 0 0 0 0-6.8ZM19.2 13.2l1.5 1.2-1.6 2.8-1.8-.6a7 7 0 0 1-1.7 1l-.4 1.9h-3.2l-.4-1.9a7 7 0 0 1-1.7-1l-1.8.6-1.6-2.8 1.5-1.2a7 7 0 0 1 0-2l-1.5-1.2L7 7.2l1.8.6a7 7 0 0 1 1.7-1l.4-1.9h3.2l.4 1.9a7 7 0 0 1 1.7 1l1.8-.6 1.6 2.8-1.5 1.2a7 7 0 0 1 0 2Z",
 /* POWER */ "M12 3.5v8M7.2 6.6a7.6 7.6 0 1 0 9.6 0",
 /* INFO */ "M12 3.5a8.5 8.5 0 1 0 0 17 8.5 8.5 0 0 0 0-17ZM12 11v5.2M12 7.8h.01",
 /* SEARCH */ "M10.8 4a6.8 6.8 0 1 0 0 13.6 6.8 6.8 0 0 0 0-13.6ZM16 16l4.4 4.4",
 /* MOON */ "M19.6 14.4A8 8 0 0 1 9.6 4.4a8.2 8.2 0 1 0 10 10Z",
 /* SUN */ "M12 8a4 4 0 1 0 0 8 4 4 0 0 0 0-8ZM12 2.8v2M12 19.2v2M2.8 12h2M19.2 12h2M5.5 5.5l1.4 1.4M17.1 17.1l1.4 1.4M5.5 18.5l1.4-1.4M17.1 6.9l1.4-1.4",
 /* CHECK */ "M4.8 12.6 9.8 17.4 19.4 7",
 /* CHEV_R */ "M9.2 5.5 15.8 12l-6.6 6.5",
 /* CHEV_L */ "M14.8 5.5 8.2 12l6.6 6.5",
 /* CHEV_D */ "M5.5 9.2 12 15.8l6.5-6.6",
 /* PLUS */ "M12 5v14M5 12h14",
 /* REFRESH */ "M19.5 12a7.5 7.5 0 1 1-2.4-5.5M19.8 4.6v4.6h-4.6",
 /* MONITOR */ "M4.5 4.5h15a1.5 1.5 0 0 1 1.5 1.5v9a1.5 1.5 0 0 1-1.5 1.5h-15A1.5 1.5 0 0 1 3 15V6a1.5 1.5 0 0 1 1.5-1.5ZM8.5 20h7M12 16.5V20",
 /* NET */ "M3.5 9.4a12 12 0 0 1 17 0M6.3 12.5a8 8 0 0 1 11.4 0M9.1 15.6a4 4 0 0 1 5.8 0M12 19h.01",
 /* VOLUME */ "M4 9.5h3.2L12 5.5v13l-4.8-4H4v-5ZM15.4 9a4.2 4.2 0 0 1 0 6M17.8 6.6a7.6 7.6 0 0 1 0 10.8",
 /* KEYBOARD */ "M4 6.5h16a1.5 1.5 0 0 1 1.5 1.5v8a1.5 1.5 0 0 1-1.5 1.5H4A1.5 1.5 0 0 1 2.5 16V8A1.5 1.5 0 0 1 4 6.5ZM6.5 10h.01M9.5 10h.01M12.5 10h.01M15.5 10h.01M18 10h.01M7.5 14h9",
 /* MOUSE */ "M12 3.5c-3.3 0-5.5 2.2-5.5 5.5v6c0 3.3 2.2 5.5 5.5 5.5s5.5-2.2 5.5-5.5V9c0-3.3-2.2-5.5-5.5-5.5ZM12 3.8v5.4",
 /* DISK */ "M3.5 14.5 6 6.6A2 2 0 0 1 7.9 5.2h8.2a2 2 0 0 1 1.9 1.4l2.5 7.9M3.5 14.5v3.2A1.8 1.8 0 0 0 5.3 19.5h13.4a1.8 1.8 0 0 0 1.8-1.8v-3.2M3.5 14.5h17M16.6 17h.01",
 /* GLOBE */ "M12 3.5a8.5 8.5 0 1 0 0 17 8.5 8.5 0 0 0 0-17ZM3.8 12h16.4M12 3.5c2.4 2.4 3.6 5.2 3.6 8.5s-1.2 6.1-3.6 8.5c-2.4-2.4-3.6-5.2-3.6-8.5S9.6 5.9 12 3.5Z",
 /* CLOCK */ "M12 3.5a8.5 8.5 0 1 0 0 17 8.5 8.5 0 0 0 0-17ZM12 7.5V12l3 1.8",
 /* SLIDERS */ "M4 7h9M17 7h3M4 17h3M11 17h9M15 4.5v5M9 14.5v5",
 /* GRID */ "M4.5 4.5h6v6h-6zM13.5 4.5h6v6h-6zM4.5 13.5h6v6h-6zM13.5 13.5h6v6h-6z",
 /* ROCKET */ "M14.5 4.2c2.6-.7 4.8-.7 5.3-.2s.5 2.7-.2 5.3L14 14.9l-4.9-4.9 5.4-5.8ZM9.1 10 6 10.6 3.8 13.4l3.6.2M14 14.9l-.6 3.1-2.8 2.2-.2-3.6M7.6 16.4c-.9.2-1.8 1.4-2.1 3.1 1.7-.3 2.9-1.2 3.1-2.1",
 /* LAYERS */ "M12 3.8 3.5 8.4 12 13l8.5-4.6L12 3.8ZM3.5 12.2 12 16.8l8.5-4.6M3.5 15.8 12 20.4l8.5-4.6",
 /* FOLDER */ "M3.5 7.2A1.7 1.7 0 0 1 5.2 5.5h4l2 2.2h7.6a1.7 1.7 0 0 1 1.7 1.7v8.4a1.7 1.7 0 0 1-1.7 1.7H5.2a1.7 1.7 0 0 1-1.7-1.7V7.2Z",
 /* BAR */ "M3.5 5.5h17a1 1 0 0 1 1 1v3h-19v-3a1 1 0 0 1 1-1ZM2.5 9.5v8a1 1 0 0 0 1 1h17a1 1 0 0 0 1-1v-8M7 14h.01",
 /* MENU */ "M4.5 6.5h15M4.5 12h15M4.5 17.5h15",
 /* WINDOW */ "M5 4.5h14a1.5 1.5 0 0 1 1.5 1.5v12a1.5 1.5 0 0 1-1.5 1.5H5A1.5 1.5 0 0 1 3.5 18V6A1.5 1.5 0 0 1 5 4.5ZM3.5 9h17M6.8 6.8h.01M9.2 6.8h.01",
 /* FONT */ "M5 19 11 5h2l6 14M7.4 14h9.2",
 /* TYPE */ "M5 6V4.5h14V6M12 4.5V19.5M9.5 19.5h5",
 /* USB */ "M12 3.5v14M9.2 6.5 12 3.5l2.8 3M12 14l-4-3v-2M12 11l4-3v-1.5M12 17.5a2 2 0 1 0 0 4 2 2 0 0 0 0-4Z",
 /* PRINTER */ "M7 9V4.5h10V9M7 17H4.5A1.5 1.5 0 0 1 3 15.5v-5A1.5 1.5 0 0 1 4.5 9h15a1.5 1.5 0 0 1 1.5 1.5v5a1.5 1.5 0 0 1-1.5 1.5H17M7 14h10v6H7v-6Z",
 /* X */ "M6 6l12 12M18 6 6 18",
 /* PLAY */ "M7.5 5v14l11-7-11-7Z",
 /* BOLT */ "M13.2 3.5 5.5 13.2h5.2L9.8 20.5l7.7-9.7h-5.2l.9-7.3Z",
 /* RESTART */ "M4.5 12a7.5 7.5 0 1 0 2.4-5.5M4.2 4.6v4.6h4.6",
 /* PIPETTE */ "M16.6 3.6a2.4 2.4 0 0 1 3.4 3.4l-2.2 2.2-3.4-3.4 2.2-2.2ZM14.4 7.4l-9.2 9.2L4 20l3.4-1.2 9.2-9.2"
};
typedef struct { int id, size; unsigned char *a; } IcC;
#define NIC 256
static IcC icc[NIC]; static int icn; static NSVGrasterizer *rast; static NSVGimage *iimg[I_COUNT];
static unsigned char *icon_mask(int id, int size)
{
    int i; IcC *e; char *svg; size_t n; unsigned char *rgba, *a; float sc;
    for (i = 0; i < icn; i++) if (icc[i].id == id && icc[i].size == size) return icc[i].a;
    if (id < 0 || id >= I_COUNT) return NULL;
    if (!rast) rast = nsvgCreateRasterizer(); if (!rast) return NULL;
    if (!iimg[id])
    {
        n = strlen(ICONS[id]) + 300; svg = (char *)malloc(n); if (!svg) return NULL;
        snprintf(svg, n, "<svg xmlns=\"http://www.w3.org/2000/svg\" width=\"24\" height=\"24\" viewBox=\"0 0 24 24\"><path d=\"%s\" fill=\"none\" stroke=\"#000000\" stroke-width=\"1.9\" stroke-linecap=\"round\" stroke-linejoin=\"round\"/></svg>", ICONS[id]);
        iimg[id] = nsvgParse(svg, "px", 96); free(svg); if (!iimg[id]) return NULL;
    }
    rgba = (unsigned char *)calloc((size_t)size * size, 4); a = (unsigned char *)malloc((size_t)size * size); if (!rgba || !a) { free(rgba); free(a); return NULL; }
    sc = size / 24.0f; nsvgRasterize(rast, iimg[id], 0, 0, sc, rgba, size, size, size * 4);
    for (i = 0; i < size * size; i++) a[i] = rgba[i * 4 + 3];
    free(rgba);
    if (icn == NIC) { free(icc[0].a); memmove(&icc[0], &icc[1], sizeof(IcC) * (NIC - 1)); icn--; }
    e = &icc[icn++]; e->id = id; e->size = size; e->a = a; return a;
}
void s_icon(Surf *s, int id, float cx, float cy, float size, u32 c)
{
    int isz = (int)(size + 0.5f), x0, y0, j, i; unsigned char *m; if (isz < 6) isz = 6;
    m = icon_mask(id, isz); if (!m) return;
    x0 = (int)floorf(cx - isz * 0.5f + 0.5f); y0 = (int)floorf(cy - isz * 0.5f + 0.5f);
    for (j = 0; j < isz; j++) { int yy = y0 + j; if (yy < s->cy0 || yy >= s->cy1) continue; for (i = 0; i < isz; i++) { int xx = x0 + i, a = m[j * isz + i]; if (!a || xx < s->cx0 || xx >= s->cx1) continue; { u32 *p = &s->px[(size_t)yy * s->w + xx]; *p = blend_a(*p, c, a * (int)(c >> 24) / 255); } } }
}

void s_image(Surf *s, const u32 *img, int iw, int ih, float x, float y, float w, float hh)
{
    int px, py, x0 = (int)floorf(x), y0 = (int)floorf(y), x1 = (int)ceilf(x + w), y1 = (int)ceilf(y + hh);
    if (!img || w < 1 || hh < 1) return;
    for (py = y0; py < y1; py++) for (px = x0; px < x1; px++)
    {
        float u = (px + 0.5f - x) * iw / w - 0.5f, v = (py + 0.5f - y) * ih / hh - 0.5f; int ix = (int)floorf(u), iy = (int)floorf(v), k; float fx = u - ix, fy = v - iy, a = 0, r = 0, g = 0, b = 0;
        for (k = 0; k < 4; k++)
        {   int sx = ix + (k & 1), sy = iy + (k >> 1); float wt = ((k & 1) ? fx : 1 - fx) * ((k >> 1) ? fy : 1 - fy); u32 p;
            if (sx < 0) sx = 0; if (sy < 0) sy = 0; if (sx >= iw) sx = iw - 1; if (sy >= ih) sy = ih - 1; p = img[sy * iw + sx];
            { float pa = (p >> 24) * wt; a += pa; r += ((p >> 16) & 255) * pa; g += ((p >> 8) & 255) * pa; b += (p & 255) * pa; } }
        if (a > 0.5f) s_blendpx(s, px, py, ARGB((int)(a + 0.5f), (int)(r / a), (int)(g / a), (int)(b / a)));
    }
}
