/* Form controls: values, focus, checkboxes/radios, <select>, and building a form submission. */
#include "mer.h"
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

int ctl_kind(const MNode *n)
{
    const char *t, *ty;
    if (!n || n->type != 1) return 0;
    t = n->tag; ty = node_attr(n, "type");
    if (!strcmp(t, "textarea")) return CTL_TEXTAREA;
    if (!strcmp(t, "select")) return CTL_SELECT;
    if (!strcmp(t, "button")) return (ty && !strcasecmp(ty, "button")) ? CTL_BUTTON : (ty && !strcasecmp(ty, "reset") ? CTL_BUTTON : CTL_SUBMIT);
    if (!strcmp(t, "input"))
    {
        if (!ty || !*ty) return CTL_TEXT;
        if (!strcasecmp(ty, "hidden")) return CTL_HIDDEN;
        if (!strcasecmp(ty, "checkbox")) return CTL_CHECK;
        if (!strcasecmp(ty, "radio")) return CTL_RADIO;
        if (!strcasecmp(ty, "submit") || !strcasecmp(ty, "image")) return CTL_SUBMIT;
        if (!strcasecmp(ty, "button") || !strcasecmp(ty, "reset")) return CTL_BUTTON;
        if (!strcasecmp(ty, "file") || !strcasecmp(ty, "range") || !strcasecmp(ty, "color")) return CTL_BUTTON;
        return CTL_TEXT;
    }
    return 0;
}
MNode *doc_control_at(Doc *d, int x, int y)
{
    MNode *n = doc_node_at(d, x, y); int i;
    while (n && !ctl_kind(n)) n = n->parent;
    if (n) return n;
    /* something transparent was painted over the box (overlays, wrappers): fall back to any control whose own box holds the point */
    for (i = d->nops - 1; i >= 0; i--)
    {
        const Op *o = &d->ops[i]; MNode *c = (MNode *)o->node;
        if (!c || c->type != 1 || o->kind == OP_LINE || !ctl_kind(c) || ctl_kind(c) == CTL_HIDDEN) continue;
        if (x >= o->x && x < o->x + o->w && y >= o->y && y < o->y + o->h) return c;
    }
    return NULL;
}
static void set_attr(Doc *d, MNode *n, const char *name, const char *val)
{
    Attr *a;
    for (a = n->attrs; a; a = a->next) if (!strcmp(a->name, name)) { a->value = arena_strndup(d->arena, val, strlen(val)); return; }
    a = (Attr *)arena_alloc(d->arena, sizeof *a); a->name = arena_strndup(d->arena, name, strlen(name)); a->value = arena_strndup(d->arena, val, strlen(val)); a->next = NULL;
    if (!n->attrs) n->attrs = a; else { Attr *t = n->attrs; while (t->next) t = t->next; t->next = a; }
}
static void del_attr(MNode *n, const char *name)
{
    Attr **pp = &n->attrs; while (*pp) { if (!strcmp((*pp)->name, name)) { *pp = (*pp)->next; return; } pp = &(*pp)->next; }
}
int ctl_checked(const MNode *n) { return node_attr(n, "checked") != NULL; }
char *ctl_text(const MNode *n)           /* concatenated text children (malloc'd) */
{
    size_t len = 0; const MNode *c; char *o;
    for (c = n->first; c; c = c->next) if (c->type == 3) len += (size_t)c->tlen;
    o = (char *)malloc(len + 1); if (!o) return NULL; len = 0;
    for (c = n->first; c; c = c->next) if (c->type == 3) { memcpy(o + len, c->text, (size_t)c->tlen); len += (size_t)c->tlen; }
    o[len] = 0; return o;
}
/* the value as the user sees it: attribute for inputs, text for textarea, chosen option for select. Returns a malloc'd string. */
char *ctl_value(const MNode *n)
{
    int k = ctl_kind(n);
    if (k == CTL_TEXTAREA) return ctl_text(n);
    if (k == CTL_SELECT)
    {
        const MNode *o = ctl_selected_option(n);
        if (!o) return strdup("");
        { const char *v = node_attr(o, "value"); if (v) return strdup(v); return ctl_text(o); }
    }
    { const char *v = node_attr(n, "value"); return strdup(v ? v : ""); }
}
static void collect_options(const MNode *n, const MNode **arr, int *cnt, int max)
{
    const MNode *c;
    for (c = n->first; c; c = c->next)
    {
        if (c->type != 1) continue;
        if (!strcmp(c->tag, "option")) { if (*cnt < max) arr[(*cnt)++] = c; }
        collect_options(c, arr, cnt, max);
    }
}
const MNode *ctl_selected_option(const MNode *sel)
{
    const MNode *arr[256]; int n = 0, i; collect_options(sel, arr, &n, 256);
    if (!n) return NULL;
    for (i = 0; i < n; i++) if (node_attr(arr[i], "selected")) return arr[i];
    return arr[0];
}
int doc_popup_options(const MNode *sel, const MNode **arr, int max) { int n = 0; collect_options(sel, arr, &n, max); return n; }
int doc_popup_click(Doc *d, int x, int y, MNode **changed)
{
    const MNode *arr[256]; int n, i, row, cur = -1; MNode *sel = d->popup;
    *changed = NULL; if (!sel) return 0;
    n = doc_popup_options(sel, arr, 256); if (n > 12) n = 12;
    if (x < d->popx || x >= d->popx + d->popw || y < d->popy || y >= d->popy + n * POP_ROWH) return 0;
    row = (y - d->popy) / POP_ROWH;
    { const MNode *all[256]; int na = doc_popup_options(sel, all, 256); for (i = 0; i < na; i++) if (node_attr(all[i], "selected")) cur = i; if (row >= na) return 1; if (row != cur) { for (i = 0; i < na; i++) del_attr((MNode *)all[i], "selected"); set_attr(d, (MNode *)all[row], "selected", ""); *changed = sel; } }
    return 1;
}
void doc_select_next(Doc *d, MNode *sel)       /* clicking a <select> steps to its next option (a full drop-down comes later) */
{
    const MNode *arr[256]; int n = 0, i, cur = 0; collect_options(sel, arr, &n, 256);
    if (!n) return;
    for (i = 0; i < n; i++) if (node_attr(arr[i], "selected")) cur = i;
    for (i = 0; i < n; i++) del_attr((MNode *)arr[i], "selected");
    set_attr(d, (MNode *)arr[(cur + 1) % n], "selected", "");
}
void doc_set_value(Doc *d, MNode *n, const char *v)
{
    if (ctl_kind(n) == CTL_TEXTAREA)
    {
        MNode *t = (MNode *)arena_alloc(d->arena, sizeof(MNode));
        t->type = 3; t->text = arena_strndup(d->arena, v, strlen(v)); t->tlen = (int)strlen(v); t->parent = n; n->first = n->last = t;
    }
    else set_attr(d, n, "value", v);
}
MNode *doc_form_of(MNode *n);
static MNode *form_of(MNode *n) { while (n && !(n->type == 1 && !strcmp(n->tag, "form"))) n = n->parent; return n; }
static void clear_radios(MNode *scope, const char *name, MNode *except)
{
    MNode *c;
    for (c = scope->first; c; c = c->next)
    {
        if (c->type != 1) continue;
        if (c != except && ctl_kind(c) == CTL_RADIO) { const char *nm = node_attr(c, "name"); if (nm && !strcmp(nm, name)) del_attr(c, "checked"); }
        clear_radios(c, name, except);
    }
}
void doc_toggle_check(Doc *d, MNode *n)
{
    int k = ctl_kind(n);
    if (k == CTL_CHECK) { if (ctl_checked(n)) del_attr(n, "checked"); else set_attr(d, n, "checked", ""); }
    else if (k == CTL_RADIO)
    {
        const char *nm = node_attr(n, "name"); MNode *f = form_of(n);
        if (nm && *nm) clear_radios(f ? f : d->root, nm, n);
        set_attr(d, n, "checked", "");
    }
}
/* ---- submission ---- */
static void enc(const char *s, char *o, size_t *l, size_t max)
{
    static const char hex[] = "0123456789ABCDEF";
    for (; *s; s++)
    {
        unsigned char c = (unsigned char)*s;
        if (*l + 4 >= max) break;
        if (isalnum(c) || c == '-' || c == '_' || c == '.' || c == '*') o[(*l)++] = (char)c;
        else if (c == ' ') o[(*l)++] = '+';
        else if (c == '\n') { memcpy(o + *l, "%0D%0A", 6); *l += 6; }
        else if (c == '\r') {}
        else { o[(*l)++] = '%'; o[(*l)++] = hex[c >> 4]; o[(*l)++] = hex[c & 15]; }
    }
}
static void gather(const MNode *n, const MNode *src, char *o, size_t *l, size_t max)
{
    const MNode *c;
    for (c = n->first; c; c = c->next)
    {
        int k; const char *nm;
        if (c->type != 1) continue;
        k = ctl_kind(c); nm = node_attr(c, "name");
        if (k && nm && *nm && !node_attr(c, "disabled"))
        {
            int add = 0; char *v = NULL;
            if (k == CTL_TEXT || k == CTL_HIDDEN || k == CTL_TEXTAREA || k == CTL_SELECT) { add = 1; v = ctl_value(c); }
            else if ((k == CTL_CHECK || k == CTL_RADIO) && ctl_checked(c)) { const char *vv = node_attr(c, "value"); add = 1; v = strdup(vv ? vv : "on"); }
            else if ((k == CTL_SUBMIT) && c == src) { const char *vv = node_attr(c, "value"); add = 1; v = strdup(vv ? vv : ""); }
            if (add && v)
            {
                if (*l) o[(*l)++] = '&';
                enc(nm, o, l, max); o[(*l)++] = '='; enc(v, o, l, max);
            }
            free(v);
        }
        gather(c, src, o, l, max);
    }
}
int doc_form_submit(Doc *d, MNode *src, char *url, size_t umax, char *method, char *body, size_t bmax)
{
    MNode *f = form_of(src); const char *act, *m; char base[2048]; size_t l = 0, q;
    if (!f) return 0;
    act = node_attr(f, "action"); m = node_attr(f, "method");
    snprintf(method, 8, "%s", (m && !strcasecmp(m, "post")) ? "POST" : "GET");
    url_resolve(d->url, (act && *act) ? act : d->url, base, sizeof base);
    for (q = 0; base[q] && base[q] != '#'; q++) {} base[q] = 0;
    gather(f, src, body, &l, bmax - 8); body[l] = 0;
    if (!strcmp(method, "POST")) snprintf(url, umax, "%s", base);
    else
    {
        char *qm = strchr(base, '?'); if (qm) *qm = 0;
        snprintf(url, umax, "%s?%s", base, body); body[0] = 0;
    }
    return 1;
}

static void gather_text(MNode *n, MNode **arr, int *cnt, int max)
{
    MNode *c;
    for (c = n->first; c; c = c->next)
    {
        if (c->type != 1) continue;
        { int k = ctl_kind(c); if ((k == CTL_TEXT || k == CTL_TEXTAREA) && !node_attr(c, "disabled") && *cnt < max) arr[(*cnt)++] = c; }
        gather_text(c, arr, cnt, max);
    }
}
MNode *doc_next_control(Doc *d, MNode *cur, int dir)      /* Tab / Shift-Tab between text fields */
{
    MNode *arr[512]; int n = 0, i, at = -1;
    gather_text(d->root, arr, &n, 512);
    if (!n) return NULL;
    for (i = 0; i < n; i++) if (arr[i] == cur) at = i;
    if (at < 0) return arr[0];
    return arr[(at + dir + n) % n];
}

/* ---- drop-down support ---- */
int ctl_options(const MNode *sel, const MNode **arr, int max) { int n = 0; collect_options(sel, arr, &n, max); return n; }
void doc_select_index(Doc *d, MNode *sel, int idx)
{
    const MNode *arr[256]; int n = 0, i; collect_options(sel, arr, &n, 256);
    if (idx < 0 || idx >= n) return;
    for (i = 0; i < n; i++) del_attr((MNode *)arr[i], "selected");
    set_attr(d, (MNode *)arr[idx], "selected", "");
}
int doc_node_rect(const Doc *d, const MNode *n, int *x, int *y, int *w, int *h)
{
    int i;
    for (i = 0; i < d->nops; i++) if (d->ops[i].node == n && d->ops[i].kind == OP_RECT) { *x = d->ops[i].x; *y = d->ops[i].y; *w = d->ops[i].w; *h = d->ops[i].h; return 1; }
    return 0;
}

MNode *doc_form_of(MNode *n) { return form_of(n); }
