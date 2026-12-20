/* bidi.c - Unicode bidirectional text (UAX #9, the part Firefox's nsBidiPresUtils/ICU apply) and Arabic joining/shaping.
   Words are resolved one at a time (layout splits text into words); layout.c then reorders the words of a line by their levels. */
#include "mer.h"
#include <stdlib.h>
#include <ctype.h>
#include <string.h>

enum { BL, BR, BAL, BEN, BAN, BN, BNSM };
static int bclass(unsigned c)
{
    if (c < 0x80) { if (c >= '0' && c <= '9') return BEN; if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z')) return BL; return BN; }
    if (c >= 0x0300 && c <= 0x036F) return BNSM;
    if (c >= 0x0590 && c <= 0x05FF) return (c >= 0x0591 && c <= 0x05BD) || c == 0x05BF || c == 0x05C1 || c == 0x05C2 || c == 0x05C4 || c == 0x05C5 || c == 0x05C7 ? BNSM : BR;
    if (c >= 0x0600 && c <= 0x06FF)
    {   if (c >= 0x0660 && c <= 0x0669) return BAN; if (c == 0x066B || c == 0x066C) return BAN; if (c >= 0x06F0 && c <= 0x06F9) return BEN;
        if ((c >= 0x064B && c <= 0x065F) || c == 0x0670 || (c >= 0x06D6 && c <= 0x06DC) || (c >= 0x06DF && c <= 0x06E4) || c == 0x06E7 || c == 0x06E8 || (c >= 0x06EA && c <= 0x06ED)) return BNSM;
        if (c == 0x060C || c == 0x061B || c == 0x061F || c == 0x066A || c == 0x06D4 || (c >= 0x0600 && c <= 0x0605)) return BN;
        return BAL; }
    if (c >= 0x0700 && c <= 0x08FF) return (c >= 0x0750 && c <= 0x077F) || (c >= 0x08A0 && c <= 0x08FF) || (c >= 0x0700 && c <= 0x074F) ? BAL : BR;
    if (c >= 0x07C0 && c <= 0x085F) return BR;
    if (c >= 0x200E && c <= 0x200F) return c == 0x200F ? BR : BL;
    if (c >= 0x2000 && c <= 0x206F) return BN;
    if (c >= 0xFB1D && c <= 0xFB4F) return BR;
    if (c >= 0xFB50 && c <= 0xFDFF) return BAL;
    if (c >= 0xFE70 && c <= 0xFEFF) return BAL;
    if (c >= 0x00A0 && c <= 0x00BF) return (c == 0xAA || c == 0xB5 || c == 0xBA) ? BL : BN;
    if (c == 0xD7 || c == 0xF7) return BN;
    if (c >= 0x2190 && c <= 0x2BFF) return BN;
    if (c >= 0x3000 && c <= 0x303F) return BN;
    if (c >= 0xFF01 && c <= 0xFF0F) return BN;
    return BL;
}
int mer_bidi_has_rtl(const char *s, int n)
{
    int i = 0; while (i < n) { unsigned char ch = (unsigned char)s[i]; if (ch < 0xD6) { i++; continue; } { unsigned c = 0; int k = ch >= 0xF0 ? 3 : ch >= 0xE0 ? 2 : 1; c = ch & (0x3F >> k); i++; while (k-- && i < n) c = (c << 6) | ((unsigned char)s[i++] & 63); { int b = bclass(c); if (b == BR || b == BAL || b == BAN) return 1; } } } return 0;
}
static int dec(const char *s, int n, unsigned *out, int max)
{
    int i = 0, k = 0; while (i < n && k < max) { unsigned char ch = (unsigned char)s[i]; unsigned c; int e; if (ch < 0x80) { c = ch; i++; } else { e = ch >= 0xF0 ? 3 : ch >= 0xE0 ? 2 : 1; c = ch & (0x3F >> e); i++; while (e-- && i < n) c = (c << 6) | ((unsigned char)s[i++] & 63); } out[k++] = c; } return k;
}
static int enc(unsigned c, char *o)
{
    if (c < 0x80) { o[0] = (char)c; return 1; } if (c < 0x800) { o[0] = (char)(0xC0 | (c >> 6)); o[1] = (char)(0x80 | (c & 63)); return 2; }
    if (c < 0x10000) { o[0] = (char)(0xE0 | (c >> 12)); o[1] = (char)(0x80 | ((c >> 6) & 63)); o[2] = (char)(0x80 | (c & 63)); return 3; }
    o[0] = (char)(0xF0 | (c >> 18)); o[1] = (char)(0x80 | ((c >> 12) & 63)); o[2] = (char)(0x80 | ((c >> 6) & 63)); o[3] = (char)(0x80 | (c & 63)); return 4;
}
/* ---- Arabic: joining type and presentation forms-B ---- */
/* forms[letter - 0x621] = { isolated, final, initial, medial } (0 = none); joining: 0 non-joining, 1 right-joining, 2 dual-joining */
static const unsigned short AF[0x4B][4] = {
 /*621*/{0xFE80,0,0,0},{0xFE81,0xFE82,0,0},{0xFE83,0xFE84,0,0},{0xFE85,0xFE86,0,0},{0xFE87,0xFE88,0,0},{0xFE89,0xFE8A,0xFE8B,0xFE8C},{0xFE8D,0xFE8E,0,0},
 /*628*/{0xFE8F,0xFE90,0xFE91,0xFE92},{0xFE93,0xFE94,0,0},{0xFE95,0xFE96,0xFE97,0xFE98},{0xFE99,0xFE9A,0xFE9B,0xFE9C},{0xFE9D,0xFE9E,0xFE9F,0xFEA0},{0xFEA1,0xFEA2,0xFEA3,0xFEA4},{0xFEA5,0xFEA6,0xFEA7,0xFEA8},
 /*62F*/{0xFEA9,0xFEAA,0,0},{0xFEAB,0xFEAC,0,0},{0xFEAD,0xFEAE,0,0},{0xFEAF,0xFEB0,0,0},{0xFEB1,0xFEB2,0xFEB3,0xFEB4},{0xFEB5,0xFEB6,0xFEB7,0xFEB8},{0xFEB9,0xFEBA,0xFEBB,0xFEBC},{0xFEBD,0xFEBE,0xFEBF,0xFEC0},
 /*637*/{0xFEC1,0xFEC2,0xFEC3,0xFEC4},{0xFEC5,0xFEC6,0xFEC7,0xFEC8},{0xFEC9,0xFECA,0xFECB,0xFECC},{0xFECD,0xFECE,0xFECF,0xFED0},
 /*63B-63F*/{0,0,0,0},{0,0,0,0},{0,0,0,0},{0,0,0,0},{0,0,0,0},
 /*640 tatweel*/{0x0640,0x0640,0x0640,0x0640},
 /*641*/{0xFED1,0xFED2,0xFED3,0xFED4},{0xFED5,0xFED6,0xFED7,0xFED8},{0xFED9,0xFEDA,0xFEDB,0xFEDC},{0xFEDD,0xFEDE,0xFEDF,0xFEE0},{0xFEE1,0xFEE2,0xFEE3,0xFEE4},{0xFEE5,0xFEE6,0xFEE7,0xFEE8},{0xFEE9,0xFEEA,0xFEEB,0xFEEC},{0xFEED,0xFEEE,0,0},{0xFEEF,0xFEF0,0,0},{0xFEF1,0xFEF2,0xFEF3,0xFEF4},
 /*64B..*/{0,0,0,0},{0,0,0,0},{0,0,0,0},{0,0,0,0},{0,0,0,0},{0,0,0,0},{0,0,0,0},{0,0,0,0},{0,0,0,0},{0,0,0,0},{0,0,0,0},{0,0,0,0},{0,0,0,0},{0,0,0,0},{0,0,0,0},{0,0,0,0},{0,0,0,0},{0,0,0,0},{0,0,0,0},{0,0,0,0},{0,0,0,0},{0,0,0,0} };
static int ajoin(unsigned c)
{
    if (c < 0x621 || c > 0x64A) return 0; { const unsigned short *f = AF[c - 0x621]; if (!f[0]) return 0; if (c == 0x640) return 2; return f[2] ? 2 : 1; }
}
static int shape_arabic(unsigned *cp, unsigned char *cl, int n)
{
    int i, o = 0; unsigned *out = (unsigned *)malloc((size_t)n * sizeof(unsigned)); unsigned char *oc = (unsigned char *)malloc((size_t)n); int *jn;
    if (!out || !oc) { free(out); free(oc); return n; }
    jn = (int *)malloc((size_t)n * sizeof(int)); if (!jn) { free(out); free(oc); return n; }
    for (i = 0; i < n; i++) jn[i] = ajoin(cp[i]);
    for (i = 0; i < n; i++)
    {
        unsigned c = cp[i]; int pj = 0, nj = 0, k;
        if (c >= 0x64B && c <= 0x65F) continue;                          /* harakat: dropped (no mark positioning yet) */
        if (c == 0x670) continue;
        if (ajoin(c) == 0) { out[o] = c; oc[o++] = cl[i]; continue; }
        for (k = i - 1; k >= 0; k--) { if (cp[k] >= 0x64B && cp[k] <= 0x65F) continue; pj = jn[k] == 2; break; }      /* previous letter joins forward only if dual-joining */
        for (k = i + 1; k < n; k++) { if (cp[k] >= 0x64B && cp[k] <= 0x65F) continue; nj = jn[k] != 0; break; }
        if (c == 0x644)                                                   /* lam + alef ligatures */
        {   int m = i + 1; while (m < n && cp[m] >= 0x64B && cp[m] <= 0x65F) m++;
            if (m < n && (cp[m] == 0x627 || cp[m] == 0x622 || cp[m] == 0x623 || cp[m] == 0x625))
            {   unsigned iso = cp[m] == 0x622 ? 0xFEF5 : cp[m] == 0x623 ? 0xFEF7 : cp[m] == 0x625 ? 0xFEF9 : 0xFEFB;
                out[o] = pj ? iso + 1 : iso; oc[o++] = BAL; i = m; continue; } }
        { const unsigned short *f = AF[c - 0x621]; unsigned g = f[0];
          if (pj && nj && f[3]) g = f[3]; else if (pj && f[1]) g = f[1]; else if (nj && f[2]) g = f[2];
          out[o] = g; oc[o++] = BAL; }
    }
    memcpy(cp, out, (size_t)o * sizeof(unsigned)); memcpy(cl, oc, (size_t)o); free(out); free(oc); free(jn); return o;
}
static unsigned mirror(unsigned c)
{
    switch (c) { case '(': return ')'; case ')': return '('; case '[': return ']'; case ']': return '['; case '{': return '}'; case '}': return '{'; case '<': return '>'; case '>': return '<'; case 0xAB: return 0xBB; case 0xBB: return 0xAB; default: return c; }
}
/* resolve one word; returns a visual-order copy, or NULL when the word is already fine as it is */
char *mer_bidi_word(Arena *a, const char *s, int n, int base_rtl, int *outn)
{
    unsigned cps[256]; unsigned char cl[256], lv[256]; int cnt, i, e = base_rtl ? 1 : 0, has = 0, hasar = 0, maxl = 0, minodd = 99;
    if (n <= 0 || n > 600) return NULL;
    cnt = dec(s, n, cps, 256); if (cnt >= 256) return NULL;
    for (i = 0; i < cnt; i++) { cl[i] = (unsigned char)bclass(cps[i]); if (cl[i] == BR || cl[i] == BAL || cl[i] == BAN) has = 1; if (cl[i] == BAL) hasar = 1; }
    if (!has) return NULL;
    if (hasar) cnt = shape_arabic(cps, cl, cnt);
    /* NSM takes the class of the character before it */
    for (i = 0; i < cnt; i++) if (cl[i] == BNSM) cl[i] = i ? cl[i - 1] : BN;
    {   int ls = e ? BR : BL, k;                                         /* last strong; sos = embedding direction */
        unsigned char dir[256];
        for (i = 0; i < cnt; i++) { if (cl[i] == BL || cl[i] == BR || cl[i] == BAL) ls = cl[i]; else if (cl[i] == BEN && ls == BAL) cl[i] = BAN; }
        ls = e ? BR : BL;
        for (i = 0; i < cnt; i++)
        {   if (cl[i] == BL) { dir[i] = 0; ls = BL; } else if (cl[i] == BR || cl[i] == BAL) { dir[i] = 1; ls = BR; }
            else if (cl[i] == BEN) dir[i] = ls == BL ? 0 : 1; else if (cl[i] == BAN) dir[i] = 1; else dir[i] = 2; }
        for (i = 0; i < cnt; i++) if (dir[i] == 2)
        {   int a0 = i, b0, ld, rd; while (i < cnt && dir[i] == 2) i++; b0 = i;
            ld = a0 ? dir[a0 - 1] : e; rd = b0 < cnt ? dir[b0] : e;
            for (k = a0; k < b0; k++) dir[k] = (unsigned char)(ld == rd ? ld : e); i--; }
        for (i = 0; i < cnt; i++)
        {   int lvv; if (cl[i] == BEN) lvv = dir[i] ? 2 : (e ? 2 : 0); else if (cl[i] == BAN) lvv = 2; else if (dir[i]) lvv = 1; else lvv = e ? 2 : 0;
            if (e == 0 && cl[i] == BEN && dir[i]) lvv = 2;
            lv[i] = (unsigned char)lvv; if (lvv > maxl) maxl = lvv; if ((lvv & 1) && lvv < minodd) minodd = lvv; }
    }
    if (minodd == 99 && !hasar) return NULL;
    { int L; for (L = maxl; L >= minodd && L > 0; L--) { int p = 0; while (p < cnt) { if (lv[p] >= L) { int q = p; while (q < cnt && lv[q] >= L) q++; { int x = p, y = q - 1; while (x < y) { unsigned t = cps[x]; unsigned char tl = lv[x]; unsigned char tc = cl[x]; cps[x] = cps[y]; cps[y] = t; lv[x] = lv[y]; lv[y] = tl; cl[x] = cl[y]; cl[y] = tc; x++; y--; } } p = q; } else p++; } } }
    {   char *o = (char *)arena_alloc(a, (size_t)cnt * 4 + 1); int k = 0;
        for (i = 0; i < cnt; i++) { unsigned c = cps[i]; if ((lv[i] & 1)) c = mirror(c); k += enc(c, o + k); }
        o[k] = 0; *outn = k; return o; }
}
/* the direction an atom (word) contributes to the line: 0 left-to-right, 1 right-to-left, 2 numeric, 3 neutral */
int mer_bidi_atom(const char *s, int n)
{
    unsigned cps[64]; int cnt = dec(s, n > 100 ? 100 : n, cps, 64), i, num = 0, neu = 1;
    for (i = 0; i < cnt; i++) { int b = bclass(cps[i]); if (b == BL) return 0; if (b == BR || b == BAL) return 1; if (b == BEN || b == BAN) num = 1; if (b != BN && b != BEN && b != BAN) neu = 0; }
    return num ? 2 : 3; (void)neu;
}

/* ---- Unicode case mapping for text-transform (Latin-1, Latin Extended-A, Greek, Cyrillic - nsCaseTransformTextRunFactory) ---- */
static unsigned cp_upper(unsigned c)
{
    if (c < 0x80) return (c >= 'a' && c <= 'z') ? c - 32 : c;
    if (c >= 0xE0 && c <= 0xFE && c != 0xF7) return c - 32;
    if (c == 0xFF) return 0x178; if (c == 0xB5) return 0x39C;
    if (c >= 0x100 && c <= 0x17F)
    {   if ((c >= 0x139 && c <= 0x148) || (c >= 0x179 && c <= 0x17E)) return (c & 1) ? c : c - 1;
        if (c == 0x131) return 'I'; if (c == 0x17F) return 'S'; if (c == 0x138 || c == 0x149) return c;
        if (c < 0x139 || (c > 0x148 && c < 0x179)) return (c & 1) ? c - 1 : c;
        return c; }
    if (c >= 0x3B1 && c <= 0x3C9) return c == 0x3C2 ? 0x3A3 : c - 32;
    if (c == 0x3AC) return 0x386; if (c >= 0x3AD && c <= 0x3AF) return c - 37; if (c == 0x3CC) return 0x38C; if (c == 0x3CD || c == 0x3CE) return c - 63; if (c == 0x3CA || c == 0x3CB) return c - 32;
    if (c >= 0x430 && c <= 0x44F) return c - 32;
    if (c >= 0x450 && c <= 0x45F) return c - 80;
    if ((c >= 0x460 && c <= 0x481) || (c >= 0x48A && c <= 0x4BF) || (c >= 0x4D0 && c <= 0x52F)) return (c & 1) ? c - 1 : c;
    if (c >= 0x4C1 && c <= 0x4CE) return (c & 1) ? c : c - 1; if (c == 0x4CF) return 0x4C0;
    if (c >= 0x561 && c <= 0x586) return c - 48;                       /* Armenian */
    if (c >= 0x1E00 && c <= 0x1EFF && !(c >= 0x1E96 && c <= 0x1E9F)) return (c & 1) ? c - 1 : c;
    return c;
}
static unsigned cp_lower(unsigned c)
{
    if (c < 0x80) return (c >= 'A' && c <= 'Z') ? c + 32 : c;
    if (c >= 0xC0 && c <= 0xDE && c != 0xD7) return c + 32;
    if (c == 0x178) return 0xFF;
    if (c >= 0x100 && c <= 0x17F)
    {   if ((c >= 0x139 && c <= 0x148) || (c >= 0x179 && c <= 0x17E)) return (c & 1) ? c + 1 : c;
        if (c == 0x130) return 'i'; if (c == 0x138 || c == 0x149 || c == 0x131 || c == 0x17F) return c;
        if (c < 0x139 || (c > 0x148 && c < 0x179)) return (c & 1) ? c : c + 1;
        return c; }
    if (c >= 0x391 && c <= 0x3A9 && c != 0x3A2) return c + 32;
    if (c == 0x386) return 0x3AC; if (c >= 0x388 && c <= 0x38A) return c + 37; if (c == 0x38C) return 0x3CC; if (c == 0x38E || c == 0x38F) return c + 63; if (c == 0x3AA || c == 0x3AB) return c + 32;
    if (c >= 0x410 && c <= 0x42F) return c + 32;
    if (c >= 0x400 && c <= 0x40F) return c + 80;
    if ((c >= 0x460 && c <= 0x481) || (c >= 0x48A && c <= 0x4BF) || (c >= 0x4D0 && c <= 0x52F)) return (c & 1) ? c : c + 1;
    if (c >= 0x4C1 && c <= 0x4CE) return (c & 1) ? c + 1 : c; if (c == 0x4C0) return 0x4CF;
    if (c >= 0x531 && c <= 0x556) return c + 48;
    if (c >= 0x1E00 && c <= 0x1EFF && !(c >= 0x1E96 && c <= 0x1E9F)) return (c & 1) ? c : c + 1;
    return c;
}
/* mode 1 upper, 2 lower, 3 capitalize (first letter of the word) */
char *mer_case_word(Arena *a, const char *s, int n, int mode, int *outn)
{
    char *o = (char *)arena_alloc(a, (size_t)n * 2 + 8); int i = 0, k = 0, first = 1;
    while (i < n)
    {
        unsigned char ch = (unsigned char)s[i]; unsigned c; int e;
        if (ch < 0x80) { c = ch; i++; } else { e = ch >= 0xF0 ? 3 : ch >= 0xE0 ? 2 : 1; c = ch & (0x3F >> e); i++; while (e-- && i < n) c = (c << 6) | ((unsigned char)s[i++] & 63); }
        if (mode == 1 && c == 0xDF) { o[k++] = 'S'; o[k++] = 'S'; continue; }
        if (mode == 1 || (mode == 3 && first)) c = cp_upper(c); else if (mode == 2) c = cp_lower(c);
        if (mode == 3 && (c < 0x80 ? isalnum((int)c) : 1)) first = 0;
        k += enc(c, o + k);
    }
    o[k] = 0; *outn = k; return o;
}

/* ---- line-break opportunities inside CJK text (UAX #14 classes ID / CL / OP, as Firefox's nsLineBreaker applies them) ---- */
static int cjk_wide(unsigned c) { return (c >= 0x2E80 && c <= 0x9FFF) || (c >= 0xAC00 && c <= 0xD7AF) || (c >= 0xF900 && c <= 0xFAFF) || (c >= 0xFF00 && c <= 0xFFEF) || (c >= 0x20000 && c <= 0x3FFFF); }
static int cjk_close(unsigned c) { switch (c) { case 0x3001: case 0x3002: case 0xFF0C: case 0xFF0E: case 0xFF1A: case 0xFF1B: case 0xFF01: case 0xFF1F: case 0xFF09: case 0xFF3D: case 0xFF5D: case 0x300D: case 0x300F: case 0x3011: case 0x3009: case 0x300B: case 0x3015: case 0x30FC: case 0x3005: case 0x309D: case 0x309E: return 1; default: return 0; } }
static int cjk_open(unsigned c) { switch (c) { case 0x300C: case 0x300E: case 0x3010: case 0x3008: case 0x300A: case 0x3014: case 0xFF08: case 0xFF3B: case 0xFF5B: return 1; default: return 0; } }
static unsigned nextcp(const char *s, int n, int *i)
{
    unsigned char ch = (unsigned char)s[*i]; unsigned c; int e; if (ch < 0x80) { (*i)++; return ch; }
    e = ch >= 0xF0 ? 3 : ch >= 0xE0 ? 2 : 1; c = ch & (0x3F >> e); (*i)++; while (e-- && *i < n) c = (c << 6) | ((unsigned char)s[(*i)++] & 63); return c;
}
int mer_cjk_has(const char *s, int n)
{
    int i = 0; while (i < n) { if ((unsigned char)s[i] < 0xE2) { i++; continue; } if (cjk_wide(nextcp(s, n, &i))) return 1; } return 0;
}
/* length in bytes of the unbreakable unit that starts at s */
int mer_cjk_unit(const char *s, int n)
{
    int i = 0; unsigned c = nextcp(s, n, &i);
    if (!cjk_wide(c)) { while (i < n) { int j = i; unsigned d = nextcp(s, n, &j); if (cjk_wide(d)) break; i = j; } return i; }
    if (cjk_open(c) && i < n) nextcp(s, n, &i);
    while (i < n) { int j = i; unsigned d = nextcp(s, n, &j); if (!cjk_close(d)) break; i = j; }
    return i;
}
