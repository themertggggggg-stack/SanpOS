/* Layout: block + inline formatting (lines, wrapping, alignment, lists, simple tables) -> flat display list. */
#include "mer.h"
#include <stdlib.h>
#include <stdio.h>
#include <ctype.h>

typedef struct Atom { u8 kind; const char *s; int n; const Style *st; const MNode *node; const char *href; int w, h, spacebefore, x, y; u8 ph; } Atom;
/* kind: 0 word, 2 br, 3 image box, 4 control box */
typedef struct PQ { MNode *n; int sx, sy, done; } PQ;
typedef struct Ctx { Doc *d; const Plat *p; int depth; int forcew; int forceh; int parh; int availw; int nfl; int fl[16][5]; PQ pq[96]; int pqn; } Ctx;   /* fl: side(1 left,2 right), x0, x1, y0, y1 */
static int mc(Ctx *c, MNode *e, int depth);
static int tbl_metrics(Ctx *c, MNode *e, int *mn, int *mx);
/* counter styles (Firefox layout/style/res/counterstyles.css): alphabetic, roman, greek, zero-padded decimal */
static void list_marker(int type, int n, char *o, size_t cap)
{
    char t[40]; size_t k = 0;
    if (n < 1) n = 1;
    if (type == 9) { snprintf(o, cap, "%02d.", n); return; }
    if (type == 7 || type == 8)
    {
        static const int V[] = { 1000, 900, 500, 400, 100, 90, 50, 40, 10, 9, 5, 4, 1 }; static const char *R[] = { "m", "cm", "d", "cd", "c", "xc", "l", "xl", "x", "ix", "v", "iv", "i" }; int i;
        if (n > 3999) { snprintf(o, cap, "%d.", n); return; }
        for (i = 0; i < 13; i++) while (n >= V[i] && k < sizeof t - 4) { const char *r = R[i]; while (*r) t[k++] = type == 8 ? (char)toupper((unsigned char)*r++) : *r++; n -= V[i]; }
        t[k++] = '.'; t[k] = 0; snprintf(o, cap, "%s", t); return;
    }
    if (type == 10) { static const char *G[] = { "\xCE\xB1", "\xCE\xB2", "\xCE\xB3", "\xCE\xB4", "\xCE\xB5", "\xCE\xB6", "\xCE\xB7", "\xCE\xB8", "\xCE\xB9", "\xCE\xBA", "\xCE\xBB", "\xCE\xBC", "\xCE\xBD", "\xCE\xBE", "\xCE\xBF", "\xCF\x80", "\xCF\x81", "\xCF\x83", "\xCF\x84", "\xCF\x85", "\xCF\x86", "\xCF\x87", "\xCF\x88", "\xCF\x89" }; snprintf(o, cap, "%s.", G[(n - 1) % 24]); return; }
    {   int base = type == 6 ? 'A' : 'a'; char r[12]; int q = 0;          /* a..z, aa..az, ... bijective base 26 */
        while (n > 0 && q < 10) { n--; r[q++] = (char)(base + n % 26); n /= 26; }
        while (q > 0 && k < sizeof t - 3) t[k++] = r[--q];
        t[k++] = '.'; t[k] = 0; snprintf(o, cap, "%s", t);
    }
}
static int block(Ctx *c, MNode *e, int x, int y, int availw, int *pend);
static void set_rc(Op *o, const Style *s, int W, int H);
static void xform_ops(Ctx *c, const Style *s, int op0, int lk0, int bx, int by, int bw, int bh);

static void add_op(Doc *d, Op o)
{
    o.z = d->curz;
    if (d->nops >= 300000) return;                                       /* a page that wants more than this would eat the machine */
    if (d->nops == d->capops) { d->capops = d->capops ? d->capops * 2 : 1024; d->ops = (Op *)realloc(d->ops, (size_t)d->capops * sizeof(Op)); }
    d->ops[d->nops++] = o;
}
static void add_link(Doc *d, int x, int y, int w, int h, const char *href)
{
    if (d->nlinks == d->caplinks) { d->caplinks = d->caplinks ? d->caplinks * 2 : 64; d->links = (Link *)realloc(d->links, (size_t)d->caplinks * sizeof(Link)); }
    d->links[d->nlinks].x = x; d->links[d->nlinks].y = y; d->links[d->nlinks].w = w; d->links[d->nlinks].h = h; d->links[d->nlinks].href = href; d->nlinks++;
}
static void rect(Doc *d, int x, int y, int w, int h, u32 c) { Op o; if (w <= 0 || h <= 0 || (c >> 24) == 0) return; memset(&o, 0, sizeof o); o.kind = OP_RECT; o.x = x; o.y = y; o.w = w; o.h = h; o.color = c; add_op(d, o); }

static void rrect(Doc *d, int x, int y, int w, int h, int r, u32 col)
{   /* rounded rectangle from rects (r = 0..4) */
    int i; if (w <= 0 || h <= 0) return; if (r * 2 > h) r = h / 2; if (r * 2 > w) r = w / 2;
    if (r <= 0) { rect(d, x, y, w, h, col); return; }
    for (i = 0; i < r; i++) { int in = r - i - (i == r - 1 ? 0 : 0); in = (r - i) > 1 ? (r - i) - (r > 2 && i == r - 1 ? 0 : 0) : 1; in = r - i; if (r >= 3 && i == r - 1) in = 1; rect(d, x + in, y + i, w - 2 * in, 1, col); rect(d, x + in, y + h - 1 - i, w - 2 * in, 1, col); }
    rect(d, x, y + r, w, h - 2 * r, col);
}
/* adjoining margins collapse to the largest positive plus the most negative (CSS 2.1 8.3.1) */
static int mcol(int a, int b) { if (a >= 0 && b >= 0) return a > b ? a : b; if (a < 0 && b < 0) return a < b ? a : b; return a + b; }
static int is_block_style(const Style *s) { if (s->ib == 2) return 0; return s->display == D_BLOCK || s->display == D_FLEX || s->display == D_GRID || s->display == D_LISTITEM || s->display == D_TABLE || s->display == D_TROW || s->display == D_TCELL; }

static int resolve_w(float v, int base);
static int rw_w(const Style *s, int base);
static int rw_mx(const Style *s, int base);
static void repl_size(Ctx *c, MNode *k, int availw, int *ow, int *oh);
/* ---------------------------------------------------------------- inline run collection */
typedef struct Run { Atom *a; int n, cap; } Run;
static void run_push(Run *r, Atom at) { if (r->n == r->cap) { r->cap = r->cap ? r->cap * 2 : 64; r->a = (Atom *)realloc(r->a, (size_t)r->cap * sizeof(Atom)); } r->a[r->n++] = at; }

/* a button holding elements (icons, spans) is a box whose content is laid out; only a plain text button is drawn as the native widget (Firefox: nsHTMLButtonControlFrame is a block that contains its children) */
static int btn_has_content(const MNode *k) { const MNode *q; for (q = k->first; q; q = q->next) if (q->type == 1 && q->style && q->style->display != D_NONE) return 1; return 0; }
static void collect_inline(Ctx *c, MNode *n, Run *r, const char *href, int *pendspace, int depth)
{
    MNode *k;
    if (depth > 200) return;
    for (k = n->first; k; k = k->next)
    {
        if (k->type == 3)
        {
            const Style *st = n->style; const MNode *owner = (n->tag && n->tag[0] == '#' && k->parent) ? k->parent : n; const char *t = k->text; int len = k->tlen, i = 0;
            if (st->vis) continue;
            if (st->pre)
            {
                while (i <= len)
                {
                    int j = i; Atom at; memset(&at, 0, sizeof at);
                    while (j < len && t[j] != '\n') j++;
                    if (j > i || j < len) { int e = j; if (e > i && t[e - 1] == '\r') e--; at.kind = 0; at.s = t + i; at.n = e - i; at.st = st; at.node = owner; at.href = href; at.w = e > i ? c->p->text_width(t + i, e - i, (int)st->fs, FCODE(st)) : 0; run_push(r, at); }
                    if (j < len) { memset(&at, 0, sizeof at); at.kind = 2; at.st = st; at.node = owner; run_push(r, at); }
                    i = j + 1;
                }
                continue;
            }
            while (i < len)
            {
                int j; Atom at;
                if (isspace((unsigned char)t[i])) { *pendspace = 1; i++; continue; }
                j = i; while (j < len && !isspace((unsigned char)t[j])) j++;
                memset(&at, 0, sizeof at); at.kind = 0; at.s = t + i; at.n = j - i; at.st = st; at.node = owner; at.href = href;
                if (st->ttrans) { int cn = 0; char *cp = mer_case_word(c->d->larena, t + i, j - i, st->ttrans, &cn); at.s = cp; at.n = cn; }
                if (mer_bidi_has_rtl(at.s, at.n)) { int bn = 0; char *vs = mer_bidi_word(c->d->larena, at.s, at.n, st->rtl, &bn); if (vs) { at.s = vs; at.n = bn; } }
                at.w = c->p->text_width(at.s, at.n, (int)st->fs, FCODE(st)); at.spacebefore = *pendspace; *pendspace = 0;
                if (st->lspace != 0) { int q, gl = 0; for (q = 0; q < at.n; q++) if (((unsigned char)at.s[q] & 0xC0) != 0x80) gl++; at.w += (int)(st->lspace * gl); }
                if (at.n > 3 && mer_cjk_has(at.s, at.n))
                {   /* CJK text has no spaces: it may wrap between characters (but not before closing or after opening punctuation) */
                    int p0 = 0, sb = at.spacebefore;
                    while (p0 < at.n)
                    {   int u = mer_cjk_unit(at.s + p0, at.n - p0); Atom ch = at; ch.s = at.s + p0; ch.n = u; ch.w = c->p->text_width(ch.s, u, (int)st->fs, FCODE(st)); ch.spacebefore = sb; sb = 0;
                        if (st->lspace != 0) { int q, gl = 0; for (q = 0; q < u; q++) if (((unsigned char)ch.s[q] & 0xC0) != 0x80) gl++; ch.w += (int)(st->lspace * gl); }
                        run_push(r, ch); p0 += u; }
                    i = j; continue;
                }
                if (st->wbreak && c->availw > 24 && at.w > c->availw && at.n > 1)
                {   /* a word wider than the line breaks wherever it has to (word-break: break-all, overflow-wrap: break-word) */
                    int p0 = 0, nn = at.n, sb = at.spacebefore;
                    while (p0 < nn)
                    {
                        int q = p0, wq = 0; Atom ch = at;
                        while (q < nn) { int cl = 1; int w2; while (q + cl < nn && ((unsigned char)at.s[q + cl] & 0xC0) == 0x80) cl++; w2 = c->p->text_width(at.s + p0, q + cl - p0, (int)st->fs, FCODE(st)) + (int)(st->lspace * (q + 1 - p0)); if (w2 > c->availw && q > p0) break; wq = w2; q += cl; }
                        ch.s = at.s + p0; ch.n = q - p0; ch.w = wq; ch.spacebefore = sb; sb = 0; run_push(r, ch); p0 = q;
                    }
                    i = j; continue;
                }
                run_push(r, at); i = j;
            }
            if (i == len && len > 0 && isspace((unsigned char)t[len - 1])) *pendspace = 1;
            continue;
        }
        if (k->type != 1) continue;
        {
            const Style *st = k->style; const char *h = href;
            if (!st || st->display == D_NONE || st->posabs) continue;
            if (!strcmp(k->tag, "a") && node_attr(k, "href")) h = node_attr(k, "href");
            if (!strcmp(k->tag, "br")) { Atom at; memset(&at, 0, sizeof at); at.kind = 2; at.st = st; at.node = k; run_push(r, at); *pendspace = 0; continue; }
            if (!strcmp(k->tag, "img") || !strcmp(k->tag, "svg") || !strcmp(k->tag, "canvas") || !strcmp(k->tag, "video") || !strcmp(k->tag, "iframe"))
            {
                Atom at; const char *w = node_attr(k, "width"), *hh = node_attr(k, "height");
                memset(&at, 0, sizeof at); at.kind = 3; at.st = st; at.node = k; at.href = h;
                (void)w; (void)hh; repl_size(c, k, c->availw, &at.w, &at.h);
                at.spacebefore = *pendspace; *pendspace = 0; run_push(r, at); continue;
            }
            if (!strcmp(k->tag, "input") || (!strcmp(k->tag, "button") && !btn_has_content(k)) || !strcmp(k->tag, "select") || !strcmp(k->tag, "textarea"))
            {
                Atom at; const char *ty = node_attr(k, "type"), *val = node_attr(k, "value"); char *lab;
                memset(&at, 0, sizeof at); at.kind = 4; at.st = st; at.node = k; at.href = h;
                if (!strcmp(k->tag, "button")) { MNode *t2 = k->first; val = (t2 && t2->type == 3) ? arena_strndup(c->d->larena, t2->text, (size_t)t2->tlen) : "Button"; }
                else if (ty && (!strcasecmp(ty, "checkbox") || !strcasecmp(ty, "radio"))) { val = ""; }
                else if (ty && (!strcasecmp(ty, "submit") || !strcasecmp(ty, "button") || !strcasecmp(ty, "reset"))) { if (!val) val = !strcasecmp(ty, "submit") ? "Submit" : "Button"; }
                else
                {
                    int kd = ctl_kind(k); char buf[700]; const char *phs = node_attr(k, "placeholder"); int foc = (k == c->d->focus);
                    if (kd == CTL_SELECT) { const MNode *op = ctl_selected_option(k); char *tt = op ? ctl_text(op) : NULL; snprintf(buf, sizeof buf, "%s  v", tt ? tt : ""); free(tt); }
                    else
                    {
                        char *cv = ctl_value(k); size_t cl, q; char *nl = cv ? strchr(cv, '\n') : NULL; if (nl) *nl = 0;
                        cl = cv ? strlen(cv) : 0; if (cl > 600) { cl = 600; cv[cl] = 0; }
                        if (ty && !strcasecmp(ty, "password")) for (q = 0; q < cl; q++) cv[q] = '*';
                        if (cl == 0 && !foc) { snprintf(buf, sizeof buf, "%s", phs ? phs : ""); at.ph = 1; }
                        else if (foc && cv) { int ps = c->d->focus_pos; if (ps < 0 || ps > (int)cl) ps = (int)cl; snprintf(buf, sizeof buf, "%.*s|%s", ps, cv, cv + ps); }
                        else snprintf(buf, sizeof buf, "%s", cv ? cv : "");
                        free(cv);
                    }
                    val = buf;
                    lab = arena_strndup(c->d->larena, val, strlen(val));
                    at.s = lab; at.n = (int)strlen(lab);
                    goto have_label;
                }
                lab = arena_strndup(c->d->larena, val ? val : "", val ? strlen(val) : 0);
                at.s = lab; at.n = (int)strlen(lab);
                have_label:
                if (ty && (!strcasecmp(ty, "checkbox") || !strcasecmp(ty, "radio"))) { at.w = at.h = (int)(st->fs * 0.85f); }
                else if (!strcmp(k->tag, "button") || (ty && (!strcasecmp(ty, "submit") || !strcasecmp(ty, "button") || !strcasecmp(ty, "reset")))) { at.w = c->p->text_width(lab, at.n, (int)st->fs, 0) + 16; at.h = c->p->font_height((int)st->fs) + 8; }
                else { at.w = st->width > 0 ? (int)st->width : (st->width <= -1000 && c->availw > 0 ? (int)((-st->width - 1000) * c->availw / 100.0f) : 170); at.h = c->p->font_height((int)st->fs) + 8; if (st->height > 0) at.h = (int)st->height + (st->bbox ? 0 : (int)(st->padding[0] + st->padding[2] + st->bw[0] + st->bw[2]));       if (st->minh > 0) { int mh = (int)st->minh + (st->bbox ? 0 : (int)(st->padding[0] + st->padding[2] + st->bw[0] + st->bw[2])); if (at.h < mh) at.h = mh; } }       /* a height the page set wins over the font-sized default; min-height is honoured too */
                at.spacebefore = *pendspace; *pendspace = 0; run_push(r, at); continue;
            }
            if (st->ib && !is_block_style(st))
            {   /* inline-block: an atomic box, shrink-to-fit width (CSS 2.1 10.3.9) */
                MNode *q; int hasb = 1; (void)q;
                for (q = k->first; q && !hasb; q = q->next) if (q->type == 1 && q->style && is_block_style(q->style)) hasb = 1;
                if (hasb)
                {
                    Atom at; int pl = (int)(st->padding[3] + st->padding[1] + st->bw[3] + st->bw[1]), mg = (int)(st->margin[3] + st->margin[1]), cwid, outer, avail = c->availw > 0 ? c->availw : 1000, op0, lk0, pend = 0, yend, m0 = (int)st->margin[0];
                    int flush = st->bg || st->padding[0] > 0 || st->bw[0] > 0;
                    if (st->width > 0) cwid = (int)st->width + (st->bbox ? 0 : pl); else if (st->width <= -1000) cwid = rw_w(st, avail - mg) + (st->bbox ? 0 : pl); else { cwid = mc(c, k, 0) + pl + 3; if (cwid > avail - mg) cwid = avail - mg; }       /* +1: the line breaker rounds each piece up, so an exact fit must not wrap */
                    if (st->maxw != -1) { int mx = rw_mx(st, avail - mg) + (st->bbox ? 0 : pl); if (cwid > mx) cwid = mx; }
                    if (st->minw > 0) { int mn = (int)st->minw + (st->bbox ? 0 : pl); if (cwid < mn) cwid = mn; }
                    if (cwid < pl + 1) cwid = pl + 1;
                    outer = cwid + mg;
                    memset(&at, 0, sizeof at); at.kind = 5; at.st = st; at.node = k; at.w = outer; at.spacebefore = *pendspace; *pendspace = 0;
                    op0 = c->d->nops; lk0 = c->d->nlinks; c->forcew = outer;
                    yend = block(c, k, 0, 0, outer, &pend); c->forcew = -1;
                    c->d->nops = op0; c->d->nlinks = lk0;
                    at.h = yend + pend + (flush ? 0 : m0); at.ph = flush ? 0 : 1;
                    if (at.h < 1) at.h = 1;
                    run_push(r, at); continue;
                }
            }
            if (is_block_style(st)) continue;               /* handled by the block pass */
            { int l = (int)(st->margin[3] + st->padding[3] + st->bw[3]), rr = (int)(st->margin[1] + st->padding[1] + st->bw[1]);
              if (l > 0) { Atom sp; memset(&sp, 0, sizeof sp); sp.kind = 0; sp.st = st; sp.node = k; sp.w = l; sp.spacebefore = *pendspace; *pendspace = 0; run_push(r, sp); }
              collect_inline(c, k, r, h, pendspace, depth + 1);
              if (rr > 0) { Atom sp; memset(&sp, 0, sizeof sp); sp.kind = 0; sp.st = st; sp.node = k; sp.w = rr; run_push(r, sp); } }
        }
    }
}

/* ---------------------------------------------------------------- line placement */
static int spacew(Ctx *c, const Style *st) { return c->p->text_width(" ", 1, (int)st->fs, FCODE(st)); }

/* lays out inline run into lines inside [x, x+w); returns new y */
static void floats_at(Ctx *c, int x, int w, int y, int h, int *L, int *R)
{   /* how far the floats overlapping the band [y, y+h) eat into the left/right of the column [x, x+w) */
    int i; *L = 0; *R = 0;
    for (i = 0; i < c->nfl; i++)
    {
        int *f = c->fl[i]; if (f[4] <= y || f[3] >= y + h) continue;
        if (f[1] >= x + w || f[2] <= x) continue;
        if (f[0] == 1) { int v = f[2] - x; if (v > *L) *L = v; } else { int v = x + w - f[1]; if (v > *R) *R = v; }
    }
}
static int float_bottom(Ctx *c, int side)
{   int i, m = -1; for (i = 0; i < c->nfl; i++) if ((c->fl[i][0] & side) && c->fl[i][4] > m) m = c->fl[i][4]; return m; }
/* the backgrounds, borders and rounded corners of inline elements (spans, links, code): one box per element on each line, painted before the text
   (Firefox: nsInlineFrame display items). The box spans the element's atoms on the line; its height is the font's content area plus padding and border. */
typedef struct IBox { const MNode *n; int x0, x1, y0, y1; } IBox;
static void inline_boxes(Ctx *c, Run *r, int i, int j, int lh, int xstart, int ytop)
{
    IBox bx[24]; int nb = 0, k, xx = xstart, any = 0, q;
    for (k = i; k < j; k++)
    {
        Atom *a = &r->a[k]; int gap, fh, ty; const MNode *n;
        if (a->kind == 2) continue;
        gap = (any && a->spacebefore) ? spacew(c, a->st) : 0; xx += gap; any = 1;
        fh = c->p->font_height((int)a->st->fs); ty = (lh - fh) / 2 + (a->st->valign > 0 ? (int)(a->st->fs * 0.2f) : (a->st->valign < 0 ? -(int)(a->st->fs * 0.33f) : 0));
        for (n = a->node; n && n->type == 1; n = n->parent)
        {
            const Style *s = n->style; int b;
            if (!s || s->display != D_INLINE || s->ib) break;
            if (s->float_ || s->posabs || (n->parent && n->parent->style && (n->parent->style->display == D_FLEX || n->parent->style->display == D_GRID))) break;       /* blockified (float, positioned, flex/grid item): the box is drawn as a block, not again as an inline box */
            if (s->vis) continue;
            if (!(s->bg || s->bw[0] > 0 || s->bw[1] > 0 || s->bw[2] > 0 || s->bw[3] > 0)) continue;
            for (b = 0; b < nb; b++) if (bx[b].n == n) break;
            if (b == nb) { if (nb == 24) continue; bx[nb].n = n; bx[nb].x0 = xx; bx[nb].x1 = xx + a->w; bx[nb].y0 = ty; bx[nb].y1 = ty + fh; nb++; }
            else { if (xx < bx[b].x0) bx[b].x0 = xx; if (xx + a->w > bx[b].x1) bx[b].x1 = xx + a->w; if (a->n > 0) { if (ty < bx[b].y0 || bx[b].y1 == bx[b].y0) bx[b].y0 = ty; if (ty + fh > bx[b].y1) bx[b].y1 = ty + fh; } }
        }
        xx += a->w;
    }
    for (q = 0; q < nb; q++)
    {
        const Style *s = bx[q].n->style; int ml = (int)s->margin[3], mr = (int)s->margin[1], pt = (int)(s->padding[0] + s->bw[0]), pb = (int)(s->padding[2] + s->bw[2]);
        int X = bx[q].x0 + ml, W = bx[q].x1 - mr - X, Y = c->d->nops, top = ytop + bx[q].y0 - pt, H = bx[q].y1 - bx[q].y0 + pt + pb, rr = 0, o0, mn;
        if (W <= 0 || H <= 0) continue;
        o0 = c->d->nops; (void)Y;
        if (s->bg) { rect(c->d, X, top, W, H, s->bg); if (c->d->nops > o0) c->d->ops[o0].node = bx[q].n; }
        if (s->bw[0] > 0) rect(c->d, X, top, W, (int)s->bw[0], BCOL(s, 0));
        if (s->bw[2] > 0) rect(c->d, X, top + H - (int)s->bw[2], W, (int)s->bw[2], BCOL(s, 2));
        /* box-decoration-break: slice (Firefox: nsInlineFrame) - only the first fragment has the start edge, only the last has the end edge */
        { int t2, first = 1, last = 1; const MNode *dn;
          for (t2 = 0; t2 < r->n && first; t2++) { if (t2 >= i) break; for (dn = r->a[t2].node; dn; dn = dn->parent) if (dn == bx[q].n) { first = 0; break; } }
          for (t2 = j; t2 < r->n && last; t2++) for (dn = r->a[t2].node; dn; dn = dn->parent) if (dn == bx[q].n) { last = 0; break; }
          if (s->bw[3] > 0 && first) rect(c->d, X, top, (int)s->bw[3], H, BCOL(s, 3));
          if (s->bw[1] > 0 && last) rect(c->d, X + W - (int)s->bw[1], top, (int)s->bw[1], H, BCOL(s, 1));
          mn = W < H ? W : H; rr = s->rad < 0 ? (int)(mn * -s->rad / 100.0f) : (int)s->rad; if (rr * 2 > mn) rr = mn / 2;
          if (rr > 0) { int o; for (o = o0; o < c->d->nops; o++) { Op *p = &c->d->ops[o]; p->rad = rr; p->cx = X; p->cy = top; p->cw = W; p->ch = H; set_rc(p, s, W, H);
                if (!first || !last) { p->hasrc = 1; p->rc[0] = p->rc[3] = (short)(first ? rr : 0); p->rc[1] = p->rc[2] = (short)(last ? rr : 0); } } } }
    }
}

static int layout_lines(Ctx *c, Run *r, int x, int y, int w0, int align, int nowrap_all, int rtl)
{
    int i = 0, q, w = w0, x0col = x, fx = x;
    for (q = 0; q < r->n; q++) if (r->a[q].kind == 3 && r->a[q].w > w && w > 0) { r->a[q].h = r->a[q].h * w / r->a[q].w; r->a[q].w = w; }
    while (i < r->n)
    {
        int j = i, cur = (i == 0 && r->n && r->a[0].st && r->a[0].st->tindent > 0) ? (int)r->a[0].st->tindent : 0, first = 1, lh = 0, k; int forced = 0, FL = 0, FR = 0;
        if (c->nfl) { floats_at(c, x0col, w0, y, 14, &FL, &FR); x = x0col + FL; w = w0 - FL - FR; fx = x;
            if ((FL || FR) && r->a[i].kind != 2 && r->a[i].w > w && w0 - FL - FR < r->a[i].w) { int nb = 1 << 30, t; for (t = 0; t < c->nfl; t++) if (c->fl[t][4] > y && c->fl[t][3] < y + 14 && c->fl[t][4] < nb) nb = c->fl[t][4]; if (nb < (1 << 30)) { y = nb; continue; } } }
        else { x = x0col; w = w0; }
        /* find the extent of this line */
        while (j < r->n)
        {
            Atom *a = &r->a[j]; int need;
            if (a->kind == 2) { j++; forced = 1; break; }
            need = a->w + ((!first && a->spacebefore) ? spacew(c, a->st) : 0);
            if (!first && cur + need > w && !(a->st->nowrap || nowrap_all)) break;
            cur += need; first = 0; j++;
        }
        if (j == i) j = i + 1;                                         /* always progress */
        /* line height */
        for (k = i; k < j; k++)
        {
            Atom *a = &r->a[k]; int h;
            if (a->kind == 2 && k == j - 1 && j - i == 1) { h = a->st->lh > 0 ? (int)a->st->lh : (int)(a->st->fs * 1.2f + 0.5f); }
            else if (a->kind == 0 || a->kind == 2) h = a->st->lh > 0 ? (int)a->st->lh : (int)(c->p->font_height((int)a->st->fs) * 1.15f + 0.5f);
            else h = a->h + 2;
            if (h > lh) lh = h;
        }
        if (lh <= 0) lh = 16;
        {   /* UAX #9 rule L2 across the words of the line: reverse runs of equal-or-higher embedding level, highest first */
            int e = rtl ? 1 : 0, n2 = j - i, m, any = 0, hi = 0, lo = 99, lvl_ok = 0;
            if (n2 > 1 && n2 <= 512)
            {   unsigned char lv[512], dr[512]; int idx[512]; Atom *tmp = NULL; unsigned char gn[512];
                int last = j; if (r->a[j - 1].kind == 2) last = j - 1;
                for (m = i; m < last; m++) { Atom *a = &r->a[m]; int d = a->kind == 0 ? mer_bidi_atom(a->s, a->n) : 3; dr[m - i] = (unsigned char)d; if (d == 1) any = 1; }
                if (any || rtl)
                {   int ls = e ? 1 : 0, lastd, nextd, p;
                    for (m = 0; m < last - i; m++) { int d = dr[m]; if (d == 0) { ls = 0; } else if (d == 1) { ls = 1; } else if (d == 2) dr[m] = (unsigned char)(ls == 0 ? 0 : 2); }
                    for (m = 0; m < last - i; m++) if (dr[m] == 3) { int a0 = m, b0, ld, rd; while (m < last - i && dr[m] == 3) m++; b0 = m; lastd = a0 ? dr[a0 - 1] : (e ? 1 : 0); nextd = b0 < last - i ? dr[b0] : (e ? 1 : 0); if (lastd == 2) lastd = 1; if (nextd == 2) nextd = 1; ld = lastd; rd = nextd; for (p = a0; p < b0; p++) dr[p] = (unsigned char)(ld == rd ? ld : (e ? 1 : 0)); m--; }
                    for (m = 0; m < last - i; m++) { int lvv = dr[m] == 1 ? 1 : dr[m] == 2 ? 2 : (e ? 2 : 0); lv[m] = (unsigned char)lvv; if (lvv > hi) hi = lvv; if ((lvv & 1) && lvv < lo) lo = lvv; idx[m] = m; }
                    lvl_ok = lo != 99;
                    if (lvl_ok)
                    {   int L; tmp = (Atom *)malloc((size_t)(last - i) * sizeof(Atom));
                        if (tmp)
                        {   for (m = 0; m < last - i; m++) { tmp[m] = r->a[i + m]; gn[m] = (unsigned char)(m + 1 < last - i ? r->a[i + m + 1].spacebefore : 0); }
                            for (L = hi; L >= lo && L > 0; L--) { int p0 = 0; while (p0 < last - i) { if (lv[p0] >= L) { int q0 = p0, x1, y1; while (q0 < last - i && lv[q0] >= L) q0++; x1 = p0; y1 = q0 - 1; while (x1 < y1) { int ti = idx[x1]; unsigned char tl = lv[x1]; idx[x1] = idx[y1]; idx[y1] = ti; lv[x1] = lv[y1]; lv[y1] = tl; x1++; y1--; } p0 = q0; } else p0++; } }
                            for (m = 0; m < last - i; m++)
                            {   Atom *dst = &r->a[i + m]; *dst = tmp[idx[m]];
                                if (m == 0) dst->spacebefore = 0;
                                else { int pi = idx[m - 1], ci = idx[m]; dst->spacebefore = ci == pi - 1 ? gn[ci] : (ci == pi + 1 ? gn[pi] : 1); } }
                            free(tmp); } }
                } }
        }
        if (align == 0 || align == 4) align = rtl ? 2 : 0; else if (align == 6) align = 0; else if (align == 5) align = rtl ? 0 : 2;
        {   /* x positions, merged text runs */
            int xo = 0, x0, line_w = 0, any = 0; int prevtext = -1, jng = 0, jx = 0, jrem = 0;
            for (k = i; k < j; k++) { Atom *a = &r->a[k]; if (a->kind == 2) continue; line_w += a->w + ((any && a->spacebefore) ? spacew(c, a->st) : 0); any = 1; }
            if (align == 1) xo = (w - line_w) / 2; else if (align == 2) xo = w - line_w; if (xo < 0) xo = 0;
            x0 = x + xo + ((i == 0 && r->a[0].st && r->a[0].st->tindent > 0) ? (int)r->a[0].st->tindent : 0); any = 0;
            jng = 0; jx = 0; jrem = 0;
            if (align == 3 && !forced && j < r->n)
            {   int ng = 0, indent = (i == 0 && r->a[0].st && r->a[0].st->tindent > 0) ? (int)r->a[0].st->tindent : 0, ex;
                for (k = i; k < j; k++) { Atom *a = &r->a[k]; if (a->kind == 2) continue; if (ng >= 0 && any && a->spacebefore) ng++; any = 1; }
                any = 0; ex = w - line_w - indent;
                if (ng > 0 && ex > 0 && ex < w / 2) { jng = ng; jx = ex / ng; jrem = ex % ng; }
            }
            inline_boxes(c, r, i, j, lh, x0, y);
            for (k = i; k < j; k++)
            {
                Atom *a = &r->a[k]; int gap;
                if (a->kind == 2) continue;
                gap = (any && a->spacebefore) ? spacew(c, a->st) : 0; if (gap && jng) { gap += jx + (jrem > 0 ? 1 : 0); if (jrem > 0) jrem--; } x0 += gap; a->x = x0; any = 1;
                if (a->kind == 0 && a->n > 0)
                {
                    int fh = c->p->font_height((int)a->st->fs), ty = y + (lh - fh) / 2 + (a->st->valign > 0 ? (int)(a->st->fs * 0.2f) : (a->st->valign < 0 ? -(int)(a->st->fs * 0.33f) : 0));
                    /* merge with the previous word when same style/link and contiguous on this line */
                    if (prevtext >= 0 && c->d->ops[c->d->nops - 1].kind == OP_TEXT && c->d->ops[c->d->nops - 1].node == a->node && r->a[prevtext].st == a->st && gap && !jng)
                    {
                        Op *o = &c->d->ops[c->d->nops - 1]; char *buf = (char *)arena_alloc(c->d->larena, (size_t)o->n + 1 + (size_t)a->n + 1);
                        memcpy(buf, o->s, (size_t)o->n); buf[o->n] = ' '; memcpy(buf + o->n + 1, a->s, (size_t)a->n); buf[o->n + 1 + a->n] = 0;
                        o->s = buf; o->n += 1 + a->n; o->w = (a->x + a->w) - o->x;
                        if (c->d->nops >= 2 && c->d->ops[c->d->nops - 2].shd) { Op *sh = &c->d->ops[c->d->nops - 2]; sh->s = o->s; sh->n = o->n; sh->w = o->w; }
                    }
                    else
                    {
                        Op o; memset(&o, 0, sizeof o); o.kind = OP_TEXT; o.x = a->x; o.y = ty; o.w = a->w; o.h = fh; o.s = a->s; o.n = a->n; o.fs = (int)a->st->fs; o.bold = FCODE(a->st);
                        o.underline = a->st->underline; o.strike = a->st->strike; o.color = a->st->color; o.node = a->node; o.ls = (short)(a->st->lspace * 16);
                        if (a->st->udk) { o.ulk = a->st->udk; o.ulc = a->st->udc ? a->st->udc : a->st->color; }
                        if (a->st->hassh && (a->st->tshc >> 24)) { Op sh = o; sh.shd = 1; sh.x += a->st->tshx; sh.y += a->st->tshy; sh.color = a->st->tshc; sh.underline = sh.strike = 0; add_op(c->d, sh); }
                        add_op(c->d, o);
                    }
                    if (a->href) add_link(c->d, a->x, y, a->w + gap, lh, a->href);
                    prevtext = k;
                }
                else if (a->kind == 3)
                {
                    if (a->st->vis) { prevtext = -1; continue; }
                    Op o; memset(&o, 0, sizeof o); o.kind = OP_IMG; o.x = a->x; o.y = y + lh - a->h - 1; o.w = a->w; o.h = a->h; o.node = a->node; o.color = 0xFFE8E8E8; { int op0_ = c->d->nops; add_op(c->d, o); if (a->st->trot != 0 || a->st->tsc || a->st->trk[0] || a->st->trk[1]) xform_ops(c, a->st, op0_, c->d->nlinks, o.x, o.y, o.w, o.h); }
                    if (a->href) add_link(c->d, a->x, o.y, a->w, a->h, a->href);
                    prevtext = -1;
                }
                else if (a->kind == 5)
                {
                    int pend = 0, by = y + lh - a->h - 1 + (a->ph ? (int)a->st->margin[0] : 0);
                    c->forcew = a->w; block(c, (MNode *)a->node, a->x, by, a->w, &pend); c->forcew = -1;
                    prevtext = -1;
                }
                else if (a->kind == 4)
                {
                    if (a->st->vis) { prevtext = -1; continue; }       /* visibility:hidden keeps its space but paints nothing */
                    int fh = c->p->font_height((int)a->st->fs), cy = y + (lh - a->h) / 2; const char *ty = node_attr(a->node, "type");
                    int isbtn = !strcmp(a->node->tag, "button") || (ty && (!strcasecmp(ty, "submit") || !strcasecmp(ty, "button") || !strcasecmp(ty, "reset")));
                    u32 bg = a->st->bg ? a->st->bg : (isbtn ? 0xFFEFEFEF : 0xFFFFFFFF);
                    Op o;
                    int foc = (a->node == c->d->focus), kd = ctl_kind(a->node), ctl0 = c->d->nops;
                    if (kd == CTL_SELECT && a->node == c->d->popup) { c->d->popx = a->x; c->d->popy = cy + a->h; c->d->popw = a->w; }
                    int pagebox = 0;
                    {   int o0 = c->d->nops, rad = (kd == CTL_CHECK) ? 2 : (kd == CTL_RADIO ? 8 : (isbtn ? 4 : 4)); u32 bd = foc ? 0xFF1A73E8 : (isbtn ? 0xFFDADCE0 : 0xFFC4C7CC);
                        int noborder = a->st->bw[0] <= 0 && a->st->bw[1] <= 0 && a->st->bw[2] <= 0 && a->st->bw[3] <= 0 && a->st->bg;      /* border:0 with a background of its own: just the filled shape, no edge */
                        if (kd != CTL_CHECK && kd != CTL_RADIO && a->st->rad != 0)                                                          /* the page's own border-radius (a negative value is a percentage) */
                        { int sh = a->w < a->h ? a->w : a->h; rad = a->st->rad > 0 ? (int)a->st->rad : (int)(-a->st->rad * sh / 100); if (rad > sh / 2) rad = sh / 2; if (rad < 0) rad = 0; }
                        if (a->st->bg == 0 && isbtn) bg = 0xFFF1F3F4;
                        pagebox = ((kd == CTL_TEXT || kd == CTL_TEXTAREA) && (((a->st->bc >> 24) & 0xFF) == 0 || (a->st->bw[0] <= 0 && a->st->bw[1] <= 0 && a->st->bw[2] <= 0 && a->st->bw[3] <= 0)) && !a->st->bg);
                        if (pagebox)      /* border:none + transparent: the page draws the box itself, the control is only its text (still clickable) */
                        { rect(c->d, a->x, cy, a->w, a->h, 0x01FFFFFF); if (c->d->nops > o0) c->d->ops[o0].node = a->node; }
                        else if (noborder) { rrect(c->d, a->x, cy, a->w, a->h, rad, bg); if (c->d->nops > o0) c->d->ops[o0].node = a->node; }
                        else {
                        rrect(c->d, a->x, cy, a->w, a->h, rad, bd); if (c->d->nops > o0) c->d->ops[o0].node = a->node;
                        rrect(c->d, a->x + 1, cy + 1, a->w - 2, a->h - 2, rad > 1 ? rad - 1 : rad, bg); }
                        if (foc) rrect(c->d, a->x + 1, cy + 1, a->w - 2, a->h - 2, rad > 1 ? rad - 1 : rad, 0x00000000); }
                    if ((kd == CTL_CHECK || kd == CTL_RADIO) && ctl_checked(a->node)) rect(c->d, a->x + 3, cy + 3, a->w - 6, a->h - 6, 0xFF1A73E8);
                    if (a->n > 0) { memset(&o, 0, sizeof o); o.kind = OP_TEXT; o.x = isbtn ? a->x + (a->w - c->p->text_width(a->s, a->n, (int)a->st->fs, 0)) / 2 : a->x + 6; o.y = cy + (a->h - fh) / 2; o.w = a->w; o.h = fh; o.s = a->s; o.n = a->n; o.fs = (int)a->st->fs; o.color = pagebox ? (a->ph ? ((a->st->color & 0x00FFFFFF) | 0x99000000) : a->st->color) : a->st->bg ? ((a->st->color >> 24) ? a->st->color : (isbtn ? 0xFF3C4043 : 0xFF000000)) : (isbtn ? 0xFF3C4043 : (!a->ph ? 0xFF000000 : 0xFF757575)); o.node = a->node; add_op(c->d, o); }
                    { int q; for (q = ctl0; q < c->d->nops; q++) if (!c->d->ops[q].node) c->d->ops[q].node = a->node; }       /* every piece of the box is clickable, not just its first strip */
                    if (a->href) add_link(c->d, a->x, cy, a->w, a->h, a->href);
                    prevtext = -1;
                }
                x0 += a->w;
            }
        }
        y += lh; i = j; (void)forced;
    }
    return y;
}

/* ---------------------------------------------------------------- blocks */
static int block(Ctx *c, MNode *e, int x, int y, int availw, int *pend);
static int flex_layout(Ctx *c, MNode *e, int x, int y, int w, int *pend);
static int grid_layout(Ctx *c, MNode *e, int x, int y, int w, int *pend);

static int mc(Ctx *c, MNode *e, int depth);
static int item_layout(Ctx *c, MNode *k, int x, int y, int ow, int *op0);
static int resolve_w(float v, int base) { if (v <= -1000) return (int)((-(v + 1000)) * base / 100.0f); return (int)v; }
static int rw_w(const Style *s, int base) { return s->wx ? (int)css_calc_len(s->wx, s->fs, base) : resolve_w(s->width, base); }
static int rw_mx(const Style *s, int base) { return s->mwx ? (int)css_calc_len(s->mwx, s->fs, base) : resolve_w(s->maxw, base); }
static void repl_size(Ctx *c, MNode *k, int availw, int *ow, int *oh)
{
    const Style *st = k->style; const char *wa = node_attr(k, "width"), *ha = node_attr(k, "height");
    int iw = 0, ih = 0, w = 0, h = 0, wauto = 1, hauto = 1; float ratio = 0;
    if (k->img) { const Img *im = (const Img *)k->img; iw = im->iw > 0 ? im->iw : im->w; ih = im->ih > 0 ? im->ih : im->h; }
    if (st->width > 0) { w = (int)st->width; wauto = 0; }
    else if (st->width <= -1000 && availw > 0) { w = rw_w(st, availw); wauto = 0; }
    if (st->height > 0) { h = (int)st->height; hauto = 0; }
    else if (st->height <= -1000 && c->parh >= 0) { h = (int)((-(st->height + 1000)) * c->parh / 100.0f); hauto = 0; }
    /* presentational width/height attributes: a CSS width makes the height auto, as in a browser */
    if (wauto && wa && atoi(wa) > 0 && !strchr(wa, '%')) { w = atoi(wa); wauto = 0; }
    if (hauto && wauto == 0 && st->width != -1) { /* CSS width given: ignore attr height */ }
    else if (hauto && ha && atoi(ha) > 0 && !strchr(ha, '%')) { h = atoi(ha); hauto = 0; }
    if (iw > 0 && ih > 0) ratio = (float)iw / ih;
    else if (wa && ha && atoi(wa) > 0 && atoi(ha) > 0 && !strchr(wa, '%') && !strchr(ha, '%')) ratio = (float)atoi(wa) / atoi(ha);      /* the width and height attributes give the picture's aspect ratio before it has loaded (aspect-ratio: auto w / h) */
    else if (!wauto && !hauto && w > 0 && h > 0) ratio = (float)w / h;
    if (st->ratio > 0 && ratio <= 0) ratio = st->ratio;
    if (wauto && hauto) { if (iw > 0 && ih > 0) { w = iw; h = ih; } else { w = 48; h = 36; } }
    else if (wauto) { w = ratio > 0 ? (int)(h * ratio + 0.5f) : h; }
    else if (hauto) { h = ratio > 0 ? (int)(w / ratio + 0.5f) : (w * 3 / 4 > 0 ? w * 3 / 4 : 36); }
    if (st->maxw != -1 && availw > 0) { int m = rw_mx(st, availw); if (m > 0 && w > m) { if (hauto && ratio > 0) h = (int)(m / ratio + 0.5f); w = m; } }
    if (st->maxh > 0 && h > (int)st->maxh) { int m = (int)st->maxh; if (wauto && ratio > 0) w = (int)(m * ratio + 0.5f); h = m; }
    if (st->minw > 0 && w < (int)st->minw) { if (hauto && ratio > 0) h = (int)(st->minw / ratio + 0.5f); w = (int)st->minw; }
    if (st->minh > 0 && h < (int)st->minh) { if (wauto && ratio > 0) w = (int)(st->minh * ratio + 0.5f); h = (int)st->minh; }
    if (w < 1) w = 1; if (h < 1) h = 1;
    *ow = w; *oh = h;
}

static int place_float(Ctx *c, MNode *k, int x, int y, int w, int *pend)
{
    const Style *s = k->style; int pl = (int)(s->padding[1] + s->padding[3] + s->bw[1] + s->bw[3]), ml = (int)s->margin[3], mr = (int)s->margin[1], fw, outer, fy = y + *pend, L, R, fx, yy, o0, saved, tries, side = s->float_;
    if (s->width > 0) fw = (int)s->width + (s->bbox ? 0 : pl);
    else if (s->width <= -1000) fw = rw_w(s, w) + (s->bbox ? 0 : pl);
    else if (!strcmp(k->tag, "img")) { int rh; repl_size(c, k, w, &fw, &rh); }
    else { fw = mc(c, k, 0) + pl; if (!strcmp(k->tag, "table")) fw += 6; }
    outer = fw + ml + mr; if (outer > w) { outer = w; fw = w - ml - mr; } if (fw < 8) fw = 8;
    for (tries = 0; tries <= 16; tries++)
    {
        int nb = 1 << 30, t; floats_at(c, x, w, fy, 16, &L, &R);
        if (!(L || R) || L + R + outer <= w) break;
        for (t = 0; t < c->nfl; t++) if (c->fl[t][4] > fy && c->fl[t][4] < nb) nb = c->fl[t][4];
        if (nb == (1 << 30)) break; fy = nb;
    }
    fx = side == 1 ? x + L : x + w - R - outer;
    saved = c->nfl; c->nfl = 0; c->forcew = outer;
    { int sav_aw = c->availw; yy = item_layout(c, k, fx, fy, outer, &o0); c->availw = sav_aw; }
    c->forcew = -1; c->nfl = saved;
    if (c->nfl >= 16) { memmove(c->fl[0], c->fl[1], sizeof c->fl[0] * 15); c->nfl = 15; }
    c->fl[c->nfl][0] = side; c->fl[c->nfl][1] = fx; c->fl[c->nfl][2] = fx + outer; c->fl[c->nfl][3] = fy; c->fl[c->nfl][4] = yy + 2; c->nfl++;
    return y;
}

/* the children of a block container: block children recurse, inline runs become anonymous line boxes */
static int children(Ctx *c, MNode *e, int x, int y, int w, int *pend)
{
    MNode *k = e->first; int in_para = 0, sav_aw = c->availw;
    (void)in_para;
    if (c->depth > 180) return y;
    c->depth++; c->availw = w;
    while (k)
    {
        const Style *st = k->type == 1 ? k->style : NULL;
        if (k->type == 1 && st && st->posabs && st->display != D_NONE && c->pqn < 96) { c->pq[c->pqn].n = k; c->pq[c->pqn].sx = x; c->pq[c->pqn].sy = y + *pend; c->pq[c->pqn].done = 0; c->pqn++; k = k->next; continue; }
        if (k->type == 1 && st && (st->display == D_NONE || st->posabs)) { k = k->next; continue; }
        if (k->type == 1 && st && st->float_ && (is_block_style(st) || st->float_)) { y = place_float(c, k, x, y, w, pend); k = k->next; continue; }
        if (k->type == 1 && st && is_block_style(st)) { if (st->clear) { int cb = float_bottom(c, st->clear); if (cb > y + *pend) { y = cb; *pend = 0; } } y = block(c, k, x, y, w, pend); k = k->next; continue; }
        {   /* a run of inline content up to the next block */
            Run r; int pendspace = 0, any = 0; MNode *m; memset(&r, 0, sizeof r);
            /* wrap consecutive inline siblings in a fake parent walk */
            for (m = k; m; m = m->next)
            {
                const Style *ms = m->type == 1 ? m->style : NULL;
                if (m->type == 1 && ms && ms->posabs && ms->display != D_NONE && c->pqn < 96) { int dup = 0, q; for (q = 0; q < c->pqn; q++) if (c->pq[q].n == m) dup = 1; if (!dup) { c->pq[c->pqn].n = m; c->pq[c->pqn].sx = x; c->pq[c->pqn].sy = y + *pend; c->pq[c->pqn].done = 0; c->pqn++; } continue; }
                if (m->type == 1 && ms && (ms->display == D_NONE || ms->posabs)) continue;
                if (m->type == 1 && ms && (is_block_style(ms) || ms->float_)) break;
                if (m->type == 3)
                {
                    MNode tmp; memset(&tmp, 0, sizeof tmp); tmp.type = 1; tmp.tag = "#anon"; tmp.style = e->style; tmp.first = m;
                    { MNode *nx = m->next; m->next = NULL; collect_inline(c, &tmp, &r, NULL, &pendspace, 0); m->next = nx; }
                }
                else if (m->type == 1)
                {
                    MNode tmp; memset(&tmp, 0, sizeof tmp); tmp.type = 1; tmp.tag = "#anon"; tmp.style = e->style; tmp.first = m;
                    { MNode *nx = m->next; m->next = NULL; collect_inline(c, &tmp, &r, NULL, &pendspace, 0); m->next = nx; }
                }
            }
            k = m;
            /* skip pure-whitespace runs */
            { int q; for (q = 0; q < r.n; q++) if (r.a[q].kind != 0 || r.a[q].n > 0) { any = 1; break; } }
            if (any) { y += *pend; *pend = 0; y = layout_lines(c, &r, x, y, w, e->style->align, e->style->nowrap, e->style->rtl); }
            free(r.a);
        }
    }
    c->depth--; c->availw = sav_aw;
    return y;
}

/* ---------------------------------------------------------------- tables (CSS 2.1 automatic / fixed layout with colspan, rowspan, valign, collapse) */
static unsigned g_lay_stamp = 1;
typedef struct TCell { MNode *n; int r, c, rs, cs, minw, maxw, pct, fix, h, o0, o1, l0, l1, bgop, done; } TCell;
typedef struct TPlan { MNode **rows; int nrows, ncols; TCell *cells; int ncell; int *cmin, *cmax, *cpct, *cfix; int spx, spy, collapse, fixedlay; MNode *caption; } TPlan;
static int tbl_metrics(Ctx *c, MNode *e, int *mn, int *mx);

static int minc(Ctx *c, MNode *e, int depth)
{
    MNode *k; int best = 0;
    if (depth > 40 || !e->style) return 0;
    if (e->style->nowrap) return mc(c, e, depth);
    for (k = e->first; k; k = k->next)
    {
        if (k->type == 3)
        {   const char *t = k->text; int n = k->tlen, a = 0; int fs = (int)e->style->fs, b = FCODE(e->style);
            while (a < n)
            {   int z; while (a < n && isspace((unsigned char)t[a])) a++; z = a; while (z < n && !isspace((unsigned char)t[z])) z++;
                if (z > a) { int wd = c->p->text_width(t + a, z - a, fs, b); if (wd > best) best = wd; }
                a = z; }
            continue; }
        if (k->type != 1 || !k->style || k->style->display == D_NONE || k->style->posabs) continue;
        {   const Style *s = k->style; int pad = (int)(s->padding[1] + s->padding[3] + s->bw[1] + s->bw[3] + s->margin[1] + s->margin[3]), v;
            if (!strcmp(k->tag, "br")) continue;
            if (!strcmp(k->tag, "img") || !strcmp(k->tag, "svg") || !strcmp(k->tag, "video") || !strcmp(k->tag, "canvas"))
            {   int iw = 0, ih; if (s->width > -1000) repl_size(c, k, 0, &iw, &ih); v = iw + pad; if (v > best) best = v; continue; }
            if (!strcmp(k->tag, "input") || !strcmp(k->tag, "select") || !strcmp(k->tag, "textarea") || !strcmp(k->tag, "button")) { v = mc(c, k, depth + 1) + pad; if (!strcmp(k->tag, "input") && node_attr(k, "type") && !strcasecmp(node_attr(k, "type"), "hidden")) v = 0; if (v > best) best = v; continue; }
            if (s->display == D_TABLE) { int mn, mx; tbl_metrics(c, k, &mn, &mx); v = mn + pad; }
            else if (is_block_style(s) && s->width > 0) v = (int)s->width + pad;
            else v = minc(c, k, depth + 1) + pad;
            if (v > best) best = v;
        }
    }
    return best;
}

static void tbl_free(TPlan *p) { free(p->rows); free(p->cells); free(p->cmin); free(p->cmax); free(p->cpct); free(p->cfix); }
/* grid + per-column constraints */
static int tbl_build(Ctx *c, MNode *e, TPlan *p)
{
    MNode *k, *g, **rows = NULL; int nrows = 0, cap = 0, ri, ncols = 0, i; unsigned char *occ; const int MAXC = 128;
    int ncell = 0, ccap = 0; TCell *cells = NULL;
    memset(p, 0, sizeof *p);
    for (k = e->first; k; k = k->next)
    {
        if (k->type != 1 || !k->style) continue;
        if (k->style->display == D_TROW) { if (nrows == cap) { cap = cap ? cap * 2 : 32; rows = (MNode **)realloc(rows, (size_t)cap * sizeof *rows); } rows[nrows++] = k; }
        else if (!strcmp(k->tag, "caption")) p->caption = k;
        else if (!strcmp(k->tag, "thead") || !strcmp(k->tag, "tbody") || !strcmp(k->tag, "tfoot"))
            for (g = k->first; g; g = g->next) if (g->type == 1 && g->style && g->style->display == D_TROW) { if (nrows == cap) { cap = cap ? cap * 2 : 32; rows = (MNode **)realloc(rows, (size_t)cap * sizeof *rows); } rows[nrows++] = g; }
    }
    p->rows = rows; p->nrows = nrows;
    p->collapse = e->style->bcollapse; p->fixedlay = e->style->tfixed;
    p->spx = p->collapse ? 0 : (int)e->style->bsx; p->spy = p->collapse ? 0 : (int)e->style->bsy;
    if (!nrows) { p->ncols = 0; return 0; }
    occ = (unsigned char *)calloc((size_t)nrows * MAXC, 1);
    for (ri = 0; ri < nrows; ri++)
    {
        int ci = 0;
        for (k = rows[ri]->first; k; k = k->next)
        {
            const char *sa; int cs = 1, rs = 1, r2, c2; TCell *cl;
            if (k->type != 1 || !k->style || k->style->display == D_NONE) continue;
            while (ci < MAXC && occ[ri * MAXC + ci]) ci++;
            if (ci >= MAXC) break;
            if ((sa = node_attr(k, "colspan"))) { cs = atoi(sa); if (cs < 1) cs = 1; if (cs > 64) cs = 64; }
            if ((sa = node_attr(k, "rowspan"))) { rs = atoi(sa); if (rs < 0) rs = 1; if (rs == 0 || rs > nrows - ri) rs = nrows - ri; if (rs > 1000) rs = 1000; }
            if (ci + cs > MAXC) cs = MAXC - ci;
            for (r2 = ri; r2 < ri + rs && r2 < nrows; r2++) for (c2 = ci; c2 < ci + cs; c2++) occ[r2 * MAXC + c2] = 1;
            if (ncell == ccap) { ccap = ccap ? ccap * 2 : 64; cells = (TCell *)realloc(cells, (size_t)ccap * sizeof *cells); }
            cl = &cells[ncell++]; memset(cl, 0, sizeof *cl); cl->n = k; cl->r = ri; cl->c = ci; cl->rs = rs; cl->cs = cs; cl->bgop = -1;
            if (ci + cs > ncols) ncols = ci + cs;
            ci += cs;
        }
    }
    free(occ);
    p->cells = cells; p->ncell = ncell; p->ncols = ncols;
    if (e->style->rtl) { int q; for (q = 0; q < ncell; q++) cells[q].c = ncols - cells[q].c - cells[q].cs; }     /* direction: rtl - the first column is on the right */
    if (!ncols) return 0;
    p->cmin = (int *)calloc((size_t)ncols, sizeof(int)); p->cmax = (int *)calloc((size_t)ncols, sizeof(int)); p->cpct = (int *)calloc((size_t)ncols, sizeof(int)); p->cfix = (int *)calloc((size_t)ncols, sizeof(int));
    for (i = 0; i < ncell; i++)             /* per-cell content metrics (cached on the node for this layout) */
    {
        TCell *cl = &cells[i]; MNode *n = cl->n; const Style *cs = n->style; int cp = (int)(cs->padding[1] + cs->padding[3] + cs->bw[1] + cs->bw[3]);
        if (n->mstamp != g_lay_stamp) { n->mmin = minc(c, n, 0) + cp; n->mmax = mc(c, n, 0) + cp; if (n->mmax < n->mmin) n->mmax = n->mmin; n->mstamp = g_lay_stamp; }
        cl->minw = n->mmin; cl->maxw = n->mmax;
        if (cs->width > 0) { int wv = (int)cs->width + (cs->bbox ? 0 : cp); cl->fix = wv; if (wv > cl->minw) cl->maxw = wv; else cl->maxw = cl->minw; }
        else if (cs->width <= -1000) { cl->pct = (int)(-(cs->width + 1000)); if (cl->pct > 100) cl->pct = 100; }
        if (cs->nowrap) cl->minw = cl->maxw;
        if (cl->cs == 1)
        {   int cc = cl->c; if (cl->minw > p->cmin[cc]) p->cmin[cc] = cl->minw; if (cl->maxw > p->cmax[cc]) p->cmax[cc] = cl->maxw; if (cl->pct > p->cpct[cc]) p->cpct[cc] = cl->pct; if (cl->fix > p->cfix[cc]) p->cfix[cc] = cl->fix; }
    }
    {   /* <col>/<colgroup> widths */
        int cc = 0; MNode *cg;
        for (cg = e->first; cg; cg = cg->next)
        {
            if (cg->type != 1) continue;
            if (!strcmp(cg->tag, "colgroup"))
            {   MNode *col; int any = 0;
                for (col = cg->first; col; col = col->next) if (col->type == 1 && !strcmp(col->tag, "col"))
                {   const char *sp = node_attr(col, "span"); int n = sp ? atoi(sp) : 1, q; any = 1; if (n < 1) n = 1;
                    for (q = 0; q < n && cc < ncols; q++, cc++) { const Style *s2 = col->style; if (s2 && s2->width > 0) { if ((int)s2->width > p->cfix[cc]) p->cfix[cc] = (int)s2->width; if ((int)s2->width > p->cmax[cc]) p->cmax[cc] = (int)s2->width; if (p->cmax[cc] > p->cmin[cc] && 0) p->cmin[cc] = p->cmax[cc]; } else if (s2 && s2->width <= -1000 && !p->cpct[cc]) p->cpct[cc] = (int)(-(s2->width + 1000)); } }
                if (!any) { const char *sp = node_attr(cg, "span"); int n = sp ? atoi(sp) : 1, q; if (n < 1) n = 1; for (q = 0; q < n && cc < ncols; q++, cc++) { const Style *s2 = cg->style; if (s2 && s2->width > 0) { if ((int)s2->width > p->cfix[cc]) p->cfix[cc] = (int)s2->width; if ((int)s2->width > p->cmax[cc]) p->cmax[cc] = (int)s2->width; } else if (s2 && s2->width <= -1000 && !p->cpct[cc]) p->cpct[cc] = (int)(-(s2->width + 1000)); } }
            }
            else if (!strcmp(cg->tag, "col")) { const char *sp = node_attr(cg, "span"); int n = sp ? atoi(sp) : 1, q; if (n < 1) n = 1; for (q = 0; q < n && cc < ncols; q++, cc++) { const Style *s2 = cg->style; if (s2 && s2->width > 0) { if ((int)s2->width > p->cfix[cc]) p->cfix[cc] = (int)s2->width; if ((int)s2->width > p->cmax[cc]) p->cmax[cc] = (int)s2->width; } else if (s2 && s2->width <= -1000 && !p->cpct[cc]) p->cpct[cc] = (int)(-(s2->width + 1000)); } }
        }
    }
    {   /* spanning cells widen the columns they cover (shortest spans first) */
        int span, q, ci2;
        for (span = 2; span <= 64; span++)
            for (i = 0; i < ncell; i++)
            {   TCell *cl = &cells[i]; int inner, sum, d, tot2; if (cl->cs != span) continue;
                inner = (cl->cs - 1) * p->spx;
                sum = 0; for (q = cl->c; q < cl->c + cl->cs; q++) sum += p->cmin[q];
                if (sum + inner < cl->minw) { d = cl->minw - sum - inner; tot2 = 0; for (q = cl->c; q < cl->c + cl->cs; q++) tot2 += p->cmax[q] > 0 ? p->cmax[q] : 1; for (q = cl->c; q < cl->c + cl->cs; q++) p->cmin[q] += (int)((long)d * (p->cmax[q] > 0 ? p->cmax[q] : 1) / tot2); }
                sum = 0; for (q = cl->c; q < cl->c + cl->cs; q++) sum += p->cmax[q];
                if (sum + inner < cl->maxw) { d = cl->maxw - sum - inner; for (q = cl->c; q < cl->c + cl->cs; q++) p->cmax[q] += d / cl->cs; }
                if (cl->pct) for (ci2 = cl->c; ci2 < cl->c + cl->cs; ci2++) if (!p->cpct[ci2]) p->cpct[ci2] = cl->pct / cl->cs;
            }
    }
    for (i = 0; i < ncols; i++) if (p->cmax[i] < p->cmin[i]) p->cmax[i] = p->cmin[i];
    return ncols;
}
static void tbl_sums(const TPlan *p, int *mn, int *mx)
{
    int i, a = 0, b = 0, need = 0; for (i = 0; i < p->ncols; i++) { a += p->cmin[i]; b += p->cmax[i]; if (p->cpct[i] > 0) { int n2 = p->cmax[i] * 100 / p->cpct[i]; if (n2 > need) need = n2; } }
    a += p->spx * (p->ncols + 1); b += p->spx * (p->ncols + 1); if (need > b - p->spx * (p->ncols + 1)) b = need + p->spx * (p->ncols + 1); if (b < a) b = a; *mn = a; *mx = b;
}
static int tbl_metrics(Ctx *c, MNode *e, int *mn, int *mx)
{
    TPlan p;
    if (e->mstamp == g_lay_stamp) { *mn = e->mmin; *mx = e->mmax; return 1; }
    tbl_build(c, e, &p);
    if (p.ncols) tbl_sums(&p, mn, mx); else { *mn = 0; *mx = 0; }
    if (e->style->width > 0) { int wv = (int)e->style->width; if (wv > *mx) *mx = wv; if (wv > *mn && 0) *mn = wv; }
    tbl_free(&p); e->mmin = *mn; e->mmax = *mx; e->mstamp = g_lay_stamp; return 1;
}
/* distributes the table's inner width W over the columns */
static void tbl_widths(const TPlan *p, int W, int *colw)
{
    int n = p->ncols, i, avail = W - p->spx * (n + 1), mn = 0, mx = 0;
    if (avail < 0) avail = 0;
    if (p->fixedlay)
    {   int used = 0, nfree = 0; for (i = 0; i < n; i++) { if (p->cfix[i]) { colw[i] = p->cfix[i]; used += colw[i]; } else if (p->cpct[i]) { colw[i] = p->cpct[i] * avail / 100; used += colw[i]; } else { colw[i] = 0; nfree++; } }
        if (nfree) { int each = (avail - used) / nfree; if (each < 0) each = 0; for (i = 0; i < n; i++) if (!colw[i]) colw[i] = each; }
        else if (used < avail) colw[n - 1] += avail - used;
        return; }
    for (i = 0; i < n; i++) { mn += p->cmin[i]; mx += p->cmax[i]; }
    if (avail <= mn) { for (i = 0; i < n; i++) colw[i] = p->cmin[i]; return; }
    {
        int rem = avail, flex, sumspan = 0, sumcmin = 0, sumP = 0;
        for (i = 0; i < n; i++) sumP += p->cpct[i];
        for (i = 0; i < n; i++) colw[i] = 0;
        for (i = 0; i < n; i++) if (p->cpct[i]) { int pw = (int)((long)p->cpct[i] * avail / (sumP > 100 ? sumP : 100)); colw[i] = pw > p->cmin[i] ? pw : p->cmin[i]; rem -= colw[i]; }
        for (i = 0; i < n; i++) if (!p->cpct[i]) { sumcmin += p->cmin[i]; sumspan += p->cmax[i] - p->cmin[i]; }
        flex = rem - sumcmin;
        if (flex <= 0) { for (i = 0; i < n; i++) if (!p->cpct[i]) colw[i] = p->cmin[i]; }
        else if (flex <= sumspan) { for (i = 0; i < n; i++) if (!p->cpct[i]) colw[i] = p->cmin[i] + (sumspan ? (int)((long)(p->cmax[i] - p->cmin[i]) * flex / sumspan) : 0); }
        else
        {   int left = flex - sumspan, tot = 0, q;
            for (i = 0; i < n; i++) if (!p->cpct[i]) colw[i] = p->cmax[i];
            for (i = 0; i < n; i++) if (!p->cpct[i] && !p->cfix[i]) tot += p->cmax[i] > 0 ? p->cmax[i] : 1;
            if (tot > 0) { for (i = 0; i < n; i++) if (!p->cpct[i] && !p->cfix[i]) colw[i] += (int)((long)left * (p->cmax[i] > 0 ? p->cmax[i] : 1) / tot); }
            else
            {   for (i = 0; i < n; i++) tot += colw[i] > 0 ? colw[i] : 1;
                for (q = 0; q < n; q++) colw[q] += (int)((long)left * (colw[q] > 0 ? colw[q] : 1) / tot); }
        }
        {   int used = 0; for (i = 0; i < n; i++) used += colw[i]; if (used < avail) { int q = n - 1; while (q > 0 && p->cfix[q] && !p->cpct[q] && 0) q--; colw[q] += avail - used; } }
    }
}
/* the box width a table takes (content width incl. spacing) */
static int table_fit(Ctx *c, MNode *e, int cw)
{
    int mn, mx; tbl_metrics(c, e, &mn, &mx);
    if (e->style->width != -1) return cw < mn ? mn : cw;
    { int w = mx < cw ? mx : cw; return w < mn ? mn : w; }
}
static void shift_range(Ctx *c, int o0, int o1, int l0, int l1, int dy)
{
    int q; if (!dy) return;
    for (q = o0; q < o1 && q < c->d->nops; q++) { Op *o = &c->d->ops[q]; o->y += dy; if (o->rad > 0) o->cy += dy; }
    for (q = l0; q < l1 && q < c->d->nlinks; q++) c->d->links[q].y += dy;
}
static void cell_borders(Ctx *c, const Style *st, int cx, int top, int cw, int h, int collapse, int lastc, int lastr)
{
    int bt = (int)st->bw[0], br = (int)st->bw[1], bb = (int)st->bw[2], bl = (int)st->bw[3];
    if (collapse) { if (!lastc) br = 0; if (!lastr) bb = 0; }
    if (bt > 0) rect(c->d, cx, top, cw, bt, BCOL(st, 0));
    if (bb > 0) rect(c->d, cx, top + h - bb, cw, bb, BCOL(st, 2));
    if (bl > 0) rect(c->d, cx, top, bl, h, BCOL(st, 3));
    if (br > 0) rect(c->d, cx + cw - br, top, br, h, BCOL(st, 1));
}
static int table_block(Ctx *c, MNode *e, int x, int y, int w, int *pend)
{
    TPlan p; int *colw, *colx, *rowh, *rowtop, ri, i, ncols, spx, spy, ycur;
    y += *pend; *pend = 0;
    tbl_build(c, e, &p); ncols = p.ncols;
    if (p.caption && p.caption->style && p.caption->style->display != D_NONE) { int pp = 0; y = block(c, p.caption, x, y, w, &pp) + pp; }
    if (!ncols || !p.nrows) { tbl_free(&p); return y; }
    spx = p.spx; spy = p.spy;
    colw = (int *)calloc((size_t)ncols, sizeof(int)); colx = (int *)calloc((size_t)ncols + 1, sizeof(int));
    rowh = (int *)calloc((size_t)p.nrows, sizeof(int)); rowtop = (int *)calloc((size_t)p.nrows + 1, sizeof(int));
    tbl_widths(&p, w, colw);
    { int cx = x + spx; for (i = 0; i < ncols; i++) { colx[i] = cx; cx += colw[i] + spx; } colx[ncols] = cx; }
    ycur = y + spy;
    for (ri = 0; ri < p.nrows; ri++)
    {
        MNode *row = p.rows[ri]; int rbg = -1, rowend_h = 0; int rowx0 = x + spx, roww = colx[ncols] - spx - rowx0;
        rowtop[ri] = ycur;
        if (row->style && row->style->bg && !row->style->vis) { rbg = c->d->nops; rect(c->d, rowx0, ycur, roww, 1, row->style->bg); }
        for (i = 0; i < p.ncell; i++)
        {
            TCell *cl = &p.cells[i]; const Style *st; int cw, pl, pr, pt, p2 = 0, h, cx;
            if (cl->r != ri) continue;
            st = cl->n->style; cx = colx[cl->c]; cw = colx[cl->c + cl->cs - 1] + colw[cl->c + cl->cs - 1] - cx;
            pl = (int)st->padding[3] + (int)st->bw[3]; pr = (int)st->padding[1] + (int)st->bw[1]; pt = (int)st->padding[0] + (int)st->bw[0];
            cl->o0 = c->d->nops; cl->l0 = c->d->nlinks;
            if (st->bg && !st->vis) { cl->bgop = c->d->nops; rect(c->d, cx, ycur, cw, 1, st->bg); }
            if ((st->bgurl || st->grad) && !st->vis) { Op o; memset(&o, 0, sizeof o); o.kind = OP_BGIMG; o.x = cx; o.y = ycur; o.w = cw; o.h = 1; o.node = cl->n; add_op(c->d, o); if (cl->bgop < 0) cl->bgop = c->d->nops - 1; }
            h = children(c, cl->n, cx + pl, ycur + pt, cw - pl - pr, &p2) + p2; h = h - ycur + (int)st->padding[2] + (int)st->bw[2];
            if (st->height > 0) { int hm = (int)st->height + (st->bbox ? 0 : (int)(st->padding[0] + st->padding[2] + st->bw[0] + st->bw[2])); if (hm > h) h = hm; }
            cl->o1 = c->d->nops; cl->l1 = c->d->nlinks; cl->h = h;
            if (cl->rs == 1 && h > rowend_h) rowend_h = h;
        }
        if (row->style && row->style->height > 0 && (int)row->style->height > rowend_h) rowend_h = (int)row->style->height;
        rowh[ri] = rowend_h;
        for (i = 0; i < p.ncell; i++)       /* spanning cells that end in this row may stretch it */
        {   TCell *cl = &p.cells[i]; int last = cl->r + cl->rs - 1, have = 0, r2; if (last != ri || cl->rs == 1 || cl->done) continue;
            for (r2 = cl->r; r2 <= ri; r2++) have += rowh[r2]; have += spy * (cl->rs - 1);
            if (cl->h > have) rowh[ri] += cl->h - have; }
        for (i = 0; i < p.ncell; i++)       /* finish every cell that ends here: vertical-align, background height, borders */
        {   TCell *cl = &p.cells[i]; const Style *st = cl->n->style; int last = cl->r + cl->rs - 1, total = 0, r2, cx, cw, dy = 0;
            if (last != ri || cl->done) continue; cl->done = 1;
            for (r2 = cl->r; r2 <= ri; r2++) total += rowh[r2]; total += spy * (cl->rs - 1);
            cx = colx[cl->c]; cw = colx[cl->c + cl->cs - 1] + colw[cl->c + cl->cs - 1] - cx;
            if (st->tva == 2) dy = (total - cl->h) / 2; else if (st->tva == 3) dy = total - cl->h;
            if (dy > 0) shift_range(c, cl->bgop >= 0 ? cl->bgop + 1 : cl->o0, cl->o1, cl->l0, cl->l1, dy);
            if (cl->bgop >= 0 && cl->bgop < c->d->nops) c->d->ops[cl->bgop].h = total;
            cell_borders(c, st, cx, rowtop[cl->r], cw, total, p.collapse, cl->c + cl->cs >= ncols, cl->r + cl->rs >= p.nrows);
        }
        if (rbg >= 0 && rbg < c->d->nops) c->d->ops[rbg].h = rowh[ri];
        ycur += rowh[ri] + spy;
    }
    free(colw); free(colx); free(rowh); free(rowtop); tbl_free(&p);
    return ycur;
}


/* ---------------------------------------------------------------- flex + grid */
static int tw_tr(Ctx *c, const char *t, int n, const Style *st)   /* text width with text-transform and letter-spacing applied (ASCII letters) */
{
    char b[256]; int i, ls = 0; if (st->lspace != 0) { int q; for (q = 0; q < n; q++) if (((unsigned char)t[q] & 0xC0) != 0x80) ls++; ls = (int)(st->lspace * ls); }
    if (!st->ttrans || n <= 0 || n >= (int)sizeof b) return c->p->text_width(t, n, (int)st->fs, FCODE(st)) + ls;
    for (i = 0; i < n; i++) b[i] = st->ttrans == 1 ? (char)toupper((unsigned char)t[i]) : (st->ttrans == 2 ? (char)tolower((unsigned char)t[i]) : (i == 0 ? (char)toupper((unsigned char)t[i]) : t[i]));
    return c->p->text_width(b, n, (int)st->fs, FCODE(st)) + ls;
}
static int mc(Ctx *c, MNode *e, int depth)
{
    MNode *k; int best = 0, cur = 0;
    if (depth > 40) return 0;
    if (e->type == 1 && (!strcmp(e->tag, "img") || !strcmp(e->tag, "svg") || !strcmp(e->tag, "canvas") || !strcmp(e->tag, "video") || !strcmp(e->tag, "iframe")) && e->style) { int iw = 0, ih; repl_size(c, e, 0, &iw, &ih); return iw; }   /* a replaced element's content size is its own size */
    for (k = e->first; k; k = k->next)
    {
        if (k->type == 3) { int a = 0, b = k->tlen; const char *t = k->text; while (a < b && isspace((unsigned char)t[a])) a++; while (b > a && isspace((unsigned char)t[b - 1])) b--; if (b > a) { int w2 = 0, q = a, sp = c->p->text_width(" ", 1, (int)e->style->fs, FCODE(e->style)); while (q < b) { int s0; while (q < b && isspace((unsigned char)t[q])) q++; s0 = q; while (q < b && !isspace((unsigned char)t[q])) q++; if (q > s0) w2 += tw_tr(c, t + s0, q - s0, e->style) + (w2 ? sp : 0); } cur += w2 + (cur ? sp : 0); } continue; }
        if (k->type != 1 || !k->style || k->style->display == D_NONE || k->style->posabs) continue;
        {
            const Style *s = k->style; int pad = (int)(s->padding[1] + s->padding[3] + s->bw[1] + s->bw[3] + s->margin[1] + s->margin[3]);
            if (!strcmp(k->tag, "br")) { if (cur > best) best = cur; cur = 0; continue; }
            if (!strcmp(k->tag, "img") || !strcmp(k->tag, "svg") || !strcmp(k->tag, "video") || !strcmp(k->tag, "canvas")) { int iw = 0, ih; if (s->width > -1000) repl_size(c, k, 0, &iw, &ih); cur += iw + (int)(s->margin[1] + s->margin[3]); continue; }
            if (!strcmp(k->tag, "input") && node_attr(k, "type") && (!strcasecmp(node_attr(k, "type"), "submit") || !strcasecmp(node_attr(k, "type"), "button") || !strcasecmp(node_attr(k, "type"), "reset"))) { const char *vv = node_attr(k, "value"); if (!vv) vv = "Submit"; cur += (s->width > 0 ? (int)s->width : c->p->text_width(vv, (int)strlen(vv), (int)s->fs, 0) + 16); continue; }
            if (!strcmp(k->tag, "input") && node_attr(k, "type") && (!strcasecmp(node_attr(k, "type"), "hidden"))) continue;
            if (!strcmp(k->tag, "input") || !strcmp(k->tag, "select") || !strcmp(k->tag, "textarea")) { cur += (s->width > 0 ? (int)s->width : 170); continue; }
            if (!strcmp(k->tag, "button")) { int tl = 0; if (k->first && k->first->type == 3 && !k->first->next) tl = c->p->text_width(k->first->text, k->first->tlen, (int)s->fs, 0); else tl = mc(c, k, depth + 1); cur += tl + ((k->first && k->first->type == 3 && !k->first->next) ? 16 : 0) + pad; continue; }       /* a button holding elements (icon + label) is as wide as its content */
            if (is_block_style(s) || (e->style && (e->style->display == D_FLEX || e->style->display == D_GRID)) || (s->ib == 1 && s->width > 0))      /* a flex/grid child is blockified; an inline-block with a set width is that wide */
            {
                int inner = s->width > 0 ? (int)s->width + pad : (s->display == D_TABLE ? ({ int a1, b1; tbl_metrics(c, k, &a1, &b1); b1; }) + pad : mc(c, k, depth + 1) + pad);
                if ((e->style && e->style->display == D_FLEX && !(e->style->fdir & 1)) || (s->ib && !is_block_style(s))) cur += inner + (s->ib && !is_block_style(s) ? 1 : 0);   /* items of a row flex container sit side by side, and an inline-block stays in its line */
                else { if (cur > best) best = cur; cur = 0; if (inner > best) best = inner; }
            }
            else cur += mc(c, k, depth + 1) + pad + (s->ib == 1 ? 1 : 0);       /* inline-block: matches the +1 the line breaker is given */
        }
    }
    if (e->style && e->style->display == D_FLEX && !(e->style->fdir & 1)) { int cnt = 0; for (k = e->first; k; k = k->next) if (k->type == 1 && k->style && k->style->display != D_NONE && !k->style->posabs) cnt++; if (cnt > 1) { best += (int)e->style->gapc * (cnt - 1); cur += (int)e->style->gapc * (cnt - 1); } }
    if (e->style && e->style->display == D_FLEX && !(e->style->fdir & 1)) { int tot = 0; for (k = e->first; k; k = k->next) if (k->type == 1 && k->style && k->style->display != D_NONE && !k->style->posabs && is_block_style(k->style) == 0) tot++; (void)tot; }
    return cur > best ? cur : best;
}


/* per-corner border radii (tl tr br bl): resolve percentages and scale them down together when neighbours overlap, as Firefox's nsRect radii clamping does */
static void set_rc(Op *o, const Style *s, int W, int H)
{
    float r[4], f = 1.0f, t; int k;
    if (!s->hasrc) { o->hasrc = 0; return; }
    for (k = 0; k < 4; k++) { r[k] = s->radc[k] < 0 ? (W < H ? W : H) * -s->radc[k] / 100.0f : s->radc[k]; if (r[k] < 0) r[k] = 0; }
    if (r[0] + r[1] > 0 && (t = (float)W / (r[0] + r[1])) < f) f = t;
    if (r[3] + r[2] > 0 && (t = (float)W / (r[3] + r[2])) < f) f = t;
    if (r[0] + r[3] > 0 && (t = (float)H / (r[0] + r[3])) < f) f = t;
    if (r[1] + r[2] > 0 && (t = (float)H / (r[1] + r[2])) < f) f = t;
    for (k = 0; k < 4; k++) o->rc[k] = (short)(r[k] * f + 0.5f);
    o->hasrc = 1;
}

static void shift_from(Doc *d, int op0, int link0, int dx, int dy)
{
    int i; if (!dx && !dy) return;
    for (i = op0; i < d->nops; i++) { d->ops[i].x += dx; d->ops[i].y += dy; if (d->ops[i].rad > 0) { d->ops[i].cx += dx; d->ops[i].cy += dy; } }
    for (i = link0; i < d->nlinks; i++) { d->links[i].x += dx; d->links[i].y += dy; }
}

typedef struct FI { MNode *n; int base, hyp, outer, ml, mr, pw, h, op0, link0, op1, link1, minm, maxm, target, frozen, ash, nat; float grow, shrink; } FI;

/* lays one item at (x,y) with outer width ow; returns the bottom y (margin included) */
static int item_layout(Ctx *c, MNode *k, int x, int y, int ow, int *op0)
{
    const Style *s = k->style; int pend = 0, yy; *op0 = c->d->nops;
    if (k->type == 1 && (is_block_style(s) || s->ib == 2 || (k->parent && k->parent->style && (k->parent->style->display == D_FLEX || k->parent->style->display == D_GRID) && !s->posabs) || !strcmp(k->tag, "img") || !strcmp(k->tag, "svg") || !strcmp(k->tag, "canvas") || !strcmp(k->tag, "video"))) { c->forcew = ow; yy = block(c, k, x, y, ow, &pend); c->forcew = -1; return yy + pend; }
    {   Run r; int ps = 0; MNode tmp; memset(&r, 0, sizeof r); memset(&tmp, 0, sizeof tmp); tmp.type = 1; tmp.tag = "#anon"; tmp.style = k->parent ? k->parent->style : s; tmp.first = k;
        { MNode *nx = k->next; k->next = NULL; collect_inline(c, &tmp, &r, NULL, &ps, 0); k->next = nx; }
        yy = r.n ? layout_lines(c, &r, x, y, ow, 0, 0, 0) : y; free(r.a); return yy; }
}

/* CSS Flexbox section 9.7 "resolve flexible lengths" (the algorithm in Firefox's nsFlexContainerFrame / servo): grow or shrink by the flex factors, freeze items that
   hit their min/max, and repeat until nothing is violated. Sizes are border-box; margins are outside them. avail is the container's inner main size. */
static void fx_resolve(FI *it, int i, int j, int avail, int gap)
{
    int k, cnt = j - i, pass; double sumhyp = 0; int grow;
    for (k = i; k < j; k++) { int h = it[k].base; if (h > it[k].maxm) h = it[k].maxm; if (h < it[k].minm) h = it[k].minm; if (h < 0) h = 0; it[k].hyp = h; sumhyp += h + it[k].ml + it[k].mr; }
    sumhyp += (double)gap * (cnt - 1); grow = sumhyp < avail;
    for (k = i; k < j; k++) { it[k].target = it[k].hyp; it[k].frozen = grow ? (it[k].grow <= 0 || it[k].base > it[k].hyp) : (it[k].shrink <= 0 || it[k].base < it[k].hyp); }
    for (pass = 0; pass <= cnt; pass++)
    {
        double used = (double)gap * (cnt - 1), tf = 0, fr; int any = 0; double viol = 0;
        for (k = i; k < j; k++) { used += (it[k].frozen ? it[k].target : it[k].base) + it[k].ml + it[k].mr; if (!it[k].frozen) { any = 1; tf += grow ? it[k].grow : it[k].shrink * it[k].base; } }
        if (!any) break;
        fr = avail - used;
        if (grow && tf < 1) { double sc = (double)(avail - used) * 0 + (double)fr * tf; if (sc < fr) fr = sc; }       /* flex factors summing to <1 take only that share of the free space */
        { double tg[64]; int viol_ct = 0; (void)viol_ct;
          for (k = i; k < j; k++) if (!it[k].frozen)
          {   double t = it[k].base, ratio;
              if (grow) { ratio = tf > 0 ? it[k].grow / (tf < 1 ? 1.0 : tf) : 0; t += fr * ratio; }
              else { double sc = it[k].shrink * it[k].base; ratio = tf > 0 ? sc / tf : 0; t += fr * ratio; }
              if (t < 0) t = 0; if (k - i < 64) tg[k - i] = t; it[k].target = (int)(t + 0.5);
              { int cl = it[k].target; if (cl > it[k].maxm) cl = it[k].maxm; if (cl < it[k].minm) cl = it[k].minm; viol += cl - it[k].target; it[k].hyp = cl; } }
          for (k = i; k < j; k++) if (!it[k].frozen)
          {   int dv = it[k].hyp - it[k].target;
              if (viol == 0 || (viol > 0 && dv > 0) || (viol < 0 && dv < 0)) { it[k].frozen = 1; it[k].target = it[k].hyp; } } }
    }
    for (k = i; k < j; k++) { it[k].target = it[k].frozen ? it[k].target : it[k].target; if (it[k].target > it[k].maxm) it[k].target = it[k].maxm; if (it[k].target < it[k].minm) it[k].target = it[k].minm; }
}
static void fx_shift(Ctx *c, int op0, int op1, int lk0, int lk1, int dx, int dy)
{
    int q; if (!dx && !dy) return;
    for (q = op0; q < op1; q++) { Op *o = &c->d->ops[q]; o->x += dx; o->y += dy; if (o->rad > 0) { o->cx += dx; o->cy += dy; } }       /* the corner box of a rounded op moves with it */
    for (q = lk0; q < lk1; q++) { c->d->links[q].x += dx; c->d->links[q].y += dy; }
}
static int fx_pct_h(Ctx *c, const Style *s) { if (s->height >= 0) return (int)s->height; if (s->height <= -1000 && c->parh >= 0) return (int)((-(s->height + 1000)) * c->parh / 100.0f); return -1; }

static int flex_layout(Ctx *c, MNode *e, int x, int y, int w, int *pend)
{
    const Style *s = e->style; FI *it; int n = 0, cap = 0, i, col = (s->fdir & 1), rev = ((s->fdir & 2) != 0) ^ (s->rtl && !(s->fdir & 1)), gapc = (int)s->gapc, gapr = (int)s->gapr, cy = y, jm = s->justify; MNode *k;
    int vpad = s->bbox ? (int)(s->padding[0] + s->padding[2] + s->bw[0] + s->bw[2]) : 0, hdef, mincont = (int)s->minh - vpad;
    (void)pend;
    for (k = e->first; k; k = k->next) cap++;
    it = (FI *)calloc((size_t)cap + 1, sizeof(FI));
    for (k = e->first; k; k = k->next)
    {
        const Style *ks;
        if (k->type == 3) { int a; for (a = 0; a < k->tlen && isspace((unsigned char)k->text[a]); a++); if (a == k->tlen) continue; }
        if (k->type == 1) { ks = k->style; if (!ks || ks->display == D_NONE) continue;
            if (ks->posabs) { int dup = 0, q; for (q = 0; q < c->pqn; q++) if (c->pq[q].n == k) dup = 1; if (!dup && c->pqn < 96) { c->pq[c->pqn].n = k; c->pq[c->pqn].sx = x; c->pq[c->pqn].sy = y; c->pq[c->pqn].done = 0; c->pqn++; } continue; } }       /* an out-of-flow child still has to be positioned */
        it[n].n = k; n++;
    }
    if (!n) { free(it); return y; }
    { int a, b; for (a = 1; a < n; a++) { FI t = it[a]; int oa = t.n->type == 1 && t.n->style ? t.n->style->order : 0; for (b = a - 1; b >= 0 && (it[b].n->type == 1 && it[b].n->style ? it[b].n->style->order : 0) > oa; b--) it[b + 1] = it[b]; it[b + 1] = t; } }
    if (rev) { for (i = 0; i < n / 2; i++) { FI t = it[i]; it[i] = it[n - 1 - i]; it[n - 1 - i] = t; } if (jm == 0) jm = 2; else if (jm == 2) jm = 0; }
    hdef = fx_pct_h(c, s); if (hdef >= 0) hdef -= vpad; if (hdef < 0 && mincont <= 0) mincont = -1;
    for (i = 0; i < n; i++)
    {
        MNode *m = it[i].n; const Style *ks = m->type == 1 ? m->style : s; int pl = (int)(ks->padding[1] + ks->padding[3] + ks->bw[1] + ks->bw[3]);
        it[i].ml = m->type == 1 ? (int)ks->margin[3] : 0; it[i].mr = m->type == 1 ? (int)ks->margin[1] : 0; it[i].pw = pl;
        it[i].grow = m->type == 1 ? ks->grow : 0; it[i].shrink = m->type == 1 ? ks->shrink : 1; it[i].maxm = 1 << 28; it[i].minm = 0;
        if (col) continue;
        if (m->type == 1 && ks->basis >= 0) it[i].base = (int)ks->basis + (ks->bbox ? 0 : pl);
        else if (m->type == 1 && ks->basis <= -1000) it[i].base = (int)((-(ks->basis + 1000)) * w / 100.0f) + (ks->bbox ? 0 : pl);
        else if (m->type == 1 && ks->width > 0) it[i].base = (int)ks->width + (ks->bbox ? 0 : pl);
        else if (m->type == 1 && ks->width <= -1000) it[i].base = (int)((-(ks->width + 1000)) * w / 100.0f) + (ks->bbox ? 0 : pl);
        else it[i].base = mc(c, m, 0) + pl + (m->type == 3 ? c->p->text_width(m->text, m->tlen, (int)s->fs, 0) : 0);
        if (m->type == 1 && ks->maxw != -1) it[i].maxm = rw_mx(ks, w) + (ks->bbox ? 0 : pl);
        if (m->type == 1 && ks->minw > 0) it[i].minm = (int)ks->minw + (ks->bbox ? 0 : pl);
        else if (m->type == 1 && ks->ovh == 0 && ks->display != D_TABLE && strcmp(m->tag, "img") && strcmp(m->tag, "svg") && strcmp(m->tag, "canvas") && strcmp(m->tag, "video") && strcmp(m->tag, "input") && strcmp(m->tag, "button") && strcmp(m->tag, "select") && strcmp(m->tag, "textarea"))
        {   int am = minc(c, m, 0) + pl; if ((ks->width > 0 || ks->basis >= 0) && am > it[i].base) am = it[i].base; it[i].minm = am; }     /* the automatic minimum size: the content, but never more than a size the author gave */
        if (it[i].minm > it[i].maxm) it[i].maxm = it[i].minm;
        it[i].outer = it[i].base + it[i].ml + it[i].mr;
    }
    if (col)
    {   /* ---- column: the main axis is vertical ---- */
        int avail, o0, tot = 0, pq = c->pqn, nfl = c->nfl, ops = c->d->nops, lks = c->d->nlinks, free_sp, between = 0, start = 0, autos = 0, ay = 0; int *ow = (int *)calloc((size_t)n, sizeof(int)), *dx = (int *)calloc((size_t)n, sizeof(int));
        for (i = 0; i < n; i++)      /* cross size (width) of each item, then its natural height by laying it out and throwing the result away */
        {
            MNode *m = it[i].n; const Style *ks = m->type == 1 ? m->style : s; int al = ks->alignself && ks->alignself != 4 ? ks->alignself : s->alignit, cw = w, bw0;
            ow[i] = w; dx[i] = 0;
            if (m->type == 1 && (ks->mauto_l || ks->mauto_r || al || (ks->width > 0 && !(ks->alignself == 4)))) {
                bw0 = ks->width > 0 ? (int)ks->width + (ks->bbox ? 0 : it[i].pw) + it[i].ml + it[i].mr : mc(c, m, 0) + it[i].pw + it[i].ml + it[i].mr;
                if (ks->width <= -1000) bw0 = (int)((-(ks->width + 1000)) * w / 100.0f) + (ks->bbox ? 0 : it[i].pw) + it[i].ml + it[i].mr;
                if (bw0 < cw) cw = bw0; if (ks->width == -1 && !ks->mauto_l && !ks->mauto_r && !al) cw = w;
                ow[i] = cw; if (ks->mauto_l && ks->mauto_r) dx[i] = (w - cw) / 2; else if (ks->mauto_l) dx[i] = w - cw; else if (al == 2) dx[i] = (w - cw) / 2; else if (al == 3) dx[i] = w - cw; }
            { int b0 = item_layout(c, m, x + dx[i], cy, ow[i], &o0); it[i].nat = b0 - cy; c->d->nops = ops; c->d->nlinks = lks; c->pqn = pq; c->nfl = nfl; }
            { int mt = m->type == 1 ? (int)ks->margin[0] : 0, mb = m->type == 1 ? (int)ks->margin[2] : 0; it[i].ml = mt; it[i].mr = mb;       /* margins along the main axis are the top and bottom ones */
              it[i].base = it[i].nat - (it[i].nat >= mt + mb ? 0 : 0); if (m->type == 1 && ks->mauto_t) autos++; if (m->type == 1 && ks->mauto_b) autos++; (void)bw0;
              if (m->type == 1 && ks->basis >= 0) it[i].base = (int)ks->basis + (ks->bbox ? 0 : (int)(ks->padding[0] + ks->padding[2] + ks->bw[0] + ks->bw[2])) + mt + mb;
              else if (m->type == 1 && ks->height > 0) it[i].base = (int)ks->height + (ks->bbox ? 0 : (int)(ks->padding[0] + ks->padding[2] + ks->bw[0] + ks->bw[2])) + mt + mb;
              it[i].base -= mt + mb; if (it[i].base < 0) it[i].base = 0;
              it[i].minm = (m->type == 1 && ks->minh > 0) ? (int)ks->minh + (ks->bbox ? 0 : (int)(ks->padding[0] + ks->padding[2] + ks->bw[0] + ks->bw[2])) : ((m->type == 1 && ks->ovh == 1) ? 0 : it[i].base);
              if (m->type == 1 && ks->height > 0 && ks->basis < 0) it[i].minm = 0;
              it[i].maxm = (m->type == 1 && ks->maxh > 0) ? (int)ks->maxh + (ks->bbox ? 0 : (int)(ks->padding[0] + ks->padding[2] + ks->bw[0] + ks->bw[2])) : (1 << 28);
              if (it[i].minm > it[i].maxm) it[i].maxm = it[i].minm; }
            tot += it[i].base + it[i].ml + it[i].mr;
        }
        tot += gapr * (n - 1);
        if (s->fwrap && hdef >= 0 && tot > hdef && n > 1)
        {   /* flex-direction: column with wrapping: fill a column down to the height, then start the next one beside it */
            int gi = 0, cx0 = x, maxb = cy, k;
            while (gi < n)
            {   int gj = gi, sum = 0, colw = 0, cyy = y;
                while (gj < n) { int add = it[gj].base + it[gj].ml + it[gj].mr + (gj > gi ? gapr : 0); if (gj > gi && sum + add > hdef) break; sum += add; gj++; }
                for (k = gi; k < gj; k++)
                {   MNode *m = it[k].n; const Style *ks = m->type == 1 ? m->style : s; int hm = m->type == 1 ? (int)(ks->margin[1] + ks->margin[3]) : 0;
                    int cwid = (m->type == 1 && ks->width > 0) ? (int)ks->width + (ks->bbox ? 0 : it[k].pw) : mc(c, m, 0) + it[k].pw;
                    if (cwid > w) cwid = w; ow[k] = cwid + hm; if (ow[k] > colw) colw = ow[k]; }
                for (k = gi; k < gj; k++)
                {   MNode *m = it[k].n; int b2; c->forceh = -1;
                    b2 = item_layout(c, m, cx0, cyy, colw, &o0); (void)b2;
                    cyy += it[k].base + it[k].ml + it[k].mr + gapr; }
                if (cyy - gapr > maxb) maxb = cyy - gapr;
                cx0 += colw + gapc; gi = gj;
            }
            free(ow); free(dx); free(it); return y + hdef > maxb ? y + hdef : maxb;
        }
        avail = hdef >= 0 ? hdef : tot; if (mincont > avail) avail = mincont;
        if (avail > tot || avail < tot) fx_resolve(it, 0, n, avail, gapr);
        else for (i = 0; i < n; i++) it[i].target = it[i].base;
        { int used = gapr * (n - 1); for (i = 0; i < n; i++) used += it[i].target + it[i].ml + it[i].mr; free_sp = avail - used; }
        if (free_sp > 0 && autos) { int share = free_sp / autos; for (i = 0; i < n; i++) { const Style *ks = it[i].n->type == 1 ? it[i].n->style : s; if (it[i].n->type == 1) { if (ks->mauto_t) it[i].ml += share; if (ks->mauto_b) it[i].mr += share; } } free_sp = 0; }
        if (free_sp > 0 || (free_sp < 0 && (jm == 1 || jm == 2 || jm == 4 || jm == 5)))
        {   if (jm == 1) start = free_sp / 2; else if (jm == 2) start = free_sp; else if (jm == 3 && n > 1 && free_sp > 0) between = free_sp / (n - 1); else if (jm == 4 && free_sp > 0) { between = free_sp / n; start = between / 2; } else if (jm == 5 && free_sp > 0) { between = free_sp / (n + 1); start = between; } }
        cy = y + start;
        for (i = 0; i < n; i++)
        {
            MNode *m = it[i].n; const Style *ks = m->type == 1 ? m->style : s; int bottom, fh = -1, mt = it[i].ml, mbm = it[i].mr;
            if (m->type == 1 && it[i].target > it[i].nat - (int)ks->margin[0] - (int)ks->margin[2] && ks->height < 0) fh = it[i].target; else if (m->type == 1 && it[i].target != it[i].nat - (int)ks->margin[0] - (int)ks->margin[2] && ks->height < 0) fh = -1;
            (void)ay; c->forceh = (m->type == 1 && (is_block_style(ks) || ks->ib == 2) && fh >= 0) ? fh : -1;
            bottom = item_layout(c, m, x + dx[i], cy + (mt - (m->type == 1 ? (int)ks->margin[0] : 0)), ow[i], &o0); c->forceh = -1; (void)bottom;
            cy += it[i].target + mt + mbm + between + (i + 1 < n ? gapr : 0);
        }
        free(ow); free(dx); free(it); return (hdef >= 0 || mincont > 0) && y + avail > cy ? y + avail : cy;
    }
    /* ---- row: lines, then every line resolved and laid out ---- */
    {
        int *lop0 = NULL, *lop1 = NULL, *llk0 = NULL, *llk1 = NULL, *lh = NULL, nl = 0, lcap = 0, line_y0 = y, k2; int sing_h = -1;
        i = 0; cy = y;
        if (!s->fwrap) { sing_h = hdef >= 0 ? hdef : -1; if (mincont > sing_h) sing_h = mincont; }
        while (i < n)
        {
            int j = i, cnt = 0, line_h = 0, lx, free_sp, autos = 0, o0, rop0, rlk0, rpq, rnfl, need = 0, pass; double sum = 0;
            while (j < n)
            {   int hy = it[j].base; double add; if (hy > it[j].maxm) hy = it[j].maxm; if (hy < it[j].minm) hy = it[j].minm;
                add = hy + it[j].ml + it[j].mr + (cnt ? gapc : 0);
                if (cnt && s->fwrap && sum + add > w) break;
                sum += add; cnt++; j++; }
            fx_resolve(it, i, j, w, gapc);
            { int used = gapc * (cnt - 1); for (k2 = i; k2 < j; k2++) used += it[k2].target + it[k2].ml + it[k2].mr; free_sp = w - used; }
            for (k2 = i; k2 < j; k2++) { const Style *ks = it[k2].n->type == 1 ? it[k2].n->style : s; it[k2].ash = 0; if (it[k2].n->type == 1) { if (ks->mauto_l) autos++; if (ks->mauto_r) autos++; } }
            if (free_sp > 0 && autos) { int share = free_sp / autos, rem = free_sp - share * autos; for (k2 = i; k2 < j; k2++) { const Style *ks = it[k2].n->type == 1 ? it[k2].n->style : s; if (it[k2].n->type == 1) { if (ks->mauto_l) { it[k2].ash += share + (rem > 0 ? 1 : 0); if (rem > 0) rem--; } if (ks->mauto_r) { it[k2].ash += share + (rem > 0 ? 1 : 0); if (rem > 0) rem--; } } } free_sp = 0; }
            lx = x; { int between = 0;
              if (free_sp != 0 && !autos)
              {   if (jm == 1) lx += free_sp / 2; else if (jm == 2) lx += free_sp; else if (free_sp > 0) { if (jm == 3 && cnt > 1) between = free_sp / (cnt - 1); else if (jm == 4) { between = free_sp / cnt; lx += between / 2; } else if (jm == 5) { between = free_sp / (cnt + 1); lx += between; } }
                  else if (jm == 4 || jm == 5) lx += free_sp / 2; }
              /* the slots: item k starts at it[k].link0 repurposed as its x */
              for (k2 = i; k2 < j; k2++) { const Style *ks = it[k2].n->type == 1 ? it[k2].n->style : s; int lead = 0; if (it[k2].n->type == 1 && ks->mauto_l) lead = it[k2].ash / (ks->mauto_r ? 2 : 1);
                  it[k2].outer = it[k2].target + it[k2].ml + it[k2].mr; it[k2].frozen = lx + lead; lx += it[k2].outer + it[k2].ash + gapc + between; } }
            rop0 = c->d->nops; rlk0 = c->d->nlinks; rpq = c->pqn; rnfl = c->nfl;
            for (pass = 0; pass < 2; pass++)
            {
                if (pass == 1) { if (!need) break; c->d->nops = rop0; c->d->nlinks = rlk0; c->pqn = rpq; c->nfl = rnfl; }
                for (k2 = i; k2 < j; k2++)
                {
                    int bottom; const Style *ks = it[k2].n->type == 1 ? it[k2].n->style : s; int al = (it[k2].n->type == 1 && ks->alignself) ? (ks->alignself == 4 ? 0 : ks->alignself) : s->alignit;
                    if (pass == 1 && it[k2].n->type == 1 && al == 0 && ks->height < 0 && !ks->mauto_t && !ks->mauto_b && it[k2].h < line_h && (is_block_style(ks) || ks->ib == 2 || (it[k2].n->parent && it[k2].n->parent->style && it[k2].n->parent->style->display == D_FLEX)))
                        c->forceh = line_h - (int)ks->margin[0] - (int)ks->margin[2];
                    it[k2].link0 = c->d->nlinks;
                    bottom = item_layout(c, it[k2].n, it[k2].frozen, cy, it[k2].outer, &o0); c->forceh = -1;
                    it[k2].op0 = o0; it[k2].op1 = c->d->nops; it[k2].link1 = c->d->nlinks;
                    if (pass == 0) { it[k2].h = bottom - cy; if (it[k2].h > line_h) line_h = it[k2].h; }
                }
                if (pass == 0)
                {   if (!s->fwrap && sing_h > line_h) line_h = sing_h;
                    for (k2 = i; k2 < j; k2++) { const Style *ks = it[k2].n->type == 1 ? it[k2].n->style : s; int al = (it[k2].n->type == 1 && ks->alignself) ? (ks->alignself == 4 ? 0 : ks->alignself) : s->alignit;
                        if (it[k2].n->type == 1 && al == 0 && ks->height < 0 && !ks->mauto_t && !ks->mauto_b && it[k2].h < line_h && (is_block_style(ks) || ks->ib == 2 || (it[k2].n->parent && it[k2].n->parent->style && it[k2].n->parent->style->display == D_FLEX))) need = 1; } }
            }
            for (k2 = i; k2 < j; k2++)       /* cross-axis placement inside the line: start/centre/end, auto margins on top/bottom */
            {
                const Style *ks = it[k2].n->type == 1 ? it[k2].n->style : s; int al = (it[k2].n->type == 1 && ks->alignself) ? (ks->alignself == 4 ? 0 : ks->alignself) : s->alignit, dy = 0, fr = line_h - it[k2].h;
                if (it[k2].n->type == 1 && ks->mauto_t && ks->mauto_b) dy = fr / 2; else if (it[k2].n->type == 1 && ks->mauto_t) dy = fr; else if (it[k2].n->type == 1 && ks->mauto_b) dy = 0;
                else if (al == 2) dy = fr / 2; else if (al == 3) dy = fr;
                if (dy > 0) fx_shift(c, it[k2].op0, it[k2].op1, it[k2].link0, it[k2].link1, 0, dy);
            }
            if (nl == lcap) { lcap = lcap ? lcap * 2 : 8; lop0 = (int *)realloc(lop0, (size_t)lcap * sizeof(int)); lop1 = (int *)realloc(lop1, (size_t)lcap * sizeof(int)); llk0 = (int *)realloc(llk0, (size_t)lcap * sizeof(int)); llk1 = (int *)realloc(llk1, (size_t)lcap * sizeof(int)); lh = (int *)realloc(lh, (size_t)lcap * sizeof(int)); }
            lop0[nl] = rop0; lop1[nl] = c->d->nops; llk0[nl] = rlk0; llk1[nl] = c->d->nlinks; lh[nl] = line_h; nl++;
            cy += line_h; i = j; if (i < n) cy += gapr;
        }
        if (s->fwrap && nl > 0 && (hdef >= 0 || mincont > 0))      /* several lines in a box with a set height: align-content decides where the lines go */
        {
            int tot = gapr * (nl - 1), l, free2, off = 0, gap2 = 0, ac = s->alignc, avail = hdef >= 0 ? hdef : mincont, top = y;
            for (l = 0; l < nl; l++) tot += lh[l];
            free2 = avail - tot;
            if (free2 > 0) { if (ac == 1) off = free2 / 2; else if (ac == 2) off = free2; else if (ac == 3 && nl > 1) gap2 = free2 / (nl - 1); else if (ac == 4) { gap2 = free2 / nl; off = gap2 / 2; } else if (ac == 5) { gap2 = free2 / (nl + 1); off = gap2; } else if (ac == 0) { gap2 = 0; } }
            if (s->fwrap == 2) { int pos = top + off + (ac == 6 || ac == 0 ? (free2 > 0 && ac != 6 && ac != 0 ? 0 : 0) : 0), l2; int t2 = top; int *oldtop = (int *)calloc((size_t)nl, sizeof(int)); int acc = top; for (l2 = 0; l2 < nl; l2++) { oldtop[l2] = acc; acc += lh[l2] + gapr; }
                acc = pos; for (l2 = nl - 1; l2 >= 0; l2--) { fx_shift(c, lop0[l2], lop1[l2], llk0[l2], llk1[l2], 0, acc - oldtop[l2]); acc += lh[l2] + gapr + gap2; } free(oldtop); (void)t2; }
            else { int acc = off; for (l = 0; l < nl; l++) { fx_shift(c, lop0[l], lop1[l], llk0[l], llk1[l], 0, acc); acc += gap2; } }
            if (free2 > 0 && (ac == 0 || ac == 6) == 0) cy = y + avail;
        }
        else if (s->fwrap == 2 && nl > 1)
        {   int l2, acc = y, *oldtop = (int *)calloc((size_t)nl, sizeof(int)), a2 = y; for (l2 = 0; l2 < nl; l2++) { oldtop[l2] = a2; a2 += lh[l2] + gapr; }
            for (l2 = nl - 1; l2 >= 0; l2--) { fx_shift(c, lop0[l2], lop1[l2], llk0[l2], llk1[l2], 0, acc - oldtop[l2]); acc += lh[l2] + gapr; } free(oldtop); }
        free(lop0); free(lop1); free(llk0); free(llk1); free(lh); (void)line_y0;
    }
    free(it); (void)shift_from; return cy;
}

static const char *gskip_ws(const char *p) { while (*p && isspace((unsigned char)*p)) p++; return p; }
/* ---------------------------------------------------------------- CSS Grid */
#define GMAXT 128
typedef struct GT { int mink, maxk; float minv, maxv; int fit, auto_rep; } GT;     /* kinds: 0 px, 1 percent, 2 fr, 3 auto, 4 min-content, 5 max-content, 6 fit-content(limit) */
typedef struct GLine { char name[40]; int idx; } GLine;
typedef struct GDef { GT t[GMAXT]; int n; GLine ln[96]; int nln; } GDef;
typedef struct GArea { char name[40]; int r0, c0, r1, c1; } GArea;
typedef struct GItem { MNode *n; int rs, re, cs, ce, rspan, cspan, placed, minw, maxw, h, o0, o1, l0, l1, x, w, done, order, ow, ox; } GItem;

static int g_term(const char *s, size_t L, float fs, int *kind, float *v)
{
    char b[64]; float px; int pc; if (L > 63) L = 63; memcpy(b, s, L); b[L] = 0;
    if (!strcmp(b, "auto")) { *kind = 3; *v = 0; return 1; } if (!strcmp(b, "min-content")) { *kind = 4; *v = 0; return 1; } if (!strcmp(b, "max-content")) { *kind = 5; *v = 0; return 1; }
    if (L > 2 && !strcmp(b + L - 2, "fr")) { *kind = 2; *v = (float)atof(b); return 1; }
    if (css_len(b, fs, &px, &pc)) { *kind = pc ? 1 : 0; *v = px; return 1; }
    *kind = 3; *v = 0; return 0;
}
/* one track from text at p (advances p); returns 0 at the end */
static const char *g_track(const char *p, float fs, GT *t)
{
    const char *q; size_t L;
    p = gskip_ws(p); if (!*p) return NULL;
    memset(t, 0, sizeof *t);
    if (!strncmp(p, "minmax(", 7))
    {   const char *a = p + 7, *comma = NULL, *e; int d = 1; for (e = a; *e && d; e++) { if (*e == '(') d++; else if (*e == ')') { d--; if (!d) break; } else if (*e == ',' && d == 1 && !comma) comma = e; }
        if (comma) { const char *a1 = gskip_ws(a), *a2 = comma, *b1 = gskip_ws(comma + 1), *b2 = e; while (a2 > a1 && isspace((unsigned char)a2[-1])) a2--; while (b2 > b1 && isspace((unsigned char)b2[-1])) b2--;
            g_term(a1, (size_t)(a2 - a1), fs, &t->mink, &t->minv); g_term(b1, (size_t)(b2 - b1), fs, &t->maxk, &t->maxv); if (t->mink == 2) t->mink = 3; }
        return *e ? e + 1 : e; }
    if (!strncmp(p, "fit-content(", 12)) { const char *e = strchr(p, ')'); float v = 0; int k; t->mink = 3; if (e) g_term(p + 12, (size_t)(e - p - 12), fs, &k, &v); t->maxk = 6; t->maxv = v; return e ? e + 1 : p + strlen(p); }
    q = p; while (*q && !isspace((unsigned char)*q)) q++; L = (size_t)(q - p);
    g_term(p, L, fs, &t->maxk, &t->maxv);
    if (t->maxk == 2) { t->mink = 3; t->minv = 0; } else { t->mink = t->maxk; t->minv = t->maxv; if (t->maxk == 3 || t->maxk == 4 || t->maxk == 5) t->mink = t->maxk; }
    return q;
}
static void g_defparse(const char *s, float fs, int avail, int gap, GDef *d)
{
    const char *p = s; d->n = 0; d->nln = 0;
    if (!s) return;
    while (*p && d->n < GMAXT - 1)
    {
        p = gskip_ws(p); if (!*p) break;
        if (*p == '[') { const char *e = strchr(p, ']'); const char *q; if (!e) break; q = p + 1;
            while (q < e) { const char *b; q = gskip_ws(q); if (q >= e) break; b = q; while (q < e && !isspace((unsigned char)*q)) q++; if (d->nln < 96) { size_t L = (size_t)(q - b); if (L > 39) L = 39; memcpy(d->ln[d->nln].name, b, L); d->ln[d->nln].name[L] = 0; d->ln[d->nln].idx = d->n; d->nln++; } }
            p = e + 1; continue; }
        if (!strncmp(p, "subgrid", 7)) { d->n = 0; return; }
        if (!strncmp(p, "repeat(", 7))
        {   const char *a = p + 7, *comma = strchr(a, ','), *e; int d1 = 1, cnt = 1, autoR = 0, fit = 0, k, tn = 0; GT tt[GMAXT]; char inner[1200]; size_t il;
            for (e = a; *e && d1; e++) { if (*e == '(') d1++; else if (*e == ')') { d1--; if (!d1) break; } }
            if (!comma || comma > e) break;
            { char cb[24]; size_t cl = (size_t)(comma - a); if (cl > 23) cl = 23; memcpy(cb, a, cl); cb[cl] = 0; { char *q2 = cb; while (isspace((unsigned char)*q2)) q2++; if (!strncmp(q2, "auto-fill", 9)) autoR = 1; else if (!strncmp(q2, "auto-fit", 8)) { autoR = 1; fit = 1; } else cnt = atoi(q2); } }
            il = (size_t)(e - comma - 1); if (il > 1199) il = 1199; memcpy(inner, comma + 1, il); inner[il] = 0;
            { const char *q = inner; GT t1; int lnb = d->nln; (void)lnb;
              while (tn < GMAXT && (q = g_track(q, fs, &t1))) { tt[tn++] = t1; } }
            if (autoR)
            {   float sum = 0; for (k = 0; k < tn; k++) sum += (tt[k].mink == 0 ? tt[k].minv : (tt[k].mink == 1 ? tt[k].minv * avail / 100.0f : 0)) > 0 ? (tt[k].mink == 0 ? tt[k].minv : tt[k].minv * avail / 100.0f) : (tt[k].maxk == 0 ? tt[k].maxv : 0);
                if (sum < 1) sum = 1; cnt = (int)((avail + gap) / (sum + gap * tn)); if (cnt < 1) cnt = 1; if (cnt > 60) cnt = 60; }
            if (cnt < 1) cnt = 1; if (cnt > 100) cnt = 100;
            { int rr, kk; for (rr = 0; rr < cnt && d->n + tn < GMAXT; rr++) for (kk = 0; kk < tn; kk++) { d->t[d->n] = tt[kk]; d->t[d->n].fit = fit; d->n++; } }
            p = *e ? e + 1 : e; continue; }
        { GT t1; const char *np = g_track(p, fs, &t1); if (!np || np == p) break; d->t[d->n++] = t1; p = np; }
    }
}
static void g_areas(const char *s, GArea *ar, int *nar, int *nr, int *nc)
{
    const char *p = s; int row = 0; *nar = 0; *nr = 0; *nc = 0;
    if (!s) return;
    while (*p)
    {
        while (*p && *p != '"' && *p != '\'') p++;
        if (!*p) break;
        { char q = *p++; int col = 0; while (*p && *p != q)
          {   char nm[40]; size_t L = 0; while (*p && isspace((unsigned char)*p) && *p != q) p++; if (*p == q) break;
              while (*p && *p != q && !isspace((unsigned char)*p) && L < 39) nm[L++] = *p++; nm[L] = 0;
              if (strcmp(nm, ".") && nm[0] && *nar < 64)
              {   int k, f = -1; for (k = 0; k < *nar; k++) if (!strcmp(ar[k].name, nm)) f = k;
                  if (f < 0) { f = (*nar)++; snprintf(ar[f].name, 40, "%s", nm); ar[f].r0 = row; ar[f].c0 = col; ar[f].r1 = row + 1; ar[f].c1 = col + 1; }
                  else { if (row + 1 > ar[f].r1) ar[f].r1 = row + 1; if (col + 1 > ar[f].c1) ar[f].c1 = col + 1; } }
              col++; }
          if (col > *nc) *nc = col; if (*p == q) p++; row++; }
    }
    *nr = row;
}
/* parses one placement part ("3", "span 2", "-1", "name", "name 2", "auto") -> kind 0 auto, 1 line idx (0-based), 2 span */
static void g_part(const char *s, size_t L, const GDef *def, const GArea *ar, int nar, int isrow, int isend, int ntracks, int *kind, int *val)
{
    char b[64]; char *p; if (L > 63) L = 63; memcpy(b, s, L); b[L] = 0; p = b; while (isspace((unsigned char)*p)) p++;
    { size_t k = strlen(p); while (k && isspace((unsigned char)p[k - 1])) p[--k] = 0; }
    *kind = 0; *val = 0;
    if (!*p || !strcmp(p, "auto")) return;
    if (!strncmp(p, "span", 4)) { int n = atoi(p + 4); if (n < 1) { const char *q = gskip_ws(p + 4); if (*q && !isdigit((unsigned char)*q)) n = 1; } *kind = 2; *val = n < 1 ? 1 : n; return; }
    if (isdigit((unsigned char)*p) || *p == '-' || *p == '+') { int n = atoi(p); if (n > 0) { *kind = 1; *val = n - 1; } else if (n < 0) { *kind = 1; *val = ntracks + 1 + n; if (*val < 0) *val = 0; } return; }
    {   int k; char nm[48];
        for (k = 0; k < def->nln; k++) if (!strcmp(def->ln[k].name, p)) { *kind = 1; *val = def->ln[k].idx; return; }
        snprintf(nm, sizeof nm, "%.34s%s", p, isend ? "-end" : "-start");
        for (k = 0; k < def->nln; k++) if (!strcmp(def->ln[k].name, nm)) { *kind = 1; *val = def->ln[k].idx; return; }
        for (k = 0; k < nar; k++) if (!strcmp(ar[k].name, p)) { *kind = 1; *val = isrow ? (isend ? ar[k].r1 : ar[k].r0) : (isend ? ar[k].c1 : ar[k].c0); return; }
    }
}
static void g_resolve(int sk, int sv, int ek, int ev, int *s, int *e, int *span)
{
    *s = -1; *e = -1; *span = 1;
    if (sk == 1 && ek == 1) { *s = sv < ev ? sv : ev; *e = sv < ev ? ev : sv; if (*e == *s) *e = *s + 1; *span = *e - *s; }
    else if (sk == 1 && ek == 2) { *s = sv; *span = ev; *e = sv + ev; }
    else if (sk == 2 && ek == 1) { *e = ev; *span = sv; *s = ev - sv; if (*s < 0) *s = 0; }
    else if (sk == 1) { *s = sv; *e = sv + 1; }
    else if (ek == 1) { *e = ev; *s = ev - 1; if (*s < 0) *s = 0; *e = *s + 1; }
    else if (sk == 2) *span = sv;
    else if (ek == 2) *span = ev;
}
static int g_split(const char *s, const char **part, size_t *len, int max)      /* splits at '/' */
{
    int n = 0; const char *p = s; if (!s) return 0;
    while (n < max) { const char *q = strchr(p, '/'); part[n] = p; len[n] = q ? (size_t)(q - p) : strlen(p); n++; if (!q) break; p = q + 1; }
    return n;
}
static int g_item_min(Ctx *c, MNode *k)
{
    if (k->type == 3) { int a = 0, n = k->tlen, best = 0, z; const char *t = k->text; while (a < n) { while (a < n && isspace((unsigned char)t[a])) a++; z = a; while (z < n && !isspace((unsigned char)t[z])) z++; if (z > a) { int wd = c->p->text_width(t + a, z - a, 16, 0); if (wd > best) best = wd; } a = z; } return best; }
    { const Style *s = k->style; int ex = (int)(s->padding[1] + s->padding[3] + s->bw[1] + s->bw[3] + s->margin[1] + s->margin[3]);
      if (s->width > 0) return (int)s->width + (s->bbox ? 0 : ex) + (s->bbox ? (int)(s->margin[1] + s->margin[3]) : 0);
      if (s->minw > 0) return (int)s->minw + ex;
      if (s->display == D_TABLE) { int a1, b1; tbl_metrics(c, k, &a1, &b1); return a1 + ex; }
      return minc(c, k, 0) + ex; }
}
static int g_item_max(Ctx *c, MNode *k)
{
    if (k->type == 3) return c->p->text_width(k->text, k->tlen, 16, 0);
    { const Style *s = k->style; int ex = (int)(s->padding[1] + s->padding[3] + s->bw[1] + s->bw[3] + s->margin[1] + s->margin[3]);
      if (s->width > 0) return (int)s->width + (s->bbox ? 0 : ex) + (s->bbox ? (int)(s->margin[1] + s->margin[3]) : 0);
      if (s->display == D_TABLE) { int a1, b1; tbl_metrics(c, k, &a1, &b1); return b1 + ex; }
      return mc(c, k, 0) + ex; }
}
static int g_visual(const Style *s) { return s->bg || s->bgurl || s->grad || s->bw[0] > 0 || s->bw[1] > 0 || s->bw[2] > 0 || s->bw[3] > 0 || s->shcol; }

static int grid_layout(Ctx *c, MNode *e, int x, int y, int w, int *pend)
{
    const Style *s = e->style; GDef *cd = (GDef *)calloc(1, sizeof(GDef)), *rd = (GDef *)calloc(1, sizeof(GDef)), *acd = (GDef *)calloc(1, sizeof(GDef)), *ard = (GDef *)calloc(1, sizeof(GDef));
    GArea ar[64]; int nar = 0, anr = 0, anc = 0, gapc = (int)s->gapc, gapr = (int)s->gapr, ncols, nrows, i, j, k2, nit = 0, cap = 0; GItem *it; MNode *k; int *colw, *colx, *rowh, *rowtop, *rowfix; unsigned char *occ; const int MAXC = 64, MAXR = 1024;
    int ycur, yend;
    (void)pend;
    g_defparse(s->gtc, s->fs, w, gapc, cd); g_defparse(s->gtr, s->fs, 0, gapr, rd); g_defparse(s->gac, s->fs, w, gapc, acd); g_defparse(s->gar, s->fs, 0, gapr, ard);
    g_areas(s->gta, ar, &nar, &anr, &anc);
    ncols = cd->n > anc ? cd->n : anc; nrows = rd->n > anr ? rd->n : anr;
    { int a; for (a = 0; a < nar; a++) { char nm[48]; if (cd->nln < 96) { snprintf(nm, sizeof nm, "%s-start", ar[a].name); snprintf(cd->ln[cd->nln].name, 40, "%s", nm); cd->ln[cd->nln].idx = ar[a].c0; cd->nln++; }
        if (cd->nln < 96) { snprintf(nm, sizeof nm, "%s-end", ar[a].name); snprintf(cd->ln[cd->nln].name, 40, "%s", nm); cd->ln[cd->nln].idx = ar[a].c1; cd->nln++; }
        if (rd->nln < 96) { snprintf(nm, sizeof nm, "%s-start", ar[a].name); snprintf(rd->ln[rd->nln].name, 40, "%s", nm); rd->ln[rd->nln].idx = ar[a].r0; rd->nln++; }
        if (rd->nln < 96) { snprintf(nm, sizeof nm, "%s-end", ar[a].name); snprintf(rd->ln[rd->nln].name, 40, "%s", nm); rd->ln[rd->nln].idx = ar[a].r1; rd->nln++; } } }
    for (k = e->first; k; k = k->next) cap++;
    it = (GItem *)calloc((size_t)cap + 1, sizeof(GItem));
    for (k = e->first; k; k = k->next)
    {
        const Style *ks;
        if (k->type == 3) { int a; for (a = 0; a < k->tlen && isspace((unsigned char)k->text[a]); a++); if (a == k->tlen) continue; }
        if (k->type == 1) { ks = k->style; if (!ks || ks->display == D_NONE || ks->posabs) continue; }
        it[nit].n = k; it[nit].order = (k->type == 1 && k->style) ? k->style->order : 0; nit++;
    }
    { int a, b; for (a = 1; a < nit; a++) { GItem t = it[a]; for (b = a - 1; b >= 0 && it[b].order > t.order; b--) it[b + 1] = it[b]; it[b + 1] = t; } }
    /* placement lines */
    for (i = 0; i < nit; i++)
    {
        GItem *g = &it[i]; const Style *ks = g->n->type == 1 ? g->n->style : NULL; int sk, sv, ek, ev, rs = -1, re = -1, cs = -1, ce = -1, rsp = 1, csp = 1;
        const char *pt[4]; size_t pl[4]; int np;
        g->rs = g->re = g->cs = g->ce = -1; g->rspan = g->cspan = 1;
        if (!ks) continue;
        if (ks->garea)
        {   int found = 0, a; char nm[48]; const char *t = gskip_ws(ks->garea); size_t L = strlen(t); while (L && isspace((unsigned char)t[L - 1])) L--;
            if (!strchr(t, '/') && L < 47) { memcpy(nm, t, L); nm[L] = 0; for (a = 0; a < nar; a++) if (!strcmp(ar[a].name, nm)) { g->rs = ar[a].r0; g->re = ar[a].r1; g->cs = ar[a].c0; g->ce = ar[a].c1; g->rspan = g->re - g->rs; g->cspan = g->ce - g->cs; found = 1; break; } }
            if (!found && strchr(t, '/'))
            {   int kk[4], vv[4]; np = g_split(t, pt, pl, 4); for (a = 0; a < 4; a++) { if (a < np) g_part(pt[a], pl[a], a % 2 == 0 ? rd : cd, ar, nar, a % 2 == 0, a >= 2, a % 2 == 0 ? nrows : ncols, &kk[a], &vv[a]); else { kk[a] = 0; vv[a] = 0; } }
                if (np == 1) { kk[1] = kk[0]; vv[1] = vv[0]; }
                g_resolve(kk[0], vv[0], kk[2], vv[2], &rs, &re, &rsp); g_resolve(kk[1], vv[1], kk[3], vv[3], &cs, &ce, &csp);
                g->rs = rs; g->re = re; g->cs = cs; g->ce = ce; g->rspan = rsp; g->cspan = csp; }
            else if (!found && nar == 0 && L < 47) { /* a custom-ident line name used as an area with no template: ignore */ }
            if (found) continue;
        }
        if (ks->gcs) { np = g_split(ks->gcs, pt, pl, 2); g_part(pt[0], pl[0], cd, ar, nar, 0, 0, ncols, &sk, &sv); if (np > 1) g_part(pt[1], pl[1], cd, ar, nar, 0, 1, ncols, &ek, &ev); else { ek = 0; ev = 0; } g_resolve(sk, sv, ek, ev, &g->cs, &g->ce, &g->cspan); }
        if (ks->grs) { np = g_split(ks->grs, pt, pl, 2); g_part(pt[0], pl[0], rd, ar, nar, 1, 0, nrows, &sk, &sv); if (np > 1) g_part(pt[1], pl[1], rd, ar, nar, 1, 1, nrows, &ek, &ev); else { ek = 0; ev = 0; } g_resolve(sk, sv, ek, ev, &g->rs, &g->re, &g->rspan); }
    }
    /* auto placement */
    occ = (unsigned char *)calloc((size_t)MAXR * MAXC, 1);
    {   int pr, pc, flow_col = s->gflow;
        #define OCC(r, c2) occ[(r) * MAXC + (c2)]
        #define FITS(r, c2, rsp, csp) ({ int ok = ((c2) + (csp) <= MAXC && (r) + (rsp) <= MAXR); int a1, b1; for (a1 = 0; ok && a1 < (rsp); a1++) for (b1 = 0; b1 < (csp); b1++) if (OCC((r) + a1, (c2) + b1)) { ok = 0; break; } ok; })
        #define MARK(g) do { int a1, b1; for (a1 = 0; a1 < (g)->rspan; a1++) for (b1 = 0; b1 < (g)->cspan; b1++) if ((g)->rs + a1 < MAXR && (g)->cs + b1 < MAXC) OCC((g)->rs + a1, (g)->cs + b1) = 1; (g)->re = (g)->rs + (g)->rspan; (g)->ce = (g)->cs + (g)->cspan; (g)->placed = 1; } while (0)
        for (i = 0; i < nit; i++) { GItem *g = &it[i]; if (g->rs >= 0 && g->cs >= 0) { if (g->rs + g->rspan > MAXR || g->cs + g->cspan > MAXC) { g->rspan = 1; g->cspan = 1; if (g->rs >= MAXR) g->rs = MAXR - 1; if (g->cs >= MAXC) g->cs = MAXC - 1; } MARK(g); } }
        for (i = 0; i < nit; i++) { GItem *g = &it[i]; if (g->placed) continue; if (g->rs >= 0 && g->cs < 0) { int cc; for (cc = 0; cc + g->cspan <= MAXC; cc++) if (FITS(g->rs, cc, g->rspan, g->cspan)) { g->cs = cc; break; } if (g->cs < 0) g->cs = 0; MARK(g); } }
        for (i = 0; i < nit; i++) { GItem *g = &it[i]; if (g->placed) continue; if (g->cs >= 0 && g->rs < 0) { int rr; for (rr = 0; rr + g->rspan <= MAXR; rr++) if (FITS(rr, g->cs, g->rspan, g->cspan)) { g->rs = rr; break; } if (g->rs < 0) g->rs = 0; MARK(g); } }
        pr = 0; pc = 0;
        for (i = 0; i < nit; i++)
        {   GItem *g = &it[i]; int tries = 0; if (g->placed) continue;
            if (g->cspan > (ncols > 0 ? ncols : 1) && g->cspan < MAXC) { /* wider than the explicit grid: grid grows */ }
            for (; tries < MAXR * 4; tries++)
            {   int lim = ncols > 0 ? ncols : 1; if (g->cspan > lim) lim = g->cspan;
                if (!flow_col) { if (pc + g->cspan > lim) { pc = 0; pr++; } if (pr + g->rspan > MAXR) { pr = MAXR - 1; break; } if (FITS(pr, pc, g->rspan, g->cspan)) break; pc++; }
                else { int rlim = nrows > 0 ? nrows : 1; if (g->rspan > rlim) rlim = g->rspan; if (pr + g->rspan > rlim) { pr = 0; pc++; } if (pc + g->cspan > MAXC) { pc = MAXC - 1; break; } if (FITS(pr, pc, g->rspan, g->cspan)) break; pr++; }
            }
            g->rs = pr; g->cs = pc; MARK(g);
            if (!flow_col) pc += g->cspan; else pr += g->rspan;
        }
    }
    free(occ);
    { int mr = 0, mc2 = 0; for (i = 0; i < nit; i++) { if (it[i].re > mr) mr = it[i].re; if (it[i].ce > mc2) mc2 = it[i].ce; } if (mr > nrows) nrows = mr; if (mc2 > ncols) ncols = mc2; }
    if (ncols < 1) ncols = 1; if (nrows < 1) nrows = 1; if (ncols > MAXC) ncols = MAXC; if (nrows > MAXR) nrows = MAXR;
    /* explicit + implicit tracks */
    {   GT *ct = (GT *)calloc((size_t)ncols, sizeof(GT)), *rt = (GT *)calloc((size_t)nrows, sizeof(GT)); float *base = (float *)calloc((size_t)ncols, sizeof(float)), *lim = (float *)calloc((size_t)ncols, sizeof(float)); int avail, free_fr = 0; float sumfr = 0;
        for (i = 0; i < ncols; i++) { if (i < cd->n) ct[i] = cd->t[i]; else if (acd->n) ct[i] = acd->t[(i - cd->n) % acd->n]; else { ct[i].mink = ct[i].maxk = 3; } }
        for (i = 0; i < nrows; i++) { if (i < rd->n) rt[i] = rd->t[i]; else if (ard->n) rt[i] = ard->t[(i - rd->n) % ard->n]; else { rt[i].mink = rt[i].maxk = 3; } }
        avail = w - gapc * (ncols - 1); if (avail < 0) avail = 0;
        { int *occupied = (int *)calloc((size_t)ncols, sizeof(int)); for (i = 0; i < nit; i++) for (j = it[i].cs; j < it[i].ce && j < ncols; j++) occupied[j] = 1;
          for (i = 0; i < ncols; i++) if (ct[i].fit && !occupied[i] && ct[i].fit == 1) { ct[i].mink = ct[i].maxk = 0; ct[i].minv = ct[i].maxv = 0; ct[i].auto_rep = 1; }
          free(occupied); }
        for (i = 0; i < nit; i++) { it[i].minw = g_item_min(c, it[i].n); it[i].maxw = g_item_max(c, it[i].n); }
        colw = (int *)calloc((size_t)ncols, sizeof(int)); colx = (int *)calloc((size_t)ncols + 1, sizeof(int));
        for (i = 0; i < ncols; i++)       /* base sizes and growth limits */
        {   float cmin = 0, cmax = 0; int any = 0;
            for (j = 0; j < nit; j++) if (it[j].cs <= i && it[j].ce > i && it[j].cspan == 1) { if (it[j].minw > cmin) cmin = (float)it[j].minw; if (it[j].maxw > cmax) cmax = (float)it[j].maxw; any = 1; }
            (void)any;
            switch (ct[i].mink) { case 0: base[i] = ct[i].minv; break; case 1: base[i] = ct[i].minv * avail / 100.0f; break; case 4: case 5: case 3: default: base[i] = ct[i].mink == 5 ? cmax : cmin; break; }
            switch (ct[i].maxk) { case 0: lim[i] = ct[i].maxv; break; case 1: lim[i] = ct[i].maxv * avail / 100.0f; break; case 2: lim[i] = 1e9f; break; case 6: lim[i] = cmax < ct[i].maxv ? cmax : ct[i].maxv; break; default: lim[i] = cmax; break; }
            if (ct[i].maxk == 2) { sumfr += ct[i].maxv > 0 ? ct[i].maxv : 1; free_fr++; if (ct[i].mink == 0 && ct[i].minv == 0) base[i] = 0; }
            if (lim[i] < base[i]) lim[i] = base[i];
        }
        for (j = 0; j < nit; j++) if (it[j].cspan > 1)       /* spanning items: share the extra over the spanned tracks that can grow */
        {   float have = 0; int n2 = 0, a; for (a = it[j].cs; a < it[j].ce && a < ncols; a++) { have += base[a]; n2++; } have += gapc * (n2 - 1);
            if (n2 && have < it[j].minw) { float d = (it[j].minw - have) / n2; for (a = it[j].cs; a < it[j].ce && a < ncols; a++) if (ct[a].mink >= 3 || ct[a].maxk == 2) { base[a] += d; if (lim[a] < base[a]) lim[a] = base[a]; } }
            have = 0; for (a = it[j].cs; a < it[j].ce && a < ncols; a++) have += lim[a]; have += gapc * (n2 - 1);
            if (n2 && have < it[j].maxw) { float d = (it[j].maxw - have) / n2; for (a = it[j].cs; a < it[j].ce && a < ncols; a++) if (ct[a].maxk >= 3 && ct[a].maxk != 2) lim[a] += d; }
        }
        {   float sumbase = 0; for (i = 0; i < ncols; i++) sumbase += base[i];
            float freesp = avail - sumbase;
            if (freesp > 0)       /* maximise tracks (non-flexible) up to their growth limit */
            {   int rounds; for (rounds = 0; rounds < ncols + 1 && freesp > 0.5f; rounds++)
                {   int cnt = 0; for (i = 0; i < ncols; i++) if (ct[i].maxk != 2 && lim[i] > base[i] + 0.01f) cnt++;
                    if (!cnt) break;
                    { float share = freesp / cnt, used = 0; for (i = 0; i < ncols; i++) if (ct[i].maxk != 2 && lim[i] > base[i] + 0.01f) { float add = lim[i] - base[i] < share ? lim[i] - base[i] : share; base[i] += add; used += add; } freesp -= used; if (used < 0.01f) break; }
                }
            }
            if (free_fr > 0)       /* flexible tracks share what is left */
            {   int fixed2[GMAXT]; int cnt2, rep; float hyp = 0, leftover; memset(fixed2, 0, sizeof fixed2);
                for (rep = 0; rep < ncols + 1; rep++)
                {   float sf = 0, fixsum = 0; int changed = 0; for (i = 0; i < ncols; i++) { if (ct[i].maxk == 2 && !fixed2[i]) sf += ct[i].maxv > 0 ? ct[i].maxv : 1; else fixsum += base[i]; }
                    leftover = avail - fixsum; if (sf < 1 && sf > 0) sf = 1; hyp = sf > 0 ? leftover / sf : 0; if (hyp < 0) hyp = 0;
                    for (i = 0; i < ncols; i++) if (ct[i].maxk == 2 && !fixed2[i]) { float f = ct[i].maxv > 0 ? ct[i].maxv : 1; if (base[i] > hyp * f + 0.01f) { fixed2[i] = 1; changed = 1; } }
                    if (!changed) break; }
                (void)cnt2;
                for (i = 0; i < ncols; i++) if (ct[i].maxk == 2 && !fixed2[i]) { float f = ct[i].maxv > 0 ? ct[i].maxv : 1; base[i] = hyp * f; }
            }
            else
            {   float sumb2 = 0; int na = 0; for (i = 0; i < ncols; i++) { sumb2 += base[i]; if (ct[i].maxk == 3 || ct[i].maxk == 4 || ct[i].maxk == 5) na++; }
                if (avail > sumb2 && na && s->justify == 0) { float share = (avail - sumb2) / na; for (i = 0; i < ncols; i++) if (ct[i].maxk == 3 || ct[i].maxk == 4 || ct[i].maxk == 5) base[i] += share; }       /* justify-content: normal stretches auto tracks */
            }
        }
        for (i = 0; i < ncols; i++) colw[i] = (int)(base[i] + 0.5f);
        { int total = 0, gaps = 0, cnt = 0; for (i = 0; i < ncols; i++) { total += colw[i]; if (!ct[i].auto_rep) cnt++; } gaps = gapc * (cnt > 0 ? cnt - 1 : 0);
          { int off = 0; if (total + gaps < w) { if (s->justify == 1) off = (w - total - gaps) / 2; else if (s->justify == 2) off = w - total - gaps; }
            { int cx2 = x + off, first = 1; for (i = 0; i < ncols; i++) { if (ct[i].auto_rep) { colx[i] = cx2; continue; } if (!first) cx2 += gapc; first = 0; colx[i] = cx2; cx2 += colw[i]; } colx[ncols] = cx2; } } }
        free(base); free(lim);
        /* rows, laid out top to bottom in one pass */
        rowh = (int *)calloc((size_t)nrows, sizeof(int)); rowtop = (int *)calloc((size_t)nrows + 1, sizeof(int)); rowfix = (int *)calloc((size_t)nrows, sizeof(int));
        ycur = y;
        for (i = 0; i < nrows; i++)
        {
            int rh = 0, rowfirstop = c->d->nops, rowfirstlink = c->d->nlinks, savepq = c->pqn, savenfl = c->nfl, needstretch = 0, pass;
            rowtop[i] = ycur;
            for (pass = 0; pass < 2; pass++)
            {
                if (pass == 1) { if (!needstretch) break; c->d->nops = rowfirstop; c->d->nlinks = rowfirstlink; c->pqn = savepq; c->nfl = savenfl; }
                for (j = 0; j < nit; j++)
                {   GItem *g = &it[j]; const Style *ks = g->n->type == 1 ? g->n->style : NULL; int ax, aw, ow, ox, ml = 0, mr = 0, jself, yy, o0;
                    if (g->rs != i) continue;
                    ax = colx[g->cs]; aw = colx[g->ce - 1] + colw[g->ce - 1] - ax;
                    if (ks) { ml = ks->margin[3] > 0 ? (int)ks->margin[3] : 0; mr = ks->margin[1] > 0 ? (int)ks->margin[1] : 0; }
                    jself = ks && ks->jself ? ks->jself : (s->jitems ? s->jitems : 4);
                    ow = aw; ox = ax;
                    if (ks && !(jself == 4 && ks->width == -1) && (ks->width != -1 || jself != 4))
                    {   int want = ks->width > 0 ? (int)ks->width + (ks->bbox ? 0 : (int)(ks->padding[1] + ks->padding[3] + ks->bw[1] + ks->bw[3])) + ml + mr : (ks->width <= -1000 ? resolve_w(ks->width, aw) + ml + mr : g->maxw);
                        if (ks->maxw != -1) { int mx = rw_mx(ks, aw) + (ks->bbox ? 0 : 0); if (want > mx + ml + mr && ks->width == -1) want = mx + ml + mr; }
                        if (want < aw) { ow = want; if (jself == 2) ox = ax + (aw - ow) / 2; else if (jself == 3) ox = ax + aw - ow; if (ks->mauto_l && ks->mauto_r) ox = ax + (aw - ow) / 2; else if (ks->mauto_l) ox = ax + aw - ow; } }
                    else if (ks && ks->width == -1 && jself == 4 && g->maxw > aw && 0) ow = aw;
                    g->ow = ow; g->ox = ox;
                    if (pass == 0) { g->o0 = c->d->nops; g->l0 = c->d->nlinks; }
                    if (pass == 1 && ks && g_visual(ks) && ks->height < 0 && (ks->alignself == 4 || (ks->alignself == 0 && s->alignit == 0)) && g->h < rh) c->forceh = rh;
                    yy = item_layout(c, g->n, ox, ycur, ow, &o0); c->forceh = -1;
                    if (pass == 0) { g->h = yy - ycur; g->o1 = c->d->nops; g->l1 = c->d->nlinks; }
                    else { g->o1 = c->d->nops; g->l1 = c->d->nlinks; }
                }
                if (pass == 0)
                {   for (j = 0; j < nit; j++) if (it[j].rs == i && it[j].rspan == 1 && it[j].h > rh) rh = it[j].h;
                    { GT *t = &rt[i]; int lo = t->mink == 0 ? (int)t->minv : 0, hi = t->maxk == 0 ? (int)t->maxv : (1 << 30);
                      if (t->mink == 0 && t->maxk == 0) { rh = (int)t->maxv; rowfix[i] = 1; } else { if (rh > hi) rh = hi; if (rh < lo) rh = lo; } }
                    for (j = 0; j < nit; j++) if (it[j].re - 1 == i && it[j].rspan > 1 && !it[j].done)
                    {   int have = 0, r2; for (r2 = it[j].rs; r2 < i; r2++) have += rowh[r2]; have += rh + gapr * (it[j].rspan - 1);
                        if (it[j].h > have && !rowfix[i]) rh += it[j].h - have; }
                    for (j = 0; j < nit; j++) { GItem *g = &it[j]; const Style *ks = g->n->type == 1 ? g->n->style : NULL; if (g->rs == i && g->rspan == 1 && ks && g_visual(ks) && ks->height < 0 && g->h < rh && (ks->alignself == 4 || (ks->alignself == 0 && s->alignit == 0))) needstretch = 1; }
                }
            }
            rowh[i] = rh;
            for (j = 0; j < nit; j++)       /* vertical alignment inside the finished rows */
            {   GItem *g = &it[j]; const Style *ks = g->n->type == 1 ? g->n->style : NULL; int total = 0, r2, dy = 0, al; if (g->re - 1 != i || g->done) continue; g->done = 1;
                for (r2 = g->rs; r2 <= i; r2++) total += rowh[r2]; total += gapr * (g->rspan - 1);
                al = ks && ks->alignself ? ks->alignself : (s->alignit ? s->alignit : 4);       /* 1 start 2 center 3 end 4 stretch */
                { int hh = g->h; if (needstretch && g->rspan == 1 && g_visual(ks ? ks : s) && g->h < rh) hh = rh; if (al == 2) dy = (total - hh) / 2; else if (al == 3) dy = total - hh; }
                if (dy > 0) shift_range(c, g->o0, g->o1, g->l0, g->l1, dy);
            }
            ycur += rowh[i] + (i + 1 < nrows ? gapr : 0);
        }
        yend = ycur;
        free(ct); free(rt); free(rowh); free(rowtop); free(rowfix); free(colw); free(colx);
    }
    free(it); free(cd); free(rd); free(acd); free(ard);
    return yend;
}

/* out-of-flow boxes: laid out after their containing block is known, painted on top of everything laid out so far */
static void shift_ops(Ctx *c, int from, int dx, int dy, int links0)
{
    int q; for (q = from; q < c->d->nops; q++) { Op *o = &c->d->ops[q]; o->x += dx; o->y += dy; if (o->rad > 0) { o->cx += dx; o->cy += dy; } }
    for (q = links0; q < c->d->nlinks; q++) { c->d->links[q].x += dx; c->d->links[q].y += dy; }
}
static void resolve_pq(Ctx *c, int from, int cbx, int cby, int cbw, int cbh, int viewport)
{
    int i, keep = from;
    for (i = from; i < c->pqn; i++)
    {
        PQ q = c->pq[i]; MNode *k = q.n; const Style *s = k->style; int fixed = s->pos == 3, availw, X, Y, op0, lk0, pend = 0, minx = 1 << 30, maxx = -(1 << 30), maxy = -(1 << 30), miny = 1 << 30, o, dx = 0, dy = 0, cx, cy, cw, ch, off[4], nat;
        if (fixed != viewport) { c->pq[keep++] = q; continue; }               /* fixed boxes wait for the root, absolute ones for their positioned ancestor */
        cx = cbx; cy = cby; cw = cbw; ch = cbh;
        for (o = 0; o < 4; o++) off[o] = s->offk[o] == 2 ? (int)(s->off[o] * (o & 1 ? cw : ch) / 100.0f) : (int)s->off[o];
        if ((s->offk[3] == 1 && s->off[3] < -900) || (s->offk[0] == 1 && s->off[0] < -900) || (s->width > 0 && s->width <= 1 && s->height > 0 && s->height <= 1)) continue;   /* visually-hidden text parked off-screen */
        if (s->offk[1] && s->offk[3] && (s->mauto_l || s->mauto_r) && !s->float_) availw = cw - off[1] - off[3];     /* left+right set with margin:auto: the box centres in the span */
        else if (s->width <= -1000) availw = rw_w(s, cw) + (s->bbox ? 0 : (int)(s->padding[1] + s->padding[3] + s->bw[1] + s->bw[3])) + (int)(s->margin[1] + s->margin[3]);
        else if (s->width > 0) availw = (int)s->width + (s->bbox ? 0 : (int)(s->padding[1] + s->padding[3] + s->bw[1] + s->bw[3])) + (int)(s->margin[1] + s->margin[3]);
        else if (s->offk[1] && s->offk[3]) availw = cw - off[1] - off[3];
        else { nat = mc(c, k, 0) + (int)(s->padding[1] + s->padding[3] + s->bw[1] + s->bw[3] + s->margin[1] + s->margin[3]) + 2; availw = nat > 0 && nat < cw ? nat : cw; }
        if (availw < 1) availw = 1;
        X = s->offk[3] ? cx + off[3] : q.sx; Y = s->offk[0] ? cy + off[0] : q.sy;
        op0 = c->d->nops; lk0 = c->d->nlinks;
        if (s->offk[0] && s->offk[2] && s->height < 0 && !s->hcont) { int fh = ch - off[0] - off[2] - (int)(s->margin[0] + s->margin[2]); if (fh > 0) c->forceh = fh; }       /* top and bottom both set: the box spans the containing block (CSS 2.1 10.6.4) */
        { int sv = c->nfl; c->nfl = 0; block(c, k, X, Y, availw, &pend); c->nfl = sv; }
        for (o = op0; o < c->d->nops; o++) { const Op *p = &c->d->ops[o]; if (p->kind == OP_CLIP || p->kind == OP_CLIPEND || p->kind == OP_BOX) continue; if (p->x < minx) minx = p->x; if (p->x + p->w > maxx) maxx = p->x + p->w; if (p->y < miny) miny = p->y; if (p->y + p->h > maxy) maxy = p->y + p->h; }
        if (maxx > minx)
        {
            int tdx = s->trk[0] == 2 ? (int)(s->tr[0] * (maxx - minx) / 100.0f) : (s->trk[0] ? (int)s->tr[0] : 0), tdy = s->trk[1] == 2 ? (int)(s->tr[1] * (maxy - miny) / 100.0f) : (s->trk[1] ? (int)s->tr[1] : 0);   /* right/bottom anchoring ignores the box's own translate(): it moves the box after it is placed */
            if (!s->offk[3] && s->offk[1]) dx = cx + cw - off[1] - (maxx - tdx);
            if (!s->offk[0] && s->offk[2]) dy = cy + ch - off[2] - (maxy - tdy);
            if (dx || dy) shift_ops(c, op0, dx, dy, lk0);
        }
        if (fixed) { int q; for (o = op0; o < c->d->nops; o++) c->d->ops[o].fixed = 1; for (q = lk0; q < c->d->nlinks; q++) c->d->links[q].fx = 1; }
    }
    c->pqn = keep;
}
/* transform: translate, scale and rotate about the box centre (Firefox: nsDisplayTransform). Scale moves every op of the subtree; a rotation turns a picture or icon
   (the paint turns the pixels) and quarter turns of plain boxes. */
static void xform_ops(Ctx *c, const Style *s, int op0, int lk0, int bx, int by, int bw, int bh)
{
    int q, ddx = s->trk[0] == 2 ? (int)(s->tr[0] * bw / 100.0f) : (s->trk[0] ? (int)s->tr[0] : 0), ddy = s->trk[1] == 2 ? (int)(s->tr[1] * bh / 100.0f) : (s->trk[1] ? (int)s->tr[1] : 0);
    float ccx = bx + bw / 2.0f, ccy = by + bh / 2.0f;
    if (s->tsc && (s->tsx != 1 || s->tsy != 1))
    {   float fx = s->tsx, fy = s->tsy, fm = fx < fy ? fx : fy; if (fm < 0.01f) fm = 0.01f;
        for (q = op0; q < c->d->nops; q++)
        {   Op *o = &c->d->ops[q]; float nx = ccx + (o->x - ccx) * fx, ny = ccy + (o->y - ccy) * fy;
            o->w = (int)(o->w * fx + 0.5f); o->h = (int)(o->h * fy + 0.5f); o->x = (int)(nx + 0.5f); o->y = (int)(ny + 0.5f);
            if (o->kind == OP_TEXT) o->fs = (int)(o->fs * fm + 0.5f) < 1 ? 1 : (int)(o->fs * fm + 0.5f);
            if (o->rad > 0) { float rx = ccx + (o->cx - ccx) * fx, ry = ccy + (o->cy - ccy) * fy; o->cx = (int)(rx + 0.5f); o->cy = (int)(ry + 0.5f); o->cw = (int)(o->cw * fx + 0.5f); o->ch = (int)(o->ch * fy + 0.5f); o->rad = (int)(o->rad * fm + 0.5f); }
        }
    }
    if (s->trot != 0)
    {   int deg = (int)(s->trot + (s->trot < 0 ? -0.5f : 0.5f)); deg %= 360; if (deg < 0) deg += 360;
        for (q = op0; q < c->d->nops; q++)
        {   Op *o = &c->d->ops[q];
            if (o->kind == OP_IMG) o->rot = (short)deg;
            else if ((deg == 90 || deg == 270) && (o->kind == OP_RECT) && !o->rad)
            {   float ox = o->x + o->w / 2.0f - ccx, oy = o->y + o->h / 2.0f - ccy, nx, ny; int t = o->w; o->w = o->h; o->h = t;
                if (deg == 90) { nx = -oy; ny = ox; } else { nx = oy; ny = -ox; }
                o->x = (int)(ccx + nx - o->w / 2.0f + 0.5f); o->y = (int)(ccy + ny - o->h / 2.0f + 0.5f); }
        }
    }
    if (ddx || ddy) shift_ops(c, op0, ddx, ddy, lk0);
}
static int block_inner(Ctx *c, MNode *e, int x, int y, int availw, int *pend);
static int block(Ctx *c, MNode *e, int x, int y, int availw, int *pend)
{
    int sv = c->d->curz, svd = c->d->curzd, r;       /* a positioned box with a z-index opens a stacking context: its ops carry a key that orders them inside the parent context */
    if (e->type == 1 && e->style && e->style->pos && e->style->zi && svd < 4)
    {   int zz = e->style->zi, p = 1, k; if (zz > 30) zz = 30; if (zz < -30) zz = -30; for (k = 0; k < 3 - svd; k++) p *= 61; c->d->curz = sv + zz * p; c->d->curzd = svd + 1; }
    r = block_inner(c, e, x, y, availw, pend);
    c->d->curz = sv; c->d->curzd = svd; return r;
}
static int block_inner(Ctx *c, MNode *e, int x, int y, int availw, int *pend)
{
    const Style *s = e->style; int ml = (int)s->margin[3], mr = (int)s->margin[1], cw, bgop = -1, bgiop = -1, clipop = -1, hclip = 0, pq0 = c->pqn, lk_begin = c->d->nlinks, op_begin = 0, shop0 = -1, shop1 = -1, top, boxx, boxw, flush_top, h_fixed = (int)s->height;
    int pl = (int)s->padding[3] + (int)s->bw[3], pr = (int)s->padding[1] + (int)s->bw[1], pt = (int)s->padding[0] + (int)s->bw[0], pb = (int)s->padding[2] + (int)s->bw[2];
    int inner_pend = 0, y_in, y_end, fl0 = c->nfl, fcd = 0, boxop = -1;
    int minh_eff = (int)s->minh;
    if (s->display == D_NONE) return y;
    if (h_fixed <= -1000 && c->parh >= 0) h_fixed = (int)((-(s->height + 1000)) * c->parh / 100.0f); else if (h_fixed < 0) h_fixed = -1;
    if (s->bbox) { int vp = pt + pb; if (h_fixed >= 0) { h_fixed -= vp; if (h_fixed < 0) h_fixed = 0; } if (minh_eff > 0) { minh_eff -= vp; if (minh_eff < 0) minh_eff = 0; } }   /* border-box: the set height includes padding and border (Firefox: BoxSizingAdjust) */
    if (c->forceh >= 0) { int hh = c->forceh - pt - pb; if (hh > minh_eff) minh_eff = hh; c->forceh = -1; }
    if (e->type == 1 && c->forcew >= 0 && (!strcmp(e->tag, "textarea") || !strcmp(e->tag, "select") || (!strcmp(e->tag, "input") && !(node_attr(e, "type") && !strcasecmp(node_attr(e, "type"), "hidden")))) && s->display != D_NONE)
    {   /* a form control that is a flex/grid item: the container decided its width; lay it out as one atom of an inline run so it is drawn like any control */
        Style sv = *e->style, *ms = (Style *)e->style; MNode par, *nx = e->next, *pv = e->prev; int fw = c->forcew, r;
        c->forcew = -1; ms->display = D_INLINE; ms->ib = 1; ms->width = (float)(fw - ml - mr); ms->wx = NULL; ms->bbox = 1; ms->wfit = 0;
        memset(&par, 0, sizeof par); par.type = 1; par.tag = "#anon"; par.style = ms; par.first = par.last = e; e->next = NULL;
        r = children(c, &par, x, y, fw, pend);
        e->next = nx; e->prev = pv; *ms = sv; return r;
    }
    if (!strcmp(e->tag, "hr")) { int hy; *pend = mcol(*pend, (int)s->margin[0]); y += *pend; *pend = 0; hy = y; rect(c->d, x + ml, hy, availw - ml - mr, 1, 0xFF9A9A9A); *pend = (int)s->margin[2]; return hy + 1; }
    if (e->type == 1 && (!strcmp(e->tag, "img") || !strcmp(e->tag, "svg") || !strcmp(e->tag, "canvas") || !strcmp(e->tag, "video") || !strcmp(e->tag, "iframe")))
    {   /* a replaced element laid out as a block: size it, centre it by auto margins, draw it, record its box */
        int rw, rh, bx, aw = availw - ml - mr, opr0; const MNode *an = e->parent; Op o;
        if (c->forcew >= 0) { aw = c->forcew - ml - mr; }
        repl_size(c, e, aw, &rw, &rh);
        if (c->forcew >= 0) { if (rw != aw && rw > 0 && !(s->height > 0)) rh = (int)((long)rh * aw / rw); rw = aw; c->forcew = -1; }   /* a flex/grid item: the container decided the width */
        *pend = mcol(*pend, (int)s->margin[0]); y += *pend; *pend = 0;
        opr0 = c->d->nops;         bx = x + ml; if (s->mauto_l && s->mauto_r) bx = x + (availw - rw) / 2; else if (s->mauto_l) bx = x + availw - rw - mr; if (bx < x) bx = x;
        memset(&o, 0, sizeof o); o.kind = OP_BOX; o.x = bx; o.y = y; o.w = rw; o.h = rh; o.node = e; if (!e->pseudo) add_op(c->d, o);
        if (!s->vis) { memset(&o, 0, sizeof o); o.kind = OP_IMG; o.x = bx; o.y = y; o.w = rw; o.h = rh; o.node = e; o.color = 0xFFE8E8E8; add_op(c->d, o); }       /* visibility:hidden keeps the box, paints nothing */
        while (an && an->type == 1 && strcmp(an->tag, "a")) an = an->parent;
        if (an && an->type == 1 && node_attr((MNode *)an, "href")) add_link(c->d, bx, y, rw, rh, node_attr((MNode *)an, "href"));
        *pend = (int)s->margin[2];
        xform_ops(c, s, opr0, c->d->nlinks, bx, y, rw, rh);
        return y + rh;
    }
    /* widths */
    cw = availw - ml - mr - pl - pr;
    if (c->forcew >= 0) { cw = c->forcew - ml - mr - pl - pr; c->forcew = -1; fcd = 1; }
    else if (s->width != -1) { cw = rw_w(s, availw); if (s->bbox) cw -= pl + pr; if (cw < 0) cw = 0; }
    if (s->wfit && !fcd && s->display != D_TABLE) { int m = mc(c, e, 0); if (m > 0 && m < cw) cw = m; }       /* width: fit-content / max-content: shrink to the content */
    if (s->maxw != -1) { int m = rw_mx(s, fcd && c->availw > 0 ? c->availw : availw); if (s->bbox) m -= pl + pr; if (cw > m) cw = m; }       /* percentages in max-width refer to the containing block, not to the width an inline-block / flex item was handed */
    if (s->ctype && e->cqw != cw) { e->cqw = cw; g_cq_changed = 1; }       /* container queries read this width on the next cascade */
    if (cw < 10) cw = 10;
    if (h_fixed < 0 && s->ratio > 0 && s->display != D_TABLE) { h_fixed = (int)((s->bbox ? cw + pl + pr : cw) / s->ratio + 0.5f) - (s->bbox ? pt + pb : 0); if (h_fixed < 0) h_fixed = 0; }
    if (s->display == D_TABLE && !fcd) cw = table_fit(c, e, cw);
    boxw = cw + pl + pr; boxx = x + ml;
    if (s->mauto_l && s->mauto_r) boxx = x + (availw - boxw) / 2; else if (s->mauto_l) boxx = x + availw - boxw - mr; if ((s->mauto_l || s->mauto_r) && boxx < x) boxx = x;
    if (s->display == D_TABLE && !s->mauto_l && !s->mauto_r && e->parent && e->parent->style && e->parent->style->mozc && boxw < availw - ml - mr) { int al = e->parent->style->align; if (al == 1) boxx = x + (availw - boxw) / 2; else if (al == 2) boxx = x + availw - boxw - mr; }
    /* top margin / flush */
    *pend = mcol(*pend, (int)s->margin[0]);
    flush_top = (s->bg || s->grad || pt > 0 || s->bw[0] > 0 || s->display == D_TABLE || s->display == D_FLEX || s->display == D_GRID);
    if (!flush_top && (h_fixed >= 0 || minh_eff > 0)) flush_top = 1;      /* a box with a height of its own starts below the collapsed margin above it (its content cannot carry the margin for it) */
    if (flush_top) { y += *pend; *pend = 0; }
    top = y;
    op_begin = c->d->nops;
    if (s->shcol && !s->vis)
    {   int n = (int)(s->shblur / 2), L, sa = (int)(s->shcol >> 24); if (n < 1) n = 1; if (n > 8) n = 8;
        for (L = n; L >= 0; L--)
        {   int ex = (int)s->shspread + L * (s->shblur > 0 ? 1 : 0); u32 a2 = (u32)(sa * (s->shblur > 0 ? (float)(n - L + 1) / (n + 1) / (n > 1 ? n * 0.5f : 1.0f) : 1.0f)); if (a2 > 255) a2 = 255; if (!a2) continue;
            { int sx = boxx + (int)s->shx - ex, sy = top + (int)s->shy - ex; shop0 = shop0 < 0 ? c->d->nops : shop0; rect(c->d, sx, sy, boxw + 2 * ex, 1, (s->shcol & 0x00FFFFFFu) | (a2 << 24)); shop1 = c->d->nops; } }
    }
    if (s->bg && !s->vis) { bgop = c->d->nops; rect(c->d, boxx, top, boxw, 1, s->bg); if (c->d->nops > bgop) c->d->ops[bgop].node = e; }
    if ((s->bgurl || s->grad) && !s->vis) { Op o; memset(&o, 0, sizeof o); o.kind = OP_BGIMG; o.x = boxx; o.y = top; o.w = boxw; o.h = 1; o.node = e; bgiop = c->d->nops; add_op(c->d, o); }
    if (s->ovh == 1 && (h_fixed >= 0 || s->maxh > 0)) { Op o; memset(&o, 0, sizeof o); o.kind = OP_CLIP; o.x = boxx; o.y = top; o.w = boxw; o.h = 1; clipop = c->d->nops; add_op(c->d, o); }
    else if (s->ovh >= 1 && boxw > 0 && !s->posabs) { Op o; memset(&o, 0, sizeof o); o.kind = OP_CLIP; o.x = boxx; o.y = top - 100000; o.w = boxw; o.h = 200000; clipop = c->d->nops; hclip = 1; add_op(c->d, o); }   /* overflow hidden/auto/scroll without a height: clip sideways only (long <pre> lines, nowrap text) */
    if (!e->pseudo) { Op o; memset(&o, 0, sizeof o); o.kind = OP_BOX; o.x = boxx; o.y = top; o.w = boxw; o.h = 1; o.node = e; boxop = c->d->nops; add_op(c->d, o); }
    y_in = top + pt; inner_pend = flush_top ? 0 : *pend;
    if (!flush_top) *pend = 0;
    /* list marker */
    if (s->display == D_LISTITEM && s->listtype && s->listtype < 11)   /* 11/12: disclosure marker, drawn by the summary ::before */
    {
        static int counter_dummy; MNode *sib; int num = 1; char mk[16]; Op o; int fh = c->p->font_height((int)s->fs);
        (void)counter_dummy;
        for (sib = e->prev; sib; sib = sib->prev) if (sib->type == 1 && sib->style && sib->style->display == D_LISTITEM) num++;
        { const char *start = e->parent ? node_attr(e->parent, "start") : NULL; if (start) num += atoi(start) - 1; }
        if (s->listtype >= 5) list_marker(s->listtype, num, mk, sizeof mk); else if (s->listtype == 2) snprintf(mk, sizeof mk, "%d.", num); else snprintf(mk, sizeof mk, "%s", s->listtype == 3 ? "\xE2\x96\xAA" : (s->listtype == 4 ? "\xE2\x97\xA6" : "\xE2\x80\xA2"));
        memset(&o, 0, sizeof o); o.kind = OP_TEXT; o.s = arena_strndup(c->d->larena, mk, strlen(mk)); o.n = (int)strlen(mk); o.fs = (int)s->fs; o.color = s->color; o.h = fh;
        o.w = c->p->text_width(mk, o.n, (int)s->fs, 0); o.x = boxx + pl - o.w - 8; o.y = y_in + inner_pend + ((s->lh > 0 ? (int)s->lh : (int)(fh * 1.15f)) - fh) / 2;
        add_op(c->d, o);
    }
    { int sv_parh = c->parh; c->parh = h_fixed >= 0 ? h_fixed : -1;
    if (s->display == D_TABLE) y_end = table_block(c, e, boxx + pl, y_in, cw, &inner_pend);
    else if (s->display == D_FLEX) y_end = flex_layout(c, e, boxx + pl, y_in, cw, &inner_pend);
    else if (s->display == D_GRID) y_end = grid_layout(c, e, boxx + pl, y_in, cw, &inner_pend);
    else if ((s->ncol > 1 || s->colw > 0) && cw > 40)
    {   /* multi-column (Firefox: nsColumnSetFrame): lay the content out at the column width, balance the height, then deal the lines out into columns */
        int gap = s->colgap >= 0 ? (int)s->colgap : (int)s->fs, n = s->ncol > 1 ? s->ncol : 0, colw2, bo0 = c->d->nops, bl0 = c->d->nlinks, hh, colh, k, q, brk[24], nb = 0, endy, pe = 0;
        if (s->colw > 0) { int fit = (int)((cw + gap) / (s->colw + gap)); if (fit < 1) fit = 1; if (n == 0 || fit < n) n = fit; }
        if (n < 2) { y_end = children(c, e, boxx + pl, y_in, cw, &inner_pend); }
        else
        {   colw2 = (cw - gap * (n - 1)) / n; if (colw2 < 10) colw2 = 10;
            endy = children(c, e, boxx + pl, y_in, colw2, &pe); hh = endy - y_in; if (hh < 0) hh = 0;
            colh = (hh + n - 1) / n;
            if (h_fixed >= 0 && h_fixed < hh) colh = h_fixed > 0 ? h_fixed : colh;
            brk[0] = 0; nb = 1;
            for (k = 1; k < n && nb < 23; k++)
            {   int b = k * colh, moved = 1, guard = 0;
                while (moved && guard++ < 50) { moved = 0; for (q = bo0; q < c->d->nops; q++) { const Op *o = &c->d->ops[q]; if (o->kind != OP_TEXT && o->kind != OP_IMG) continue; if (o->y - y_in < b && o->y - y_in + o->h > b && o->y - y_in > brk[nb - 1]) { b = o->y - y_in; moved = 1; break; } } }
                if (b <= brk[nb - 1]) b = brk[nb - 1] + 1;
                brk[nb++] = b; }
            { int maxh = 0;
              for (q = bo0; q < c->d->nops; q++)
              {   Op *o = &c->d->ops[q]; int rel = o->y - y_in, col2 = 0, dx2, dy2;
                  for (k = 1; k < nb; k++) if (rel >= brk[k]) col2 = k;
                  dx2 = col2 * (colw2 + gap); dy2 = -brk[col2];
                  o->x += dx2; o->y += dy2; if (o->rad > 0) { o->cx += dx2; o->cy += dy2; }
                  if (o->kind != OP_BOX && o->kind != OP_CLIP && o->kind != OP_CLIPEND && o->y + o->h - y_in > maxh) maxh = o->y + o->h - y_in; }
              for (q = bl0; q < c->d->nlinks; q++)
              {   int rel = c->d->links[q].y - y_in, col2 = 0; for (k = 1; k < nb; k++) if (rel >= brk[k]) col2 = k;
                  c->d->links[q].x += col2 * (colw2 + gap); c->d->links[q].y -= brk[col2]; }
              if (s->crw > 0) for (k = 1; k < nb; k++) { int rx = boxx + pl + k * (colw2 + gap) - gap / 2 - (int)s->crw / 2; rect(c->d, rx, y_in, (int)s->crw, maxh > 0 ? maxh : colh, s->crc ? s->crc : s->color); }
              y_end = y_in + maxh; }
            inner_pend = pe;
        }
    }
    else { int bo0 = c->d->nops, bl0 = c->d->nlinks, tgt = h_fixed >= 0 ? h_fixed : minh_eff;
        y_end = children(c, e, boxx + pl, y_in, cw, &inner_pend);
        if (!strcmp(e->tag, "button") && tgt > 0 && y_end - y_in < tgt) shift_ops(c, bo0, 0, (tgt - (y_end - y_in)) / 2, bl0);   /* a button centres its content in the block axis (Firefox: nsHTMLButtonControlFrame) */
    }
    c->parh = sv_parh; }
    if (c->nfl > fl0 && (s->bg || s->grad || pb > 0 || s->bw[2] > 0 || s->ovh || h_fixed >= 0 || s->float_ || s->display == D_TABLE || s->display == D_FLEX || s->display == D_GRID))
    {   int fi; for (fi = fl0; fi < c->nfl; fi++) if (c->fl[fi][4] > y_end) y_end = c->fl[fi][4]; c->nfl = fl0; }   /* a box that makes its own formatting context contains its floats */
    /* bottom */
    if (s->bg || s->grad || pb > 0 || s->bw[2] > 0 || h_fixed >= 0 || minh_eff > 0 || s->display == D_TABLE || s->display == D_FLEX || s->display == D_GRID)
    {
        y_end += inner_pend; inner_pend = 0;
        if (h_fixed >= 0) y_end = y_in + h_fixed;       /* a set height is the height; taller content spills out (Firefox: the block size is the computed one) */
        if (minh_eff > 0 && y_end - y_in < minh_eff) y_end = y_in + minh_eff;
        if (s->ovh == 1) { if (h_fixed >= 0 && y_end - y_in > h_fixed) y_end = y_in + h_fixed; if (s->maxh > 0 && y_end - y_in > (int)s->maxh) y_end = y_in + (int)s->maxh; }
        y_end += pb; *pend = (int)s->margin[2];
    }
    else *pend = mcol(inner_pend, (int)s->margin[2]);
    if (boxop >= 0) c->d->ops[boxop].h = y_end - top;
    if (bgop >= 0) { c->d->ops[bgop].h = y_end - top; }
    if (bgiop >= 0) { c->d->ops[bgiop].h = y_end - top; }
    if (s->clamp > 0 && y_end > y_in)
    {   /* -webkit-line-clamp: keep the first N lines, drop the rest and end the last one with an ellipsis (Firefox: nsBlockFrame line clamping) */
        int ys[64], nl = 0, q, k, lim = boxx + pl + cw;
        for (q = op_begin; q < c->d->nops; q++)
        {   const Op *o = &c->d->ops[q]; int seen = 0; if (o->kind != OP_TEXT || o->shd) continue;
            for (k = 0; k < nl; k++) if (ys[k] == o->y) { seen = 1; break; }
            if (!seen && nl < 64) ys[nl++] = o->y; }
        if (nl > (int)s->clamp)
        {   int t, mid, cut, lasty, w2 = 0;
            for (k = 0; k < nl; k++) for (t = k + 1; t < nl; t++) if (ys[t] < ys[k]) { int tmp = ys[k]; ys[k] = ys[t]; ys[t] = tmp; }
            lasty = ys[s->clamp - 1]; cut = ys[s->clamp]; mid = (cut - lasty) / 2;
            /* the last kept text run on the last line gets the ellipsis */
            for (q = c->d->nops - 1; q >= op_begin; q--) { Op *o = &c->d->ops[q]; if (o->kind == OP_TEXT && o->y == lasty && !o->shd && o->s)
                {   int ew = c->p->text_width("\xE2\x80\xA6", 3, o->fs, o->bold), nn = o->n, wd; char *cp = arena_strndup(c->d->larena, o->s, (size_t)o->n + 3);
                    while (nn > 0 && ((unsigned char)cp[nn - 1] == ' ')) nn--;
                    for (; nn > 0; nn--) { if (((unsigned char)cp[nn] & 0xC0) == 0x80) continue; wd = c->p->text_width(cp, nn, o->fs, o->bold); if (o->x + wd + ew <= lim) break; }
                    memcpy(cp + nn, "\xE2\x80\xA6", 3); cp[nn + 3] = 0; o->s = cp; o->n = nn + 3; o->w = c->p->text_width(cp, nn + 3, o->fs, o->bold);
                    if (q > op_begin && c->d->ops[q - 1].shd) { Op *sh = &c->d->ops[q - 1]; sh->s = cp; sh->n = o->n; sh->w = o->w; }
                    break; } }
            (void)w2;
            { int dst = op_begin; for (q = op_begin; q < c->d->nops; q++) { Op o = c->d->ops[q]; if (o.kind != OP_BOX && o.kind != OP_CLIP && o.kind != OP_CLIPEND && o.y >= cut - mid) continue; c->d->ops[dst++] = o; } c->d->nops = dst; }
            { int dst = lk_begin, q2; for (q2 = lk_begin; q2 < c->d->nlinks; q2++) { if (c->d->links[q2].y >= cut - mid) continue; c->d->links[dst++] = c->d->links[q2]; } c->d->nlinks = dst; }
            y_end = cut - mid;
        }
    }
    if (s->tellip && s->ovh == 1 && y_end > top)
    {   int lim = boxx + pl + cw, q;
        for (q = op_begin; q < c->d->nops; q++)
        {
            Op *o = &c->d->ops[q]; int nn, wd;
            if (o->kind != OP_TEXT || !o->s || o->x + o->w <= lim) continue;
            if (o->x >= lim) { o->n = 0; o->w = 0; continue; }
            { int ew = c->p->text_width("\xE2\x80\xA6", 3, o->fs, o->bold); char *cp = arena_strndup(c->d->larena, o->s, (size_t)o->n + 3);
              for (nn = o->n; nn > 0; nn--) { if (((unsigned char)cp[nn] & 0xC0) == 0x80) continue; wd = c->p->text_width(cp, nn, o->fs, o->bold); if (o->x + wd + ew <= lim) break; }
              memcpy(cp + nn, "\xE2\x80\xA6", 3); cp[nn + 3] = 0; o->s = cp; o->n = nn + 3; o->w = c->p->text_width(cp, nn + 3, o->fs, o->bold); }
        }
    }
    if (shop0 >= 0) { int q; for (q = shop0; q < shop1; q++) { Op *o = &c->d->ops[q]; if (o->kind == OP_RECT && o->h == 1) o->h = y_end - top + (o->w - boxw); if (o->kind == OP_RECT) { int mn = boxw < y_end - top ? boxw : y_end - top, hr = s->rad < 0 ? (int)(mn * -s->rad / 100.0f) : (int)s->rad; if (hr * 2 > mn) hr = mn / 2; o->hole = 1; o->hx = boxx; o->hy = top; o->hw = boxw; o->hh = y_end - top; o->hrad = hr; } } }
    if (clipop >= 0) { if (!hclip) c->d->ops[clipop].h = y_end - top; { Op o; memset(&o, 0, sizeof o); o.kind = OP_CLIPEND; add_op(c->d, o); } }
    if (e->tag && !strcmp(e->tag, "a") && node_attr(e, "href") && y_end > top) add_link(c->d, boxx, top, boxw, y_end - top, node_attr(e, "href"));
    {   int bn0 = c->d->nops;
        if (s->bw[0] > 0 || s->bw[1] > 0 || s->bw[2] > 0 || s->bw[3] > 0)
        {
            int bh = y_end - top;
            rect(c->d, boxx, top, boxw, (int)s->bw[0], BCOL(s, 0)); rect(c->d, boxx, top + bh - (int)s->bw[2], boxw, (int)s->bw[2], BCOL(s, 2));
            rect(c->d, boxx, top, (int)s->bw[3], bh, BCOL(s, 3)); rect(c->d, boxx + boxw - (int)s->bw[1], top, (int)s->bw[1], bh, BCOL(s, 1));
        }
        if (s->rad != 0 && y_end > top)
        {   int bh = y_end - top, mn = boxw < bh ? boxw : bh, r = s->rad < 0 ? (int)(mn * -s->rad / 100.0f) : (int)s->rad, q;
            if (r * 2 > mn) r = mn / 2;
            if (r > 0) { for (q = bn0; q < c->d->nops; q++) { Op *o = &c->d->ops[q]; o->rad = r; o->cx = boxx; o->cy = top; o->cw = boxw; o->ch = bh; set_rc(o, s, boxw, bh); }
                         if (shop0 >= 0) for (q = shop0; q < shop1; q++) { Op *o = &c->d->ops[q]; if (o->kind == OP_RECT) { o->rad = r + (o->w - boxw) / 2; o->cx = o->x; o->cy = o->y; o->cw = o->w; o->ch = o->h; } }
                         if (bgop >= 0) { Op *o = &c->d->ops[bgop]; o->rad = r; o->cx = boxx; o->cy = top; o->cw = boxw; o->ch = bh; set_rc(o, s, boxw, bh); }
                         if (bgiop >= 0) { Op *o = &c->d->ops[bgiop]; o->rad = r; o->cx = boxx; o->cy = top; o->cw = boxw; o->ch = bh; set_rc(o, s, boxw, bh); } }
        }
    }
    if (s->pos && c->pqn > pq0 && y_end >= top) resolve_pq(c, pq0, boxx + (int)s->bw[3], top + (int)s->bw[0], boxw - (int)(s->bw[1] + s->bw[3]), y_end - top - (int)(s->bw[0] + s->bw[2]), 0);       /* the containing block of an absolute box is the padding box */
    if (s->pos == 1 && (s->offk[0] || s->offk[2] || s->offk[1] || s->offk[3]))
    {   int ddx = s->offk[3] ? (int)s->off[3] : (s->offk[1] ? -(int)s->off[1] : 0), ddy = s->offk[0] ? (int)s->off[0] : (s->offk[2] ? -(int)s->off[2] : 0);
        if (s->offk[0] == 2 || s->offk[3] == 2 || s->offk[1] == 2 || s->offk[2] == 2) ddx = ddy = 0;
        if (ddx || ddy) shift_ops(c, op_begin, ddx, ddy, lk_begin); }
    xform_ops(c, s, op_begin, lk_begin, boxx, top, boxw, y_end - top);
    {   /* a sticky box inside this one may travel only as far as this box's content bottom (Firefox: StickyScrollContainer clamps to the containing block) */
        int q, cb = y_end - pb; for (q = op_begin; q < c->d->nops; q++) { Op *o = &c->d->ops[q]; if (o->sticky && !o->stkb) o->stkb = cb; }
        for (q = lk_begin; q < c->d->nlinks; q++) { Link *k = &c->d->links[q]; if (k->fx == 2 && !k->stkb) k->stkb = cb; } }
    if (s->pos == 4 && s->offk[0] == 1) { int q; for (q = op_begin; q < c->d->nops; q++) { Op *o = &c->d->ops[q]; o->sticky = 1; o->stkt = (int)s->off[0]; o->stky = top; o->stkb = 0; o->stkh = y_end - top; }
        for (q = lk_begin; q < c->d->nlinks; q++) { Link *k = &c->d->links[q]; k->fx = 2; k->stkt = (int)s->off[0]; k->stky = top; k->stkb = 0; k->stkh = y_end - top; } }
    if (s->hasfilt)
    {   int q; for (q = op_begin; q < c->d->nops; q++)
        {   Op *o = &c->d->ops[q]; float r, g, b, lum, a; if (o->kind != OP_RECT && o->kind != OP_TEXT && o->kind != OP_LINE) continue;
            a = (float)(o->color >> 24); r = ((o->color >> 16) & 255) / 255.0f; g = ((o->color >> 8) & 255) / 255.0f; b = (o->color & 255) / 255.0f;
            if (s->fsep > 0) { float r2 = 0.393f * r + 0.769f * g + 0.189f * b, g2 = 0.349f * r + 0.686f * g + 0.168f * b, b2 = 0.272f * r + 0.534f * g + 0.131f * b; r += (r2 - r) * s->fsep; g += (g2 - g) * s->fsep; b += (b2 - b) * s->fsep; }
            if (s->fgray > 0) { lum = 0.2126f * r + 0.7152f * g + 0.0722f * b; r += (lum - r) * s->fgray; g += (lum - g) * s->fgray; b += (lum - b) * s->fgray; }
            if (s->fsat != 1) { lum = 0.2126f * r + 0.7152f * g + 0.0722f * b; r = lum + (r - lum) * s->fsat; g = lum + (g - lum) * s->fsat; b = lum + (b - lum) * s->fsat; }
            r *= s->fbri; g *= s->fbri; b *= s->fbri;
            if (s->fcon != 1) { r = (r - 0.5f) * s->fcon + 0.5f; g = (g - 0.5f) * s->fcon + 0.5f; b = (b - 0.5f) * s->fcon + 0.5f; }
            if (s->finv > 0) { r += (1 - 2 * r) * s->finv; g += (1 - 2 * g) * s->finv; b += (1 - 2 * b) * s->finv; }
            r = r < 0 ? 0 : r > 1 ? 1 : r; g = g < 0 ? 0 : g > 1 ? 1 : g; b = b < 0 ? 0 : b > 1 ? 1 : b;
            o->color = ((u32)a << 24) | ((u32)(r * 255 + 0.5f) << 16) | ((u32)(g * 255 + 0.5f) << 8) | (u32)(b * 255 + 0.5f);
        }
    }
    if (s->opac < 1.0f)
    {   int q; for (q = op_begin; q < c->d->nops; q++) { Op *o = &c->d->ops[q]; if (o->kind == OP_RECT || o->kind == OP_TEXT || o->kind == OP_LINE) o->color = (o->color & 0x00FFFFFFu) | ((u32)((o->color >> 24) * s->opac) << 24); else if (o->kind == OP_BGIMG || o->kind == OP_IMG) { int a2 = (int)((255 - o->opq) * s->opac + 0.5f); o->opq = (u8)(255 - a2); } } }
    if (0)
    {
        int bh = y_end - top;
        rect(c->d, boxx, top, boxw, (int)s->bw[0], s->bc); rect(c->d, boxx, top + bh - (int)s->bw[2], boxw, (int)s->bw[2], s->bc);
        rect(c->d, boxx, top, (int)s->bw[3], bh, s->bc); rect(c->d, boxx + boxw - (int)s->bw[1], top, (int)s->bw[1], bh, s->bc);
    }
    return y_end;
}

/* ---------------------------------------------------------------- public */
static MNode *find_tag(MNode *n, const char *t) { MNode *k, *r; if (n->type == 1 && !strcmp(n->tag, t)) return n; for (k = n->first; k; k = k->next) if (k->type == 1 && (r = find_tag(k, t))) return r; return NULL; }


/* display:contents - the element makes no box and its children take its place. For the layout pass the children are spliced into the parent's list and put back afterwards. */
typedef struct CUndo { MNode *e, *p, *first, *last; } CUndo;
static int is_ct(const MNode *k) { return k->type == 1 && k->style && k->style->display == D_CONTENTS; }
/* an inline element holding block-level children: the block pass would never see them (they sit inside an inline run), so the element is
   laid out as a block, the anonymous-block-box result of the CSS 2.1 9.2.1.1 block-in-inline split without the line fragments around it */
static void blockify_bii(MNode *n)
{
    MNode *k;
    for (k = n->first; k; k = k->next)
    {
        if (k->type != 1) continue;
        blockify_bii(k);
        if (k->style && k->style->display == D_INLINE && !k->style->ib && !k->style->float_ && !k->style->posabs && strcmp(k->tag, "img") && strcmp(k->tag, "svg") && strcmp(k->tag, "br"))
        {   MNode *q; for (q = k->first; q; q = q->next) if (q->type == 1 && q->style && q->style->display != D_NONE && !q->style->posabs && is_block_style(q->style)) { ((Style *)k->style)->display = D_BLOCK; break; } }
    }
}
static void ct_flat(MNode *n, CUndo **u, int *nu, int *cu)
{
    MNode *k = n->first;
    while (k)
    {
        MNode *nx = k->next;
        if (is_ct(k))
        {
            MNode *f = k->first, *l = k->last, *q;
            if (*nu == *cu) { *cu = *cu ? *cu * 2 : 16; *u = (CUndo *)realloc(*u, (size_t)*cu * sizeof(CUndo)); }
            (*u)[*nu].e = k; (*u)[*nu].p = n; (*u)[*nu].first = f; (*u)[*nu].last = l; (*nu)++;
            if (f)
            {
                for (q = f; q; q = q->next) q->parent = n;
                f->prev = k->prev; l->next = k->next;
                if (k->prev) k->prev->next = f; else n->first = f;
                if (k->next) k->next->prev = l; else n->last = l;
            }
            else { if (k->prev) k->prev->next = k->next; else n->first = k->next; if (k->next) k->next->prev = k->prev; else n->last = k->prev; }
            k = f ? f : nx; continue;
        }
        if (k->type == 1) ct_flat(k, u, nu, cu);
        k = k->next;
    }
}
static void ct_undo(CUndo *u, int nu)
{
    int i;
    for (i = nu - 1; i >= 0; i--)
    {
        MNode *e = u[i].e, *p = u[i].p, *f = u[i].first, *l = u[i].last, *q;
        if (f) { for (q = f; q; q = q->next) { q->parent = e; if (q == l) break; } f->prev = NULL; l->next = NULL; }
        if (e->prev) e->prev->next = e; else p->first = e;
        if (e->next) e->next->prev = e; else p->last = e;
    }
    free(u);
}
static void doc_relayout_once(Doc *d, int vw);
void doc_relayout(Doc *d, int vw)
{
    int pass;
    for (pass = 0; pass < 3; pass++)
    {   g_cq_changed = 0; doc_relayout_once(d, vw);
        if (!g_cq_changed || !d->sheet || pass == 2) break;
        d->csshash = 0; css_reset_used_vh(); css_restyle(d);
    }
}
static void doc_relayout_once(Doc *d, int vw)
{
    g_lay_stamp++;
    Ctx c; int pend = 0, y; CUndo *ctu = NULL; int ctn = 0;
    MNode *body, *html;
    if (!d->larena) d->larena = arena_new();
    arena_reset(d->larena);
    d->lay_gen++; d->nops = 0; d->nlinks = 0; d->width = vw; d->sel_on = 0; d->sa_op = -1;
    css_set_viewport(vw); css_set_viewport_h(d->vh);
    if (d->sheet && (d->style_vw != vw || (d->usesvh && d->style_vh != (d->vh > 0 ? d->vh : 600))))
    {   /* the viewport changed: media queries and vw/vh lengths are evaluated against it, so cascade again */
        d->csshash = 0; css_reset_used_vh(); css_restyle(d); d->usesvh = css_used_vh();
    }
    d->style_vw = vw; d->style_vh = d->vh > 0 ? d->vh : 600;
    c.d = d; c.p = d->plat; c.depth = 0; c.forcew = -1; c.forceh = -1; c.parh = -1; c.nfl = 0; c.availw = vw;
    { int nu = 0, cu = 0; ctu = NULL; ct_flat(d->root, &ctu, &nu, &cu); ctn = nu; }
    blockify_bii(d->root);
    html = find_tag(d->root, "html"); body = find_tag(d->root, "body");
    d->canvas = 0xFFFFFFFF;
    if (body && body->style && body->style->bg) d->canvas = body->style->bg | 0xFF000000;
    if (html && html->style && html->style->bg) d->canvas = html->style->bg | 0xFF000000;
    y = 0;
    c.pqn = 0;
    if (body) { u32 bg = body->style->bg; body->style->bg = 0; y = block(&c, body, 0, 0, vw, &pend); body->style->bg = bg; }
    else y = children(&c, d->root, 0, 0, vw, &pend);
    { int pass; for (pass = 0; pass < 2 && c.pqn; pass++) { resolve_pq(&c, 0, 0, 0, vw, d->vh > 0 ? d->vh : 600, 0); resolve_pq(&c, 0, 0, 0, vw, d->vh > 0 ? d->vh : 600, 1); } }
    ct_undo(ctu, ctn);
    if (d->popup && ctl_kind(d->popup) == CTL_SELECT)
    {   const MNode *arr[256]; int n = doc_popup_options(d->popup, arr, 256), i, sel = -1, show = n > 12 ? 12 : n; Op o;
        for (i = 0; i < n; i++) if (node_attr(arr[i], "selected")) sel = i; if (sel < 0 && n) sel = 0;
        if (show > 0)
        {
            memset(&o, 0, sizeof o); o.kind = OP_RECT; o.x = d->popx - 1; o.y = d->popy - 1; o.w = d->popw + 2; o.h = show * POP_ROWH + 2; o.color = 0xFF767676; o.fixed = 0; add_op(d, o);
            memset(&o, 0, sizeof o); o.kind = OP_RECT; o.x = d->popx; o.y = d->popy; o.w = d->popw; o.h = show * POP_ROWH; o.color = 0xFFFFFFFF; add_op(d, o);
            for (i = 0; i < show; i++)
            {
                char *tt = ctl_text(arr[i]); int fh = d->plat->font_height(14); const char *s2 = tt ? tt : "";
                if (i == sel) { memset(&o, 0, sizeof o); o.kind = OP_RECT; o.x = d->popx; o.y = d->popy + i * POP_ROWH; o.w = d->popw; o.h = POP_ROWH; o.color = 0xFF3B7BD8; add_op(d, o); }
                memset(&o, 0, sizeof o); o.kind = OP_TEXT; o.x = d->popx + 6; o.y = d->popy + i * POP_ROWH + (POP_ROWH - fh) / 2; o.w = d->popw - 12; o.h = fh; o.s = arena_strndup(d->larena, s2, strlen(s2)); o.n = (int)strlen(s2); o.fs = 14; o.color = i == sel ? 0xFFFFFFFF : 0xFF000000; add_op(d, o);
                free(tt);
            }
        }
    }
    d->height = y + pend;
    if (d->height < 1) d->height = 1;
}

Doc *doc_load(const char *html, size_t n, int vw, const Plat *p)
{
    Doc *d = (Doc *)calloc(1, sizeof *d); MNode *t;
    d->arena = arena_new(); d->plat = p; d->canvas = 0xFFFFFFFF; css_set_viewport(vw); css_set_viewport_h(0);
    d->root = html_parse(d->arena, html, n); d->quirks = html_is_quirks(html, n);
    css_reset_used_vh(); css_restyle(d); d->usesvh = css_used_vh(); d->style_vw = vw; d->style_vh = 600;
    t = find_tag(d->root, "title"); d->title = t && t->first ? arena_strndup(d->arena, t->first->text, (size_t)t->first->tlen) : "";
    doc_relayout(d, vw);
    return d;
}
static void free_imgs(MNode *n) { MNode *k; if (n->img) { img_free((Img *)n->img); n->img = NULL; } if (n->bgimg) { img_free((Img *)n->bgimg); n->bgimg = NULL; } if (n->maskimg) { img_free((Img *)n->maskimg); n->maskimg = NULL; } for (k = n->first; k; k = k->next) free_imgs(k); }
void doc_free(Doc *d) { if (!d) return; free(d->src); if (d->icon) img_free((Img *)d->icon); free_imgs(d->root); free(d->ops); free(d->links); arena_free(d->arena); if (d->sarena) arena_free(d->sarena); if (d->larena) arena_free(d->larena); if (d->carena) arena_free(d->carena); css_free_sheet(d); free(d); }
int mer_sticky_shift(int stkt, int stky, int stkb, int stkh, int sy)
{
    int sh = stkt - (stky - sy), mx;
    if (sh < 0) return 0;
    if (stkb > 0) { mx = stkb - (stky + stkh); if (sh > mx) sh = mx; if (sh < 0) sh = 0; }
    return sh;
}
static int op_dy(const Doc *d, const Op *o) { return o->fixed ? d->scrolly : o->sticky ? mer_sticky_shift(o->stkt, o->stky, o->stkb, o->stkh, d->scrolly) : 0; }
static int lk_dy(const Doc *d, const Link *l) { return l->fx == 1 ? d->scrolly : l->fx == 2 ? mer_sticky_shift(l->stkt, l->stky, l->stkb, l->stkh, d->scrolly) : 0; }
const char *doc_link_at(const Doc *d, int x, int y)
{
    int i; for (i = d->nlinks - 1; i >= 0; i--) { const Link *l = &d->links[i]; int dy = lk_dy(d, l); if (x >= l->x && x < l->x + l->w && y >= l->y + dy && y < l->y + dy + l->h) return l->href; }
    return NULL;
}

MNode *doc_node_at(const Doc *d, int x, int y)
{
    int i;
    for (i = d->nops - 1; i >= 0; i--)
    {
        const Op *o = &d->ops[i];
        if (!o->node || o->kind == OP_LINE || o->kind == OP_BOX) continue;
        { int dy = op_dy(d, o); if (x >= o->x && x < o->x + o->w && y >= o->y + dy && y < o->y + dy + o->h) return (MNode *)o->node; }
    }
    return NULL;
}
