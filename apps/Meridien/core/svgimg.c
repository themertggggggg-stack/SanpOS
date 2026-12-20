/* SVG -> bitmap through nanosvg (zlib licence). Handles shapes, paths, gradients, transforms; no text and no CSS classes. */
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include <math.h>
#define NANOSVG_IMPLEMENTATION
#include "third_party/nanosvg.h"
#define NANOSVGRAST_IMPLEMENTATION
#include "third_party/nanosvgrast.h"
#include "mer.h"

int looks_like_svg(const unsigned char *d, size_t n)
{
    size_t i = 0, lim = n < 600 ? n : 600; 
    while (i < lim && (d[i] == ' ' || d[i] == '\n' || d[i] == '\r' || d[i] == '\t' || d[i] == 0xEF || d[i] == 0xBB || d[i] == 0xBF)) i++;
    if (i >= lim || d[i] != '<') return 0;
    { size_t k; for (k = i; k + 4 <= lim; k++) if (!memcmp(d + k, "<svg", 4)) return 1; }
    return 0;
}
Img *svg_decode(const unsigned char *d, size_t n)
{
    char *txt = (char *)malloc(n + 1); NSVGimage *im; NSVGrasterizer *rs; Img *out = NULL; float sc, tw, th; int w, h;
    if (!txt) return NULL; memcpy(txt, d, n); txt[n] = 0;
    im = nsvgParse(txt, "px", 96.0f); free(txt);
    if (!im) return NULL;
    tw = im->width; th = im->height;
    if (tw < 1 || th < 1 || tw > 20000 || th > 20000) { nsvgDelete(im); return NULL; }
    sc = 320.0f / (tw > th ? tw : th);                            /* icons and logos are drawn big enough to look sharp when the page scales them */
    if (sc < 1.0f && (tw > th ? tw : th) <= 1400.0f) sc = 1.0f;
    if (sc < 1.0f) sc = 1400.0f / (tw > th ? tw : th);
    if (sc > 8.0f) sc = 8.0f;
    w = (int)(tw * sc + 0.5f); h = (int)(th * sc + 0.5f); if (w < 1) w = 1; if (h < 1) h = 1;
    if ((long long)w * h > 4000000LL || (img_mem_ok && !img_mem_ok((size_t)w * h * 8))) { nsvgDelete(im); return NULL; }
    rs = nsvgCreateRasterizer();
    if (rs)
    {
        unsigned char *rgba = (unsigned char *)malloc((size_t)w * h * 4);
        if (rgba)
        {
            size_t i; nsvgRasterize(rs, im, 0, 0, sc, rgba, w, h, w * 4);
            out = (Img *)calloc(1, sizeof *out);
            if (out) { out->w = w; out->h = h; out->px = (u32 *)malloc((size_t)w * h * 4);
                if (!out->px) { free(out); out = NULL; } else { out->iw = (int)(tw + 0.5f); out->ih = (int)(th + 0.5f); if (out->iw < 1) out->iw = 1; if (out->ih < 1) out->ih = 1; } if (out) for (i = 0; i < (size_t)w * h; i++) { const unsigned char *q = rgba + i * 4; out->px[i] = (u32)q[3] << 24 | (u32)q[0] << 16 | (u32)q[1] << 8 | q[2]; } }
            free(rgba);
        }
        nsvgDeleteRasterizer(rs);
    }
    if (out) out->nsvg = im; else nsvgDelete(im);
    return out;
}
void svg_free(void *p) { if (p) nsvgDelete((NSVGimage *)p); }
u32 *svg_raster(void *p, int w, int h)
{
    NSVGimage *im = (NSVGimage *)p; NSVGrasterizer *rs; unsigned char *rgba; u32 *o; float sx, sy, sc, tx, ty; size_t i;
    if (!im || w < 1 || h < 1) return NULL;
    sx = (float)w / im->width; sy = (float)h / im->height; sc = sx < sy ? sx : sy; tx = ((float)w - im->width * sc) / 2; ty = ((float)h - im->height * sc) / 2;
    rs = nsvgCreateRasterizer(); if (!rs) return NULL; rgba = (unsigned char *)calloc((size_t)w * h, 4); o = (u32 *)malloc((size_t)w * h * 4);
    if (!rgba || !o) { free(rgba); free(o); nsvgDeleteRasterizer(rs); return NULL; }
    nsvgRasterize(rs, im, tx, ty, sc, rgba, w, h, w * 4);
    for (i = 0; i < (size_t)w * h; i++) { const unsigned char *q = rgba + i * 4; o[i] = (u32)q[3] << 24 | (u32)q[0] << 16 | (u32)q[1] << 8 | q[2]; }
    free(rgba); nsvgDeleteRasterizer(rs); return o;
}

/* inline <svg> in a page: serialise it, put back the capital letters the HTML parser removed, and give currentColor the text colour */
static void repl(char *s, const char *from, const char *to)
{
    size_t fl = strlen(from), tl = strlen(to); char *p = s;
    while ((p = strstr(p, from)) != NULL) { memcpy(p, to, tl); p += fl; }       /* same length only */
}
typedef struct { char *b; size_t l, c; } SB;
static void sb_put(SB *o, const char *t, size_t n) { if (o->l + n + 1 > o->c) { o->c = (o->l + n + 1) * 2 + 256; o->b = (char *)realloc(o->b, o->c); } memcpy(o->b + o->l, t, n); o->l += n; o->b[o->l] = 0; }
static void sb_s(SB *o, const char *t) { sb_put(o, t, strlen(t)); }
/* the HTML parser lower-cases SVG names; nanosvg wants them back in camelCase */
static const char *svg_fix(const char *n)
{
    static const char *T[] = { "lineargradient", "linearGradient", "radialgradient", "radialGradient", "clippath", "clipPath", "textpath", "textPath", "viewbox", "viewBox", "gradientunits", "gradientUnits",
        "gradienttransform", "gradientTransform", "preserveaspectratio", "preserveAspectRatio", "spreadmethod", "spreadMethod", "patternunits", "patternUnits", "patterntransform", "patternTransform",
        "clippathunits", "clipPathUnits", "maskunits", "maskUnits", "maskcontentunits", "maskContentUnits", "stddeviation", "stdDeviation", NULL };
    int i; for (i = 0; T[i]; i += 2) if (!strcmp(n, T[i])) return T[i + 1];
    return n;
}
static void svg_esc(SB *o, const char *v) { for (; *v; v++) { if (*v == '"') sb_s(o, "&quot;"); else if (*v == '&') sb_s(o, "&amp;"); else if (*v == '<') sb_s(o, "&lt;"); else sb_put(o, v, 1); } }
static void svg_paint(SB *o, const char *attr, int kind, u32 col, u32 cur)
{
    char t[64];
    if (kind == 2) snprintf(t, sizeof t, " %s=\"none\"", attr);
    else if (kind == 1 || kind == 4) { u32 c = kind == 4 ? cur : col; snprintf(t, sizeof t, " %s=\"#%06X\"", attr, (unsigned)(c & 0xFFFFFF)); if ((c >> 24) != 255 && kind == 1) { sb_s(o, t); snprintf(t, sizeof t, " %s-opacity=\"%.3f\"", attr, (c >> 24) / 255.0); } }
    else return;
    sb_s(o, t);
}
/* serialise one element; the cascade's own fill/stroke/width/display (class rules, <style>, var(), inheritance of currentColor) are written as attributes so nanosvg sees them */
static void svg_ser(const MNode *n, SB *o, u32 cur)
{
    const MNode *k; const Attr *a; const Style *st = n->style;
    if (n->type == 3) { const MNode *p = n->parent; if (p && p->tag && (!strcmp(p->tag, "style") || !strcmp(p->tag, "script"))) return; { size_t i; for (i = 0; i < (size_t)n->tlen; i++) { char ch = n->text[i]; if (ch == '<') sb_s(o, "&lt;"); else if (ch == '&') sb_s(o, "&amp;"); else sb_put(o, &ch, 1); } } return; }
    if (n->pseudo || !n->tag) return;
    if (!strcmp(n->tag, "style") || !strcmp(n->tag, "script")) return;
    sb_s(o, "<"); sb_s(o, svg_fix(n->tag));
    for (a = n->attrs; a; a = a->next)
    {   if (!strcmp(a->name, "style") || !strcmp(a->name, "class")) continue;
        sb_s(o, " "); sb_s(o, svg_fix(a->name)); sb_s(o, "=\"");
        if (a->value && strstr(a->value, "currentcolor")) { char *t = strdup(a->value), *p = t; char hex[8]; snprintf(hex, sizeof hex, "#%06X", (unsigned)(cur & 0xFFFFFF)); while ((p = strstr(p, "currentcolor")) != NULL) { memcpy(p, hex, 7); memset(p + 7, ' ', 5); p += 12; } svg_esc(o, t); free(t); }
        else if (a->value && strstr(a->value, "currentColor")) { char *t = strdup(a->value), *p = t; char hex[8]; snprintf(hex, sizeof hex, "#%06X", (unsigned)(cur & 0xFFFFFF)); while ((p = strstr(p, "currentColor")) != NULL) { memcpy(p, hex, 7); memset(p + 7, ' ', 5); p += 12; } svg_esc(o, t); free(t); }
        else svg_esc(o, a->value ? a->value : "");
        sb_s(o, "\"");
    }
    if (st)
    {   u32 cc = st->color;
        if (!strcmp(n->tag, "svg") && st->svgfk == 0 && !(st->svgown & 1) && !node_attr((MNode *)n, "fill")) { /* nothing set anywhere: leave nanosvg's black default */ }
        if (st->svgown & 1) svg_paint(o, "fill", st->svgfk, st->svgfill, cc);
        if (st->svgown & 2) svg_paint(o, "stroke", st->svgsk, st->svgstroke, cc);
        if (st->svgown & 4) { char t[40]; snprintf(t, sizeof t, " stroke-width=\"%g\"", st->svgsw); sb_s(o, t); }
        if (st->display == D_NONE && strcmp(n->tag, "svg")) sb_s(o, " display=\"none\"");
        else if (!strcmp(n->tag, "svg") && st->svgfk != 0 && !(st->svgown & 1) && !node_attr((MNode *)n, "fill")) svg_paint(o, "fill", st->svgfk, st->svgfill, cc);
    }
    sb_s(o, ">");
    for (k = n->first; k; k = k->next) svg_ser(k, o, k->style ? k->style->color : cur);
    sb_s(o, "</"); sb_s(o, svg_fix(n->tag)); sb_s(o, ">");
}
char *svg_inline_text(const MNode *n, unsigned color)
{
    SB o; memset(&o, 0, sizeof o); sb_s(&o, "");
    svg_ser(n, &o, color);
    return o.b;
}
