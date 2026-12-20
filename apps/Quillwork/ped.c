/* ped.c - the editor: selection, editing with undo/redo, formatting, clipboard, find */
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include <math.h>
#include "parch.h"

void (*Plat_ClipSet)(const char *utf8, int len);
char *(*Plat_ClipGet)(int *len);

static void OnSplice(void *u, int pos, int ndel, int nins) { Ed *e = (Ed *)u; Lay_Edit(&e->L, &e->d, pos, ndel, nins); }

void Ed_Init(Ed *e)
{
    memset(e, 0, sizeof *e);
    Doc_Init(&e->d); Lay_Init(&e->L);
    e->d.user = e; e->d.onSplice = OnSplice;
    e->zoom = 1.0f; e->viewW = 800; e->viewH = 600; e->matchCase = 0;
    Lay_All(&e->L, &e->d, e->zoom, e->viewW - 2 * MARGIN_X);
}

static void FreeRec(UndoRec *r) { free(r->oc); free(r->of); free(r->op); free(r->nc); free(r->nf); free(r->np); memset(r, 0, sizeof *r); }
static void ClearUndo(Ed *e) { int i; for (i = 0; i < e->nu; i++) FreeRec(&e->u[i]); e->nu = e->upos = 0; e->lastKind = 0; }

void Ed_Free(Ed *e)
{
    ClearUndo(e); free(e->u); free(e->cc); free(e->cf); free(e->cp); free(e->cplain);
    Lay_Free(&e->L); Doc_Free(&e->d);
}

static void Relayout(Ed *e) { Lay_All(&e->L, &e->d, e->zoom, e->viewW - 2 * MARGIN_X); }

void Ed_NewDoc(Ed *e)
{
    ClearUndo(e); Doc_Reset(&e->d);
    e->caret = e->anchor = 0; e->upstream = 0; e->pendOn = 0; e->goalOn = 0; e->scrollY = 0;
    e->modified = 0; e->path[0] = 0; e->isRTF = 1; e->saveRTF = 1; e->d.enc = 0;
    Relayout(e);
}

void Ed_Resize(Ed *e, int w, int h)
{
    e->viewW = w < 120 ? 120 : w; e->viewH = h < 40 ? 40 : h;
    Relayout(e); Ed_Scroll(e, 0);
}

void Ed_SetZoom(Ed *e, float z)
{
    if (z < 0.5f) z = 0.5f; if (z > 3.0f) z = 3.0f;
    if (fabsf(z - e->zoom) < 0.001f) return;
    {   float ratio = e->L.totalH > 0 ? (float)e->scrollY / (float)e->L.totalH : 0;
        e->zoom = z; Relayout(e); e->scrollY = (int)(ratio * e->L.totalH); }
    Ed_EnsureVisible(e);
}

int Ed_Sel(const Ed *e, int *a, int *b)
{
    int x = e->anchor < e->caret ? e->anchor : e->caret, y = e->anchor < e->caret ? e->caret : e->anchor;
    if (a) *a = x; if (b) *b = y;
    return x != y;
}

int Ed_DocHeight(const Ed *e) { return e->L.totalH; }

static void ClampScroll(Ed *e)
{
    int mx = e->L.totalH + 24 - e->viewH;
    if (mx < 0) mx = 0;
    if (e->scrollY > mx) e->scrollY = mx;
    if (e->scrollY < 0) e->scrollY = 0;
}
void Ed_Scroll(Ed *e, int dy) { e->scrollY += dy; ClampScroll(e); }

void Ed_EnsureVisible(Ed *e)
{
    int li = Lay_LineOf(&e->L, e->caret, e->upstream);
    if (li >= 0 && li < e->L.n) {
        const Line *ln = &e->L.l[li];
        if (ln->y < e->scrollY + 12) e->scrollY = ln->y - 12;
        else if (ln->y + ln->h > e->scrollY + e->viewH - 12) e->scrollY = ln->y + ln->h - e->viewH + 12;
    }
    ClampScroll(e);
}

/* ---------------------------------------------------------------- undoable edits */
static int Clamp(const Doc *d, int v) { return v < 0 ? 0 : v > d->n - 1 ? d->n - 1 : v; }

static u32 InsFmt(const Ed *e, int pos)
{
    const Doc *d = &e->d;
    if (e->pendOn) return e->pendFmt;
    if (pos > 0 && d->c[pos - 1] != 10) return d->f[pos - 1];
    return d->f[pos < d->n ? pos : d->n - 1];
}

static void *Dup(const void *p, size_t n) { void *q = malloc(n ? n : 1); if (q && n) memcpy(q, p, n); return q; }

void Ed_Replace(Ed *e, int pos, int ndel, const u32 *c, const u32 *f, const u8 *p, int nins, int kind)
{
    Doc *d = &e->d; UndoRec *r = NULL; int merged = 0;
    pos = Clamp(d, pos); if (ndel < 0) ndel = 0; if (pos + ndel > d->n - 1) ndel = d->n - 1 - pos;
    if (!ndel && !nins) return;
    /* anything that could be redone is gone now */
    if (e->upos < e->nu) { int i; for (i = e->upos; i < e->nu; i++) FreeRec(&e->u[i]); e->nu = e->upos; }
    if (e->nu > 0) r = &e->u[e->nu - 1];
    if (r && kind && kind == e->lastKind) {
        if (kind == 1 && ndel == 0 && r->nold == 0 && r->pos + r->nnew == pos) {                         /* typing continues */
            r->nc = (u32 *)realloc(r->nc, sizeof(u32) * (r->nnew + nins)); r->nf = (u32 *)realloc(r->nf, sizeof(u32) * (r->nnew + nins)); r->np = (u8 *)realloc(r->np, r->nnew + nins);
            memcpy(r->nc + r->nnew, c, sizeof(u32) * nins); memcpy(r->nf + r->nnew, f, sizeof(u32) * nins);
            if (p) memcpy(r->np + r->nnew, p, nins); else memset(r->np + r->nnew, 0, nins);
            r->nnew += nins; merged = 1;
        } else if (kind == 2 && nins == 0 && r->nnew == 0 && r->pos == pos + ndel) {                    /* backspace continues */
            u32 *oc = (u32 *)malloc(sizeof(u32) * (r->nold + ndel)), *of = (u32 *)malloc(sizeof(u32) * (r->nold + ndel)); u8 *op = (u8 *)malloc(r->nold + ndel);
            memcpy(oc, d->c + pos, sizeof(u32) * ndel); memcpy(of, d->f + pos, sizeof(u32) * ndel); memcpy(op, d->p + pos, ndel);
            memcpy(oc + ndel, r->oc, sizeof(u32) * r->nold); memcpy(of + ndel, r->of, sizeof(u32) * r->nold); memcpy(op + ndel, r->op, r->nold);
            free(r->oc); free(r->of); free(r->op); r->oc = oc; r->of = of; r->op = op; r->nold += ndel; r->pos = pos; merged = 1;
        } else if (kind == 3 && nins == 0 && r->nnew == 0 && r->pos == pos) {                           /* delete continues */
            r->oc = (u32 *)realloc(r->oc, sizeof(u32) * (r->nold + ndel)); r->of = (u32 *)realloc(r->of, sizeof(u32) * (r->nold + ndel)); r->op = (u8 *)realloc(r->op, r->nold + ndel);
            memcpy(r->oc + r->nold, d->c + pos, sizeof(u32) * ndel); memcpy(r->of + r->nold, d->f + pos, sizeof(u32) * ndel); memcpy(r->op + r->nold, d->p + pos, ndel);
            r->nold += ndel; merged = 1;
        }
    }
    if (!merged) {
        if (e->nu >= e->capu) { e->capu = e->capu ? e->capu * 2 : 64; e->u = (UndoRec *)realloc(e->u, sizeof(UndoRec) * e->capu); }
        if (e->nu >= 2000) { FreeRec(&e->u[0]); memmove(e->u, e->u + 1, sizeof(UndoRec) * (e->nu - 1)); e->nu--; }
        r = &e->u[e->nu++]; memset(r, 0, sizeof *r);
        r->pos = pos; r->nold = ndel; r->nnew = nins; r->kind = kind;
        r->oc = (u32 *)Dup(d->c + pos, sizeof(u32) * ndel); r->of = (u32 *)Dup(d->f + pos, sizeof(u32) * ndel); r->op = (u8 *)Dup(d->p + pos, ndel);
        r->nc = (u32 *)Dup(c, sizeof(u32) * nins); r->nf = (u32 *)Dup(f, sizeof(u32) * nins);
        if (p) r->np = (u8 *)Dup(p, nins); else { r->np = (u8 *)malloc(nins ? nins : 1); memset(r->np, 0, nins); }
        r->caret0 = e->caret; r->anchor0 = e->anchor;
    }
    e->upos = e->nu;
    Doc_Splice(d, pos, ndel, c, f, p, nins);
    e->caret = e->anchor = pos + nins; e->upstream = 0; e->goalOn = 0; e->pendOn = 0;
    r->caret1 = e->caret; r->anchor1 = e->anchor;
    e->modified = 1; e->docVer++; e->lastKind = kind;
    Ed_EnsureVisible(e);
}

void Ed_Undo(Ed *e)
{
    UndoRec *r;
    if (e->upos <= 0) return;
    r = &e->u[--e->upos];
    Doc_Splice(&e->d, r->pos, r->nnew, r->oc, r->of, r->op, r->nold);
    e->caret = r->caret0; e->anchor = r->anchor0; e->upstream = 0; e->goalOn = 0; e->pendOn = 0; e->lastKind = 0;
    e->modified = 1; e->docVer++; Ed_EnsureVisible(e);
}
void Ed_Redo(Ed *e)
{
    UndoRec *r;
    if (e->upos >= e->nu) return;
    r = &e->u[e->upos++];
    Doc_Splice(&e->d, r->pos, r->nold, r->nc, r->nf, r->np, r->nnew);
    e->caret = r->caret1; e->anchor = r->anchor1; e->upstream = 0; e->goalOn = 0; e->pendOn = 0; e->lastKind = 0;
    e->modified = 1; e->docVer++; Ed_EnsureVisible(e);
}

/* ---------------------------------------------------------------- typing and deleting */
static void DeleteSel(Ed *e)
{
    int a, b;
    if (Ed_Sel(e, &a, &b)) Ed_Replace(e, a, b - a, NULL, NULL, NULL, 0, 0);
}

void Ed_InsertChars(Ed *e, const u32 *cp, int n, int kind)
{
    Doc *d = &e->d; int a, b, i, m = 0, hadSel; u32 *c, *f; u8 *p; u32 fm; u8 pa;
    if (n <= 0) return;
    hadSel = Ed_Sel(e, &a, &b);
    if (!hadSel) a = b = e->caret;
    fm = InsFmt(e, hadSel ? a : e->caret);
    pa = d->p[Doc_ParaEnd(d, a)];
    c = (u32 *)malloc(sizeof(u32) * n); f = (u32 *)malloc(sizeof(u32) * n); p = (u8 *)malloc(n);
    for (i = 0; i < n; i++) {
        u32 ch = cp[i];
        if (ch == 13) continue;
        if (ch < 32 && ch != 9 && ch != 10) continue;
        c[m] = ch; f[m] = fm; p[m] = (ch == 10) ? pa : 0; m++;
    }
    if (m) Ed_Replace(e, a, b - a, c, f, p, m, hadSel ? 0 : kind);
    free(c); free(f); free(p);
}

void Ed_InsertNewline(Ed *e)
{
    Doc *d = &e->d; u32 nl = 10; int a, b;
    if (!Ed_Sel(e, &a, &b)) {
        int ps = Doc_ParaStart(d, e->caret), pe = Doc_ParaEnd(d, e->caret);
        if (ps == pe && (d->p[pe] & PP_BULLET)) {                       /* Enter on an empty bullet ends the list */
            u32 f = d->f[pe]; u8 p = (u8)(d->p[pe] & ~PP_BULLET);
            Ed_Replace(e, pe, 1, &nl, &f, &p, 1, 0);
            e->caret = e->anchor = pe; return;
        }
    }
    Ed_InsertChars(e, &nl, 1, 0);
}

static int IsWord(u32 c) { return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_' || c >= 128; }
static int WordLeft(const Doc *d, int pos)
{
    while (pos > 0 && d->c[pos - 1] == ' ') pos--;
    if (pos > 0 && d->c[pos - 1] == 10) return pos - 1;
    if (pos > 0 && IsWord(d->c[pos - 1])) while (pos > 0 && IsWord(d->c[pos - 1])) pos--;
    else if (pos > 0) while (pos > 0 && !IsWord(d->c[pos - 1]) && d->c[pos - 1] != ' ' && d->c[pos - 1] != 10) pos--;
    return pos;
}
static int WordRight(const Doc *d, int pos)
{
    int len = Doc_Len(d);
    if (pos >= len) return len;
    if (d->c[pos] == 10) return pos + 1;
    if (IsWord(d->c[pos])) while (pos < len && IsWord(d->c[pos])) pos++;
    else while (pos < len && !IsWord(d->c[pos]) && d->c[pos] != ' ' && d->c[pos] != 10) pos++;
    while (pos < len && d->c[pos] == ' ') pos++;
    return pos;
}

void Ed_Backspace(Ed *e, int word)
{
    Doc *d = &e->d; int a, b;
    if (Ed_Sel(e, &a, &b)) { DeleteSel(e); return; }
    if (e->caret <= 0) return;
    {   int ps = Doc_ParaStart(d, e->caret), pe = Doc_ParaEnd(d, e->caret);
        if (e->caret == ps && (d->p[pe] & (PP_BULLET | (7 << 3)))) {                 /* at the start of a bullet / indented paragraph: take the list formatting off first */
            u32 f = d->f[pe], c = 10; u8 p = d->p[pe];
            if (p & PP_BULLET) p = (u8)(p & ~PP_BULLET); else p = (u8)(p & ~(7 << 3));
            { int keep = e->caret; Ed_Replace(e, pe, 1, &c, &f, &p, 1, 0); e->caret = e->anchor = keep; }
            return;
        } }
    {   int from = word ? WordLeft(d, e->caret) : e->caret - 1;
        Ed_Replace(e, from, e->caret - from, NULL, NULL, NULL, 0, word ? 0 : 2); }
}

void Ed_DeleteFwd(Ed *e, int word)
{
    Doc *d = &e->d; int a, b, len = Doc_Len(d);
    if (Ed_Sel(e, &a, &b)) { DeleteSel(e); return; }
    if (e->caret >= len) return;
    {   int to = word ? WordRight(d, e->caret) : e->caret + 1;
        Ed_Replace(e, e->caret, to - e->caret, NULL, NULL, NULL, 0, word ? 0 : 3); }
}

/* ---------------------------------------------------------------- caret movement */
void Ed_SetCaret(Ed *e, int pos, int extend, int upstream)
{
    pos = pos < 0 ? 0 : pos > Doc_Len(&e->d) ? Doc_Len(&e->d) : pos;
    e->caret = pos; if (!extend) e->anchor = pos;
    e->upstream = upstream; e->goalOn = 0; e->pendOn = 0; e->lastKind = 0;
    Ed_EnsureVisible(e);
}

void Ed_Move(Ed *e, int how, int extend)
{
    const Doc *d = &e->d; int len = Doc_Len(d), p = e->caret, up = 0, a, b, sel = Ed_Sel(e, &a, &b), li, keepGoal = 0;
    li = Lay_LineOf(&e->L, p, e->upstream);
    switch (how) {
    case MV_LEFT:  if (sel && !extend) p = a; else if (p > 0) p--; break;
    case MV_RIGHT: if (sel && !extend) p = b; else if (p < len) p++; break;
    case MV_WORDL: p = WordLeft(d, p); break;
    case MV_WORDR: p = WordRight(d, p); break;
    case MV_HOME:  p = e->L.l[li].s; break;
    case MV_END:   p = e->L.l[li].e; if (!e->L.l[li].last) up = 1; break;
    case MV_DOCHOME: p = 0; break;
    case MV_DOCEND:  p = len; break;
    case MV_UP: case MV_DOWN: case MV_PGUP: case MV_PGDN: {
        int target = li, ty; float gx;
        if (!e->goalOn) { e->goalX = Lay_X(&e->L, d, li, p); e->goalOn = 1; }
        gx = e->goalX; keepGoal = 1;
        if (how == MV_UP) target = li - 1;
        else if (how == MV_DOWN) target = li + 1;
        else {
            int dy = how == MV_PGUP ? -(e->viewH - 40) : (e->viewH - 40);
            ty = e->L.l[li].y + dy; if (ty < 0) ty = 0;
            { int t = Lay_LineOf(&e->L, Lay_Hit(&e->L, d, 0, (float)ty, NULL), 0); target = t; }
            e->scrollY += dy;
        }
        if (target < 0) { p = 0; up = 0; }
        else if (target >= e->L.n) { p = len; up = 0; }
        else { const Line *t = &e->L.l[target]; p = Lay_Hit(&e->L, d, gx, t->y + t->h * 0.5f, &up); }
        break; }
    }
    if (p < 0) p = 0; if (p > len) p = len;
    e->caret = p; if (!extend) e->anchor = p;
    e->upstream = up; e->pendOn = 0; e->lastKind = 0;
    if (!keepGoal) e->goalOn = 0;
    Ed_EnsureVisible(e);
}

void Ed_SelectAll(Ed *e) { e->anchor = 0; e->caret = Doc_Len(&e->d); e->goalOn = 0; e->pendOn = 0; e->lastKind = 0; }
void Ed_SelectWord(Ed *e, int pos)
{
    const Doc *d = &e->d; int len = Doc_Len(d), a = pos, b = pos;
    if (pos > len) pos = len;
    a = b = pos;
    if (pos < len && IsWord(d->c[pos])) { while (a > 0 && IsWord(d->c[a - 1])) a--; while (b < len && IsWord(d->c[b])) b++; }
    else if (pos > 0 && IsWord(d->c[pos - 1])) { while (a > 0 && IsWord(d->c[a - 1])) a--; }
    else if (pos < len && d->c[pos] != 10) { b = pos + 1; }
    while (b < len && d->c[b] == ' ') b++;
    e->anchor = a; e->caret = b; e->goalOn = 0; e->pendOn = 0; e->lastKind = 0;
}
void Ed_SelectPara(Ed *e, int pos)
{
    const Doc *d = &e->d; int a = Doc_ParaStart(d, pos), b = Doc_ParaEnd(d, pos);
    if (b < Doc_Len(d)) b++;
    e->anchor = a; e->caret = b; e->goalOn = 0; e->pendOn = 0; e->lastKind = 0;
}

/* ---------------------------------------------------------------- character formatting */
u32 Ed_CurFmt(const Ed *e)
{
    int a, b;
    if (e->pendOn) return e->pendFmt;
    if (Ed_Sel(e, &a, &b)) return e->d.f[a];
    return InsFmt(e, e->caret);
}
u8 Ed_CurPara(const Ed *e) { return e->d.p[Doc_ParaEnd(&e->d, e->caret)]; }

/* replaces [a,b) by itself with a changed format (one undo step), keeping the selection */
static void ReformatRange(Ed *e, int a, int b, u32 mask, u32 value, int keepSel)
{
    Doc *d = &e->d; int n = b - a, i, changed = 0, ca = e->anchor, cc = e->caret; u32 *c, *f; u8 *p;
    if (n <= 0) return;
    c = (u32 *)Dup(d->c + a, sizeof(u32) * n); f = (u32 *)Dup(d->f + a, sizeof(u32) * n); p = (u8 *)Dup(d->p + a, n);
    for (i = 0; i < n; i++) { u32 nf = (f[i] & ~mask) | value; if (nf != f[i]) { f[i] = nf; changed = 1; } }
    if (changed) Ed_Replace(e, a, n, c, f, p, n, 0);
    if (keepSel) { e->anchor = ca; e->caret = cc; }
    free(c); free(f); free(p);
}

void Ed_ApplyFmt(Ed *e, u32 mask, u32 value)
{
    int a, b; Doc *d = &e->d;
    if (Ed_Sel(e, &a, &b)) { ReformatRange(e, a, b, mask, value, 1); e->pendOn = 0; return; }
    {   u32 cur = InsFmt(e, e->caret);
        if (d->c[e->caret] == 10 && (e->caret == 0 || d->c[e->caret - 1] == 10)) {          /* an empty paragraph: its mark carries the format */
            int keep = e->caret; ReformatRange(e, keep, keep + 1, mask, value, 0); e->caret = e->anchor = keep;
        }
        e->pendFmt = (cur & ~mask) | value; e->pendOn = 1; }
}

void Ed_ToggleFlag(Ed *e, u32 flag)
{
    int a, b, all = 1, i;
    if (Ed_Sel(e, &a, &b)) { for (i = a; i < b; i++) if (e->d.c[i] != 10 && !(e->d.f[i] & flag)) { all = 0; break; } }
    else all = (Ed_CurFmt(e) & flag) != 0;
    Ed_ApplyFmt(e, flag, all ? 0 : flag);
}
void Ed_SetSize(Ed *e, int pt) { if (pt < 6) pt = 6; if (pt > 200) pt = 200; Ed_ApplyFmt(e, 0xFFu, (u32)pt); }
void Ed_SetFamily(Ed *e, int fam) { Ed_ApplyFmt(e, 3u << 8, (u32)fam << 8); }
void Ed_SetColor(Ed *e, int idx) { Ed_ApplyFmt(e, 0xFFu << 16, (u32)idx << 16); }
void Ed_GrowSize(Ed *e, int dir)
{
    static const int st[] = { 6, 7, 8, 9, 10, 11, 12, 14, 16, 18, 20, 22, 24, 26, 28, 32, 36, 40, 48, 60, 72, 96, 120, 160, 200 };
    int cur = FM_SIZE(Ed_CurFmt(e)), i, n = (int)(sizeof st / sizeof st[0]);
    if (dir > 0) { for (i = 0; i < n; i++) if (st[i] > cur) { Ed_SetSize(e, st[i]); return; } }
    else { for (i = n - 1; i >= 0; i--) if (st[i] < cur) { Ed_SetSize(e, st[i]); return; } }
}

/* ---------------------------------------------------------------- paragraph formatting */
static void ParaApply(Ed *e, int op, int arg)
{
    Doc *d = &e->d; int a, b, sel = Ed_Sel(e, &a, &b), ps, pe, n, i, ca = e->anchor, cc = e->caret, desired = 0, changed = 0; u32 *c, *f; u8 *p;
    if (!sel) b = a = e->caret; else b = b - 1 < a ? a : b - 1;
    ps = Doc_ParaStart(d, a); pe = Doc_ParaEnd(d, b); n = pe + 1 - ps;
    c = (u32 *)Dup(d->c + ps, sizeof(u32) * n); f = (u32 *)Dup(d->f + ps, sizeof(u32) * n); p = (u8 *)Dup(d->p + ps, n);
    if (op == 1) desired = (p[Doc_ParaEnd(d, a) - ps] & PP_BULLET) ? 0 : 1;           /* bullets: follow the first paragraph */
    for (i = 0; i < n; i++) if (c[i] == 10) {
        u8 o = p[i], nw = o; int al = PP_ALIGN(o), ind = PP_IND(o);
        if (op == 0) al = arg;
        else if (op == 1) nw = (u8)(desired ? (o | PP_BULLET) : (o & ~PP_BULLET));
        else if (op == 2) { ind += arg; if (ind < 0) ind = 0; if (ind > 7) ind = 7; }
        if (op != 1) nw = PP_MAKE(al, (o & PP_BULLET) != 0, ind);
        if (nw != o) { p[i] = nw; changed = 1; }
    }
    if (changed) Ed_Replace(e, ps, n, c, f, p, n, 0);
    e->anchor = ca; e->caret = cc; e->upstream = 0;
    free(c); free(f); free(p);
}
void Ed_SetAlign(Ed *e, int al) { ParaApply(e, 0, al); }
void Ed_ToggleBullet(Ed *e) { ParaApply(e, 1, 0); }
void Ed_Indent(Ed *e, int delta) { ParaApply(e, 2, delta); }

/* ---------------------------------------------------------------- clipboard */
static char *ToUtf8(const u32 *c, int n, int *outLen)
{
    char *s = (char *)malloc((size_t)n * 4 + 1); int i, k = 0;
    for (i = 0; i < n; i++) k += Txt_ToUtf8(c[i], s + k);
    s[k] = 0; if (outLen) *outLen = k; return s;
}

void Ed_Copy(Ed *e)
{
    int a, b, n, len;
    if (!Ed_Sel(e, &a, &b)) return;
    n = b - a;
    free(e->cc); free(e->cf); free(e->cp); free(e->cplain);
    e->cc = (u32 *)Dup(e->d.c + a, sizeof(u32) * n); e->cf = (u32 *)Dup(e->d.f + a, sizeof(u32) * n); e->cp = (u8 *)Dup(e->d.p + a, n); e->cn = n;
    memcpy(e->ccol, e->d.col, sizeof e->ccol); e->cncol = e->d.ncol;
    e->cplain = ToUtf8(e->cc, n, &len);
    if (Plat_ClipSet) Plat_ClipSet(e->cplain, len);
}
void Ed_Cut(Ed *e) { int a, b; if (!Ed_Sel(e, &a, &b)) return; Ed_Copy(e); DeleteSel(e); }

void Ed_PastePlain(Ed *e, const char *s, int len)
{
    u32 *cp = (u32 *)malloc(sizeof(u32) * (len + 1)); int i = 0, n = 0;
    while (i < len) { u32 c; i += PF_Utf8(s + i, &c); if (c == 13) { if (i < len && s[i] == 10) continue; c = 10; } cp[n++] = c; }
    Ed_InsertChars(e, cp, n, 0); free(cp);
}

void Ed_Paste(Ed *e)
{
    int len = 0, usedInternal = 0; char *sys = Plat_ClipGet ? Plat_ClipGet(&len) : NULL;
    if (e->cn > 0 && e->cplain && (!sys || (len == (int)strlen(e->cplain) && !memcmp(sys, e->cplain, len)))) {
        int a, b, i; u32 *f = (u32 *)Dup(e->cf, sizeof(u32) * e->cn);
        for (i = 0; i < e->cn; i++) {                                    /* colours are table indexes: carry them over by value */
            int ci = FM_COL(f[i]);
            if (ci > 0 && ci < e->cncol) f[i] = (f[i] & ~(0xFFu << 16)) | ((u32)Doc_Color(&e->d, e->ccol[ci]) << 16);
            else if (ci >= e->cncol) f[i] &= ~(0xFFu << 16);
        }
        if (!Ed_Sel(e, &a, &b)) a = b = e->caret;
        Ed_Replace(e, a, b - a, e->cc, f, e->cp, e->cn, 0);
        free(f); usedInternal = 1;
    }
    if (!usedInternal && sys && len > 0) Ed_PastePlain(e, sys, len);
    free(sys);
}

/* ---------------------------------------------------------------- find and replace */
static u32 Fold(u32 c) { if (c < 128) return (c >= 'A' && c <= 'Z') ? c + 32 : c; if (c >= 0xC0 && c <= 0xDE && c != 0xD7) return c + 32; return c; }
static int Needle(const char *s, u32 *out, int max) { int i = 0, n = 0; while (s[i] && n < max) { u32 c; i += PF_Utf8(s + i, &c); out[n++] = c; } return n; }

static int MatchAt(const Ed *e, int pos, const u32 *nd, int nn)
{
    int i;
    if (pos + nn > Doc_Len(&e->d)) return 0;
    for (i = 0; i < nn; i++) {
        u32 x = e->d.c[pos + i], y = nd[i];
        if (e->matchCase ? x != y : Fold(x) != Fold(y)) return 0;
    }
    return 1;
}

int Ed_Find(Ed *e, int forward, int wrap)
{
    u32 nd[128]; int nn = Needle(e->findS, nd, 128), len = Doc_Len(&e->d), a, b, from, i;
    if (nn == 0 || len < nn) return 0;
    Ed_Sel(e, &a, &b);
    if (forward) {
        for (from = b, i = 0; from + nn <= len; from++) if (MatchAt(e, from, nd, nn)) goto found; else i++;
        if (wrap) for (from = 0; from < b && from + nn <= len; from++) if (MatchAt(e, from, nd, nn)) goto found;
    } else {
        for (from = (a - 1 < len - nn ? a - 1 : len - nn); from >= 0; from--) if (MatchAt(e, from, nd, nn)) goto found;
        if (wrap) for (from = len - nn; from >= a; from--) if (MatchAt(e, from, nd, nn)) goto found;
    }
    return 0;
found:
    e->anchor = from; e->caret = from + nn; e->upstream = 0; e->goalOn = 0; e->pendOn = 0; e->lastKind = 0;
    Ed_EnsureVisible(e);
    return 1;
}

static int SelMatches(const Ed *e)
{
    u32 nd[128]; int nn = Needle(e->findS, nd, 128), a, b;
    if (nn == 0 || !Ed_Sel(e, &a, &b) || b - a != nn) return 0;
    return MatchAt(e, a, nd, nn);
}

int Ed_ReplaceOne(Ed *e)
{
    if (SelMatches(e)) {
        u32 rp[128], *f; int rn = Needle(e->replS, rp, 128), a, b, i; u8 *p; u32 fm;
        Ed_Sel(e, &a, &b); fm = e->d.f[a];
        f = (u32 *)malloc(sizeof(u32) * (rn + 1)); p = (u8 *)calloc(rn + 1, 1);
        for (i = 0; i < rn; i++) f[i] = fm;
        Ed_Replace(e, a, b - a, rp, f, p, rn, 0);
        free(f); free(p);
    }
    return Ed_Find(e, 1, 1);
}

int Ed_ReplaceAll(Ed *e)
{
    u32 nd[128], rp[128], *c, *f; u8 *p; int nn = Needle(e->findS, nd, 128), rn = Needle(e->replS, rp, 128), len = Doc_Len(&e->d), i = 0, k = 0, count = 0;
    if (nn == 0) return 0;
    c = (u32 *)malloc(sizeof(u32) * ((size_t)len * (rn > nn ? rn : 1) + 8)); f = (u32 *)malloc(sizeof(u32) * ((size_t)len * (rn > nn ? rn : 1) + 8)); p = (u8 *)malloc((size_t)len * (rn > nn ? rn : 1) + 8);
    while (i < len) {
        if (MatchAt(e, i, nd, nn)) { int j; for (j = 0; j < rn; j++) { c[k] = rp[j]; f[k] = e->d.f[i]; p[k] = 0; k++; } i += nn; count++; }
        else { c[k] = e->d.c[i]; f[k] = e->d.f[i]; p[k] = e->d.p[i]; k++; i++; }
    }
    if (count) { int keep = e->caret; Ed_Replace(e, 0, len, c, f, p, k, 0); Ed_SetCaret(e, keep > Doc_Len(&e->d) ? Doc_Len(&e->d) : keep, 0, 0); }
    free(c); free(f); free(p);
    return count;
}

void Ed_Stats(const Ed *e, int *words, int *chars, int *line, int *col)
{
    const Doc *d = &e->d; int i, len = Doc_Len(d), inw = 0, w = 0, li;
    for (i = 0; i < len; i++) { int sp = (d->c[i] == ' ' || d->c[i] == 10 || d->c[i] == 9); if (!sp && !inw) w++; inw = !sp; }
    if (words) *words = w; if (chars) *chars = len;
    li = Lay_LineOf(&e->L, e->caret, e->upstream);
    if (line) *line = li + 1;
    if (col) *col = e->caret - e->L.l[li].s + 1;
}

int Ed_IsEmpty(const Ed *e) { return Doc_Len(&e->d) == 0; }

/* ---------------------------------------------------------------- files */
int Ed_LoadBuf(Ed *e, const char *buf, size_t len, const char *path)
{
    int rc, rtf = Rtf_Is(buf, len);
    void (*hook)(void *, int, int, int) = e->d.onSplice;
    ClearUndo(e); Doc_Reset(&e->d);
    e->d.onSplice = NULL;
    rc = rtf ? Rtf_Load(&e->d, buf, len) : Txt_Load(&e->d, buf, len, FM_DEFAULT);
    e->d.onSplice = hook;
    if (rc) { Doc_Reset(&e->d); }
    e->caret = e->anchor = 0; e->upstream = 0; e->pendOn = 0; e->goalOn = 0; e->scrollY = 0; e->modified = 0; e->docVer++;
    e->isRTF = rtf; e->saveRTF = rtf;
    if (path && path != e->path) { strncpy(e->path, path, sizeof e->path - 1); e->path[sizeof e->path - 1] = 0; }
    Relayout(e);
    return rc;
}

char *Ed_SaveBuf(Ed *e, int asRTF, size_t *len) { return asRTF ? Rtf_Save(&e->d, len) : Txt_Save(&e->d, len); }

void Ed_MarkSaved(Ed *e, const char *path, int asRTF)
{
    if (path && path != e->path) { strncpy(e->path, path, sizeof e->path - 1); e->path[sizeof e->path - 1] = 0; }
    e->isRTF = asRTF; e->saveRTF = asRTF; e->modified = 0; e->lastKind = 0;
}
