/* play.c - line layout: word wrapping, alignment, bullets, and incremental re-layout after an edit */
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include "parch.h"

#define PXPT (96.0f / 72.0f)
#define INDENT_W 48.0f
#define BULLET_W 26.0f
float Lay_Em(u32 f, float zoom) { int s = FM_SIZE(f); if (s < 1) s = 11; return s * PXPT * zoom; }
float Lay_TabW(float zoom) { return 48.0f * zoom; }
static int FaceOf(u32 f) { return PF_Face(FM_FAM(f), (f & FM_BOLD) != 0, (f & FM_ITALIC) != 0); }

static float CharAdv(const Doc *d, int i, float x, float zoom)
{
    u32 c = d->c[i], f = d->f[i];
    if (c == '\t') { float tw = Lay_TabW(zoom); return tw - fmodf(x, tw); }
    return PF_Adv(FaceOf(f), Lay_Em(f, zoom), c);
}

void Lay_Init(Lay *L) { memset(L, 0, sizeof *L); L->zoom = 1.0f; L->width = 600; }
void Lay_Free(Lay *L) { free(L->l); memset(L, 0, sizeof *L); }

static void Push(Lay *L, const Line *ln)
{
    if (L->n >= L->cap) { L->cap = L->cap ? L->cap * 2 : 256; L->l = (Line *)realloc(L->l, sizeof(Line) * L->cap); }
    L->l[L->n++] = *ln;
}

/* lays out one paragraph [ps, pe] (pe = its paragraph mark) starting at y; appends its lines to out; returns the y after it */
static int LayPara(Lay *out, const Doc *d, int ps, int pe, int y, float zoom, float width)
{
    u8 pp = d->p[pe]; int al = PP_ALIGN(pp);
    float ind = PP_IND(pp) * INDENT_W * zoom + ((pp & PP_BULLET) ? BULLET_W * zoom : 0), avail = width - ind;
    int i = ps, first = 1;
    if (avail < 24) avail = 24;
    do {
        Line ln; int s = i, e, lb = -1, k; float x = 0, w = 0, wTrim = 0, maxA = 0, maxD = 0, maxG = 0; u32 lastf = 0xFFFFFFFFu;
        while (i < pe) {
            float a = CharAdv(d, i, x, zoom); u32 c = d->c[i];
            if (c != ' ' && x + a > avail && i > s) break;
            x += a; i++;
            if (c == ' ' || c == '\t' || c == '-') lb = i;
        }
        if (i < pe) e = (lb > s) ? lb : i; else e = pe;
        i = e;
        /* measure what really ended up on the line */
        x = 0; wTrim = 0;
        for (k = s; k < e; k++) {
            u32 f = d->f[k], c = d->c[k]; float a = CharAdv(d, k, x, zoom);
            if (f != lastf) { float A, D, H, em = Lay_Em(f, zoom); PF_Metrics(FaceOf(f), em, &A, &D, &H); if (A > maxA) maxA = A; if (D > maxD) maxD = D; if (H - A - D > maxG) maxG = H - A - D; lastf = f; }
            x += a; if (c != ' ') wTrim = x;
        }
        w = wTrim;
        if (s == e) { u32 f = d->f[pe]; float A, D, H; PF_Metrics(FaceOf(f), Lay_Em(f, zoom), &A, &D, &H); maxA = A; maxD = D; maxG = H - A - D; }
        if (maxG < 0) maxG = 0;
        ln.s = s; ln.e = e; ln.y = y; ln.asc = (int)(maxA + maxG * 0.5f + 0.5f);
        ln.h = ln.asc + (int)(maxD + maxG * 0.5f + 0.999f); if (ln.h < 4) ln.h = 4;
        ln.w = w; ln.first = (u8)first; ln.last = (u8)(e >= pe);
        ln.x0 = ind + (al == 1 ? (avail - w) * 0.5f : al == 2 ? (avail - w) : 0.0f); if (ln.x0 < ind) ln.x0 = ind;
        Push(out, &ln);
        y += ln.h; first = 0;
    } while (i < pe);
    return y;
}

void Lay_All(Lay *L, const Doc *d, float zoom, float width)
{
    int ps = 0, y = 0;
    L->n = 0; L->zoom = zoom; L->width = width;
    while (ps <= d->n - 1) {
        int pe = Doc_ParaEnd(d, ps);
        y = LayPara(L, d, ps, pe, y, zoom, width);
        ps = pe + 1;
    }
    L->totalH = y;
}

int Lay_LineOf(const Lay *L, int pos, int upstream)
{
    int lo = 0, hi = L->n - 1, mid;
    if (L->n == 0) return 0;
    while (lo < hi) { mid = (lo + hi + 1) / 2; if (L->l[mid].s <= pos) lo = mid; else hi = mid - 1; }
    if (upstream && lo > 0 && L->l[lo].s == pos && !L->l[lo - 1].last) lo--;
    return lo;
}

void Lay_Edit(Lay *L, const Doc *d, int pos, int ndel, int nins)
{
    int ia, ib, sNew, eMarkOld, eMarkNew, ps, y, yTop, oldBottom, delta = nins - ndel, k, cnt, newCount;
    Lay tmp;
    if (L->n == 0) { Lay_All(L, d, L->zoom, L->width); return; }
    ia = Lay_LineOf(L, pos, 0); while (ia > 0 && !L->l[ia].first) ia--;
    ib = Lay_LineOf(L, pos + ndel, 0); while (ib < L->n - 1 && !L->l[ib].last) ib++;
    if (ib < ia) ib = ia;
    sNew = L->l[ia].s; eMarkOld = L->l[ib].e; eMarkNew = eMarkOld + delta;
    yTop = L->l[ia].y; oldBottom = L->l[ib].y + L->l[ib].h;
    memset(&tmp, 0, sizeof tmp);
    ps = sNew; y = yTop;
    for (;;) {
        int pe = Doc_ParaEnd(d, ps);
        y = LayPara(&tmp, d, ps, pe, y, L->zoom, L->width);
        ps = pe + 1;
        if (pe >= eMarkNew || ps > d->n - 1) break;
    }
    cnt = ib - ia + 1; newCount = tmp.n;
    if (L->n - cnt + newCount > L->cap) { L->cap = (L->n - cnt + newCount) * 2; L->l = (Line *)realloc(L->l, sizeof(Line) * L->cap); }
    memmove(L->l + ia + newCount, L->l + ia + cnt, sizeof(Line) * (L->n - ia - cnt));
    memcpy(L->l + ia, tmp.l, sizeof(Line) * newCount);
    L->n += newCount - cnt;
    for (k = ia + newCount; k < L->n; k++) { L->l[k].s += delta; L->l[k].e += delta; L->l[k].y += y - oldBottom; }
    L->totalH = L->n ? L->l[L->n - 1].y + L->l[L->n - 1].h : 0;
    free(tmp.l);
}

float Lay_X(const Lay *L, const Doc *d, int li, int pos)
{
    const Line *ln; float x = 0; int i;
    if (li < 0 || li >= L->n) return 0;
    ln = &L->l[li];
    if (pos > ln->e) pos = ln->e;
    for (i = ln->s; i < pos; i++) x += CharAdv(d, i, x, L->zoom);
    return ln->x0 + x;
}

int Lay_Hit(const Lay *L, const Doc *d, float x, float y, int *upstream)
{
    int lo = 0, hi, mid, i; const Line *ln; float cx;
    if (upstream) *upstream = 0;
    if (L->n == 0) return 0;
    hi = L->n - 1;
    while (lo < hi) { mid = (lo + hi + 1) / 2; if (L->l[mid].y <= y) lo = mid; else hi = mid - 1; }
    ln = &L->l[lo]; cx = ln->x0;
    {   float xr = 0;
        for (i = ln->s; i < ln->e; i++) {
            float a = CharAdv(d, i, xr, L->zoom);
            if (x < cx + a * 0.5f) return i;
            cx += a; xr += a;
        }
    }
    if (!ln->last && upstream) *upstream = 1;
    return ln->e;
}
