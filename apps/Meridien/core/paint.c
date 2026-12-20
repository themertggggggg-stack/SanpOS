/* Painter: rasterises the display list into an ARGB buffer, visible region only (binary search skipped: ops are y-ordered mostly, so cull per-op). */
#include "mer.h"
#include <string.h>
#include <stdlib.h>
#include <math.h>
static inline u32 blend(u32 d, u32 s)
{
    u32 a = s >> 24; if (a == 255) return s; if (a == 0) return d;
    { u32 ia = 255 - a, r = (((s >> 16) & 255) * a + ((d >> 16) & 255) * ia) / 255, g = (((s >> 8) & 255) * a + ((d >> 8) & 255) * ia) / 255, b = ((s & 255) * a + (d & 255) * ia) / 255; return 0xFF000000u | r << 16 | g << 8 | b; }
}
static int g_cx0, g_cy0, g_cx1, g_cy1;                 /* current overflow clip (inside the buffer) */
static void fillrect(u32 *px, int pw, int ph, int x, int y, int w, int h, u32 c)
{
    int x1 = x + w, y1 = y + h, i, j; (void)pw; (void)ph;
    if (x < g_cx0) x = g_cx0; if (y < g_cy0) y = g_cy0; if (x1 > g_cx1) x1 = g_cx1; if (y1 > g_cy1) y1 = g_cy1;
    for (j = y; j < y1; j++) { u32 *r = px + (size_t)j * pw; if ((c >> 24) == 255) for (i = x; i < x1; i++) r[i] = c; else for (i = x; i < x1; i++) r[i] = blend(r[i], c); }
}
/* a rect clipped to a rounded box: pixels in the corner outside the quarter circle are skipped, the edge pixels are blended for smooth corners */
/* the corner a pixel falls in: its radius and the pixel's offsets from that corner circle's centre (0 when outside every corner box) */
static int corner_at(const int *rc, int i, int j, int bx, int by, int bw, int bh, int r, int *pdx, int *pdy)
{
    int dx, dy;
    if (!rc)
    {   dy = j < by + r ? by + r - j : (j >= by + bh - r ? j - (by + bh - r) + 1 : 0); dx = i < bx + r ? bx + r - i : (i >= bx + bw - r ? i - (bx + bw - r) + 1 : 0);
        *pdx = dx; *pdy = dy; return r;
    }
    *pdx = *pdy = 0;
    if (rc[0] > 0 && i < bx + rc[0] && j < by + rc[0]) { *pdx = bx + rc[0] - i; *pdy = by + rc[0] - j; return rc[0]; }
    if (rc[1] > 0 && i >= bx + bw - rc[1] && j < by + rc[1]) { *pdx = i - (bx + bw - rc[1]) + 1; *pdy = by + rc[1] - j; return rc[1]; }
    if (rc[2] > 0 && i >= bx + bw - rc[2] && j >= by + bh - rc[2]) { *pdx = i - (bx + bw - rc[2]) + 1; *pdy = j - (by + bh - rc[2]) + 1; return rc[2]; }
    if (rc[3] > 0 && i < bx + rc[3] && j >= by + bh - rc[3]) { *pdx = bx + rc[3] - i; *pdy = j - (by + bh - rc[3]) + 1; return rc[3]; }
    return 0;
}
static void fillround(u32 *px, int pw, int ph, int x, int y, int w, int h, u32 c, int bx, int by, int bw, int bh, int r0, const int *rc, int hx, int hy, int hw, int hh, int hr)
{
    int x1 = x + w, y1 = y + h, i, j; if (x < g_cx0) x = g_cx0; if (y < g_cy0) y = g_cy0; if (x1 > g_cx1) x1 = g_cx1; if (y1 > g_cy1) y1 = g_cy1;
    for (j = y; j < y1; j++)
    {
        u32 *row = px + (size_t)j * pw;
        for (i = x; i < x1; i++)
        {
            int dx, dy, r = corner_at(rc, i, j, bx, by, bw, bh, r0, &dx, &dy);
            u32 col = c;
            if (hw > 0 && i >= hx && i < hx + hw && j >= hy && j < hy + hh)       /* inside the shadow-casting box itself: not shadowed */
            {   int hdx = i < hx + hr ? hx + hr - i : (i >= hx + hw - hr ? i - (hx + hw - hr) + 1 : 0), hdy = j < hy + hr ? hy + hr - j : (j >= hy + hh - hr ? j - (hy + hh - hr) + 1 : 0);
                if (!(hdx && hdy) || (float)(hdx * hdx + hdy * hdy) - (float)(hdx + hdy) + 0.5f <= (float)hr * hr) continue; }
            if (dx && dy)
            {   float d2 = (float)(dx * dx + dy * dy) - (float)(dx + dy) + 0.5f, rr = (float)r * r;       /* distance of the pixel centre from the corner circle centre */
                if (d2 > rr + (float)r) continue;
                if (d2 > rr - (float)r) { u32 a = (u32)((c >> 24) * (rr + (float)r - d2) / (2.0f * r)); col = (c & 0x00FFFFFFu) | (a << 24); }
            }
            row[i] = blend(row[i], col);
        }
    }
}

static int zs(int v, int z);
/* ---- CSS gradients: painted per visible pixel, clipped to the overflow clip and to the (rounded) border box ---- */
typedef struct { u32 *px; int pw, ph, ox, oy, bx, by, bw, bh, r; int rc[4]; int hasrc; } GCtx;
static void grad_put(void *vc, int i, int j, u32 col)
{
    GCtx *c = (GCtx *)vc; int x = c->ox + i, y = c->oy + j; u32 a;
    if (x < g_cx0 || x >= g_cx1 || y < g_cy0 || y >= g_cy1 || (col >> 24) == 0) return;
    if (c->r > 0)
    {   int dx, dy, r = corner_at(c->hasrc ? c->rc : NULL, x, y, c->bx, c->by, c->bw, c->bh, c->r, &dx, &dy);
        if (dx && dy) { float d2 = (float)(dx * dx + dy * dy) - (float)(dx + dy) + 0.5f, rr = (float)r * r; if (d2 > rr + (float)r) return; if (d2 > rr - (float)r) { a = (u32)((col >> 24) * (rr + (float)r - d2) / (2.0f * r)); col = (col & 0x00FFFFFFu) | (a << 24); } }
    }
    c->px[(size_t)y * c->pw + x] = blend(c->px[(size_t)y * c->pw + x], col);
}
static void paint_gradient(u32 *px, int pw, int ph, int ox, int oy, int ow, int oh, const Op *o, int z, int sy)
{
    const char *txt = (o->node && o->node->style) ? o->node->style->grad : NULL; Grad *g; GCtx c; int i0, i1, j0, j1;
    if (!txt || ow <= 0 || oh <= 0) return;
    g = grad_parse(txt, 0); if (!g) return;
    c.px = px; c.pw = pw; c.ph = ph; c.ox = ox; c.oy = oy;
    c.r = o->rad > 0 ? zs(o->rad, z) : 0; c.bx = o->rad > 0 ? zs(o->cx, z) : ox; c.by = o->rad > 0 ? zs(o->cy, z) - sy : oy; c.bw = o->rad > 0 ? zs(o->cw, z) : ow; c.bh = o->rad > 0 ? zs(o->ch, z) : oh;
    i0 = g_cx0 - ox; i1 = g_cx1 - ox; j0 = g_cy0 - oy; j1 = g_cy1 - oy;
    c.hasrc = 0; if (o->rad > 0 && o->hasrc) { int k; c.hasrc = 1; for (k = 0; k < 4; k++) c.rc[k] = zs(o->rc[k], z); }
    grad_paint(g, ow, oh, i0, i1, j0, j1, &c, grad_put); grad_free(g);
}
static void paint_bgop(u32 *px, int pw, int ph, int ox, int oy, int ow, int oh, const Op *o, int z, int sy)
{
    const Style *st = o->node ? o->node->style : NULL; int hasimg = o->node && o->node->bgimg && st;
    if (!st) return;
    if (st->grad && !st->gradtop) paint_gradient(px, pw, ph, ox, oy, ow, oh, o, z, sy);
    if (hasimg) img_paint_bg(px, pw, ph, ox, oy, ow, oh, (const Img *)o->node->bgimg, st->bgsize, st->bgrep, st->bgpx, st->bgpy);
    if (st->grad && st->gradtop) paint_gradient(px, pw, ph, ox, oy, ow, oh, o, z, sy);
}
volatile int mer_pt_active, mer_pt_op, mer_pt_kind, mer_pt_x, mer_pt_y, mer_pt_w, mer_pt_h, mer_pt_iw, mer_pt_ih; volatile unsigned mer_pt_seq;
int mer_zoom = 100;                                   /* page zoom in percent: the layout is done at width/zoom, the painter scales every op */
static int zs(int v, int z) { long long r = (long long)v * z / 100; if (v > 0 && r < 1) r = 1; return (int)r; }

/* ---- text selection (as in Firefox: drag across text, Ctrl+A, Ctrl+C) ---- */
static int sel_locate(const Doc *d, int x, int y, int *op, int *ch)
{
    int i, best = -1, bestd = 1 << 30;
    for (i = 0; i < d->nops; i++)
    {
        const Op *o = &d->ops[i]; int dy, dxx;
        if (o->kind != OP_TEXT || !o->s || o->n <= 0) continue;
        dy = y < o->y ? o->y - y : (y >= o->y + o->h ? y - (o->y + o->h) + 1 : 0);
        dxx = x < o->x ? o->x - x : (x > o->x + o->w ? x - (o->x + o->w) : 0);
        if (dy * 1000 + dxx < bestd) { bestd = dy * 1000 + dxx; best = i; }
    }
    if (best < 0) return 0;
    {   const Op *o = &d->ops[best]; int k = 0, prev = 0;
        while (k < o->n)
        {
            int cl = 1, w2; while (k + cl < o->n && ((unsigned char)o->s[k + cl] & 0xC0) == 0x80) cl++;
            w2 = d->plat->text_width(o->s, k + cl, o->fs, o->bold);
            if (x < o->x + (prev + w2) / 2) break;
            prev = w2; k += cl;
        }
        *op = best; *ch = k;
    }
    return 1;
}
void doc_sel_clear(Doc *d) { d->sel_on = 0; }
void doc_sel_start(Doc *d, int x, int y) { int op, ch; d->sel_on = 0; if (sel_locate(d, x, y, &op, &ch)) { d->sa_op = d->sb_op = op; d->sa_ch = d->sb_ch = ch; } else d->sa_op = -1; }
void doc_sel_extend(Doc *d, int x, int y) { int op, ch; if (d->sa_op < 0) return; if (sel_locate(d, x, y, &op, &ch)) { d->sb_op = op; d->sb_ch = ch; d->sel_on = !(d->sa_op == d->sb_op && d->sa_ch == d->sb_ch); } }
void doc_sel_all(Doc *d)
{
    int i, first = -1, last = -1; for (i = 0; i < d->nops; i++) if (d->ops[i].kind == OP_TEXT && d->ops[i].n > 0) { if (first < 0) first = i; last = i; }
    if (first < 0) return; d->sa_op = first; d->sa_ch = 0; d->sb_op = last; d->sb_ch = d->ops[last].n; d->sel_on = 1;
}
static int sel_range(const Doc *d, int *a, int *ac, int *b, int *bc)
{
    if (!d->sel_on) return 0;
    if (d->sa_op < d->sb_op || (d->sa_op == d->sb_op && d->sa_ch <= d->sb_ch)) { *a = d->sa_op; *ac = d->sa_ch; *b = d->sb_op; *bc = d->sb_ch; } else { *a = d->sb_op; *ac = d->sb_ch; *b = d->sa_op; *bc = d->sa_ch; }
    return 1;
}
char *doc_sel_text(const Doc *d)
{
    int a, ac, b, bc, i; char *out; size_t len = 0, cap = 256; int lasty = -1;
    if (!sel_range(d, &a, &ac, &b, &bc)) return NULL;
    out = (char *)malloc(cap);
    for (i = a; i <= b && i < d->nops; i++)
    {
        const Op *o = &d->ops[i]; int lo = i == a ? ac : 0, hi = i == b ? bc : o->n; size_t need;
        if (o->kind != OP_TEXT || !o->s || hi <= lo) continue;
        need = len + (size_t)(hi - lo) + 3; if (need > cap) { cap = need * 2; out = (char *)realloc(out, cap); }
        if (len) out[len++] = (lasty >= 0 && o->y > lasty + o->h / 2) ? '\n' : ' ';
        memcpy(out + len, o->s + lo, (size_t)(hi - lo)); len += (size_t)(hi - lo); lasty = o->y;
    }
    out[len] = 0; return out;
}
/* a picture turned by deg about its centre: the picture is drawn twice, on black and on white, to recover its colour and alpha, then sampled through the inverse rotation
   (Firefox composites a rotated layer the same way: draw once, transform the result) */
static void paint_rot_img(u32 *px, int pw, int ph, int ox, int oy, int ow, int oh, const Img *im, int fit, int opx, int opy, int deg)
{
    u32 *b = (u32 *)malloc((size_t)ow * oh * 4), *w = (u32 *)malloc((size_t)ow * oh * 4); float rad = deg * 0.0174533f, cs = cosf(rad), sn = sinf(rad), cx = ox + ow / 2.0f, cy = oy + oh / 2.0f;
    int hw, hh, x, y, X0, X1, Y0, Y1; size_t n = (size_t)ow * oh, i;
    if (!b || !w || ow < 1 || oh < 1) { free(b); free(w); return; }
    for (i = 0; i < n; i++) { b[i] = 0xFF000000u; w[i] = 0xFFFFFFFFu; }
    img_paint_fit(b, ow, oh, 0, 0, ow, oh, im, fit, opx, opy); img_paint_fit(w, ow, oh, 0, 0, ow, oh, im, fit, opx, opy);
    hw = (int)(fabsf(ow * cs) + fabsf(oh * sn)) / 2 + 2; hh = (int)(fabsf(ow * sn) + fabsf(oh * cs)) / 2 + 2;
    X0 = (int)cx - hw; X1 = (int)cx + hw; Y0 = (int)cy - hh; Y1 = (int)cy + hh;
    for (y = Y0; y <= Y1; y++)
    {   if (y < 0 || y >= ph) continue;
        for (x = X0; x <= X1; x++)
        {   float dx, dy, u, v; int ux, uy; u32 pb, pw_; int ch, a, rgb[3]; u32 d;
            if (x < 0 || x >= pw) continue;
            dx = x + 0.5f - cx; dy = y + 0.5f - cy; u = dx * cs + dy * sn + ow / 2.0f; v = -dx * sn + dy * cs + oh / 2.0f;
            ux = (int)floorf(u); uy = (int)floorf(v); if (ux < 0 || uy < 0 || ux >= ow || uy >= oh) continue;
            pb = b[(size_t)uy * ow + ux]; pw_ = w[(size_t)uy * ow + ux];
            a = 255 - (int)(((pw_ >> 16) & 255) - ((pb >> 16) & 255)); if (a < 0) a = 0; if (a > 255) a = 255; if (!a) continue;
            for (ch = 0; ch < 3; ch++) { int sh = 16 - ch * 8, cb = (int)((pb >> sh) & 255); rgb[ch] = cb * 255 / a; if (rgb[ch] > 255) rgb[ch] = 255; }
            d = px[(size_t)y * pw + x];
            px[(size_t)y * pw + x] = 0xFF000000u | (u32)((rgb[0] * a + (int)((d >> 16) & 255) * (255 - a)) / 255) << 16 | (u32)((rgb[1] * a + (int)((d >> 8) & 255) * (255 - a)) / 255) << 8 | (u32)((rgb[2] * a + (int)(d & 255) * (255 - a)) / 255);
        }
    }
    free(b); free(w);
}
void doc_paint(const Doc *d, u32 *px, int pw, int ph, int sy)
{
    int i, z = mer_zoom < 25 ? 25 : mer_zoom > 500 ? 500 : mer_zoom, ncl = 0, stk[16][4]; mer_pt_active = 1; mer_pt_seq++; g_cx0 = 0; g_cy0 = 0; g_cx1 = pw; g_cy1 = ph; fillrect(px, pw, ph, 0, 0, pw, ph, d->canvas);
    int zp, zany = 0, zk[96], nzk = 0; for (i = 0; i < d->nops; i++) if (d->ops[i].z) { zany = 1; break; }
    if (zany)
    {   int a2, b2; zk[nzk++] = 0;
        for (i = 0; i < d->nops; i++) { int k = d->ops[i].z, f = 0; for (a2 = 0; a2 < nzk; a2++) if (zk[a2] == k) { f = 1; break; } if (!f && nzk < 96) zk[nzk++] = k; }
        for (a2 = 1; a2 < nzk; a2++) { int t = zk[a2]; for (b2 = a2 - 1; b2 >= 0 && zk[b2] > t; b2--) zk[b2 + 1] = zk[b2]; zk[b2 + 1] = t; }
    }
    for (zp = 0; zp < (zany ? nzk : 1); zp++)
    { ncl = 0; g_cx0 = 0; g_cy0 = 0; g_cx1 = pw; g_cy1 = ph;
    for (i = 0; i < d->nops; i++)
    {
        const Op *o = &d->ops[i]; if (zany && o->z != zk[zp]) continue; int ox = zs(o->x, z), oy = zs(o->y, z) - (o->fixed ? 0 : sy) + (o->sticky ? zs(mer_sticky_shift(o->stkt, o->stky, o->stkb, o->stkh, sy * 100 / z), z) : 0), ow = zs(o->w, z), oh = zs(o->h, z);
        if (o->kind == OP_CLIP) { if (ncl < 16) { stk[ncl][0] = g_cx0; stk[ncl][1] = g_cy0; stk[ncl][2] = g_cx1; stk[ncl][3] = g_cy1; ncl++; } if (ox > g_cx0) g_cx0 = ox; if (oy > g_cy0) g_cy0 = oy; if (ox + ow < g_cx1) g_cx1 = ox + ow; if (oy + oh < g_cy1) g_cy1 = oy + oh; if (g_cx1 < g_cx0) g_cx1 = g_cx0; if (g_cy1 < g_cy0) g_cy1 = g_cy0; continue; }
        if (o->kind == OP_BOX) continue;
        if (o->kind == OP_CLIPEND) { if (ncl > 0) { ncl--; g_cx0 = stk[ncl][0]; g_cy0 = stk[ncl][1]; g_cx1 = stk[ncl][2]; g_cy1 = stk[ncl][3]; } continue; }
        if (oy > ph || oy + oh < 0) continue;
        if (ncl > 0 && (o->kind == OP_TEXT || o->kind == OP_IMG || o->kind == OP_BGIMG))
        {   /* a clipped text/image: draw it, then put back whatever the clip should have hidden */
            int bx0 = ox < 0 ? 0 : ox, by0 = oy < 0 ? 0 : oy, bx1 = ox + ow > pw ? pw : ox + ow, by1 = oy + oh > ph ? ph : oy + oh;
            if (bx1 <= g_cx0 || bx0 >= g_cx1 || by1 <= g_cy0 || by0 >= g_cy1) continue;
            if (bx0 < g_cx0 || bx1 > g_cx1 || by0 < g_cy0 || by1 > g_cy1)
            {
                int bw2 = bx1 - bx0, bh2 = by1 - by0, yy; u32 *sv = (bw2 > 0 && bh2 > 0) ? (u32 *)malloc((size_t)bw2 * bh2 * 4) : NULL;
                if (sv)
                {
                    for (yy = 0; yy < bh2; yy++) memcpy(sv + (size_t)yy * bw2, px + (size_t)(by0 + yy) * pw + bx0, (size_t)bw2 * 4);
                    if (o->kind == OP_TEXT) { int fs = zs(o->fs, z); if (fs < 5) fs = 5; d->plat->draw_text(px, pw, ph, ox, oy, o->s, o->n, fs, o->bold, o->color); if (o->underline) fillrect(px, pw, ph, ox, oy + oh - 1, ow, 1, o->color); }
                    else if (o->kind == OP_IMG && o->node && o->node->img) img_paint_fit(px, pw, ph, ox, oy, ow, oh, (const Img *)o->node->img, o->node->style ? o->node->style->ofit : 0, o->node->style ? o->node->style->opx : 50, o->node->style ? o->node->style->opy : 50);
                    else if (o->kind == OP_BGIMG) paint_bgop(px, pw, ph, ox, oy, ow, oh, o, z, sy);
                    for (yy = 0; yy < bh2; yy++)
                    {   int xx, y2 = by0 + yy; u32 *src = sv + (size_t)yy * bw2, *dst = px + (size_t)y2 * pw;
                        for (xx = 0; xx < bw2; xx++) { int x2 = bx0 + xx; if (x2 < g_cx0 || x2 >= g_cx1 || y2 < g_cy0 || y2 >= g_cy1) dst[x2] = src[xx]; }
                    }
                    free(sv); continue;
                }
            }
        }
        if ((o->kind == OP_BGIMG || o->kind == OP_IMG) && o->opq)
        {   /* a faded picture or gradient: paint it, then mix the result back towards what was there before */
            int bx0 = ox < 0 ? 0 : ox, by0 = oy < 0 ? 0 : oy, bx1 = ox + ow > pw ? pw : ox + ow, by1 = oy + oh > ph ? ph : oy + oh, bw2 = bx1 - bx0, bh2 = by1 - by0, yy, al = 255 - o->opq;
            u32 *sv; if (al <= 0 || bw2 <= 0 || bh2 <= 0) continue;
            sv = (u32 *)malloc((size_t)bw2 * bh2 * 4); if (!sv) continue;
            for (yy = 0; yy < bh2; yy++) memcpy(sv + (size_t)yy * bw2, px + (size_t)(by0 + yy) * pw + bx0, (size_t)bw2 * 4);
            if (o->kind == OP_BGIMG) paint_bgop(px, pw, ph, ox, oy, ow, oh, o, z, sy); else if (o->node && o->node->img) img_paint_fit(px, pw, ph, ox, oy, ow, oh, (const Img *)o->node->img, o->node->style ? o->node->style->ofit : 0, o->node->style ? o->node->style->opx : 50, o->node->style ? o->node->style->opy : 50);
            for (yy = 0; yy < bh2; yy++) { u32 *dst = px + (size_t)(by0 + yy) * pw + bx0, *src = sv + (size_t)yy * bw2; int xx; for (xx = 0; xx < bw2; xx++) { u32 a = dst[xx], b = src[xx], r = 0; int k; for (k = 0; k < 4; k++) { unsigned ca = (a >> (k * 8)) & 255, cb = (b >> (k * 8)) & 255; r |= (u32)((ca * (unsigned)al + cb * (unsigned)(255 - al)) / 255) << (k * 8); } dst[xx] = r; } }
            free(sv); continue;
        }
        mer_pt_op = i; mer_pt_kind = o->kind; mer_pt_x = ox; mer_pt_y = oy; mer_pt_w = ow; mer_pt_h = oh; mer_pt_seq++;
        mer_pt_iw = (o->kind == OP_IMG && o->node && o->node->img) ? ((const Img *)o->node->img)->w : 0; mer_pt_ih = (o->kind == OP_IMG && o->node && o->node->img) ? ((const Img *)o->node->img)->h : 0;
        if (o->kind == OP_RECT && (o->rad > 0 || o->hole)) { int rcs[4]; if (o->hasrc) { int k; for (k = 0; k < 4; k++) rcs[k] = zs(o->rc[k], z); } fillround(px, pw, ph, ox, oy, ow, oh, o->color, o->rad > 0 ? zs(o->cx, z) : ox, o->rad > 0 ? zs(o->cy, z) - sy : oy, o->rad > 0 ? zs(o->cw, z) : ow, o->rad > 0 ? zs(o->ch, z) : oh, o->rad > 0 ? zs(o->rad, z) : 0, (o->rad > 0 && o->hasrc) ? rcs : NULL, o->hole ? zs(o->hx, z) : 0, zs(o->hy, z) - sy, o->hole ? zs(o->hw, z) : 0, zs(o->hh, z), zs(o->hrad, z)); }
        else if (o->kind == OP_RECT && o->node && o->node->style && o->node->style->mkurl && o->color == o->node->style->bg)
        {   const Style *ms = o->node->style; if (o->node->maskimg) img_paint_mask(px, pw, ph, ox, oy, ow, oh, (const Img *)o->node->maskimg, ms->mksize, ms->mkrep, ms->mkpx, ms->mkpy, o->color); }   /* masked: nothing until the picture is there */
        else if (o->kind == OP_RECT) fillrect(px, pw, ph, ox, oy, ow, oh, o->color);
        else if (o->kind == OP_BGIMG) paint_bgop(px, pw, ph, ox, oy, ow, oh, o, z, sy);
        else if (o->kind == OP_IMG && o->rot && o->node && o->node->img) paint_rot_img(px, pw, ph, ox, oy, ow, oh, (const Img *)o->node->img, o->node->style ? o->node->style->ofit : 0, o->node->style ? o->node->style->opx : 50, o->node->style ? o->node->style->opy : 50, o->rot);
        else if (o->kind == OP_IMG && o->node && o->node->img) img_paint_fit(px, pw, ph, ox, oy, ow, oh, (const Img *)o->node->img, o->node->style ? o->node->style->ofit : 0, o->node->style ? o->node->style->opx : 50, o->node->style ? o->node->style->opy : 50);
        else if (o->kind == OP_IMG) { fillrect(px, pw, ph, ox, oy, ow, oh, o->color); fillrect(px, pw, ph, ox, oy, ow, 1, 0xFFBBBBBB); fillrect(px, pw, ph, ox, oy + oh - 1, ow, 1, 0xFFBBBBBB); fillrect(px, pw, ph, ox, oy, 1, oh, 0xFFBBBBBB); fillrect(px, pw, ph, ox + ow - 1, oy, 1, oh, 0xFFBBBBBB); }
        else if (o->kind == OP_TEXT)
        {
            int fs = zs(o->fs, z); if (fs < 5) fs = 5;
            {   int sa, sac, sb, sbc; if (sel_range(d, &sa, &sac, &sb, &sbc) && i >= sa && i <= sb)
                {   int lo = i == sa ? sac : 0, hi = i == sb ? sbc : o->n, x0 = lo > 0 ? d->plat->text_width(o->s, lo, fs, o->bold) : 0, x1 = hi >= o->n ? ow : d->plat->text_width(o->s, hi, fs, o->bold);
                    if (hi > lo) fillrect(px, pw, ph, ox + x0, oy, x1 - x0, oh, 0xAA3B7BD8); } }
            if (o->ls) { int k = 0, cx2 = ox; while (k < o->n) { int cl = 1; while (k + cl < o->n && ((unsigned char)o->s[k + cl] & 0xC0) == 0x80) cl++; d->plat->draw_text(px, pw, ph, cx2, oy, o->s + k, cl, fs, o->bold, o->color); cx2 += d->plat->text_width(o->s + k, cl, fs, o->bold) + zs(o->ls, z) / 16; k += cl; } }
            else d->plat->draw_text(px, pw, ph, ox, oy, o->s, o->n, fs, o->bold, o->color);
            if (o->underline)
            {   u32 uc = o->ulk ? o->ulc : o->color; int ux;
                if (o->ulk == 2) for (ux = 0; ux < ow; ux++) fillrect(px, pw, ph, ox + ux, oy + oh - 2 + (((ux / 2) & 1) ? 1 : 0), 1, 1, uc);        /* wavy */
                else if (o->ulk == 3) for (ux = 0; ux < ow; ux += 3) fillrect(px, pw, ph, ox + ux, oy + oh - 1, 2, 1, uc);       /* dotted/dashed */
                else fillrect(px, pw, ph, ox, oy + oh - 1, ow, 1, uc);
            }
            if (o->strike) fillrect(px, pw, ph, ox, oy + oh / 2, ow, 1, o->color);
        }
    }
    }
    mer_pt_active = 0; mer_pt_seq++;
}

/* ---- find in page: every case-insensitive occurrence of needle in the text runs (ASCII folding; UTF-8 bytes compare exactly) ---- */
int doc_find_all(const Doc *d, const char *needle, int *xs, int *ys, int *ws, int *hs, int max)
{
    int i, found = 0; size_t nl = needle ? strlen(needle) : 0;
    if (!nl || !d) return 0;
    for (i = 0; i < d->nops; i++)
    {
        const Op *o = &d->ops[i]; int k;
        if (o->kind != OP_TEXT || !o->s || o->n < (int)nl) continue;
        for (k = 0; k + (int)nl <= o->n; k++)
        {
            size_t q; for (q = 0; q < nl; q++) { unsigned char a = (unsigned char)o->s[k + q], b = (unsigned char)needle[q]; if (a >= 'A' && a <= 'Z') a += 32; if (b >= 'A' && b <= 'Z') b += 32; if (a != b) break; }
            if (q == nl)
            {
                if (found < max) { int x0 = d->plat->text_width(o->s, k, o->fs, o->bold), w0 = d->plat->text_width(o->s + k, (int)nl, o->fs, o->bold); xs[found] = o->x + x0; ys[found] = o->y; ws[found] = w0; hs[found] = o->h; }
                found++; k += (int)nl - 1;
            }
        }
    }
    return found;
}
