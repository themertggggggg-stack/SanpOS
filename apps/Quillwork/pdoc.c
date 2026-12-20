/* pdoc.c - the document: characters with a format word each, paragraph formats on the paragraph marks */
#include <stdlib.h>
#include <string.h>
#include "parch.h"

void Doc_Init(Doc *d)
{
    memset(d, 0, sizeof *d);
    d->cap = 256;
    d->c = (u32 *)malloc(sizeof(u32) * d->cap); d->f = (u32 *)malloc(sizeof(u32) * d->cap); d->p = (u8 *)malloc(d->cap);
    Doc_Reset(d);
}
void Doc_Free(Doc *d) { free(d->c); free(d->f); free(d->p); d->c = NULL; d->f = NULL; d->p = NULL; d->n = d->cap = 0; }

void Doc_Reset(Doc *d)
{
    d->n = 1; d->c[0] = 10; d->f[0] = FM_DEFAULT; d->p[0] = 0;
    d->ncol = 1; d->col[0] = 0;
}

static int Grow(Doc *d, int need)
{
    if (need <= d->cap) return 1;
    {   int nc = d->cap; u32 *a, *b; u8 *c;
        while (nc < need) nc *= 2;
        a = (u32 *)realloc(d->c, sizeof(u32) * nc); if (!a) return 0; d->c = a;
        b = (u32 *)realloc(d->f, sizeof(u32) * nc); if (!b) return 0; d->f = b;
        c = (u8 *)realloc(d->p, nc); if (!c) return 0; d->p = c;
        d->cap = nc; }
    return 1;
}

int Doc_Splice(Doc *d, int pos, int ndel, const u32 *c, const u32 *f, const u8 *p, int nins)
{
    int tail;
    if (pos < 0) pos = 0;
    if (pos > d->n - 1) pos = d->n - 1;                         /* never before-or-after the end mark: it can not be deleted */
    if (ndel < 0) ndel = 0;
    if (pos + ndel > d->n - 1) ndel = d->n - 1 - pos;
    if (nins < 0) nins = 0;
    if (!Grow(d, d->n - ndel + nins)) return 0;
    tail = d->n - pos - ndel;
    if (ndel != nins) {
        memmove(d->c + pos + nins, d->c + pos + ndel, sizeof(u32) * tail);
        memmove(d->f + pos + nins, d->f + pos + ndel, sizeof(u32) * tail);
        memmove(d->p + pos + nins, d->p + pos + ndel, tail);
    }
    if (nins) {
        memcpy(d->c + pos, c, sizeof(u32) * nins);
        memcpy(d->f + pos, f, sizeof(u32) * nins);
        if (p) memcpy(d->p + pos, p, nins); else memset(d->p + pos, 0, nins);
    }
    d->n += nins - ndel;
    if (d->onSplice) d->onSplice(d->user, pos, ndel, nins);
    return 1;
}

int Doc_Color(Doc *d, u32 rgb)
{
    int i, best = 1; long bd = 1L << 30;
    rgb &= 0xFFFFFF;
    for (i = 1; i < d->ncol; i++) if (d->col[i] == rgb) return i;
    if (d->ncol < 256) { d->col[d->ncol] = rgb; return d->ncol++; }
    for (i = 1; i < d->ncol; i++) {
        int dr = (int)((rgb >> 16) & 255) - (int)((d->col[i] >> 16) & 255), dg = (int)((rgb >> 8) & 255) - (int)((d->col[i] >> 8) & 255), db = (int)(rgb & 255) - (int)(d->col[i] & 255);
        long dd = (long)dr * dr + (long)dg * dg + (long)db * db;
        if (dd < bd) { bd = dd; best = i; }
    }
    return best;
}
u32 Doc_ColorRGB(const Doc *d, int idx) { return idx > 0 && idx < d->ncol ? d->col[idx] : 0; }

int Doc_ParaStart(const Doc *d, int pos)
{
    if (pos > d->n - 1) pos = d->n - 1;
    while (pos > 0 && d->c[pos - 1] != 10) pos--;
    return pos;
}
int Doc_ParaEnd(const Doc *d, int pos)
{
    if (pos < 0) pos = 0;
    while (pos < d->n - 1 && d->c[pos] != 10) pos++;
    return pos;
}
