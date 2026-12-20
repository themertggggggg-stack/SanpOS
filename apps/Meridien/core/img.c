/* Image decoding (PNG/JPEG/GIF/BMP via stb_image, public domain) and scaled painting. */
#include "mer.h"
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <stdio.h>
#include <strings.h>
#define STB_IMAGE_IMPLEMENTATION
#include "third_party/libwebp/src/webp/decode.h"
#define STBI_NO_THREAD_LOCALS
#define STBI_NO_STDIO
#define STBI_ONLY_PNG
#define STBI_ONLY_JPEG
#define STBI_ONLY_GIF
#define STBI_ONLY_BMP
#define STBI_NO_LINEAR
#define STBI_NO_HDR
#include "third_party/stb_image.h"
#define FREEPX(q) do { if (isweb) WebPFree(q); else stbi_image_free(q); } while (0)

/* ---- .ico (favicons): pick the best entry <= 64px; PNG-in-ICO goes back through img_decode, BMP entries are read here ---- */
static unsigned rd16(const unsigned char *p) { return p[0] | p[1] << 8; }
static unsigned rd32(const unsigned char *p) { return p[0] | p[1] << 8 | p[2] << 16 | (unsigned)p[3] << 24; }
static Img *ico_decode(const unsigned char *d, size_t n)
{
    unsigned cnt = rd16(d + 4), i, best = 0; int bw = -1, bb = 0;
    if (cnt == 0 || n < 6 + 16u * cnt) return NULL;
    for (i = 0; i < cnt; i++)
    {
        const unsigned char *e = d + 6 + 16 * i; int w = e[0] ? e[0] : 256, bpp = (int)rd16(e + 6);
        int score = (w <= 64) ? w : 1000 - w;
        if (score > bw || (score == bw && bpp > bb)) { bw = score; bb = bpp; best = i; }
    }
    {
        const unsigned char *e = d + 6 + 16 * best; unsigned sz = rd32(e + 8), off = rd32(e + 12);
        const unsigned char *b; Img *im; int w, h, bpp, y, x; unsigned hs, pal, stride, mstride; const unsigned char *pix, *mask, *pl;
        if ((size_t)off + sz > n || sz < 16) return NULL;
        b = d + off;
        if (!memcmp(b, "\x89PNG", 4)) { int w2, h2, c2; if (!stbi_info_from_memory(b, (int)sz, &w2, &h2, &c2) || w2 > 512 || h2 > 512) return NULL; { unsigned char *p = stbi_load_from_memory(b, (int)sz, &w2, &h2, &c2, 4); Img *r; int k; if (!p) return NULL; r = (Img *)malloc(sizeof *r); if (!r) { stbi_image_free(p); return NULL; } r->w = r->iw = w2; r->h = r->ih = h2; r->px = (u32 *)malloc((size_t)w2 * h2 * 4); if (!r->px) { free(r); stbi_image_free(p); return NULL; } for (k = 0; k < w2 * h2; k++) r->px[k] = (u32)p[k * 4 + 3] << 24 | (u32)p[k * 4] << 16 | (u32)p[k * 4 + 1] << 8 | p[k * 4 + 2]; stbi_image_free(p); return r; } }
        hs = rd32(b); w = (int)rd32(b + 4); h = (int)rd32(b + 8) / 2; bpp = (int)rd16(b + 14);
        if (hs < 40 || w <= 0 || w > 256 || h <= 0 || h > 256 || rd32(b + 16) != 0) return NULL;
        pal = bpp <= 8 ? (rd32(b + 32) ? rd32(b + 32) : 1u << bpp) : 0;
        pl = b + hs; stride = (((unsigned)w * bpp + 31) / 32) * 4; mstride = (((unsigned)w + 31) / 32) * 4;
        pix = pl + pal * 4; mask = pix + stride * h;
        if ((size_t)(mask + mstride * h - d) > n) return NULL;
        if (bpp != 32 && bpp != 24 && bpp != 8 && bpp != 4 && bpp != 1) return NULL;
        im = (Img *)calloc(1, sizeof *im); if (!im) return NULL;
        im->w = im->iw = w; im->h = im->ih = h; im->px = (u32 *)malloc((size_t)w * h * 4); if (!im->px) { free(im); return NULL; }
        { int anyalpha = 0;
          if (bpp == 32) for (y = 0; y < h && !anyalpha; y++) for (x = 0; x < w; x++) if (pix[(size_t)y * stride + x * 4 + 3]) { anyalpha = 1; break; }
          for (y = 0; y < h; y++) for (x = 0; x < w; x++)
          {
              const unsigned char *r = pix + (size_t)(h - 1 - y) * stride; unsigned B, G, R, A = 255, idx;
              if (bpp == 32) { B = r[x * 4]; G = r[x * 4 + 1]; R = r[x * 4 + 2]; A = anyalpha ? r[x * 4 + 3] : 255; }
              else if (bpp == 24) { B = r[x * 3]; G = r[x * 3 + 1]; R = r[x * 3 + 2]; }
              else { idx = bpp == 8 ? r[x] : bpp == 4 ? ((x & 1) ? r[x / 2] & 15 : r[x / 2] >> 4) : ((r[x / 8] >> (7 - (x & 7))) & 1); if (idx >= pal) idx = 0; B = pl[idx * 4]; G = pl[idx * 4 + 1]; R = pl[idx * 4 + 2]; }
              if (!(bpp == 32 && anyalpha) && ((mask[(size_t)(h - 1 - y) * mstride + x / 8] >> (7 - (x & 7))) & 1)) A = 0;
              im->px[(size_t)y * w + x] = A << 24 | R << 16 | G << 8 | B;
          } }
        return im;
    }
}

int (*img_mem_ok)(size_t bytes);   /* set by the GUI: is that much memory free (with headroom)? decoding is skipped when not */

Img *img_decode(const unsigned char *data, size_t n)
{
    int w, h, ch, f = 1, nw, nh, x, y; unsigned char *p; Img *im;
    if (n > 0x7fffffff) return NULL;
    if (n > 22 && data[0] == 0 && data[1] == 0 && data[2] == 1 && data[3] == 0) return ico_decode(data, n);
    if (looks_like_svg(data, n)) return svg_decode(data, n);
    int isweb = (n > 12 && !memcmp(data, "RIFF", 4) && !memcmp(data + 8, "WEBP", 4));
    if (isweb)
    {
        if (!WebPGetInfo(data, n, &w, &h)) return NULL;
        if (w <= 0 || h <= 0 || (long long)w * h > 6000000LL || (img_mem_ok && !img_mem_ok((size_t)w * h * 8))) return NULL;
        p = WebPDecodeRGBA(data, n, &w, &h);
        if (!p) return NULL;
    }
    else
    {
        if (!stbi_info_from_memory(data, (int)n, &w, &h, &ch)) return NULL;
        if (w <= 0 || h <= 0 || (long long)w * h > 6000000LL || (img_mem_ok && !img_mem_ok((size_t)w * h * 8))) return NULL;          /* too big to decode safely: skip (keeps memory in check) */
        p = stbi_load_from_memory(data, (int)n, &w, &h, &ch, 4);
        if (!p) return NULL;
    }
    while ((w / f > 1400 || h / f > 1400) && f < 16) f++;                          /* shrink big pictures once, by a whole factor: the screen never needs more */
    nw = w / f; nh = h / f; if (nw < 1) nw = 1; if (nh < 1) nh = 1;
    im = (Img *)calloc(1, sizeof *im); if (!im) { FREEPX(p); return NULL; }
    im->w = nw; im->h = nh; im->iw = w; im->ih = h; im->px = (u32 *)malloc((size_t)nw * nh * 4);
    if (!im->px) { free(im); FREEPX(p); return NULL; }
    for (y = 0; y < nh; y++) for (x = 0; x < nw; x++)
    {
        unsigned r = 0, g = 0, b = 0, a = 0, cnt = 0; int dy, dx;
        for (dy = 0; dy < f; dy++) for (dx = 0; dx < f; dx++) { const unsigned char *q = p + ((size_t)(y * f + dy) * w + (size_t)(x * f + dx)) * 4; r += q[0]; g += q[1]; b += q[2]; a += q[3]; cnt++; }
        im->px[(size_t)y * nw + x] = (u32)(a / cnt) << 24 | (u32)(r / cnt) << 16 | (u32)(g / cnt) << 8 | (b / cnt);
    }
    FREEPX(p); return im;
}
void img_free(Img *im) { if (im) { free(im->px); free(im->cpx); if (im->nsvg) svg_free(im->nsvg); free(im); } }

/* srcset="a.jpg 480w, b.jpg 960w" / "a.jpg 1x, b.jpg 2x": pick one good candidate (about 700 px wide, else the largest) */
static int pick_srcset(const char *ss, char *out, size_t max)
{
    const char *p = ss; long best = -1, bestscore = -1; char cand[1024], bestu[1024]; bestu[0] = 0;
    while (*p)
    {
        const char *e; size_t ul = 0, dl; long val = 0; char unit = 0, *q;
        while (*p == ' ' || *p == ',' || *p == '\n' || *p == '\t') p++;
        if (!*p) break;
        while (p[ul] && p[ul] != ' ' && p[ul] != ',' && p[ul] != '\n' && p[ul] != '\t') ul++;
        if (ul >= sizeof cand) ul = sizeof cand - 1;
        memcpy(cand, p, ul); cand[ul] = 0; p += ul;
        /* a URL may itself contain commas (data: or resize params); we only split on whitespace-terminated tokens */
        while (*p == ' ') p++;
        e = p; dl = 0; while (e[dl] && e[dl] != ',' ) dl++;
        if (dl && dl < 24) { char d[32]; memcpy(d, e, dl); d[dl] = 0; val = strtol(d, &q, 10); unit = *q; if (unit == '.') { val = (long)(atof(d) * 100); unit = 'x'; } else if (unit == 'x') val *= 100; p = e + dl; }
        else if (dl) p = e + dl;
        if (unit == 'w') val = val * 1; else if (unit == 'x') val = val * 480 / 100 * 1; else { val = 480; unit = 'x'; }
        { long score = unit == 'x' ? (val < 480 ? 1000 + val : 100000 - val) : (val >= 700 ? 100000 - val : val);   /* density candidates: the smallest one that is at least 1x */ if (best < 0 || score > bestscore) { best = val; bestscore = score; snprintf(bestu, sizeof bestu, "%s", cand); } }
    }
    if (!bestu[0]) return 0;
    snprintf(out, max, "%s", bestu); return 1;
}
static int type_ok(const char *ty) { return !ty || !*ty || strcasestr(ty, "webp") || strcasestr(ty, "jpeg") || strcasestr(ty, "jpg") || strcasestr(ty, "png") || strcasestr(ty, "gif"); }
static unsigned sig_of(const char *t) { unsigned h = 5381; while (*t) h = h * 33 + (unsigned char)*t++; return h ? h : 1; }
static void each(MNode *n, void (*cb)(const char *, MNode *, void *), void *u)
{
    MNode *k;
    if (n->type == 1 && !strcmp(n->tag, "img") && !n->img)
    {
        char buf[1100]; const char *s = node_attr(n, "src"), *ss;
        if (n->parent && n->parent->type == 1 && !strcmp(n->parent->tag, "picture"))
        {
            MNode *sib;
            for (sib = n->parent->first; sib; sib = sib->next)
                if (sib->type == 1 && !strcmp(sib->tag, "source") && type_ok(node_attr(sib, "type")) && (ss = node_attr(sib, "srcset")) && pick_srcset(ss, buf, sizeof buf)) { cb(buf, n, u); s = NULL; break; }
            if (!s && sib) goto kids;
        }
        if ((ss = node_attr(n, "srcset")) && pick_srcset(ss, buf, sizeof buf)) s = buf;     /* srcset wins over src, which is only the fallback */
        else if (!s || !*s || !strncmp(s, "data:image/gif;base64,R0lGODlhAQABA", 35)) s = node_attr(n, "data-src");
        if ((!s || !*s) && (ss = node_attr(n, "data-srcset")) && pick_srcset(ss, buf, sizeof buf)) s = buf;
        if (s && *s) cb(s, n, u);
    }
    else if (n->type == 1 && !strcmp(n->tag, "svg") && !n->img && n->style && !(node_attr(n, "aria-hidden") && 0))
    {
        char *t = svg_inline_text(n, n->style->color);
        if (t) n->svgsig = sig_of(t);
        if (t && strlen(t) < 150000) cb(t, n, u);
        free(t);
        return;                                                                 /* its children are drawing parts, not images */
    }
kids:
    for (k = n->first; k; k = k->next) if (k->type == 1) each(k, cb, u);
}
static int refresh_svgs(MNode *n)
{
    MNode *k; int cnt = 0;
    if (n->type == 1 && !strcmp(n->tag, "svg") && n->style && n->img && n->svgsig)
    {   char *t = svg_inline_text(n, n->style->color);
        if (t && strlen(t) < 150000) { unsigned sg = sig_of(t); if (sg != n->svgsig) { Img *ni = img_decode((const unsigned char *)t, strlen(t)); if (ni) { img_free((Img *)n->img); n->img = ni; n->svgsig = sg; cnt++; } } }
        free(t); return cnt;
    }
    for (k = n->first; k; k = k->next) if (k->type == 1) cnt += refresh_svgs(k);
    return cnt;
}
int doc_refresh_svgs(Doc *d) { return d->root ? refresh_svgs(d->root) : 0; }
void doc_each_image(Doc *d, void (*cb)(const char *, MNode *, void *), void *u) { each(d->root, cb, u); }

/* paint an image scaled into (x,y,w,h), clipped to the buffer; 2x2 box-ish filter when shrinking, nearest when growing */
/* The picture at the size it is drawn at: SVG is drawn again at that size (sharp at any size), shrunk pictures are area-averaged and enlarged ones are smoothed, once, then cached.
   Nearest-neighbour sampling of a 960px icon down to 20px is what made small icons look crunchy. */
static const Img *img_scaled(const Img *im0, int w, int h, Img *tmp)
{
    Img *im = (Img *)im0; size_t cnt = (size_t)w * (size_t)h;
    if (w <= 0 || h <= 0 || cnt > 4000000u) return im0;
    if (im->cpx && im->cw == w && im->ch == h) { tmp->w = w; tmp->h = h; tmp->px = im->cpx; tmp->iw = im->iw; tmp->ih = im->ih; return tmp; }
    if (!im->nsvg && im->w == w && im->h == h) return im0;
    { u32 *out = NULL;
      if (im->nsvg) out = svg_raster(im->nsvg, w, h);
      else
      {   int sw = im->w, sh = im->h, X, Y; out = (u32 *)malloc(cnt * 4); if (!out) return im0;
          for (Y = 0; Y < h; Y++)
          {   float fy0 = (float)Y * sh / h, fy1 = (float)(Y + 1) * sh / h; int y0 = (int)fy0, y1 = (int)(fy1 + 0.999f); if (y1 > sh) y1 = sh; if (y1 <= y0) y1 = y0 + 1;
              for (X = 0; X < w; X++)
              {   float fx0 = (float)X * sw / w, fx1 = (float)(X + 1) * sw / w; int x0 = (int)fx0, x1 = (int)(fx1 + 0.999f), yy, xx; double sa = 0, sr = 0, sg = 0, sb = 0, sum = 0;
                  if (x1 > sw) x1 = sw; if (x1 <= x0) x1 = x0 + 1;
                  if (sw <= w && sh <= h)
                  {   /* enlarging: bilinear between the four nearest pixels */
                      float gx = ((float)X + 0.5f) * sw / w - 0.5f, gy = ((float)Y + 0.5f) * sh / h - 0.5f; int ix = (int)(gx < 0 ? 0 : gx), iy = (int)(gy < 0 ? 0 : gy), jx = ix + 1 < sw ? ix + 1 : ix, jy = iy + 1 < sh ? iy + 1 : iy; float tx = gx < 0 ? 0 : gx - ix, ty = gy < 0 ? 0 : gy - iy;
                      const u32 *p00 = &im->px[(size_t)iy * sw + ix], *p10 = &im->px[(size_t)iy * sw + jx], *p01 = &im->px[(size_t)jy * sw + ix], *p11 = &im->px[(size_t)jy * sw + jx];
                      float wt[4] = { (1 - tx) * (1 - ty), tx * (1 - ty), (1 - tx) * ty, tx * ty }; const u32 *pp[4] = { p00, p10, p01, p11 }; int q;
                      for (q = 0; q < 4; q++) { u32 s = *pp[q]; double a = (s >> 24) * wt[q]; sa += a; sr += ((s >> 16) & 255) * a; sg += ((s >> 8) & 255) * a; sb += (s & 255) * a; }
                      if (sa > 0) out[(size_t)Y * w + X] = (u32)(sa + 0.5) << 24 | (u32)(sr / sa + 0.5) << 16 | (u32)(sg / sa + 0.5) << 8 | (u32)(sb / sa + 0.5); else out[(size_t)Y * w + X] = 0;
                      continue;
                  }
                  for (yy = y0; yy < y1; yy++) for (xx = x0; xx < x1; xx++) { u32 s = im->px[(size_t)yy * sw + xx]; double a = s >> 24; sa += a; sr += ((s >> 16) & 255) * a; sg += ((s >> 8) & 255) * a; sb += (s & 255) * a; sum += 1; }
                  if (sa > 0 && sum > 0) out[(size_t)Y * w + X] = (u32)(sa / sum + 0.5) << 24 | (u32)(sr / sa + 0.5) << 16 | (u32)(sg / sa + 0.5) << 8 | (u32)(sb / sa + 0.5); else out[(size_t)Y * w + X] = 0;
              }
          }
      }
      if (!out) return im0;
      free(im->cpx); im->cpx = out; im->cw = w; im->ch = h; tmp->w = w; tmp->h = h; tmp->px = out; tmp->iw = im->iw; tmp->ih = im->ih; return tmp; }
}
void img_paint_clip(u32 *px, int pw, int ph, int x, int y, int w, int h, const Img *im, int cx, int cy, int cw, int ch)
{
    Img sc_tmp; im = img_scaled(im, w, h, &sc_tmp);
    int i, j; int x0 = cx > x ? cx - x : 0, y0 = cy > y ? cy - y : 0, x1 = x + w, y1 = y + h;
    if (w <= 0 || h <= 0) return;
    if (x1 > cx + cw) x1 = cx + cw; if (y1 > cy + ch) y1 = cy + ch; if (x1 > pw) x1 = pw; if (y1 > ph) y1 = ph;
    if (x0 < 0 - x) x0 = -x; if (y0 < 0 - y) y0 = -y;
    x1 -= x; y1 -= y;
    for (j = y0; j < y1; j++)
    {
        int sy = (int)((long long)j * im->h / h); u32 *dst = px + (size_t)(y + j) * pw + x; const u32 *src = im->px + (size_t)sy * im->w;
        for (i = x0; i < x1; i++)
        {
            u32 s = src[(int)((long long)i * im->w / w)], a = s >> 24;
            if (a == 255) dst[i] = s;
            else if (a) { u32 d = dst[i], ia = 255 - a; dst[i] = 0xFF000000u | ((((s >> 16) & 255) * a + ((d >> 16) & 255) * ia) / 255) << 16 | ((((s >> 8) & 255) * a + ((d >> 8) & 255) * ia) / 255) << 8 | (((s & 255) * a + (d & 255) * ia) / 255); }
        }
    }
}
void img_paint(u32 *px, int pw, int ph, int x, int y, int w, int h, const Img *im) { img_paint_clip(px, pw, ph, x, y, w, h, im, x, y, w, h); }
/* object-fit / object-position: fit 0 fill, 1 contain, 2 cover, 3 none, 4 scale-down; position in percent */
void img_paint_fit(u32 *px, int pw, int ph, int x, int y, int w, int h, const Img *im, int fit, int opx, int opy)
{
    int iw = im->iw > 0 ? im->iw : im->w, ih = im->ih > 0 ? im->ih : im->h, dw, dh;
    if (!fit || iw <= 0 || ih <= 0 || w <= 0 || h <= 0) { img_paint(px, pw, ph, x, y, w, h, im); return; }
    if (fit == 3) { dw = iw; dh = ih; }
    else {
        long long a = (long long)w * ih, b = (long long)h * iw;   /* compare box ratio with image ratio without division */
        int contain = a <= b;                                      /* width limits */
        if (fit == 2) contain = !contain;
        if (contain) { dw = w; dh = (int)((long long)w * ih / iw); } else { dh = h; dw = (int)((long long)h * iw / ih); }
        if (fit == 4 && (dw > iw || dh > ih)) { dw = iw; dh = ih; }
    }
    if (dw < 1) dw = 1; if (dh < 1) dh = 1;
    img_paint_clip(px, pw, ph, x + (int)((long long)(w - dw) * opx / 100), y + (int)((long long)(h - dh) * opy / 100), dw, dh, im, x, y, w, h);
}

/* ---- the page's icon: <link rel="icon" href=...>, preferring plain "icon"/"shortcut icon" over apple-touch-icon ---- */
static int rel_has(const char *rel, const char *tok, int exact)
{
    size_t tl = strlen(tok); const char *p = rel;
    while (*p) { while (*p == ' ') p++; { const char *e = p; while (*e && *e != ' ') e++; if ((size_t)(e - p) == tl && !strncasecmp(p, tok, tl)) return 1; if (!exact && (size_t)(e - p) >= tl && !strncasecmp(e - tl, tok, tl)) return 1; p = e; } }
    return 0;
}
static const char *find_icon(MNode *n, int exact)
{
    MNode *c; const char *r;
    if (n->type == 1 && n->tag && !strcmp(n->tag, "link") && (r = node_attr(n, "rel")) && node_attr(n, "href") && *node_attr(n, "href") && rel_has(r, "icon", exact)) return node_attr(n, "href");
    for (c = n->first; c; c = c->next) { const char *h = find_icon(c, exact); if (h) return h; }
    return NULL;
}
const char *doc_icon_href(const Doc *d) { const char *h = find_icon(d->root, 1); return h ? h : find_icon(d->root, 0); }

/* CSS background-image: size (auto/cover/contain), position in percent, repeat; clipped to the box and the screen */
void img_paint_bg(u32 *px, int pw, int ph, int bx, int by, int bw, int bh, const Img *im, int size, int rep, int posx, int posy)
{
    double iw = im->iw > 0 ? im->iw : im->w, ih = im->ih > 0 ? im->ih : im->h, sc = 1.0, dw, dh, ox, oy; int x0, y0, x1, y1, i, j;
    if (bw <= 0 || bh <= 0 || iw < 1 || ih < 1) return;
    if (size == 1) { double a = bw / iw, b = bh / ih; sc = a > b ? a : b; } else if (size == 2) { double a = bw / iw, b = bh / ih; sc = a < b ? a : b; }
    dw = iw * sc; dh = ih * sc; if (dw < 1 || dh < 1) return;
    ox = (bw - dw) * posx / 100.0; oy = (bh - dh) * posy / 100.0;
    x0 = bx < 0 ? 0 : bx; y0 = by < 0 ? 0 : by; x1 = bx + bw > pw ? pw : bx + bw; y1 = by + bh > ph ? ph : by + bh;
    for (j = y0; j < y1; j++)
    {
        double v = j - by - oy; int sy; const u32 *src; u32 *dst = px + (size_t)j * pw;
        if (rep == 0 || rep == 3) { v = fmod(v, dh); if (v < 0) v += dh; } else if (v < 0 || v >= dh) continue;
        sy = (int)(v * im->h / dh); if (sy >= im->h) sy = im->h - 1; src = im->px + (size_t)sy * im->w;
        for (i = x0; i < x1; i++)
        {
            double u = i - bx - ox; int sx; u32 s, a;
            if (rep == 0 || rep == 2) { u = fmod(u, dw); if (u < 0) u += dw; } else if (u < 0 || u >= dw) continue;
            sx = (int)(u * im->w / dw); if (sx >= im->w) sx = im->w - 1; s = src[sx]; a = s >> 24;
            if (a == 255) dst[i] = s;
            else if (a) { u32 d = dst[i], ia = 255 - a; dst[i] = 0xFF000000u | ((((s >> 16) & 255) * a + ((d >> 16) & 255) * ia) / 255) << 16 | ((((s >> 8) & 255) * a + ((d >> 8) & 255) * ia) / 255) << 8 | (((s & 255) * a + (d & 255) * ia) / 255); }
        }
    }
}
static void each_bg(MNode *n, void (*cb)(const char *, MNode *, void *), void *u)
{
    MNode *k;
    if (n->type == 1 && n->style && n->style->bgurl && !n->bgimg && n->style->display != D_NONE) { char buf[2000]; size_t L = n->style->bgulen; if (L < sizeof buf) { memcpy(buf, n->style->bgurl, L); buf[L] = 0; cb(buf, n, u); } }
    for (k = n->first; k; k = k->next) each_bg(k, cb, u);
}
static void each_mask(MNode *n, void (*cb)(const char *, MNode *, void *), void *u)
{
    MNode *k;
    if (n->type == 1 && n->style && n->style->mkurl && !n->maskimg && n->style->display != D_NONE) { char buf[2000]; size_t L = n->style->mkulen; if (L < sizeof buf) { memcpy(buf, n->style->mkurl, L); buf[L] = 0; cb(buf, n, u); } }
    for (k = n->first; k; k = k->next) each_mask(k, cb, u);
}
void doc_each_maskimage(Doc *d, void (*cb)(const char *, MNode *, void *), void *u) { each_mask(d->root, cb, u); }
/* CSS mask-image: paint `color` through the picture's alpha channel */
void img_paint_mask(u32 *px, int pw, int ph, int bx, int by, int bw, int bh, const Img *im, int size, int rep, int posx, int posy, u32 color)
{
    double iw = im->iw > 0 ? im->iw : im->w, ih = im->ih > 0 ? im->ih : im->h, sc = 1.0, dw, dh, ox, oy; int x0, y0, x1, y1, i, j; unsigned ca = color >> 24;
    if (bw <= 0 || bh <= 0 || iw < 1 || ih < 1 || !ca) return;
    if (size == 1) { double a = bw / iw, b = bh / ih; sc = a > b ? a : b; } else if (size == 2) { double a = bw / iw, b = bh / ih; sc = a < b ? a : b; }
    dw = iw * sc; dh = ih * sc; if (dw < 1 || dh < 1) return;
    ox = (bw - dw) * posx / 100.0; oy = (bh - dh) * posy / 100.0;
    x0 = bx < 0 ? 0 : bx; y0 = by < 0 ? 0 : by; x1 = bx + bw > pw ? pw : bx + bw; y1 = by + bh > ph ? ph : by + bh;
    for (j = y0; j < y1; j++)
    {
        double v = j - by - oy; int sy; const u32 *src; u32 *dst = px + (size_t)j * pw;
        if (rep == 0 || rep == 3) { v = fmod(v, dh); if (v < 0) v += dh; } else if (v < 0 || v >= dh) continue;
        sy = (int)(v * im->h / dh); if (sy >= im->h) sy = im->h - 1; src = im->px + (size_t)sy * im->w;
        for (i = x0; i < x1; i++)
        {
            double u = i - bx - ox; int sx; unsigned a;
            if (rep == 0 || rep == 2) { u = fmod(u, dw); if (u < 0) u += dw; } else if (u < 0 || u >= dw) continue;
            sx = (int)(u * im->w / dw); if (sx >= im->w) sx = im->w - 1; a = (src[sx] >> 24) * ca / 255;
            if (a == 255) dst[i] = color | 0xFF000000u;
            else if (a) { u32 d = dst[i], ia = 255 - a; dst[i] = 0xFF000000u | ((((color >> 16) & 255) * a + ((d >> 16) & 255) * ia) / 255) << 16 | ((((color >> 8) & 255) * a + ((d >> 8) & 255) * ia) / 255) << 8 | (((color & 255) * a + (d & 255) * ia) / 255); }
        }
    }
}
void doc_each_bgimage(Doc *d, void (*cb)(const char *, MNode *, void *), void *u) { each_bg(d->root, cb, u); }
