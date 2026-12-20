/* js.c - JavaScript (QuickJS-ng, MIT) + a compact DOM/window bridge. Memory-capped, time-capped, single context per page. */
#include "mer.h"
#include "third_party/quickjs/quickjs.h"
#include <stdio.h>
#include <stdlib.h>
#include <ctype.h>
#include <sys/time.h>

typedef struct JS { JSRuntime *rt; JSContext *cx; JSClassID cls; JSValue proto; NetXfer xfer; long long t0, deadline; int ui, nextid; Doc *d; char base[2048]; } JS;
/* every native function finds its page through the JS context, so several pages (tabs, worker + UI tasks) can run at once */
#define G ((JS *)JS_GetContextOpaque(cx))
static long long now_ms(void) { struct timeval t; gettimeofday(&t, NULL); return (long long)t.tv_sec * 1000 + t.tv_usec / 1000; }
#define LOGCAP 16384
static void clog(Doc *d, const char *s) { size_t l; if (!d->console) { d->console = (char *)calloc(1, LOGCAP); } l = strlen(d->console); if (l + strlen(s) + 2 < LOGCAP) { strcat(d->console, s); strcat(d->console, "\n"); } }

static int interrupt_cb(JSContext *c, void *u) { JS *j = (JS *)JS_GetContextOpaque(c); (void)u; return j && j->deadline && now_ms() > j->deadline; }

static JSValue wrap(JSContext *cx, MNode *n)
{
    if (!n) return JS_NULL;
    if (n->js) return JS_DupValue(cx, *(JSValue *)n->js);
    { JSValue o = JS_NewObjectProtoClass(cx, G->proto, G->cls); JSValue *keep = (JSValue *)malloc(sizeof *keep); JS_SetOpaque(o, n); *keep = JS_DupValue(cx, o); n->js = keep; return o; }
}
static MNode *unwrap(JSContext *cx, JSValueConst v) { (void)cx; return (MNode *)JS_GetOpaque(v, G->cls); }
static const char *S(JSContext *cx, JSValueConst v) { return JS_ToCString(cx, v); }
#define AR() (G->d->arena)
static MNode *newnode(JSContext *cx, int type) { MNode *n = (MNode *)arena_alloc(AR(), sizeof(MNode)); memset(n, 0, sizeof *n); n->type = (u8)type; return n; }

#define FN(name) static JSValue name(JSContext *cx, JSValueConst this_val, int argc, JSValueConst *argv)
#define NODE0 MNode *n = argc > 0 ? unwrap(cx, argv[0]) : NULL; (void)this_val; (void)argc;
FN(f_tag) { NODE0; return n && n->tag ? JS_NewString(cx, n->tag) : JS_NULL; }
FN(f_type) { NODE0; return JS_NewInt32(cx, n ? n->type : 0); }
FN(f_parent) { NODE0; return n ? wrap(cx, n->parent) : JS_NULL; }
static MNode *sk_f(MNode *k) { while (k && k->pseudo) k = k->next; return k; }
static MNode *sk_b(MNode *k) { while (k && k->pseudo) k = k->prev; return k; }
FN(f_first) { NODE0; return n ? wrap(cx, sk_f(n->first)) : JS_NULL; }
FN(f_last) { NODE0; return n ? wrap(cx, sk_b(n->last)) : JS_NULL; }
FN(f_next) { NODE0; return n ? wrap(cx, sk_f(n->next)) : JS_NULL; }
FN(f_prev) { NODE0; return n ? wrap(cx, sk_b(n->prev)) : JS_NULL; }
FN(f_getattr) { NODE0; const char *k = S(cx, argv[1]); const char *v = n && k ? node_attr(n, k) : NULL; JSValue r = v ? JS_NewString(cx, v) : JS_NULL; JS_FreeCString(cx, k); return r; }
FN(f_setattr)
{
    NODE0; const char *k = S(cx, argv[1]), *v = S(cx, argv[2]);
    if (n && k && v)
    {
        Attr *a; for (a = n->attrs; a; a = a->next) if (!strcmp(a->name, k)) break;
        if (a) a->value = arena_strndup(AR(), v, strlen(v));
        else { a = (Attr *)arena_alloc(AR(), sizeof *a); a->name = arena_strndup(AR(), k, strlen(k)); a->value = arena_strndup(AR(), v, strlen(v)); a->next = NULL; { Attr **t = &n->attrs; while (*t) t = &(*t)->next; *t = a; } }
        G->d->dirty = 1;
    }
    JS_FreeCString(cx, k); JS_FreeCString(cx, v); return JS_UNDEFINED;
}
FN(f_delattr) { NODE0; const char *k = S(cx, argv[1]); if (n && k) { Attr **t = &n->attrs; while (*t) { if (!strcmp((*t)->name, k)) { *t = (*t)->next; G->d->dirty = 1; break; } t = &(*t)->next; } } JS_FreeCString(cx, k); return JS_UNDEFINED; }
FN(f_attrs) { NODE0; JSValue arr = JS_NewArray(cx); Attr *a; uint32_t i = 0; if (n) for (a = n->attrs; a; a = a->next) { JSValue p = JS_NewArray(cx); JS_SetPropertyUint32(cx, p, 0, JS_NewString(cx, a->name)); JS_SetPropertyUint32(cx, p, 1, JS_NewString(cx, a->value ? a->value : "")); JS_SetPropertyUint32(cx, arr, i++, p); } return arr; }

static void textof(const MNode *n, char **buf, size_t *len, size_t *cap)
{
    const MNode *k;
    if (n->type == 3) { if (*len + (size_t)n->tlen + 1 > *cap) { *cap = (*len + (size_t)n->tlen + 1) * 2; *buf = (char *)realloc(*buf, *cap); } memcpy(*buf + *len, n->text, (size_t)n->tlen); *len += (size_t)n->tlen; (*buf)[*len] = 0; return; }   /* JS_Eval needs the source 0-terminated */
    for (k = n->first; k; k = k->next) if (!k->pseudo) textof(k, buf, len, cap);
}
FN(f_submitform) { NODE0; char url[2048], m[8], body[4096]; JSValue arr; if (!n || !doc_form_submit(G->d, n, url, sizeof url, m, body, sizeof body)) return JS_NULL; arr = JS_NewArray(cx); JS_SetPropertyUint32(cx, arr, 0, JS_NewString(cx, url)); JS_SetPropertyUint32(cx, arr, 1, JS_NewString(cx, m)); JS_SetPropertyUint32(cx, arr, 2, JS_NewString(cx, body)); return arr; }
FN(f_text) { NODE0; char *b = NULL; size_t l = 0, c = 0; JSValue r; if (!n) return JS_NULL; textof(n, &b, &l, &c); r = JS_NewStringLen(cx, b ? b : "", l); free(b); return r; }

static void detach(MNode *c)
{
    if (!c->parent) return;
    if (c->prev) c->prev->next = c->next; else c->parent->first = c->next;
    if (c->next) c->next->prev = c->prev; else c->parent->last = c->prev;
    c->parent = c->prev = c->next = NULL;
}
static void clear_children(MNode *n)
{   MNode *k = n->first, *nx;
    for (; k; k = nx) { nx = k->next; k->parent = k->prev = k->next = NULL; }
    n->first = n->last = NULL;
}
static void attach(MNode *p, MNode *c, MNode *before)
{
    detach(c); c->parent = p;
    if (!before) { c->prev = p->last; c->next = NULL; if (p->last) p->last->next = c; else p->first = c; p->last = c; }
    else { c->next = before; c->prev = before->prev; if (before->prev) before->prev->next = c; else p->first = c; before->prev = c; }
}
FN(f_settext)
{
    NODE0; const char *s = S(cx, argv[1]);
    if (n && s)
    {
        if (n->type == 3) { n->text = arena_strndup(AR(), s, strlen(s)); n->tlen = (int)strlen(s); }
        else { MNode *t; clear_children(n); if (*s) { t = newnode(cx, 3); t->text = arena_strndup(AR(), s, strlen(s)); t->tlen = (int)strlen(s); attach(n, t, NULL); } }
        G->d->dirty = 1;
    }
    JS_FreeCString(cx, s); return JS_UNDEFINED;
}
FN(f_create) { const char *t = S(cx, argv[0]); MNode *n = newnode(cx, 1); char *lt = arena_strndup(AR(), t, strlen(t)); char *q; for (q = lt; *q; q++) *q = (char)tolower((unsigned char)*q); n->tag = lt; JS_FreeCString(cx, t); (void)this_val; (void)argc; return wrap(cx, n); }
FN(f_createtext) { const char *t = S(cx, argv[0]); MNode *n = newnode(cx, 3); n->text = arena_strndup(AR(), t, strlen(t)); n->tlen = (int)strlen(t); JS_FreeCString(cx, t); (void)this_val; (void)argc; return wrap(cx, n); }
FN(f_append) { MNode *p = unwrap(cx, argv[0]), *c = unwrap(cx, argv[1]), *b = argc > 2 ? unwrap(cx, argv[2]) : NULL; MNode *q; (void)this_val; if (!p || !c) return JS_NULL; for (q = p; q; q = q->parent) if (q == c) return JS_NULL; if (b == c) b = c->next;   /* insertBefore(x, x): the reference becomes x's next sibling */
    attach(p, c, b && b->parent == p ? b : NULL); G->d->dirty = 1; return JS_DupValue(cx, argv[1]); }
FN(f_remove) { NODE0; if (n) { detach(n); G->d->dirty = 1; } return JS_UNDEFINED; }

static void ser(const MNode *n, int inner_only, char **b, size_t *l, size_t *c);
static void put(char **b, size_t *l, size_t *c, const char *s, size_t n) { if (*l + n + 1 > *c) { *c = (*l + n + 1) * 2; *b = (char *)realloc(*b, *c); } memcpy(*b + *l, s, n); *l += n; (*b)[*l] = 0; }
static void esc(char **b, size_t *l, size_t *c, const char *s, size_t n, int attr) { size_t i; for (i = 0; i < n; i++) { if (s[i] == '&') put(b, l, c, "&amp;", 5); else if (s[i] == '<') put(b, l, c, "&lt;", 4); else if (s[i] == '>') put(b, l, c, "&gt;", 4); else if (attr && s[i] == '"') put(b, l, c, "&quot;", 6); else put(b, l, c, s + i, 1); } }
static int isvoid(const char *t) { static const char *v[] = { "br", "img", "hr", "input", "meta", "link", "area", "base", "col", "embed", "source", "track", "wbr", NULL }; int i; for (i = 0; v[i]; i++) if (!strcmp(t, v[i])) return 1; return 0; }
char *node_outer_html(const MNode *n) { char *b = NULL; size_t l = 0, c = 0; put(&b, &l, &c, "", 0); ser(n, 0, &b, &l, &c); return b; }
static void ser(const MNode *n, int inner_only, char **b, size_t *l, size_t *c)
{
    const MNode *k;
    if (n->type == 3) { const MNode *p = n->parent; if (p && p->tag && (!strcmp(p->tag, "script") || !strcmp(p->tag, "style"))) put(b, l, c, n->text, (size_t)n->tlen); else esc(b, l, c, n->text, (size_t)n->tlen, 0); return; }
    if (!inner_only) { const Attr *a; put(b, l, c, "<", 1); put(b, l, c, n->tag, strlen(n->tag)); for (a = n->attrs; a; a = a->next) { put(b, l, c, " ", 1); put(b, l, c, a->name, strlen(a->name)); put(b, l, c, "=\"", 2); esc(b, l, c, a->value ? a->value : "", a->value ? strlen(a->value) : 0, 1); put(b, l, c, "\"", 1); } put(b, l, c, ">", 1); }
    if (!inner_only && isvoid(n->tag)) return;
    for (k = n->first; k; k = k->next) if (!k->pseudo) ser(k, 0, b, l, c);
    if (!inner_only) { put(b, l, c, "</", 2); put(b, l, c, n->tag, strlen(n->tag)); put(b, l, c, ">", 1); }
}
FN(f_html) { NODE0; int outer = argc > 1 && JS_ToBool(cx, argv[1]); char *b = NULL; size_t l = 0, c = 0; JSValue r; if (!n) return JS_NULL; ser(n, !outer, &b, &l, &c); r = JS_NewStringLen(cx, b ? b : "", l); free(b); return r; }
FN(f_sethtml)
{
    NODE0; const char *s = S(cx, argv[1]);
    if (n && s)
    {
        MNode *frag = html_parse_fragment(AR(), s, strlen(s)), *k, *nx; clear_children(n);
        for (k = frag->first; k; k = nx) { nx = k->next; k->parent = NULL; k->prev = k->next = NULL; attach(n, k, NULL); }
        G->d->dirty = 1;
    }
    JS_FreeCString(cx, s); return JS_UNDEFINED;
}
static MNode *clone(JSContext *cx, MNode *n, int deep)
{
    MNode *c = newnode(cx, n->type), *k; const Attr *a; Attr **t = &c->attrs;
    c->tag = n->tag; c->text = n->text; c->tlen = n->tlen;
    for (a = n->attrs; a; a = a->next) { Attr *x = (Attr *)arena_alloc(AR(), sizeof *x); x->name = a->name; x->value = a->value; x->next = NULL; *t = x; t = &x->next; }
    if (deep) for (k = n->first; k; k = k->next) if (!k->pseudo) attach(c, clone(cx, k, 1), NULL);
    return c;
}
FN(f_clone) { NODE0; (void)this_val; return n ? wrap(cx, clone(cx, n, argc > 1 && JS_ToBool(cx, argv[1]))) : JS_NULL; }

static MNode *find_id(MNode *n, const char *id) { MNode *k, *r; const char *v; if (n->type == 1 && (v = node_attr(n, "id")) && !strcmp(v, id)) return n; for (k = n->first; k; k = k->next) if (k->type == 1 && (r = find_id(k, id))) return r; return NULL; }
FN(f_byid) { const char *id = S(cx, argv[0]); MNode *r = id ? find_id(G->d->root, id) : NULL; JS_FreeCString(cx, id); (void)this_val; (void)argc; return wrap(cx, r); }
static void qsa(MNode *n, const char *sel, JSContext *cx, JSValue arr, uint32_t *cnt, int one)
{
    MNode *k;
    for (k = n->first; k; k = k->next)
    {
        if (k->type != 1) continue;
        if (css_matches(AR(), sel, k)) { JS_SetPropertyUint32(cx, arr, (*cnt)++, wrap(cx, k)); if (one) return; }
        qsa(k, sel, cx, arr, cnt, one); if (one && *cnt) return;
    }
}
FN(f_qsa) { NODE0; const char *sel = S(cx, argv[1]); JSValue arr = JS_NewArray(cx); uint32_t cnt = 0; if (n && sel) qsa(n, sel, cx, arr, &cnt, argc > 2 && JS_ToBool(cx, argv[2])); JS_FreeCString(cx, sel); return arr; }
FN(f_matches) { NODE0; const char *sel = S(cx, argv[1]); int r = n && sel && n->type == 1 && css_matches(AR(), sel, n); JS_FreeCString(cx, sel); return JS_NewBool(cx, r); }
FN(f_scrollget) { (void)this_val; (void)argc; (void)argv; return JS_NewInt32(cx, G->d->scrolly); }
FN(f_scrollset)
{   int y = 0, mx; (void)this_val; if (argc > 0) JS_ToInt32(cx, &y, argv[0]);
    mx = G->d->height - (G->d->vh > 0 ? G->d->vh : 600); if (mx < 0) mx = 0; if (y > mx) y = mx; if (y < 0) y = 0;
    G->d->scroll_req = y; G->d->scroll_set = 1; G->d->scrolly = y; return JS_UNDEFINED;
}
FN(f_isdirty) { (void)this_val; (void)argc; (void)argv; return JS_NewInt32(cx, G->d->dirty); }
FN(f_docheight) { (void)this_val; (void)argc; (void)argv; return JS_NewInt32(cx, G->d->height); }
FN(f_viewport) { JSValue a = JS_NewArray(cx); (void)this_val; (void)argc; (void)argv; JS_SetPropertyUint32(cx, a, 0, JS_NewInt32(cx, G->d->width > 0 ? G->d->width : 1000)); JS_SetPropertyUint32(cx, a, 1, JS_NewInt32(cx, G->d->vh > 0 ? G->d->vh : 600)); return a; }

/* ---- layout geometry + computed style for scripts ---- */
static int g_reflows;
static void reflow(JSContext *cx)
{   Doc *d = G->d; if (d->dirty && g_reflows < 6) { g_reflows++; doc_restyle(d, d->width > 0 ? d->width : 1000); } }
static unsigned g_idxgen; static int g_idxn = -1; static Doc *g_idxdoc;
static void box_index(Doc *d)
{   int i; if (g_idxdoc == d && g_idxgen == d->lay_gen && g_idxn == d->nops) return;
    for (i = 0; i < d->nops; i++) if (d->ops[i].kind == OP_BOX && d->ops[i].node) { MNode *n = (MNode *)d->ops[i].node; n->boxi = i + 1; n->boxgen = d->lay_gen; }
    g_idxdoc = d; g_idxgen = d->lay_gen; g_idxn = d->nops;
}
static int node_box(Doc *d, MNode *n, int *r)
{   int i; box_index(d); r[4] = r[5] = 0;
    if (n->boxgen == d->lay_gen && n->boxi > 0 && n->boxi <= d->nops && d->ops[n->boxi - 1].node == n) { const Op *o = &d->ops[n->boxi - 1]; r[0] = o->x; r[1] = o->y; r[2] = o->w; r[3] = o->h; r[4] = o->fixed ? 1 : (o->sticky ? 2 : 0); r[5] = o->stkt; return 1; }
    {   int x0 = 1 << 30, y0 = 1 << 30, x1 = -(1 << 30), y1 = -(1 << 30), got = 0;   /* inline element: the union of what it painted */
        for (i = 0; i < d->nops; i++)
        {   const Op *o = &d->ops[i]; const MNode *q; if (!o->node || o->kind == OP_CLIP || o->kind == OP_CLIPEND || o->kind == OP_BOX || o->kind == OP_LINE) continue;
            for (q = o->node; q; q = q->parent) if (q == n) break;
            if (!q) continue;
            if (o->x < x0) x0 = o->x; if (o->y < y0) y0 = o->y; if (o->x + o->w > x1) x1 = o->x + o->w; if (o->y + o->h > y1) y1 = o->y + o->h; got = 1;
        }
        if (got) { r[0] = x0; r[1] = y0; r[2] = x1 - x0; r[3] = y1 - y0; return 1; }
    }
    return 0;
}
FN(f_rect)
{   NODE0; JSValue a; int r[6]; (void)this_val; if (!n || n->type != 1) return JS_NULL; reflow(cx);
    if (!node_box(G->d, n, r)) return JS_NULL;
    a = JS_NewArray(cx); { int k; for (k = 0; k < 6; k++) JS_SetPropertyUint32(cx, a, (uint32_t)k, JS_NewInt32(cx, r[k])); } return a;
}
static void cs_color(char *o, size_t m, u32 c) { unsigned a = c >> 24; if (a == 0 && (c & 0xFFFFFF) == 0) { snprintf(o, m, "rgba(0, 0, 0, 0)"); return; } if (a >= 255 || a == 0) snprintf(o, m, "rgb(%u, %u, %u)", (c >> 16) & 255, (c >> 8) & 255, c & 255); else snprintf(o, m, "rgba(%u, %u, %u, %.3g)", (c >> 16) & 255, (c >> 8) & 255, c & 255, a / 255.0); }
static void cs_len(char *o, size_t m, float v) { if (v == (int)v) snprintf(o, m, "%dpx", (int)v); else snprintf(o, m, "%.4gpx", v); }
static void cs_off(char *o, size_t m, const Style *s, int i) { if (!s->offk[i]) snprintf(o, m, "auto"); else if (s->offk[i] == 2) snprintf(o, m, "%.4g%%", s->off[i]); else cs_len(o, m, s->off[i]); }
static int cs_get(Doc *d, MNode *n, const char *p, char *o, size_t m)
{
    const Style *s = n->style; int r[6], have; static const char *sides[4] = { "top", "right", "bottom", "left" }; int i;
    o[0] = 0; if (!s) return 0;
    if (p[0] == '-' && p[1] == '-') { const struct CVar *v; for (v = s->vars; v; v = v->next) if (!strcmp(v->name, p)) { const char *a = v->val; size_t l; while (*a == ' ') a++; snprintf(o, m, "%s", a); l = strlen(o); while (l && o[l - 1] == ' ') o[--l] = 0; return 1; } return 1; }
    if (!strcmp(p, "display")) { const char *v = s->display == D_NONE ? "none" : s->display == D_BLOCK ? "block" : s->display == D_LISTITEM ? "list-item" : s->display == D_TABLE ? "table" : s->display == D_TROW ? "table-row" : s->display == D_TCELL ? "table-cell" : s->display == D_FLEX ? (s->ib == 2 ? "inline-flex" : "flex") : s->display == D_GRID ? (s->ib == 2 ? "inline-grid" : "grid") : (s->ib == 1 ? "inline-block" : "inline"); snprintf(o, m, "%s", v); return 1; }
    if (!strcmp(p, "position")) { static const char *pn[] = { "static", "relative", "absolute", "fixed", "sticky" }; snprintf(o, m, "%s", pn[s->pos > 4 ? 0 : s->pos]); return 1; }
    if (!strcmp(p, "visibility")) { snprintf(o, m, "%s", s->vis ? "hidden" : "visible"); return 1; }
    if (!strcmp(p, "opacity")) { snprintf(o, m, "%.4g", s->opac > 0 || s->opac == 0 ? s->opac : 1.0f); return 1; }
    if (!strcmp(p, "color")) { cs_color(o, m, s->color | 0xFF000000u); return 1; }
    if (!strcmp(p, "background-color")) { cs_color(o, m, s->bg); return 1; }
    if (!strcmp(p, "font-size")) { cs_len(o, m, s->fs); return 1; }
    if (!strcmp(p, "font-weight")) { snprintf(o, m, "%s", s->bold ? "700" : "400"); return 1; }
    if (!strcmp(p, "font-style")) { snprintf(o, m, "%s", s->italic ? "italic" : "normal"); return 1; }
    if (!strcmp(p, "line-height")) { if (s->lh > 0) cs_len(o, m, s->lh); else snprintf(o, m, "normal"); return 1; }
    if (!strcmp(p, "text-align")) { snprintf(o, m, "%s", s->align == 1 ? "center" : s->align == 2 ? "right" : "left"); return 1; }
    if (!strcmp(p, "text-decoration") || !strcmp(p, "text-decoration-line")) { snprintf(o, m, "%s", s->underline ? "underline" : s->strike ? "line-through" : "none"); return 1; }
    if (!strcmp(p, "text-transform")) { snprintf(o, m, "%s", s->ttrans == 1 ? "uppercase" : s->ttrans == 2 ? "lowercase" : s->ttrans == 3 ? "capitalize" : "none"); return 1; }
    if (!strcmp(p, "white-space")) { snprintf(o, m, "%s", s->pre ? "pre" : s->nowrap ? "nowrap" : "normal"); return 1; }
    if (!strcmp(p, "float") || !strcmp(p, "css-float")) { snprintf(o, m, "%s", s->float_ == 1 ? "left" : s->float_ == 2 ? "right" : "none"); return 1; }
    if (!strcmp(p, "clear")) { snprintf(o, m, "%s", s->clear == 1 ? "left" : s->clear == 2 ? "right" : s->clear == 3 ? "both" : "none"); return 1; }
    if (!strcmp(p, "box-sizing")) { snprintf(o, m, "%s", s->bbox ? "border-box" : "content-box"); return 1; }
    if (!strcmp(p, "overflow") || !strcmp(p, "overflow-x") || !strcmp(p, "overflow-y")) { snprintf(o, m, "%s", s->ovh == 1 ? "hidden" : s->ovh == 2 ? "auto" : "visible"); return 1; }
    if (!strcmp(p, "flex-direction")) { snprintf(o, m, "%s", (s->fdir & 1) ? "column" : "row"); return 1; }
    if (!strcmp(p, "flex-wrap")) { snprintf(o, m, "%s", s->fwrap ? "wrap" : "nowrap"); return 1; }
    if (!strcmp(p, "flex-grow")) { snprintf(o, m, "%.4g", s->grow); return 1; }
    if (!strcmp(p, "flex-shrink")) { snprintf(o, m, "%.4g", s->shrink); return 1; }
    if (!strcmp(p, "z-index") || !strcmp(p, "cursor") || !strcmp(p, "pointer-events")) { snprintf(o, m, "%s", p[0] == 'z' ? "auto" : p[0] == 'c' ? "auto" : "auto"); return 1; }
    if (!strcmp(p, "transform")) { if (s->trk[0] || s->trk[1]) snprintf(o, m, "matrix(1, 0, 0, 1, %.4g, %.4g)", s->trk[0] == 1 ? s->tr[0] : 0.0f, s->trk[1] == 1 ? s->tr[1] : 0.0f); else snprintf(o, m, "none"); return 1; }
    for (i = 0; i < 4; i++)
    {   char k[40];
        snprintf(k, sizeof k, "margin-%s", sides[i]); if (!strcmp(p, k)) { cs_len(o, m, s->margin[i]); return 1; }
        snprintf(k, sizeof k, "padding-%s", sides[i]); if (!strcmp(p, k)) { cs_len(o, m, s->padding[i]); return 1; }
        snprintf(k, sizeof k, "border-%s-width", sides[i]); if (!strcmp(p, k)) { cs_len(o, m, s->bw[i]); return 1; }
        if (!strcmp(p, sides[i])) { cs_off(o, m, s, i); return 1; }
    }
    have = node_box(d, n, r);
    if (!strcmp(p, "width") || !strcmp(p, "height"))
    {   int w = p[0] == 'w'; float v;
        if (s->display == D_NONE || !have) { float sv = w ? s->width : s->height; if (sv >= 0) cs_len(o, m, sv); else snprintf(o, m, "auto"); return 1; }
        v = (float)(w ? r[2] - (s->bbox ? 0 : 0) : r[3]);
        if (!s->bbox) v -= w ? s->padding[1] + s->padding[3] + s->bw[1] + s->bw[3] : s->padding[0] + s->padding[2] + s->bw[0] + s->bw[2];
        if (v < 0) v = 0; if (s->bbox) v += 0; cs_len(o, m, v); return 1;
    }
    if (!strcmp(p, "min-height")) { cs_len(o, m, s->minh); return 1; }
    if (!strcmp(p, "max-height")) { if (s->maxh > 0) cs_len(o, m, s->maxh); else snprintf(o, m, "none"); return 1; }
    if (!strcmp(p, "min-width")) { cs_len(o, m, s->minw); return 1; }
    if (!strcmp(p, "max-width")) { if (s->maxw >= 0) cs_len(o, m, s->maxw); else snprintf(o, m, "none"); return 1; }
    if (!strcmp(p, "border-radius")) { cs_len(o, m, s->rad > 0 ? s->rad : 0); return 1; }
    if (!strcmp(p, "vertical-align")) { snprintf(o, m, "%s", s->valign > 0 ? "super" : s->valign < 0 ? "sub" : "baseline"); return 1; }
    if (!strcmp(p, "list-style-type")) { snprintf(o, m, "%s", s->listtype == 2 ? "decimal" : s->listtype == 3 ? "square" : s->listtype == 4 ? "circle" : s->listtype ? "disc" : "none"); return 1; }
    return 0;
}
FN(f_cs)
{   NODE0; const char *p = argc > 1 ? S(cx, argv[1]) : NULL; char o[256]; JSValue r; (void)this_val; if (!n || n->type != 1 || !p) { JS_FreeCString(cx, p); return JS_UNDEFINED; }
    reflow(cx); if (!cs_get(G->d, n, p, o, sizeof o)) { JS_FreeCString(cx, p); return JS_UNDEFINED; }
    r = JS_NewString(cx, o); JS_FreeCString(cx, p); return r;
}
FN(f_root) { (void)this_val; (void)argc; (void)argv; return wrap(cx, G->d->root); }
FN(f_now) { (void)this_val; (void)argc; (void)argv; return JS_NewFloat64(cx, (double)(now_ms() - G->t0)); }
FN(f_fullscreen) { int v = 0; (void)this_val; if (argc > 0) JS_ToInt32(cx, &v, argv[0]); G->d->fs_want = v ? 1 : 2; return JS_UNDEFINED; }
FN(f_fsOn) { (void)this_val; (void)argc; (void)argv; return JS_NewInt32(cx, G->d->fs_on); }
FN(f_log) { const char *s = S(cx, argv[0]); (void)this_val; (void)argc; if (s) clog(G->d, s); JS_FreeCString(cx, s); return JS_UNDEFINED; }
FN(f_base) { (void)this_val; (void)argc; (void)argv; return JS_NewString(cx, G->d->url); }
FN(f_resolve)
{
    const char *r = S(cx, argv[0]), *b = argc > 1 ? S(cx, argv[1]) : G->d->url; char out[2048]; (void)this_val;
    url_resolve(b, r, out, sizeof out); JS_FreeCString(cx, r); if (argc > 1) JS_FreeCString(cx, b); return JS_NewString(cx, out);
}
FN(f_netget)
{
    const char *u = S(cx, argv[0]); NetResp r; char err[200] = ""; JSValue o; (void)this_val; (void)argc;
    if (!G->xfer || !u) { JS_FreeCString(cx, u); return JS_NULL; }
    if (G->ui) { JS_FreeCString(cx, u); o = JS_NewObject(cx); JS_SetPropertyStr(cx, o, "status", JS_NewInt32(cx, 0)); JS_SetPropertyStr(cx, o, "error", JS_NewString(cx, "network is not available while the page is idle")); return o; }   /* never block the window on a download */
    { long long save = G->deadline; G->deadline = 0; r.body = NULL; if (net_get(G->xfer, u, &r, err, sizeof err) < 0) { JS_FreeCString(cx, u); G->deadline = save; o = JS_NewObject(cx); JS_SetPropertyStr(cx, o, "status", JS_NewInt32(cx, 0)); JS_SetPropertyStr(cx, o, "error", JS_NewString(cx, err)); return o; } G->deadline = save; }
    o = JS_NewObject(cx); JS_SetPropertyStr(cx, o, "status", JS_NewInt32(cx, r.status)); JS_SetPropertyStr(cx, o, "type", JS_NewString(cx, r.ctype)); JS_SetPropertyStr(cx, o, "url", JS_NewString(cx, r.final_url));
    JS_SetPropertyStr(cx, o, "text", JS_NewStringLen(cx, r.body ? r.body : "", r.blen)); net_free(&r); JS_FreeCString(cx, u); return o;
}
JsAsyncFn js_async_fn = NULL;
FN(f_afetch)
{   /* afetch(method, url, body, contentType, extraHeaders) -> request id, or -1 when the caller must use the blocking path */
    const char *m, *u, *b = NULL, *ct = NULL, *xh = NULL; int id = -1; (void)this_val;
    if (!G->ui || !js_async_fn) return JS_NewInt32(cx, -1);
    m = S(cx, argv[0]); u = S(cx, argv[1]);
    if (argc > 2 && JS_IsString(argv[2])) b = S(cx, argv[2]); if (argc > 3 && JS_IsString(argv[3])) ct = S(cx, argv[3]); if (argc > 4 && JS_IsString(argv[4])) xh = S(cx, argv[4]);
    if (m && u) { int nid = ++G->nextid; if (js_async_fn(G->d, nid, m, u, b, b ? strlen(b) : 0, ct, xh)) id = nid; }
    if (m) JS_FreeCString(cx, m); if (u) JS_FreeCString(cx, u); if (b) JS_FreeCString(cx, b); if (ct) JS_FreeCString(cx, ct); if (xh) JS_FreeCString(cx, xh);
    return JS_NewInt32(cx, id);
}
FN(f_netreq)
{   /* netreq(method, url, body, contentType, extraHeaders) */
    const char *m = S(cx, argv[0]), *u = S(cx, argv[1]), *b = argc > 2 && !JS_IsNull(argv[2]) && !JS_IsUndefined(argv[2]) ? S(cx, argv[2]) : NULL, *ct = argc > 3 && JS_IsString(argv[3]) ? S(cx, argv[3]) : NULL, *xh = argc > 4 && JS_IsString(argv[4]) ? S(cx, argv[4]) : NULL;
    NetResp r; char err[200] = ""; JSValue o; (void)this_val;
    if (!G->xfer || !u || !m || G->ui) { o = JS_NewObject(cx); JS_SetPropertyStr(cx, o, "status", JS_NewInt32(cx, 0)); goto done; }
    { long long save = G->deadline; G->deadline = 0; r.body = NULL; 
      if (net_request_ex(G->xfer, m, u, b, b ? strlen(b) : 0, ct, xh, &r, err, sizeof err) < 0) { G->deadline = save; o = JS_NewObject(cx); JS_SetPropertyStr(cx, o, "status", JS_NewInt32(cx, 0)); JS_SetPropertyStr(cx, o, "error", JS_NewString(cx, err)); goto done; }
      G->deadline = save; }
    o = JS_NewObject(cx); JS_SetPropertyStr(cx, o, "status", JS_NewInt32(cx, r.status)); JS_SetPropertyStr(cx, o, "type", JS_NewString(cx, r.ctype)); JS_SetPropertyStr(cx, o, "url", JS_NewString(cx, r.final_url));
    JS_SetPropertyStr(cx, o, "text", JS_NewStringLen(cx, r.body ? r.body : "", r.blen)); net_free(&r);
done:
    if (m) JS_FreeCString(cx, m); if (u) JS_FreeCString(cx, u); if (b) JS_FreeCString(cx, b); if (ct) JS_FreeCString(cx, ct); if (xh) JS_FreeCString(cx, xh);
    return o;
}
FN(f_canvaspix) { NODE0; int w = 0, h = 0; size_t sz = 0; uint8_t *buf; (void)this_val;
    if (!n || argc < 4 || JS_ToInt32(cx, &w, argv[1]) || JS_ToInt32(cx, &h, argv[2]) || w < 1 || h < 1 || w > 8192 || h > 8192) return JS_UNDEFINED;
    buf = JS_GetArrayBuffer(cx, &sz, argv[3]); if (!buf || sz < (size_t)w * h * 4) return JS_UNDEFINED;
    { Img *im = (Img *)n->img; size_t i, cnt = (size_t)w * h; int resized;
      if (!im || im->w != w || im->h != h) { Img *ni = (Img *)calloc(1, sizeof(Img)); if (!ni) return JS_UNDEFINED; ni->px = (u32 *)malloc(cnt * 4); if (!ni->px) { free(ni); return JS_UNDEFINED; } ni->w = ni->iw = w; ni->h = ni->ih = h; if (im) img_free(im); n->img = ni; im = ni; resized = 1; } else resized = 0;
      for (i = 0; i < cnt; i++) { const uint8_t *p = buf + i * 4; im->px[i] = ((u32)p[3] << 24) | ((u32)p[0] << 16) | ((u32)p[1] << 8) | p[2]; }
      if (resized) G->d->dirty = 1; G->d->repaint = 1; }
    return JS_UNDEFINED; }
FN(f_textmask) { const char *s = argc > 0 ? S(cx, argv[0]) : NULL; int px = 16, bold = 0, w, h, i; u32 *buf; uint8_t *a; JSValue o, ab; (void)this_val;
    if (!s) return JS_UNDEFINED; if (argc > 1) JS_ToInt32(cx, &px, argv[1]); if (argc > 2) JS_ToInt32(cx, &bold, argv[2]); if (px < 4) px = 4; if (px > 400) px = 400;
    w = mer_text_width_em(s, (int)strlen(s), px, bold); h = px + px / 2 + 2; if (w < 1) w = 1; if (w > 4096) w = 4096;
    buf = (u32 *)malloc((size_t)w * h * 4); a = (uint8_t *)malloc((size_t)w * h); if (!buf || !a) { free(buf); free(a); JS_FreeCString(cx, s); return JS_UNDEFINED; }
    for (i = 0; i < w * h; i++) buf[i] = 0xFFFFFFFFu;
    mer_draw_text_em(buf, w, h, 0, 0, s, (int)strlen(s), px, bold, 0xFF000000u);
    for (i = 0; i < w * h; i++) a[i] = (uint8_t)(255 - (buf[i] & 0xFF));
    ab = JS_NewArrayBufferCopy(cx, a, (size_t)w * h); o = JS_NewObject(cx);
    JS_SetPropertyStr(cx, o, "w", JS_NewInt32(cx, w)); JS_SetPropertyStr(cx, o, "h", JS_NewInt32(cx, h)); JS_SetPropertyStr(cx, o, "data", ab);
    free(buf); free(a); JS_FreeCString(cx, s); return o; }
FN(f_imgpix) { NODE0; const Img *im = n ? (const Img *)n->img : NULL; size_t i, cnt; uint8_t *b; JSValue o, ab; (void)this_val;
    if (!im || !im->px) return JS_UNDEFINED; cnt = (size_t)im->w * im->h; b = (uint8_t *)malloc(cnt * 4); if (!b) return JS_UNDEFINED;
    for (i = 0; i < cnt; i++) { u32 p = im->px[i]; b[i * 4] = (p >> 16) & 255; b[i * 4 + 1] = (p >> 8) & 255; b[i * 4 + 2] = p & 255; b[i * 4 + 3] = p >> 24; }
    ab = JS_NewArrayBufferCopy(cx, b, cnt * 4); free(b); o = JS_NewObject(cx);
    JS_SetPropertyStr(cx, o, "w", JS_NewInt32(cx, im->w)); JS_SetPropertyStr(cx, o, "h", JS_NewInt32(cx, im->h)); JS_SetPropertyStr(cx, o, "data", ab); return o; }
FN(f_textw) { const char *s = argc > 0 ? S(cx, argv[0]) : NULL; int px = 16, bold = 0, w; (void)this_val; if (!s) return JS_NewInt32(cx, 0); if (argc > 1) JS_ToInt32(cx, &px, argv[1]); if (argc > 2) JS_ToInt32(cx, &bold, argv[2]); w = mer_text_width_em(s, (int)strlen(s), px < 1 ? 1 : px, bold); JS_FreeCString(cx, s); return JS_NewInt32(cx, w); }
FN(f_imgsize) { NODE0; const Img *im = n ? (const Img *)n->img : NULL; JSValue a; if (!im) return JS_NULL; a = JS_NewArray(cx); JS_SetPropertyUint32(cx, a, 0, JS_NewInt32(cx, im->iw > 0 ? im->iw : im->w)); JS_SetPropertyUint32(cx, a, 1, JS_NewInt32(cx, im->ih > 0 ? im->ih : im->h)); return a; }
FN(f_dirty) { (void)cx; (void)this_val; (void)argc; (void)argv; G->d->dirty = 1; return JS_UNDEFINED; }

extern int net_mobile;
static const char PRELUDE[] =
#include "js_prelude.inc"
;

static char *norm(JSContext *cx, const char *base, const char *name, void *o) { char out[2048]; char *r; (void)o; if (name[0] == '.' || name[0] == '/') url_resolve(base, name, out, sizeof out); else snprintf(out, sizeof out, "%s", name); r = (char *)js_malloc(cx, strlen(out) + 1); strcpy(r, out); return r; }
static JSModuleDef *loader(JSContext *cx, const char *name, void *o)
{
    JSValue v, fn; NetResp r; char err[200]; (void)o;
    if (!strncmp(name, "data:", 5))
    {   /* data:text/javascript[;charset=..][;base64],<payload> */
        const char *c = strchr(name, ','); size_t n, i, k = 0; char *b; int b64;
        if (!c) { JS_ThrowReferenceError(cx, "bad data: module"); return NULL; }
        b64 = (size_t)(c - name) >= 7 && !strncmp(c - 7, ";base64", 7); c++; n = strlen(c); b = (char *)malloc(n + 1); if (!b) return NULL;
        if (b64) { int acc = 0, bits = 0; for (i = 0; i < n; i++) { const char *t = strchr("ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/", c[i]); if (!t || !c[i]) continue; acc = (acc << 6) | (int)(t - "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/"); bits += 6; if (bits >= 8) { bits -= 8; b[k++] = (char)((acc >> bits) & 255); } } }
        else for (i = 0; i < n; i++) { if (c[i] == '%' && i + 2 < n + 0 && isxdigit((unsigned char)c[i + 1]) && isxdigit((unsigned char)c[i + 2])) { char h[3] = { c[i + 1], c[i + 2], 0 }; b[k++] = (char)strtol(h, NULL, 16); i += 2; } else b[k++] = c[i]; }
        b[k] = 0; v = JS_Eval(cx, b, k, name, JS_EVAL_TYPE_MODULE | JS_EVAL_FLAG_COMPILE_ONLY); free(b);
        if (JS_IsException(v)) return NULL; fn = v; return (JSModuleDef *)JS_VALUE_GET_PTR(fn);
    }
    if (!G->xfer || net_get(G->xfer, name, &r, err, sizeof err) < 0) { JS_ThrowReferenceError(cx, "could not load module %s", name); return NULL; }
    v = JS_Eval(cx, r.body ? r.body : "", r.blen, name, JS_EVAL_TYPE_MODULE | JS_EVAL_FLAG_COMPILE_ONLY); net_free(&r);
    if (JS_IsException(v)) return NULL; fn = v; return (JSModuleDef *)JS_VALUE_GET_PTR(fn);
}

static JSValue wrap_pub(JS *j, MNode *n) { JSContext *cx = j->cx; return wrap(cx, n); }
#undef G
#undef AR
static void report(JSContext *cx, const char *what)
{
    JS *G = (JS *)JS_GetContextOpaque(cx);
    JSValue e = JS_GetException(cx); const char *s = JS_ToCString(cx, e); char buf[600]; JSValue st = JS_GetPropertyStr(cx, e, "stack"); const char *ss = JS_IsUndefined(st) ? NULL : JS_ToCString(cx, st);
    snprintf(buf, sizeof buf, "JS error (%s): %.200s %.200s", what, s ? s : "?", ss ? ss : ""); clog(G->d, buf);
    if (s) JS_FreeCString(cx, s); if (ss) JS_FreeCString(cx, ss); JS_FreeValue(cx, st); JS_FreeValue(cx, e);
}
static void drain(JS *G) { JSContext *c; int guard = 0; while (guard++ < 100000 && JS_ExecutePendingJob(G->rt, &c) > 0) {} }
static int run(JS *G, const char *code, size_t len, const char *name, int module)
{
    JSValue v; JS_UpdateStackTop(G->rt); G->deadline = now_ms() + 4000;
    v = JS_Eval(G->cx, code, len, name, module ? JS_EVAL_TYPE_MODULE : 0);
    if (JS_IsException(v)) { report(G->cx, name); G->deadline = 0; return 0; }
    JS_FreeValue(G->cx, v); drain(G); G->deadline = 0; return 1;
}

size_t js_mem_limit = 96u * 1024 * 1024;
void js_init(Doc *d, NetXfer x)
{
    JS *j = (JS *)calloc(1, sizeof *j); JSContext *cx; JSValue g, dom; JSClassDef cd; static JSClassID cid;
    j->rt = JS_NewRuntime(); JS_SetMemoryLimit(j->rt, js_mem_limit); JS_SetMaxStackSize(j->rt, 768 * 1024); JS_SetInterruptHandler(j->rt, interrupt_cb, NULL);
    JS_SetModuleLoaderFunc(j->rt, norm, loader, NULL);
    j->cx = cx = JS_NewContext(j->rt); j->d = d; j->xfer = x; j->t0 = now_ms(); snprintf(j->base, sizeof j->base, "%s", d->url);
    JS_NewClassID(j->rt, &cid); j->cls = cid; memset(&cd, 0, sizeof cd); cd.class_name = "NodeH"; JS_NewClass(j->rt, cid, &cd); j->proto = JS_NewObject(cx);
    JS_SetContextOpaque(cx, j); JS_SetRuntimeOpaque(j->rt, j); d->jsrt = j;
    g = JS_GetGlobalObject(cx); dom = JS_NewObject(cx);
#define REG(nm, fn, n) JS_SetPropertyStr(cx, dom, nm, JS_NewCFunction(cx, fn, nm, n))
    REG("tag", f_tag, 1); REG("type", f_type, 1); REG("parent", f_parent, 1); REG("first", f_first, 1); REG("last", f_last, 1); REG("next", f_next, 1); REG("prev", f_prev, 1);
    REG("getAttr", f_getattr, 2); REG("setAttr", f_setattr, 3); REG("delAttr", f_delattr, 2); REG("attrs", f_attrs, 1); REG("text", f_text, 1); REG("setText", f_settext, 2);
    REG("create", f_create, 1); REG("createText", f_createtext, 1); REG("append", f_append, 3); REG("remove", f_remove, 1); REG("html", f_html, 2); REG("setHTML", f_sethtml, 2);
    REG("viewport", f_viewport, 0); REG("scrollY", f_scrollget, 0); REG("scrollTo", f_scrollset, 1); REG("docHeight", f_docheight, 0); REG("isdirty", f_isdirty, 0); REG("rect", f_rect, 1); REG("cs", f_cs, 2); REG("clone", f_clone, 2); REG("byId", f_byid, 1); REG("qsa", f_qsa, 3); REG("matches", f_matches, 2); REG("root", f_root, 0); REG("now", f_now, 0); REG("log", f_log, 1); REG("fullscreen", f_fullscreen, 1); REG("fsOn", f_fsOn, 0);
    REG("base", f_base, 0); REG("submitform", f_submitform, 1); REG("resolve", f_resolve, 2); REG("get", f_netget, 1); REG("netreq", f_netreq, 5); REG("afetch", f_afetch, 5); REG("dirty", f_dirty, 0); REG("canvaspix", f_canvaspix, 4); REG("textmask", f_textmask, 3); REG("imgpix", f_imgpix, 1); REG("textw", f_textw, 3); REG("imgsize", f_imgsize, 1);
    JS_SetPropertyStr(cx, g, "__dom", dom); JS_SetPropertyStr(cx, g, "__P", JS_DupValue(cx, j->proto));
    JS_FreeValue(cx, g);
    j->deadline = now_ms() + 4000;
    { JSValue v = JS_Eval(cx, PRELUDE, sizeof PRELUDE - 1, "meridien-prelude", 0); if (JS_IsException(v)) report(cx, "prelude"); else JS_FreeValue(cx, v); }
    if (net_mobile) { static const char mu[] = "navigator.userAgent = 'Mozilla/5.0 (Linux; SanpOS) Meridien/57 Mobile'; navigator.platform = 'Linux';"; JSValue v = JS_Eval(cx, mu, sizeof mu - 1, "meridien-mobile", 0); if (JS_IsException(v)) report(cx, "mobile"); else JS_FreeValue(cx, v); }
    j->deadline = 0;
}

static void set_cs(JS *G, MNode *n)
{   JSValue g = JS_GetGlobalObject(G->cx), f = JS_GetPropertyStr(G->cx, g, "__setcs");
    if (JS_IsFunction(G->cx, f)) { JSValue a = n ? wrap(G->cx, n) : JS_NULL, r = JS_Call(G->cx, f, JS_UNDEFINED, 1, &a); JS_FreeValue(G->cx, r); JS_FreeValue(G->cx, a); }
    JS_FreeValue(G->cx, f); JS_FreeValue(G->cx, g);
}
static void run_scripts(JS *G, MNode *n, Doc *d)
{
    MNode *k;
    for (k = n->first; k; k = k->next)
    {
        if (k->type != 1) continue;
        if (!strcmp(k->tag, "script"))
        {
            const char *ty = node_attr(k, "type"), *src = node_attr(k, "src"); int mod = ty && !strcasecmp(ty, "module");
            if (ty && *ty && !mod && strncasecmp(ty, "text/javascript", 15) && strncasecmp(ty, "application/javascript", 22) && strcasecmp(ty, "text/ecmascript") && strcasecmp(ty, "application/ecmascript")) continue;
            if (node_attr(k, "nomodule") || node_attr(k, "data-mer-ran")) continue;
            if (src && *src && G->xfer)
            {
                char url[2048]; NetResp r; char err[200]; url_resolve(d->url, src, url, sizeof url);
                if (net_get(G->xfer, url, &r, err, sizeof err) > 0 && r.status == 200) { set_cs(G, k); run(G, r.body, r.blen, url, mod); set_cs(G, NULL); net_free(&r); }
                else { char m[300]; snprintf(m, sizeof m, "script load failed: %.200s", url); clog(d, m); }
            }
            else if (k->first && k->first->type == 3) { char *b = NULL; size_t l = 0, c = 0; textof(k, &b, &l, &c); if (b) { set_cs(G, k); run(G, b, l, "inline", mod); set_cs(G, NULL); free(b); } }
        }
        else run_scripts(G, k, d);
    }
}
void js_scrolled(Doc *d)
{   JS *G = (JS *)d->jsrt; if (!G) return; JS_UpdateStackTop(G->rt); G->ui = 1; G->deadline = now_ms() + 300; { const char *rs = "try{__scrolled()}catch(e){}"; run(G, rs, strlen(rs), "scroll", 0); } G->deadline = 0; }
void js_resized(Doc *d)
{   JS *G = (JS *)d->jsrt; if (!G) return; JS_UpdateStackTop(G->rt); G->ui = 1; G->deadline = now_ms() + 500; { const char *rs = "try{window.dispatchEvent(new Event('resize'))}catch(e){}"; run(G, rs, strlen(rs), "resize", 0); }; G->deadline = 0; }
void js_run_page_scripts(Doc *d)
{
    JS *G = (JS *)d->jsrt; if (!G) return; JS_UpdateStackTop(G->rt);
    g_reflows = 0; run_scripts(G, d->root, d);
    run(G, "__lifecycle()", 13, "lifecycle", 0);
    js_tick(d, 300);
}
void js_net_done(Doc *d, int id, int status, const char *type, const char *url, const char *text, size_t len)
{
    JSValue g, f, a[5], r; JS *G = (JS *)d->jsrt; if (!G) return; JS_UpdateStackTop(G->rt);
    G->ui = 1; G->deadline = now_ms() + 1500;
    g = JS_GetGlobalObject(G->cx); f = JS_GetPropertyStr(G->cx, g, "__netdone");
    if (JS_IsFunction(G->cx, f))
    {
        a[0] = JS_NewInt32(G->cx, id); a[1] = JS_NewInt32(G->cx, status); a[2] = JS_NewString(G->cx, type ? type : ""); a[3] = JS_NewString(G->cx, url ? url : ""); a[4] = JS_NewStringLen(G->cx, text ? text : "", text ? len : 0);
        r = JS_Call(G->cx, f, JS_UNDEFINED, 5, a); if (JS_IsException(r)) report(G->cx, "net"); else JS_FreeValue(G->cx, r);
        { int i; for (i = 0; i < 5; i++) JS_FreeValue(G->cx, a[i]); }
    }
    JS_FreeValue(G->cx, f); JS_FreeValue(G->cx, g); drain(G); G->deadline = 0; G->ui = 0;
}
int js_tick(Doc *d, int budget_ms)
{
    JSValue g, f, r; int next = -1; JS *G = (JS *)d->jsrt; if (!G) return -1; JS_UpdateStackTop(G->rt); g_reflows = 0;
    G->ui = 1; G->deadline = now_ms() + 300;      /* a tick never holds the window for more than a third of a second */
    g = JS_GetGlobalObject(G->cx); f = JS_GetPropertyStr(G->cx, g, "__tick");
    if (JS_IsFunction(G->cx, f)) { JSValue a = JS_NewInt32(G->cx, budget_ms); r = JS_Call(G->cx, f, JS_UNDEFINED, 1, &a); if (JS_IsException(r)) report(G->cx, "timer"); else { JS_ToInt32(G->cx, &next, r); JS_FreeValue(G->cx, r); } }
    JS_FreeValue(G->cx, f); JS_FreeValue(G->cx, g); drain(G); G->deadline = 0; G->ui = 0; return next;
}
int js_fire(Doc *d, MNode *n, const char *type)
{
    JSValue g, f, a[2], r; int prevented = 0; JS *G = (JS *)d->jsrt; if (!G) return 0; JS_UpdateStackTop(G->rt);
    G->ui = 1; G->deadline = now_ms() + 3000;
    g = JS_GetGlobalObject(G->cx); f = JS_GetPropertyStr(G->cx, g, "__fire");
    if (JS_IsFunction(G->cx, f)) { a[0] = wrap_pub(G, n); a[1] = JS_NewString(G->cx, type); r = JS_Call(G->cx, f, JS_UNDEFINED, 2, a); if (JS_IsException(r)) report(G->cx, "event"); else { prevented = JS_ToBool(G->cx, r); JS_FreeValue(G->cx, r); } JS_FreeValue(G->cx, a[0]); JS_FreeValue(G->cx, a[1]); }
    JS_FreeValue(G->cx, f); JS_FreeValue(G->cx, g); drain(G); G->deadline = 0; G->ui = 0; return prevented;
}
static void unkeep(JSContext *cx, MNode *n) { MNode *k; if (n->js) { JS_FreeValue(cx, *(JSValue *)n->js); free(n->js); n->js = NULL; } for (k = n->first; k; k = k->next) unkeep(cx, k); }
void mjs_free(Doc *d)
{
    JS *j = (JS *)d->jsrt; if (!j) return; unkeep(j->cx, d->root);
    /* the arena owns the nodes; the QuickJS runtime is dropped with its objects (wrapper table entries are freed with the context) */
    JS_FreeContext(j->cx); JS_FreeRuntime(j->rt); free(j); d->jsrt = NULL; free(d->console); d->console = NULL;
}

/* re-run cascade + layout after DOM changes made by scripts */
void doc_restyle(Doc *d, int vw)
{
    d->dirty = 0; css_reset_used_vh(); css_restyle(d); d->usesvh = css_used_vh(); doc_relayout(d, vw);
}

int js_take_nav(Doc *d, char *url, size_t um, char *method, char *body, size_t bm)
{
    JS *G = (JS *)d->jsrt; JSValue g, v; int got = 0; const char *s;
    if (!G) return 0;
    g = JS_GetGlobalObject(G->cx); v = JS_GetPropertyStr(G->cx, g, "__nav");
    if (JS_IsString(v) && (s = JS_ToCString(G->cx, v)))
    {
        JSValue m = JS_GetPropertyStr(G->cx, g, "__navm"), b = JS_GetPropertyStr(G->cx, g, "__navb"); const char *ms = JS_IsString(m) ? JS_ToCString(G->cx, m) : NULL, *bs = JS_IsString(b) ? JS_ToCString(G->cx, b) : NULL;
        snprintf(url, um, "%s", s); snprintf(method, 8, "%s", ms ? ms : "GET"); snprintf(body, bm, "%s", bs ? bs : ""); got = 1;
        if (ms) JS_FreeCString(G->cx, ms); if (bs) JS_FreeCString(G->cx, bs); JS_FreeValue(G->cx, m); JS_FreeValue(G->cx, b); JS_FreeCString(G->cx, s);
    }
    JS_FreeValue(G->cx, v);
    if (got) { JS_SetPropertyStr(G->cx, g, "__nav", JS_UNDEFINED); JS_SetPropertyStr(G->cx, g, "__navm", JS_UNDEFINED); JS_SetPropertyStr(G->cx, g, "__navb", JS_UNDEFINED); }
    JS_FreeValue(G->cx, g); return got;
}
