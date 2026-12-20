/* HTML tokenizer + forgiving tree builder (HTML5-style recovery for the common cases: void elements, optional end tags, raw text elements) */
#include "mer.h"
#include <stdio.h>
#include <ctype.h>
#include <strings.h>
#include <strings.h>
#include <stdlib.h>

static int is_void(const char *t)
{
    static const char *v[] = { "area", "base", "br", "col", "embed", "hr", "img", "input", "link", "meta", "param", "source", "track", "wbr", NULL };
    int i; for (i = 0; v[i]; i++) if (!strcmp(v[i], t)) return 1; return 0;
}
static int in_list(const char *t, const char **l) { int i; for (i = 0; l[i]; i++) if (!strcmp(l[i], t)) return 1; return 0; }
static const char *BLOCKS[] = { "address", "article", "aside", "blockquote", "div", "dl", "fieldset", "figure", "footer", "form", "h1", "h2", "h3", "h4", "h5", "h6", "header", "hr", "main", "nav", "ol", "p", "pre", "section", "table", "ul", NULL };

const char *node_attr(const MNode *n, const char *name)
{
    const Attr *a; for (a = n->attrs; a; a = a->next) if (!strcmp(a->name, name)) return a->value; return NULL;
}

static void append(MNode *p, MNode *c)
{
    c->parent = p; c->prev = p->last;
    if (p->last) p->last->next = c; else p->first = c;
    p->last = c;
}

#include "entities.inc"
static const unsigned short CP1252[32] = { 0x20AC,0x81,0x201A,0x0192,0x201E,0x2026,0x2020,0x2021,0x02C6,0x2030,0x0160,0x2039,0x0152,0x8D,0x017D,0x8F,0x90,0x2018,0x2019,0x201C,0x201D,0x2022,0x2013,0x2014,0x02DC,0x2122,0x0161,0x203A,0x0153,0x9D,0x017E,0x0178 };
/* entity decoding into out (returns length): numeric (with the windows-1252 remap) and every HTML5 named reference */
static int decode(const char *s, int n, char *out)
{
    int i = 0, o = 0;
    while (i < n)
    {
        if (s[i] == '&')
        {
            int j = i + 1;
            if (j < n && s[j] == '#')
            {
                unsigned long cp = 0; j++;
                if (j < n && (s[j] == 'x' || s[j] == 'X')) { j++; while (j < n && isxdigit((unsigned char)s[j])) { cp = cp * 16 + (unsigned)(isdigit((unsigned char)s[j]) ? s[j] - '0' : (tolower(s[j]) - 'a' + 10)); j++; } }
                else while (j < n && isdigit((unsigned char)s[j])) { cp = cp * 10 + (unsigned)(s[j] - '0'); j++; }
                if (j < n && s[j] == ';') j++;
                if (cp >= 0x80 && cp <= 0x9F) cp = CP1252[cp - 0x80];
                if (cp == 0 || cp > 0x10FFFF || (cp >= 0xD800 && cp <= 0xDFFF)) cp = 0xFFFD;
                if (cp < 0x80) out[o++] = (char)cp;
                else if (cp < 0x800) { out[o++] = (char)(0xC0 | (cp >> 6)); out[o++] = (char)(0x80 | (cp & 0x3F)); }
                else if (cp < 0x10000) { out[o++] = (char)(0xE0 | (cp >> 12)); out[o++] = (char)(0x80 | ((cp >> 6) & 0x3F)); out[o++] = (char)(0x80 | (cp & 0x3F)); }
                else { out[o++] = (char)(0xF0 | (cp >> 18)); out[o++] = (char)(0x80 | ((cp >> 12) & 0x3F)); out[o++] = (char)(0x80 | ((cp >> 6) & 0x3F)); out[o++] = (char)(0x80 | (cp & 0x3F)); }
                i = j; continue;
            }
            else
            {
                int L = 0, lo = 0, hi = (int)(sizeof ENTS / sizeof ENTS[0]) - 1; char nm[40];
                while (j + L < n && isalnum((unsigned char)s[j + L]) && L < 31) L++;
                if (L > 0)
                {   int try_len; int semi = (j + L < n && s[j + L] == ';');
                    for (try_len = L; try_len > 0; try_len--)      /* legacy names without ';' match their longest prefix */
                    {   memcpy(nm, s + j, (size_t)try_len); nm[try_len] = 0; lo = 0; hi = (int)(sizeof ENTS / sizeof ENTS[0]) - 1;
                        while (lo <= hi) { int mid = (lo + hi) / 2, cmp = strcmp(nm, ENTS[mid].n);
                            if (!cmp) { const Ent *en = &ENTS[mid];
                                if ((try_len == L && semi) || en->legacy) { const char *v = en->v; while (*v) out[o++] = *v++; i = j + try_len; if (try_len == L && semi) i++; goto next; }
                                break; }
                            if (cmp < 0) hi = mid - 1; else lo = mid + 1; }
                        if (try_len == L && !semi && 0) break; }
                }
            }
        }
        out[o++] = s[i++];
    next:;
    }
    out[o] = 0; return o;
}

static MNode *new_node(Arena *a, int type) { MNode *n = (MNode *)arena_alloc(a, sizeof *n); n->type = (u8)type; return n; }

static void add_text(Arena *a, MNode *cur, const char *s, int n)
{
    MNode *t; char *buf;
    if (n <= 0) return;
    t = new_node(a, 3); buf = (char *)arena_alloc(a, (size_t)n + 1);
    t->tlen = decode(s, n, buf); t->text = buf;
    append(cur, t);
}

static MNode *html_parse_raw(Arena *a, const char *src, size_t len)
{
    MNode *root = new_node(a, 1), *cur; size_t i = 0; long nelem = 0;
    root->tag = "#root"; cur = root;
    while (i < len)
    {
        if (nelem > 70000) break;                                       /* absurdly big page: show what we have rather than exhaust memory */
        if (src[i] != '<') { size_t j = i; while (j < len && src[j] != '<') j++; add_text(a, cur, src + i, (int)(j - i)); i = j; continue; }
        if (i + 3 < len && !strncmp(src + i, "<!--", 4)) { const char *e = strstr(src + i + 4, "-->"); i = e ? (size_t)(e - src) + 3 : len; continue; }
        if (i + 1 < len && (src[i + 1] == '!' || src[i + 1] == '?')) { while (i < len && src[i] != '>') i++; i++; continue; }
        if (i + 1 < len && src[i + 1] == '/')
        {
            size_t j = i + 2, k; char tag[64]; int L = 0; MNode *p;
            while (j < len && (isalnum((unsigned char)src[j]) || src[j] == '-' || src[j] == '_' || src[j] == ':') && L < 63) tag[L++] = (char)tolower((unsigned char)src[j++]);
            tag[L] = 0; while (j < len && src[j] != '>') j++; i = j + 1; (void)k;
            for (p = cur; p && p != root; p = p->parent) if (!strcmp(p->tag, tag)) { cur = p->parent; break; }
            continue;
        }
        if (i + 1 < len && isalpha((unsigned char)src[i + 1]))
        {
            size_t j = i + 1; char tag[64]; int L = 0, selfclose = 0; MNode *e; Attr **tail;
            while (j < len && (isalnum((unsigned char)src[j]) || src[j] == '-' || src[j] == '_' || src[j] == ':') && L < 63) tag[L++] = (char)tolower((unsigned char)src[j++]);
            tag[L] = 0; e = new_node(a, 1); nelem++; e->tag = arena_strndup(a, tag, (size_t)L); tail = &e->attrs;
            for (;;)
            {
                while (j < len && isspace((unsigned char)src[j])) j++;
                if (j >= len) break;
                if (src[j] == '>') { j++; break; }
                if (src[j] == '/') { selfclose = 1; j++; continue; }
                {
                    size_t ns = j, ne; Attr *at; const char *val = ""; int vl = 0; char *vb;
                    while (j < len && !isspace((unsigned char)src[j]) && src[j] != '=' && src[j] != '>' && src[j] != '/') j++;
                    ne = j; at = (Attr *)arena_alloc(a, sizeof *at);
                    { char *nm = arena_strndup(a, src + ns, ne - ns); size_t q; for (q = 0; nm[q]; q++) nm[q] = (char)tolower((unsigned char)nm[q]); at->name = nm; }
                    while (j < len && isspace((unsigned char)src[j])) j++;
                    if (j < len && src[j] == '=')
                    {
                        j++; while (j < len && isspace((unsigned char)src[j])) j++;
                        if (j < len && (src[j] == '"' || src[j] == '\'')) { char qc = src[j++]; size_t vs = j; while (j < len && src[j] != qc) j++; val = src + vs; vl = (int)(j - vs); j++; }
                        else { size_t vs = j; while (j < len && !isspace((unsigned char)src[j]) && src[j] != '>') j++; val = src + vs; vl = (int)(j - vs); }
                    }
                    vb = (char *)arena_alloc(a, (size_t)vl + 1); decode(val, vl, vb); at->value = vb;
                    *tail = at; tail = &at->next;
                }
            }
            i = j;
            /* implied end tags */
            if (!strcmp(e->tag, "li")) { MNode *p; for (p = cur; p && p != root; p = p->parent) { if (!strcmp(p->tag, "li")) { cur = p->parent; break; } if (!strcmp(p->tag, "ul") || !strcmp(p->tag, "ol")) break; } }
            else if (!strcmp(e->tag, "dt") || !strcmp(e->tag, "dd")) { if (!strcmp(cur->tag, "dt") || !strcmp(cur->tag, "dd")) cur = cur->parent; }
            else if (!strcmp(e->tag, "tr")) { MNode *p; for (p = cur; p && p != root; p = p->parent) { if (!strcmp(p->tag, "tr")) { cur = p->parent; break; } if (!strcmp(p->tag, "table")) break; } }
            else if (!strcmp(e->tag, "td") || !strcmp(e->tag, "th")) { MNode *p; for (p = cur; p && p != root; p = p->parent) { if (!strcmp(p->tag, "td") || !strcmp(p->tag, "th")) { cur = p->parent; break; } if (!strcmp(p->tag, "tr") || !strcmp(p->tag, "table")) break; } }
            if (in_list(e->tag, BLOCKS) && !strcmp(cur->tag, "p")) cur = cur->parent;       /* a block closes an open <p> */
            append(cur, e);
            if (!is_void(e->tag) && !selfclose)
            {
                if (!strcmp(e->tag, "script") || !strcmp(e->tag, "style") || !strcmp(e->tag, "textarea") || !strcmp(e->tag, "title"))
                {   /* raw text up to the matching end tag */
                    size_t k = i; char endt[32]; int el = snprintf(endt, sizeof endt, "</%s", e->tag);
                    while (k < len) { if (src[k] == '<' && k + (size_t)el <= len && !strncasecmp(src + k, endt, (size_t)el)) break; k++; }
                    if (k > i) { MNode *t = new_node(a, 3); char *b = (char *)arena_alloc(a, k - i + 1);
                        if (!strcmp(e->tag, "title") || !strcmp(e->tag, "textarea")) t->tlen = decode(src + i, (int)(k - i), b); else { memcpy(b, src + i, k - i); t->tlen = (int)(k - i); }
                        t->text = b; append(e, t); }
                    i = k; while (i < len && src[i] != '>') i++; i++;
                }
                else cur = e;
            }
            continue;
        }
        add_text(a, cur, src + i, 1); i++;
    }
    return root;
}


/* tree construction fix-up (cf. nsHtml5TreeBuilder "initial/before html/before head/in head" insertion modes):
   a document with no <html> gets html > head + body synthesized; head-only elements before the first
   body content go to the head. */
MNode *html_parse(Arena *a, const char *src, size_t len)
{
    MNode *root = html_parse_raw(a, src, len), *k, *nx, *html, *head = NULL, *body = NULL; int started = 0, explicit_hb = 0;
    for (k = root->first; k; k = k->next) if (k->type == 1 && !strcmp(k->tag, "html")) return root;
    for (k = root->first; k; k = k->next) if (k->type == 1 && (!strcmp(k->tag, "head") || !strcmp(k->tag, "body"))) explicit_hb = 1;
    html = new_node(a, 1); html->tag = "html";
    {   MNode *list = root->first; root->first = root->last = NULL;
        for (k = list; k; k = nx)
        {
            int headish, ws = 0; nx = k->next; k->next = k->prev = NULL; k->parent = NULL;
            if (k->type == 3) { int q; ws = 1; for (q = 0; q < k->tlen; q++) if (!isspace((unsigned char)k->text[q])) { ws = 0; break; } }
            headish = k->type == 1 && (!strcmp(k->tag, "style") || !strcmp(k->tag, "title") || !strcmp(k->tag, "meta") || !strcmp(k->tag, "link") ||
                       !strcmp(k->tag, "script") || !strcmp(k->tag, "base") || !strcmp(k->tag, "noscript") || !strcmp(k->tag, "template"));
            if (explicit_hb) { append(html, k); continue; }
            if (!started && (headish || ws))
            {
                if (ws) continue;
                if (!head) { head = new_node(a, 1); head->tag = "head"; append(html, head); }
                append(head, k);
            }
            else
            {
                started = 1;
                if (!head) { head = new_node(a, 1); head->tag = "head"; append(html, head); }
                if (!body) { body = new_node(a, 1); body->tag = "body"; append(html, body); }
                append(body, k);
            }
        }
        if (!explicit_hb) { if (!head) { head = new_node(a, 1); head->tag = "head"; append(html, head); } if (!body) { body = new_node(a, 1); body->tag = "body"; append(html, body); } }
    }
    append(root, html);
    return root;
}

MNode *html_parse_fragment(Arena *a, const char *src, size_t n) { return html_parse_raw(a, src, n); }
