/* prtf.c - plain text and RTF (a practical subset: fonts, size, bold/italic/underline/strike, colour, alignment, bullets, indents, unicode) */
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include <ctype.h>
#include "parch.h"

static const unsigned short cp1252[32] = { 0x20AC, '?', 0x201A, 0x0192, 0x201E, 0x2026, 0x2020, 0x2021, 0x02C6, 0x2030, 0x0160, 0x2039, 0x0152, '?', 0x017D, '?',
                                           '?', 0x2018, 0x2019, 0x201C, 0x201D, 0x2022, 0x2013, 0x2014, 0x02DC, 0x2122, 0x0161, 0x203A, 0x0153, '?', 0x017E, 0x0178 };
static u32 Win1252(unsigned b) { return (b >= 0x80 && b < 0xA0) ? cp1252[b - 0x80] : b; }

int Txt_ToUtf8(u32 c, char *o)
{
    if (c < 0x80) { o[0] = (char)c; return 1; }
    if (c < 0x800) { o[0] = (char)(0xC0 | (c >> 6)); o[1] = (char)(0x80 | (c & 63)); return 2; }
    if (c < 0x10000) { o[0] = (char)(0xE0 | (c >> 12)); o[1] = (char)(0x80 | ((c >> 6) & 63)); o[2] = (char)(0x80 | (c & 63)); return 3; }
    o[0] = (char)(0xF0 | (c >> 18)); o[1] = (char)(0x80 | ((c >> 12) & 63)); o[2] = (char)(0x80 | ((c >> 6) & 63)); o[3] = (char)(0x80 | (c & 63)); return 4;
}

/* ------------------------------------------------------------------ a growing list of characters */
typedef struct { u32 *c, *f; u8 *p; int n, cap; } Buf;
static void BAdd(Buf *b, u32 c, u32 f, u8 p)
{
    if (b->n >= b->cap) { b->cap = b->cap ? b->cap * 2 : 1024; b->c = (u32 *)realloc(b->c, sizeof(u32) * b->cap); b->f = (u32 *)realloc(b->f, sizeof(u32) * b->cap); b->p = (u8 *)realloc(b->p, b->cap); }
    b->c[b->n] = c; b->f[b->n] = f; b->p[b->n] = p; b->n++;
}
static void BFree(Buf *b) { free(b->c); free(b->f); free(b->p); memset(b, 0, sizeof *b); }

/* ------------------------------------------------------------------ plain text */
static int ValidUtf8(const unsigned char *s, size_t n)
{
    size_t i = 0;
    while (i < n) {
        unsigned char c = s[i];
        if (c < 0x80) { i++; continue; }
        if ((c & 0xE0) == 0xC0) { if (i + 1 >= n || (s[i + 1] & 0xC0) != 0x80 || c < 0xC2) return 0; i += 2; }
        else if ((c & 0xF0) == 0xE0) { if (i + 2 >= n || (s[i + 1] & 0xC0) != 0x80 || (s[i + 2] & 0xC0) != 0x80) return 0; i += 3; }
        else if ((c & 0xF8) == 0xF0) { if (i + 3 >= n || (s[i + 1] & 0xC0) != 0x80 || (s[i + 2] & 0xC0) != 0x80 || (s[i + 3] & 0xC0) != 0x80) return 0; i += 4; }
        else return 0;
    }
    return 1;
}

int Txt_Load(Doc *d, const char *buf, size_t len, u32 fmt)
{
    const unsigned char *s = (const unsigned char *)buf; size_t i = 0; Buf b; int utf8, k;
    memset(&b, 0, sizeof b);
    if (len >= 3 && s[0] == 0xEF && s[1] == 0xBB && s[2] == 0xBF) { i = 3; utf8 = 1; }
    else utf8 = ValidUtf8(s, len);
    d->enc = utf8 ? 0 : 1;
    while (i < len) {
        u32 c;
        if (utf8) { int u = PF_Utf8((const char *)s + i, &c); i += u; } else { c = Win1252(s[i]); i++; }
        if (c == 13) { if (i < len && s[i] == 10) continue; c = 10; }
        if (c < 32 && c != 9 && c != 10) continue;
        BAdd(&b, c, fmt, 0);
    }
    if (b.n > 0 && b.c[b.n - 1] == 10) b.n--;                  /* the last line break is the end mark */
    d->f[d->n - 1] = fmt;
    k = Doc_Splice(d, Doc_Len(d), 0, b.c, b.f, b.p, b.n);
    BFree(&b);
    return k ? 0 : 1;
}

char *Txt_Save(const Doc *d, size_t *outLen)
{
    int i, latin = (d->enc == 1); size_t k = 0; char *o;
    if (d->n <= 1) { o = (char *)malloc(1); o[0] = 0; *outLen = 0; return o; }
    if (latin) for (i = 0; i < d->n; i++) if (d->c[i] >= 256) { latin = 0; break; }
    o = (char *)malloc((size_t)d->n * 4 + 1);
    for (i = 0; i < d->n; i++) {
        u32 c = d->c[i];
        if (latin) o[k++] = (char)c; else k += Txt_ToUtf8(c, o + k);
    }
    o[k] = 0; *outLen = k; return o;
}

/* ------------------------------------------------------------------ RTF: writing */
typedef struct { char *s; size_t n, cap; } SB;
static void SAdd(SB *b, const char *t, size_t l) { if (b->n + l + 1 > b->cap) { b->cap = (b->n + l + 1) * 2 + 256; b->s = (char *)realloc(b->s, b->cap); } memcpy(b->s + b->n, t, l); b->n += l; b->s[b->n] = 0; }
static void SStr(SB *b, const char *t) { SAdd(b, t, strlen(t)); }
static void SFmt(SB *b, const char *fmt, int a) { char t[64]; snprintf(t, sizeof t, fmt, a); SStr(b, t); }

char *Rtf_Save(const Doc *d, size_t *outLen)
{
    SB b = { 0 }; int i, ps = 0;
    SStr(&b, "{\\rtf1\\ansi\\ansicpg1252\\deff0\\nouicompat\n");
    SStr(&b, "{\\fonttbl{\\f0\\fswiss\\fcharset0 Calibri;}{\\f1\\froman\\fcharset0 Cambria;}{\\f2\\fmodern\\fcharset0 Courier New;}{\\f3\\fnil\\fcharset2 Symbol;}}\n");
    SStr(&b, "{\\colortbl ;");
    for (i = 1; i < d->ncol; i++) { char t[64]; snprintf(t, sizeof t, "\\red%u\\green%u\\blue%u;", (d->col[i] >> 16) & 255, (d->col[i] >> 8) & 255, d->col[i] & 255); SStr(&b, t); }
    SStr(&b, "}\n\\viewkind4\\uc1 ");
    {   u32 cur = 0xFFFFFFFFu;
        for (i = 0; i < d->n; i++) {
            u32 c = d->c[i], f = d->f[i];
            if (i == ps) {                                         /* paragraph properties */
                int pe = Doc_ParaEnd(d, i); u8 pp = d->p[pe]; int ind = PP_IND(pp);
                SStr(&b, "\\pard");
                SStr(&b, PP_ALIGN(pp) == 1 ? "\\qc" : PP_ALIGN(pp) == 2 ? "\\qr" : "\\ql");
                if (pp & PP_BULLET) { SStr(&b, "{\\pntext\\f3\\'B7\\tab}{\\*\\pn\\pnlvlblt\\pnf3\\pnindent360{\\pntxtb\\'B7}}\\fi-360"); SFmt(&b, "\\li%d", (ind + 1) * 720); }
                else if (ind) SFmt(&b, "\\li%d", ind * 720);
                SStr(&b, " ");
            }
            if (f != cur) {                                         /* character properties: only what changed */
                if (cur == 0xFFFFFFFFu || FM_FAM(f) != FM_FAM(cur)) SFmt(&b, "\\f%d", FM_FAM(f));
                if (cur == 0xFFFFFFFFu || FM_SIZE(f) != FM_SIZE(cur)) SFmt(&b, "\\fs%d", FM_SIZE(f) * 2);
                if (cur == 0xFFFFFFFFu || FM_COL(f) != FM_COL(cur)) SFmt(&b, "\\cf%d", FM_COL(f));
                if (cur == 0xFFFFFFFFu || (f & FM_BOLD) != (cur & FM_BOLD)) SStr(&b, (f & FM_BOLD) ? "\\b" : "\\b0");
                if (cur == 0xFFFFFFFFu || (f & FM_ITALIC) != (cur & FM_ITALIC)) SStr(&b, (f & FM_ITALIC) ? "\\i" : "\\i0");
                if (cur == 0xFFFFFFFFu || (f & FM_UNDER) != (cur & FM_UNDER)) SStr(&b, (f & FM_UNDER) ? "\\ul" : "\\ulnone");
                if (cur == 0xFFFFFFFFu || (f & FM_STRIKE) != (cur & FM_STRIKE)) SStr(&b, (f & FM_STRIKE) ? "\\strike" : "\\strike0");
                SStr(&b, " "); cur = f;
            }
            if (c == 10) { SStr(&b, "\\par\n"); ps = i + 1; }
            else if (c == 9) SStr(&b, "\\tab ");
            else if (c == '\\' || c == '{' || c == '}') { char t[3] = { '\\', (char)c, 0 }; SStr(&b, t); }
            else if (c < 128) { char t[2] = { (char)c, 0 }; SStr(&b, t); }
            else if (c < 0x10000) { int v = (int)c; if (v > 32767) v -= 65536; SFmt(&b, "\\u%d?", v); }
            else { u32 v = c - 0x10000; int hi = (int)(0xD800 + (v >> 10)) - 65536, lo = (int)(0xDC00 + (v & 0x3FF)) - 65536; SFmt(&b, "\\u%d?", hi); SFmt(&b, "\\u%d?", lo); }
        }
    }
    SStr(&b, "}\n");
    *outLen = b.n; return b.s;
}

/* ------------------------------------------------------------------ RTF: reading */
int Rtf_Is(const char *buf, size_t len) { return len >= 5 && !memcmp(buf, "{\\rtf", 5); }

typedef struct { u32 fmt; u8 par; int uc; int skip; int dest; } RState;   /* dest: 0 text, 1 skip, 2 fonttbl, 3 colortbl */
#define MAXFONT 128

static int FamFromName(const char *n, int hint)
{
    char l[64]; int i;
    for (i = 0; n[i] && i < 63; i++) l[i] = (char)tolower((unsigned char)n[i]);
    l[i] = 0;
    if (strstr(l, "courier") || strstr(l, "mono") || strstr(l, "consolas") || strstr(l, "lucida console") || strstr(l, "typewriter") || strstr(l, "terminal") || strstr(l, "fixed")) return FAM_MONO;
    if (strstr(l, "times") || strstr(l, "cambria") || strstr(l, "georgia") || strstr(l, "garamond") || strstr(l, "palatino") || strstr(l, "book") || strstr(l, "caladea") || (strstr(l, "serif") && !strstr(l, "sans")) || strstr(l, "century") || strstr(l, "minion")) return FAM_SERIF;
    if (strstr(l, "arial") || strstr(l, "calibri") || strstr(l, "helvet") || strstr(l, "verdana") || strstr(l, "tahoma") || strstr(l, "segoe") || strstr(l, "sans") || strstr(l, "carlito") || strstr(l, "open sans")) return FAM_SANS;
    return hint == 1 ? FAM_SERIF : hint == 2 ? FAM_MONO : FAM_SANS;                 /* \froman, \fmodern, otherwise sans */
}

int Rtf_Load(Doc *d, const char *buf, size_t len)
{
    RState st[64]; int sp = 0, i = 0, pastFont = 0;
    unsigned char fontFam[MAXFONT]; int defFont = 0, haveDef = 0;
    int rtfCol[260]; int nRtfCol = 0, ctR = -1, ctG = -1, ctB = -1;
    int curFont = 0, fontHint = 0; char fname[64]; int fn = 0;
    Buf b; int bulletSeen = 0, hiIdx = -1; u32 hiVal = 0;
    memset(&b, 0, sizeof b); memset(fontFam, 0, sizeof fontFam); (void)pastFont;
    st[0].fmt = FM_MAKE(12, FAM_SANS, 0, 0); st[0].par = 0; st[0].uc = 1; st[0].skip = 0; st[0].dest = 0;
    while ((size_t)i < len) {
        unsigned char ch = (unsigned char)buf[i];
        if (ch == '{') { if (sp < 63) { st[sp + 1] = st[sp]; sp++; } i++; continue; }
        if (ch == '}') {
            int wasDest = st[sp].dest;
            if (sp > 0) sp--;
            if (wasDest == 2 && haveDef && defFont < MAXFONT) st[sp].fmt = (st[sp].fmt & ~(3u << 8)) | ((u32)fontFam[defFont] << 8);
            i++; continue;
        }
        if (ch == '\r' || ch == '\n') { i++; continue; }
        if (ch == '\\') {
            int j = i + 1, neg = 0, param = 0, hasParam = 0; char w[40]; int wl = 0;
            if ((size_t)j >= len) break;
            if (!isalpha((unsigned char)buf[j])) {                       /* control symbol */
                unsigned char s = (unsigned char)buf[j];
                i = j + 1;
                if (s == '\'') {
                    unsigned v = 0; int k;
                    for (k = 0; k < 2 && (size_t)i < len && isxdigit((unsigned char)buf[i]); k++, i++) v = v * 16 + (isdigit((unsigned char)buf[i]) ? buf[i] - '0' : (tolower((unsigned char)buf[i]) - 'a' + 10));
                    if (st[sp].skip > 0) { st[sp].skip--; continue; }
                    if (st[sp].dest == 0) BAdd(&b, Win1252(v), st[sp].fmt, 0);
                } else if (s == '*') { st[sp].dest = 1; }
                else if (s == '~') { if (st[sp].dest == 0) BAdd(&b, 0xA0, st[sp].fmt, 0); }
                else if (s == '_') { if (st[sp].dest == 0) BAdd(&b, '-', st[sp].fmt, 0); }
                else if (s == '\\' || s == '{' || s == '}') {
                    if (st[sp].skip > 0) { st[sp].skip--; continue; }
                    if (st[sp].dest == 0) BAdd(&b, s, st[sp].fmt, 0);
                    else if (st[sp].dest == 2 && fn < 62) fname[fn++] = (char)s;
                }
                continue;
            }
            while ((size_t)j < len && isalpha((unsigned char)buf[j]) && wl < 38) w[wl++] = buf[j++];
            w[wl] = 0;
            if ((size_t)j < len && buf[j] == '-') { neg = 1; j++; }
            while ((size_t)j < len && isdigit((unsigned char)buf[j])) { param = param * 10 + (buf[j] - '0'); hasParam = 1; j++; }
            if (neg) param = -param;
            if ((size_t)j < len && buf[j] == ' ') j++;                   /* the delimiter space belongs to the control word */
            i = j;
            if (st[sp].skip > 0) { st[sp].skip--; if (strcmp(w, "u")) continue; }
            /* destinations that are never shown */
            if (!strcmp(w, "fonttbl")) { st[sp].dest = 2; fn = 0; continue; }
            if (!strcmp(w, "colortbl")) { st[sp].dest = 3; nRtfCol = 0; ctR = ctG = ctB = -1; continue; }
            if (!strcmp(w, "stylesheet") || !strcmp(w, "info") || !strcmp(w, "header") || !strcmp(w, "footer") || !strcmp(w, "headerl") || !strcmp(w, "headerr") || !strcmp(w, "footerl") || !strcmp(w, "footerr") ||
                !strcmp(w, "pict") || !strcmp(w, "object") || !strcmp(w, "listtable") || !strcmp(w, "listoverridetable") || !strcmp(w, "rsidtbl") || !strcmp(w, "generator") || !strcmp(w, "latentstyles") ||
                !strcmp(w, "themedata") || !strcmp(w, "datastore") || !strcmp(w, "colorschememapping") || !strcmp(w, "fldinst") || !strcmp(w, "xmlnstbl") || !strcmp(w, "mmathPr") || !strcmp(w, "pgdsctbl") || !strcmp(w, "revtbl")) { st[sp].dest = 1; continue; }
            if (!strcmp(w, "pntext") || !strcmp(w, "listtext")) { bulletSeen = 1; st[sp].dest = 1; continue; }
            if (!strcmp(w, "pnlvlblt")) { bulletSeen = 1; continue; }
            if (st[sp].dest == 2) {                                        /* inside the font table */
                if (!strcmp(w, "f")) { curFont = hasParam && param >= 0 && param < MAXFONT ? param : 0; fontHint = 0; fn = 0; }
                else if (!strcmp(w, "froman")) fontHint = 1;
                else if (!strcmp(w, "fmodern")) fontHint = 2;
                continue;
            }
            if (st[sp].dest == 3) {                                        /* colour table */
                if (!strcmp(w, "red")) ctR = param; else if (!strcmp(w, "green")) ctG = param; else if (!strcmp(w, "blue")) ctB = param;
                continue;
            }
            if (st[sp].dest != 0) continue;
            /* ---- character formatting ---- */
            if (!strcmp(w, "b")) st[sp].fmt = hasParam && param == 0 ? st[sp].fmt & ~FM_BOLD : st[sp].fmt | FM_BOLD;
            else if (!strcmp(w, "i")) st[sp].fmt = hasParam && param == 0 ? st[sp].fmt & ~FM_ITALIC : st[sp].fmt | FM_ITALIC;
            else if (!strcmp(w, "ul") || !strcmp(w, "uld") || !strcmp(w, "uldb") || !strcmp(w, "ulw")) st[sp].fmt = hasParam && param == 0 ? st[sp].fmt & ~FM_UNDER : st[sp].fmt | FM_UNDER;
            else if (!strcmp(w, "ulnone")) st[sp].fmt &= ~FM_UNDER;
            else if (!strcmp(w, "strike") || !strcmp(w, "striked")) st[sp].fmt = hasParam && param == 0 ? st[sp].fmt & ~FM_STRIKE : st[sp].fmt | FM_STRIKE;
            else if (!strcmp(w, "fs")) { int pt = (param + 1) / 2; if (pt < 6) pt = 6; if (pt > 200) pt = 200; st[sp].fmt = (st[sp].fmt & ~0xFFu) | (u32)pt; }
            else if (!strcmp(w, "f")) { int fam = (hasParam && param >= 0 && param < MAXFONT) ? fontFam[param] : 0; st[sp].fmt = (st[sp].fmt & ~(3u << 8)) | ((u32)fam << 8); }
            else if (!strcmp(w, "deff")) { defFont = param; haveDef = 1; }
            else if (!strcmp(w, "cf")) { int idx = (hasParam && param >= 0 && param < nRtfCol) ? rtfCol[param] : 0; st[sp].fmt = (st[sp].fmt & ~(0xFFu << 16)) | ((u32)idx << 16); }
            else if (!strcmp(w, "plain")) st[sp].fmt = (FM_MAKE(12, FAM_SANS, 0, 0) & ~(3u << 8)) | (st[0].fmt & (3u << 8));
            /* ---- paragraph formatting ---- */
            else if (!strcmp(w, "pard")) { st[sp].par = 0; bulletSeen = 0; }
            else if (!strcmp(w, "ql") || !strcmp(w, "qj")) st[sp].par = PP_MAKE(0, (st[sp].par & PP_BULLET) != 0, PP_IND(st[sp].par));
            else if (!strcmp(w, "qc")) st[sp].par = PP_MAKE(1, (st[sp].par & PP_BULLET) != 0, PP_IND(st[sp].par));
            else if (!strcmp(w, "qr")) st[sp].par = PP_MAKE(2, (st[sp].par & PP_BULLET) != 0, PP_IND(st[sp].par));
            else if (!strcmp(w, "li")) {
                int bul = bulletSeen || (st[sp].par & PP_BULLET) != 0, lv = (param + 360) / 720; if (bul) lv--; if (lv < 0) lv = 0; if (lv > 7) lv = 7;
                st[sp].par = PP_MAKE(PP_ALIGN(st[sp].par), bul, lv);
            }
            /* ---- text ---- */
            else if (!strcmp(w, "par") || !strcmp(w, "line") || !strcmp(w, "sect") || !strcmp(w, "page")) {
                if (!strcmp(w, "par") || !strcmp(w, "line")) {
                    u8 p = st[sp].par; if (bulletSeen) p |= PP_BULLET;
                    BAdd(&b, 10, st[sp].fmt, p);
                    if (!strcmp(w, "par")) bulletSeen = 0;
                }
            }
            else if (!strcmp(w, "tab")) BAdd(&b, 9, st[sp].fmt, 0);
            else if (!strcmp(w, "emdash")) BAdd(&b, 0x2014, st[sp].fmt, 0);
            else if (!strcmp(w, "endash")) BAdd(&b, 0x2013, st[sp].fmt, 0);
            else if (!strcmp(w, "bullet")) BAdd(&b, 0x2022, st[sp].fmt, 0);
            else if (!strcmp(w, "lquote")) BAdd(&b, 0x2018, st[sp].fmt, 0);
            else if (!strcmp(w, "rquote")) BAdd(&b, 0x2019, st[sp].fmt, 0);
            else if (!strcmp(w, "ldblquote")) BAdd(&b, 0x201C, st[sp].fmt, 0);
            else if (!strcmp(w, "rdblquote")) BAdd(&b, 0x201D, st[sp].fmt, 0);
            else if (!strcmp(w, "uc")) st[sp].uc = param;
            else if (!strcmp(w, "u")) {
                u32 cp = (u32)(param < 0 ? param + 65536 : param);
                if (cp >= 0xD800 && cp < 0xDC00) { BAdd(&b, 0xFFFD, st[sp].fmt, 0); hiIdx = b.n - 1; hiVal = cp; }
                else if (cp >= 0xDC00 && cp < 0xE000 && hiIdx >= 0 && hiIdx == b.n - 1) { b.c[hiIdx] = 0x10000 + ((hiVal - 0xD800) << 10) + (cp - 0xDC00); hiIdx = -1; }
                else BAdd(&b, cp, st[sp].fmt, 0);
                st[sp].skip = st[sp].uc;
            }
            continue;
        }
        /* plain character */
        i++;
        if (st[sp].skip > 0) { st[sp].skip--; continue; }
        if (st[sp].dest == 2) {                                              /* font names end with ; */
            if (ch == ';') {
                fname[fn] = 0;
                if (curFont >= 0 && curFont < MAXFONT) fontFam[curFont] = (unsigned char)FamFromName(fname, fontHint);
                fn = 0;
            } else if (fn < 62) fname[fn++] = (char)ch;
            continue;
        }
        if (st[sp].dest == 3) {
            if (ch == ';') {
                if (nRtfCol < 258) rtfCol[nRtfCol++] = (ctR < 0 && ctG < 0 && ctB < 0) ? 0 : Doc_Color(d, ((u32)(ctR < 0 ? 0 : ctR & 255) << 16) | ((u32)(ctG < 0 ? 0 : ctG & 255) << 8) | (u32)(ctB < 0 ? 0 : ctB & 255));
                ctR = ctG = ctB = -1;
            }
            continue;
        }
        if (st[sp].dest != 0) continue;
        BAdd(&b, Win1252(ch), st[sp].fmt, 0);
    }
    /* the last paragraph mark becomes the end mark */
    {   u32 endFmt = FM_DEFAULT; u8 endPar = 0;
        if (b.n > 0 && b.c[b.n - 1] == 10) { endFmt = b.f[b.n - 1]; endPar = b.p[b.n - 1]; b.n--; }
        else if (b.n > 0) endFmt = b.f[b.n - 1];
        if (!Doc_Splice(d, Doc_Len(d), 0, b.c, b.f, b.p, b.n)) { BFree(&b); return 1; }
        d->f[d->n - 1] = endFmt; d->p[d->n - 1] = endPar;
    }
    BFree(&b);
    return 0;
}
