#include <math.h>
/* CSS: parser, selector matching (tag/#id/.class/[attr]/descendant/child/adjacent/first-child, groups), cascade with specificity + !important, inheritance. */
#include "mer.h"
static int imgset_str(const char *v, Style *s)
{
    const char *is = strstr(v, "image-set("), *qq; char qc; const char *e;
    if (!is || !(qq = strpbrk(is, "\"'"))) return 0;
    qc = *qq; e = strchr(qq + 1, qc); if (!e || e <= qq + 1 || e - (qq + 1) >= 1900) return 0;
    s->bgurl = qq + 1; s->bgulen = (unsigned short)(e - (qq + 1)); return 1;
}
#include <string.h>
#include <ctype.h>
#include <strings.h>
#include <stdlib.h>
#include <stdio.h>

typedef struct Simple { const char *tag, *id; const char *cls[6]; int ncls; const char *aname, *aval; u8 aop; u8 firstchild, lastchild, never; u8 pc, submode, nth, onlychild, firsttype, lasttype, empty; int nsub; struct Simple *sub[24]; int subn[24]; int na, nb; char subc[24]; u8 aci; char comb; /* combinator to the PREVIOUS simple: ' ' '>' '+' or 0 for the first */ } Simple;
typedef struct Decl { const char *name, *value; u8 imp; } Decl;
typedef struct Rule { Simple *sel; int nsel; int spec; int order; Decl *decls; int ndecls; unsigned seen; int ua; int layer; const char *cq; } Rule;
static int g_in_ua;
#define HSIZE 4096
typedef struct Sheet { Rule *rules; int n, cap; int order; int *head, *nxt; unsigned stamp; int haspseudo; } Sheet;
static int g_sawpseudo; static Arena *g_darena, *g_ca;   /* head[]: rule buckets by id / class / tag of the last simple selector (HSIZE = universal) */
static unsigned hstr(unsigned kind, const char *s, size_t n) { unsigned h = 5381 + kind * 7919; size_t i; for (i = 0; i < n; i++) h = h * 33 + (unsigned char)s[i]; return h & (HSIZE - 1); }
static void build_index(Sheet *sh)
{
    int i; free(sh->head); free(sh->nxt);
    sh->head = (int *)malloc((HSIZE + 1) * sizeof(int)); sh->nxt = (int *)malloc((size_t)(sh->n + 1) * sizeof(int));
    for (i = 0; i <= HSIZE; i++) sh->head[i] = -1;
    for (i = 0; i < sh->n; i++)
    {
        const Rule *r = &sh->rules[i]; const Simple *l = &r->sel[r->nsel - 1]; unsigned slot;
        if (l->id) slot = hstr(1, l->id, strlen(l->id));
        else if (l->ncls > 0) slot = hstr(2, l->cls[0], strlen(l->cls[0]));
        else if (l->tag) slot = hstr(3, l->tag, strlen(l->tag));
        else slot = HSIZE;
        sh->nxt[i] = sh->head[slot]; sh->head[slot] = i;
    }
}

static int g_vw = 1024, g_vh = 600, g_usedvh = 0;
int css_noscript_visible = 0;

static const char *skipws(const char *p) { while (*p && isspace((unsigned char)*p)) p++; return p; }
static int ieq(const char *a, const char *b) { return strcasecmp(a, b) == 0; }

/* ------------------------------------------------------------------ values */
static const struct { const char *n; u32 c; } NAMED[] = {
    {"aliceblue", 0xFFF0F8FF}, {"antiquewhite", 0xFFFAEBD7}, {"aqua", 0xFF00FFFF}, {"aquamarine", 0xFF7FFFD4},
    {"azure", 0xFFF0FFFF}, {"beige", 0xFFF5F5DC}, {"bisque", 0xFFFFE4C4}, {"black", 0xFF000000},
    {"blanchedalmond", 0xFFFFEBCD}, {"blue", 0xFF0000FF}, {"blueviolet", 0xFF8A2BE2}, {"brown", 0xFFA52A2A},
    {"burlywood", 0xFFDEB887}, {"cadetblue", 0xFF5F9EA0}, {"chartreuse", 0xFF7FFF00}, {"chocolate", 0xFFD2691E},
    {"coral", 0xFFFF7F50}, {"cornflowerblue", 0xFF6495ED}, {"cornsilk", 0xFFFFF8DC}, {"crimson", 0xFFDC143C},
    {"cyan", 0xFF00FFFF}, {"darkblue", 0xFF00008B}, {"darkcyan", 0xFF008B8B}, {"darkgoldenrod", 0xFFB8860B},
    {"darkgray", 0xFFA9A9A9}, {"darkgreen", 0xFF006400}, {"darkgrey", 0xFFA9A9A9}, {"darkkhaki", 0xFFBDB76B},
    {"darkmagenta", 0xFF8B008B}, {"darkolivegreen", 0xFF556B2F}, {"darkorange", 0xFFFF8C00}, {"darkorchid", 0xFF9932CC},
    {"darkred", 0xFF8B0000}, {"darksalmon", 0xFFE9967A}, {"darkseagreen", 0xFF8FBC8F}, {"darkslateblue", 0xFF483D8B},
    {"darkslategray", 0xFF2F4F4F}, {"darkslategrey", 0xFF2F4F4F}, {"darkturquoise", 0xFF00CED1}, {"darkviolet", 0xFF9400D3},
    {"deeppink", 0xFFFF1493}, {"deepskyblue", 0xFF00BFFF}, {"dimgray", 0xFF696969}, {"dimgrey", 0xFF696969},
    {"dodgerblue", 0xFF1E90FF}, {"firebrick", 0xFFB22222}, {"floralwhite", 0xFFFFFAF0}, {"forestgreen", 0xFF228B22},
    {"fuchsia", 0xFFFF00FF}, {"gainsboro", 0xFFDCDCDC}, {"ghostwhite", 0xFFF8F8FF}, {"gold", 0xFFFFD700},
    {"goldenrod", 0xFFDAA520}, {"gray", 0xFF808080}, {"green", 0xFF008000}, {"greenyellow", 0xFFADFF2F},
    {"grey", 0xFF808080}, {"honeydew", 0xFFF0FFF0}, {"hotpink", 0xFFFF69B4}, {"indianred", 0xFFCD5C5C},
    {"indigo", 0xFF4B0082}, {"ivory", 0xFFFFFFF0}, {"khaki", 0xFFF0E68C}, {"lavender", 0xFFE6E6FA},
    {"lavenderblush", 0xFFFFF0F5}, {"lawngreen", 0xFF7CFC00}, {"lemonchiffon", 0xFFFFFACD}, {"lightblue", 0xFFADD8E6},
    {"lightcoral", 0xFFF08080}, {"lightcyan", 0xFFE0FFFF}, {"lightgoldenrodyellow", 0xFFFAFAD2}, {"lightgray", 0xFFD3D3D3},
    {"lightgreen", 0xFF90EE90}, {"lightgrey", 0xFFD3D3D3}, {"lightpink", 0xFFFFB6C1}, {"lightsalmon", 0xFFFFA07A},
    {"lightseagreen", 0xFF20B2AA}, {"lightskyblue", 0xFF87CEFA}, {"lightslategray", 0xFF778899}, {"lightslategrey", 0xFF778899},
    {"lightsteelblue", 0xFFB0C4DE}, {"lightyellow", 0xFFFFFFE0}, {"lime", 0xFF00FF00}, {"limegreen", 0xFF32CD32},
    {"linen", 0xFFFAF0E6}, {"magenta", 0xFFFF00FF}, {"maroon", 0xFF800000}, {"mediumaquamarine", 0xFF66CDAA},
    {"mediumblue", 0xFF0000CD}, {"mediumorchid", 0xFFBA55D3}, {"mediumpurple", 0xFF9370DB}, {"mediumseagreen", 0xFF3CB371},
    {"mediumslateblue", 0xFF7B68EE}, {"mediumspringgreen", 0xFF00FA9A}, {"mediumturquoise", 0xFF48D1CC}, {"mediumvioletred", 0xFFC71585},
    {"midnightblue", 0xFF191970}, {"mintcream", 0xFFF5FFFA}, {"mistyrose", 0xFFFFE4E1}, {"moccasin", 0xFFFFE4B5},
    {"navajowhite", 0xFFFFDEAD}, {"navy", 0xFF000080}, {"oldlace", 0xFFFDF5E6}, {"olive", 0xFF808000},
    {"olivedrab", 0xFF6B8E23}, {"orange", 0xFFFFA500}, {"orangered", 0xFFFF4500}, {"orchid", 0xFFDA70D6},
    {"palegoldenrod", 0xFFEEE8AA}, {"palegreen", 0xFF98FB98}, {"paleturquoise", 0xFFAFEEEE}, {"palevioletred", 0xFFDB7093},
    {"papayawhip", 0xFFFFEFD5}, {"peachpuff", 0xFFFFDAB9}, {"peru", 0xFFCD853F}, {"pink", 0xFFFFC0CB},
    {"plum", 0xFFDDA0DD}, {"powderblue", 0xFFB0E0E6}, {"purple", 0xFF800080}, {"rebeccapurple", 0xFF663399},
    {"red", 0xFFFF0000}, {"rosybrown", 0xFFBC8F8F}, {"royalblue", 0xFF4169E1}, {"saddlebrown", 0xFF8B4513},
    {"salmon", 0xFFFA8072}, {"sandybrown", 0xFFF4A460}, {"seagreen", 0xFF2E8B57}, {"seashell", 0xFFFFF5EE},
    {"sienna", 0xFFA0522D}, {"silver", 0xFFC0C0C0}, {"skyblue", 0xFF87CEEB}, {"slateblue", 0xFF6A5ACD},
    {"slategray", 0xFF708090}, {"slategrey", 0xFF708090}, {"snow", 0xFFFFFAFA}, {"springgreen", 0xFF00FF7F},
    {"steelblue", 0xFF4682B4}, {"tan", 0xFFD2B48C}, {"teal", 0xFF008080}, {"thistle", 0xFFD8BFD8},
    {"tomato", 0xFFFF6347}, {"transparent", 0x00000000}, {"turquoise", 0xFF40E0D0}, {"violet", 0xFFEE82EE},
    {"wheat", 0xFFF5DEB3}, {"white", 0xFFFFFFFF}, {"whitesmoke", 0xFFF5F5F5}, {"yellow", 0xFFFFFF00},
    {"yellowgreen", 0xFF9ACD32},
    {NULL, 0} };

static int parse_color(const char *v, u32 *out);
int css_parse_color(const char *v, u32 *out) { return parse_color(v, out); }
static Arena *g_ga;      /* arena of the style being computed (gradient text copies live as long as the style) */
static const char *find_gradient(const char *v)
{
    const char *best = NULL, *p = v; static const char *K[] = { "repeating-linear-gradient(", "repeating-radial-gradient(", "repeating-conic-gradient(", "linear-gradient(", "radial-gradient(", "conic-gradient(", 0 }; int i;
    for (i = 0; K[i]; i++) { const char *q = p; while ((q = strcasestr(q, K[i]))) { if ((q == v || !(isalnum((unsigned char)q[-1]) || q[-1] == '-')) && (!best || q < best)) { best = q; break; } q++; } }
    return best;
}

/* CSS Color 4 functions (hsl, hwb, lab, lch, oklab, oklch, color-mix, light-dark, color(srgb ...)), as Firefox's StyleColor resolves them */
static float c4_srgb_enc(float l) { if (l <= 0) return 0; if (l >= 1) return 1; return l <= 0.0031308f ? 12.92f * l : 1.055f * powf(l, 1.0f / 2.4f) - 0.055f; }
static float c4_srgb_dec(float v) { return v <= 0.04045f ? v / 12.92f : powf((v + 0.055f) / 1.055f, 2.4f); }
static u32 c4_pack(float r, float g, float b, float a)
{
    r = r < 0 ? 0 : r > 1 ? 1 : r; g = g < 0 ? 0 : g > 1 ? 1 : g; b = b < 0 ? 0 : b > 1 ? 1 : b; a = a < 0 ? 0 : a > 1 ? 1 : a;
    return ((u32)(a * 255 + 0.5f) << 24) | ((u32)(r * 255 + 0.5f) << 16) | ((u32)(g * 255 + 0.5f) << 8) | (u32)(b * 255 + 0.5f);
}
static void c4_hsl(float h, float s, float l, float *r, float *g, float *b)
{
    float cc, x, m; h = fmodf(h, 360.0f); if (h < 0) h += 360.0f; if (s < 0) s = 0; if (s > 1) s = 1; if (l < 0) l = 0; if (l > 1) l = 1;
    cc = (1 - fabsf(2 * l - 1)) * s; x = cc * (1 - fabsf(fmodf(h / 60.0f, 2.0f) - 1)); m = l - cc / 2;
    if (h < 60) { *r = cc; *g = x; *b = 0; } else if (h < 120) { *r = x; *g = cc; *b = 0; } else if (h < 180) { *r = 0; *g = cc; *b = x; }
    else if (h < 240) { *r = 0; *g = x; *b = cc; } else if (h < 300) { *r = x; *g = 0; *b = cc; } else { *r = cc; *g = 0; *b = x; }
    *r += m; *g += m; *b += m;
}
static void c4_oklab(float L, float a, float b, float *r, float *g, float *bl)
{
    float l_ = L + 0.3963377774f * a + 0.2158037573f * b, m_ = L - 0.1055613458f * a - 0.0638541728f * b, s_ = L - 0.0894841775f * a - 1.2914855480f * b;
    float l = l_ * l_ * l_, m = m_ * m_ * m_, s = s_ * s_ * s_;
    *r = c4_srgb_enc(4.0767416621f * l - 3.3077115913f * m + 0.2309699292f * s);
    *g = c4_srgb_enc(-1.2684380046f * l + 2.6097574011f * m - 0.3413193965f * s);
    *bl = c4_srgb_enc(-0.0041960863f * l - 0.7034186147f * m + 1.7076147010f * s);
}
static void c4_lab(float L, float a, float b, float *r, float *g, float *bl)
{
    float fy = (L + 16) / 116, fx = fy + a / 500, fz = fy - b / 200, x, y, z, lr, lg, lb; const float e = 216.0f / 24389.0f, k = 24389.0f / 27.0f;
    x = (fx * fx * fx > e ? fx * fx * fx : (116 * fx - 16) / k) * 0.3457f / 0.3585f; y = L > 8 ? fy * fy * fy : L / k; z = (fz * fz * fz > e ? fz * fz * fz : (116 * fz - 16) / k) * (1 - 0.3457f - 0.3585f) / 0.3585f;
    { float x2 = 0.9554734527f * x - 0.0230985368f * y + 0.0632593086f * z, y2 = -0.0283697069f * x + 1.0099954580f * y + 0.0210413989f * z, z2 = 0.0123140016f * x - 0.0205076964f * y + 1.3303659366f * z;   /* D50 -> D65 */
      lr = 3.2409699419f * x2 - 1.5373831776f * y2 - 0.4986107603f * z2; lg = -0.9692436363f * x2 + 1.8759675015f * y2 + 0.0415550574f * z2; lb = 0.0556300797f * x2 - 0.2039769589f * y2 + 1.0569715142f * z2; }
    *r = c4_srgb_enc(lr); *g = c4_srgb_enc(lg); *bl = c4_srgb_enc(lb);
}
/* split a function's argument text at top-level separators into numbers (percent flagged); returns the count */
static int c4_nums(const char *p, float *v, int *pc, int max, int *slash)
{
    int n = 0; *slash = -1;
    while (*p && *p != ')' && n < max)
    {   char *e; p = skipws(p); if (*p == '/') { *slash = n; p++; continue; } if (*p == ',') { p++; continue; }
        if (!strncasecmp(p, "none", 4)) { v[n] = 0; pc[n++] = 0; p += 4; continue; }
        v[n] = (float)strtod(p, &e); if (e == p) break; p = e; pc[n] = 0;
        if (*p == '%') { pc[n] = 1; p++; } else if (!strncasecmp(p, "deg", 3)) p += 3; else if (!strncasecmp(p, "turn", 4)) { v[n] *= 360; p += 4; } else if (!strncasecmp(p, "rad", 3)) { v[n] *= 57.29578f; p += 3; } else if (!strncasecmp(p, "grad", 4)) { v[n] *= 0.9f; p += 4; }
        n++;
    }
    return n;
}
static int c4_color(const char *v, u32 *out)
{
    float n[6], r, g, b, a = 1; int pc[6], cnt, sl;
    if (!strncasecmp(v, "hsl", 3) || !strncasecmp(v, "hwb", 3))
    {   const char *p = strchr(v, '('); int hwb = !strncasecmp(v, "hwb", 3); if (!p) return 0;
        cnt = c4_nums(p + 1, n, pc, 4, &sl); if (cnt < 3) return 0; if (cnt > 3) a = pc[3] ? n[3] / 100.0f : n[3];
        if (hwb) { float w = n[1] / 100.0f, bk = n[2] / 100.0f, rr, gg, bb; if (w + bk >= 1) { rr = gg = bb = w / (w + bk); } else { c4_hsl(n[0], 1, 0.5f, &rr, &gg, &bb); rr = rr * (1 - w - bk) + w; gg = gg * (1 - w - bk) + w; bb = bb * (1 - w - bk) + w; } r = rr; g = gg; b = bb; }
        else c4_hsl(n[0], n[1] / 100.0f, n[2] / 100.0f, &r, &g, &b);
        *out = c4_pack(r, g, b, a); return 1;
    }
    if (!strncasecmp(v, "oklab(", 6) || !strncasecmp(v, "oklch(", 6) || !strncasecmp(v, "lab(", 4) || !strncasecmp(v, "lch(", 4))
    {   int ok = v[0] == 'o' || v[0] == 'O', lch = !strncasecmp(v + (ok ? 2 : 0), "lch", 3); const char *p = strchr(v, '('); float L, A, B;
        cnt = c4_nums(p + 1, n, pc, 4, &sl); if (cnt < 3) return 0; if (cnt > 3) a = pc[3] ? n[3] / 100.0f : n[3];
        L = ok ? (pc[0] ? n[0] / 100.0f : n[0]) : n[0];
        if (lch) { float ch = n[1] * (pc[1] ? (ok ? 0.4f : 1.5f) / 100.0f : 1), hr = n[2] * 0.01745329f; A = ch * cosf(hr); B = ch * sinf(hr); }
        else { A = n[1] * (pc[1] ? (ok ? 0.4f : 1.25f) / 100.0f : 1); B = n[2] * (pc[2] ? (ok ? 0.4f : 1.25f) / 100.0f : 1); }
        if (ok) c4_oklab(L, A, B, &r, &g, &b); else c4_lab(L, A, B, &r, &g, &b);
        *out = c4_pack(r, g, b, a); return 1;
    }
    if (!strncasecmp(v, "color(", 6))
    {   const char *p = skipws(v + 6); float f[4]; int q[4], c2, s2; int lin = 0, isp3 = 0;
        if (!strncasecmp(p, "srgb-linear", 11)) { lin = 1; p += 11; } else if (!strncasecmp(p, "srgb", 4)) p += 4; else if (!strncasecmp(p, "display-p3", 10)) { isp3 = 1; p += 10; } else return 0;
        c2 = c4_nums(p, f, q, 4, &s2); if (c2 < 3) return 0; if (c2 > 3) a = q[3] ? f[3] / 100.0f : f[3];
        r = q[0] ? f[0] / 100.0f : f[0]; g = q[1] ? f[1] / 100.0f : f[1]; b = q[2] ? f[2] / 100.0f : f[2];
        if (lin) { r = c4_srgb_enc(r); g = c4_srgb_enc(g); b = c4_srgb_enc(b); }
        (void)isp3; *out = c4_pack(r, g, b, a); return 1;
    }
    if (!strncasecmp(v, "light-dark(", 11) || !strncasecmp(v, "color-mix(", 10))
    {   const char *p = strchr(v, '(') + 1; int depth = 0; char a1[96], a2[96], a3[96]; size_t i = 0, L; const char *st = p; char *parts[3] = { a1, a2, a3 }; int np = 0;
        for (;; p++)
        {   if (*p == '(') depth++; else if ((*p == ',' && depth == 0) || (*p == ')' && depth == 0) || !*p)
            {   L = (size_t)(p - st); if (L > 95) L = 95; if (np < 3) { memcpy(parts[np], st, L); parts[np][L] = 0; np++; } st = p + 1; (void)i; if (*p != ',') break; }
            else if (*p == ')') depth--; }
        if (v[0] == 'l' || v[0] == 'L') { return np >= 1 && parse_color(a1, out); }      /* light-dark(): this engine renders the light scheme */
        if (np == 3)
        {   u32 c1, c2; float p1 = -1, p2 = -1, w1, w2; char *e; const char *t;
            if (!parse_color(skipws(a2), &c1)) { return 0; } if (!parse_color(skipws(a3), &c2)) return 0;
            t = strrchr(a2, ' '); if (t && strchr(t, '%')) p1 = (float)strtod(t, &e); t = strrchr(a3, ' '); if (t && strchr(t, '%')) p2 = (float)strtod(t, &e);
            if (p1 < 0 && p2 < 0) { p1 = p2 = 50; } else if (p1 < 0) p1 = 100 - p2; else if (p2 < 0) p2 = 100 - p1;
            { float sum = p1 + p2, al; if (sum <= 0) return 0; w1 = p1 / sum; w2 = p2 / sum; al = sum < 100 ? sum / 100.0f : 1;
              { float a_1 = ((c1 >> 24) & 255) / 255.0f, a_2 = ((c2 >> 24) & 255) / 255.0f, ra = a_1 * w1 + a_2 * w2, ch[3]; int k;
                for (k = 0; k < 3; k++) { int sh = 16 - 8 * k; float x1 = ((c1 >> sh) & 255) / 255.0f * a_1, x2 = ((c2 >> sh) & 255) / 255.0f * a_2; ch[k] = ra > 0 ? (x1 * w1 + x2 * w2) / ra : 0; }
                *out = c4_pack(ch[0], ch[1], ch[2], ra * al); return 1; } }
        }
        return 0;
    }
    return 0;
}
static int parse_color(const char *v, u32 *out)
{
    int i; v = skipws(v);
    if (*v == '#')
    {
        unsigned long x; char *e; int L; v++; x = strtoul(v, &e, 16); L = (int)(e - v);
        if (L == 3) { u32 r = (x >> 8) & 15, g = (x >> 4) & 15, b = x & 15; *out = 0xFF000000 | (r * 17) << 16 | (g * 17) << 8 | (b * 17); return 1; }
        if (L == 4) { u32 r = (x >> 12) & 15, g = (x >> 8) & 15, b = (x >> 4) & 15, a = x & 15; *out = (a * 17) << 24 | (r * 17) << 16 | (g * 17) << 8 | (b * 17); return 1; }
        if (L == 6) { *out = 0xFF000000 | (u32)x; return 1; }
        if (L == 8) { *out = ((u32)(x & 0xFF) << 24) | (u32)(x >> 8); return 1; }
        return 0;
    }
    if (!strncasecmp(v, "rgb", 3))
    {
        const char *p = strchr(v, '('); float c[4] = { 0, 0, 0, 1 }; int k;
        if (!p) return 0; p++;
        for (k = 0; k < 4; k++)
        {
            char *e; p = skipws(p); c[k] = (float)strtod(p, &e); if (e == p) break; p = e;
            if (*p == '%') { c[k] = c[k] * 255.0f / 100.0f; if (k == 3) c[k] /= 255.0f; p++; }
            p = skipws(p); if (*p == ',' || *p == '/') p++;
        }
        for (k = 0; k < 3; k++) if (c[k] < 0) c[k] = 0; else if (c[k] > 255) c[k] = 255;
        if (c[3] < 0) c[3] = 0; else if (c[3] > 1) c[3] = 1;
        *out = ((u32)(c[3] * 255 + 0.5f) << 24) | ((u32)c[0] << 16) | ((u32)c[1] << 8) | (u32)c[2]; return 1;
    }
    if (isalpha((unsigned char)*v) && strchr(v, '(') && c4_color(v, out)) return 1;
    for (i = 0; NAMED[i].n; i++) { size_t L = strlen(NAMED[i].n); if (!strncasecmp(v, NAMED[i].n, L) && !isalnum((unsigned char)v[L])) { *out = NAMED[i].c; return 1; } }
    return 0;
}

/* returns 1 and px for lengths; pct set when a percentage */
static int parse_len(const char *v, float fs, float *px, int *pct)
{
    char *e; double d; v = skipws(v); if (pct) *pct = 0;
    if (!(isdigit((unsigned char)*v) || *v == '.' || *v == '-' || *v == '+')) return 0;
    d = strtod(v, &e); if (e == v) return 0;
    if (*e == '%') { if (pct) *pct = 1; *px = (float)d; return 1; }
    if (!strncasecmp(e, "px", 2)) *px = (float)d;
    else if (!strncasecmp(e, "rem", 3)) *px = (float)d * 16.0f;
    else if (!strncasecmp(e, "em", 2)) *px = (float)d * fs;
    else if (!strncasecmp(e, "pt", 2)) *px = (float)d * 4.0f / 3.0f;
    else if (!strncasecmp(e, "vw", 2) || !strncasecmp(e, "dvw", 3) || !strncasecmp(e, "svw", 3) || !strncasecmp(e, "lvw", 3)) *px = (float)d * (float)g_vw / 100.0f;
    else if (!strncasecmp(e, "vh", 2) || !strncasecmp(e, "dvh", 3) || !strncasecmp(e, "svh", 3) || !strncasecmp(e, "lvh", 3)) { *px = (float)d * (float)g_vh / 100.0f; g_usedvh = 1; }
    else if (!strncasecmp(e, "vmin", 4)) { *px = (float)d * (float)(g_vw < g_vh ? g_vw : g_vh) / 100.0f; g_usedvh = 1; }
    else if (!strncasecmp(e, "vmax", 4)) { *px = (float)d * (float)(g_vw > g_vh ? g_vw : g_vh) / 100.0f; g_usedvh = 1; }
    else if (!strncasecmp(e, "ch", 2)) *px = (float)d * fs * 0.55f;
    else if (!strncasecmp(e, "mm", 2)) *px = (float)d * 3.78f;
    else if (!strncasecmp(e, "pc", 2)) *px = (float)d * 16.0f;
    else if (!strncasecmp(e, "Q", 1)) *px = (float)d * 0.945f;
    else if (!strncasecmp(e, "ex", 2)) *px = (float)d * fs * 0.5f;
    else if (!strncasecmp(e, "cm", 2)) *px = (float)d * 37.8f;
    else if (!strncasecmp(e, "in", 2)) *px = (float)d * 96.0f;
    else *px = (float)d;                                   /* unitless: treat as px (0, quirks) */
    return 1;
}

void style_init_root(Style *s)
{
    memset(s, 0, sizeof *s);
    s->display = D_INLINE; s->color = 0xFF000000; s->fs = 16; s->width = -1; s->maxw = -1; s->height = -1;
}


/* ---- calc()/min()/max()/clamp() -> plain px, and var() substitution ---- */
typedef struct { const char *p; float fs; int bad; float base; } MP;   /* base: what 100% means in px, -1 when unknown */
static float mp_expr(MP *m);
static int is_pct_math(const char *v) { return strchr(v, '%') && (strstr(v, "calc(") || strstr(v, "min(") || strstr(v, "max(") || strstr(v, "clamp(")); }
static float mp_prim(MP *m)
{
    const char *p = skipws(m->p); float v = 0;
    if (*p == '(') { m->p = p + 1; v = mp_expr(m); p = skipws(m->p); if (*p == ')') p++; m->p = p; return v; }
    if (isalpha((unsigned char)*p) && (!strncasecmp(p, "calc(", 5) || !strncasecmp(p, "min(", 4) || !strncasecmp(p, "max(", 4) || !strncasecmp(p, "clamp(", 6)))
    {
        int kind = !strncasecmp(p, "min(", 4) ? 1 : !strncasecmp(p, "max(", 4) ? 2 : !strncasecmp(p, "clamp(", 6) ? 3 : 0; float a[3]; int n = 0, got = 0, i, anybad = 0;
        p = strchr(p, '(') + 1; m->p = p;
        for (;;)
        {
            int sb = m->bad; float x; m->bad = 0; x = mp_expr(m); if (!m->bad && n < 3) { a[n++] = x; got++; } else if (m->bad) anybad = 1; m->bad = sb;
            p = skipws(m->p); if (*p == ',') { m->p = p + 1; continue; } break;
        }
        if (*p == ')') p++; m->p = p;
        if (!got || anybad) { m->bad = 1; return 0; }
        if (kind == 0) return a[0];
        if (kind == 1) { v = a[0]; for (i = 1; i < n; i++) if (a[i] < v) v = a[i]; return v; }
        if (kind == 2) { v = a[0]; for (i = 1; i < n; i++) if (a[i] > v) v = a[i]; return v; }
        if (n == 3) { v = a[1]; if (v < a[0]) v = a[0]; if (v > a[2]) v = a[2]; return v; }
        m->bad = 1; return 0;
    }
    { float px; int pc; char *e; if (!parse_len(p, m->fs, &px, &pc)) { m->bad = 1; return 0; } if (pc) { if (m->base >= 0) px = px * m->base / 100.0f; else m->bad = 1; }
      strtod(p, &e); while (isalpha((unsigned char)*e) || *e == '%') e++; m->p = e; return px; }
}
static float mp_term(MP *m)
{
    float v = mp_prim(m);
    for (;;) { const char *p = skipws(m->p); if (*p == '*') { m->p = p + 1; v *= mp_prim(m); } else if (*p == '/') { float d; m->p = p + 1; d = mp_prim(m); if (d != 0) v /= d; } else break; }
    return v;
}
static float mp_expr(MP *m)
{
    float v = mp_term(m);
    for (;;) { const char *p = skipws(m->p); if (*p == '+' && isspace((unsigned char)p[1])) { m->p = p + 1; v += mp_term(m); } else if (*p == '-' && isspace((unsigned char)p[1])) { m->p = p + 1; v -= mp_term(m); } else break; }
    return v;
}
/* evaluate a width expression such as min(calc(100% - 32px), 1008px) once the container width is known */
float css_calc_len(const char *expr, float fs, int base) { MP m; float r; m.p = expr; m.fs = fs; m.bad = 0; m.base = (float)base; r = mp_prim(&m); return m.bad ? 0 : r; }
static const char *cvar_get(const struct CVar *v, const char *n, size_t L) { for (; v; v = v->next) if (strlen(v->name) == L && !strncmp(v->name, n, L)) return v->val; return NULL; }
/* expands var() and evaluates math functions in value v into out; returns out (or v when nothing to do) */
static const char *expand_value2(const Style *s, const char *v, char *out, size_t max, int mathon)
{
    int hv, hm;
    char tmp[2048]; size_t k = 0; int depth, unres = 0;
    if (strstr(v, "env("))      /* env(safe-area-inset-*, fallback): no device insets here, so the fallback (or 0px) stands in */
    {   const char *p = v; char e2[2048]; size_t n = 0;
        while (*p && n < sizeof e2 - 20)
        {   if (!strncmp(p, "env(", 4) && (p == v || !isalnum((unsigned char)p[-1])))
            {   const char *q = p + 4, *r = q, *fb; int par = 1; while (*r && par) { if (*r == '(') par++; else if (*r == ')') par--; if (par) r++; }
                fb = q; while (fb < r && *fb != ',') fb++;
                if (fb < r) { fb++; while (fb < r && isspace((unsigned char)*fb)) fb++; if ((size_t)(r - fb) < 40) { memcpy(e2 + n, fb, (size_t)(r - fb)); n += (size_t)(r - fb); } else { memcpy(e2 + n, "0px", 3); n += 3; } }
                else { memcpy(e2 + n, "0px", 3); n += 3; }
                p = *r ? r + 1 : r; continue; }
            e2[n++] = *p++; }
        e2[n] = 0; memcpy(out, e2, n + 1 > max ? max - 1 : n + 1); out[max - 1] = 0; v = out;
    }
    hv = !!strstr(v, "var("); hm = mathon && (strstr(v, "calc(") || strstr(v, "min(") || strstr(v, "max(") || strstr(v, "clamp("));
    if (!hv && !hm) return v;
    for (depth = 0; depth < 6 && strstr(v, "var("); depth++)
    {
        const char *p = v; k = 0;
        while (*p && k < sizeof tmp - 2)
        {
            if (!strncmp(p, "var(", 4) && (p == v || !isalnum((unsigned char)p[-1])))
            {
                const char *q = p + 4, *ne, *r; int par = 1; const char *val; size_t L;
                q = skipws(q); ne = q; while (*ne && *ne != ',' && *ne != ')' && !isspace((unsigned char)*ne)) ne++;
                val = cvar_get(s->vars, q, (size_t)(ne - q));
                r = ne; while (*r && par) { if (*r == '(') par++; else if (*r == ')') par--; if (par) r++; }
                if (!val) { const char *fb = skipws(ne); if (*fb == ',') { fb = skipws(fb + 1); val = fb; L = (size_t)(r - fb); goto put; } val = ""; unres = 1; }
                L = strlen(val);
              put:
                if (k + L < sizeof tmp - 2) { memcpy(tmp + k, val, L); k += L; }
                p = *r ? r + 1 : r; continue;
            }
            tmp[k++] = *p++;
        }
        tmp[k] = 0; v = memcpy(out, tmp, k + 1 > max ? max - 1 : k + 1); out[max - 1] = 0;
        if (unres) { out[0] = 0; return out; }   /* invalid at computed-value time: declaration dropped */
    }
    if (mathon && (strstr(v, "calc(") || strstr(v, "min(") || strstr(v, "max(") || strstr(v, "clamp(")))
    {
        const char *p = v; k = 0;
        while (*p && k < sizeof tmp - 40)
        {
            if ((!strncasecmp(p, "calc(", 5) || !strncasecmp(p, "min(", 4) || !strncasecmp(p, "max(", 4) || !strncasecmp(p, "clamp(", 6)) && (p == v || !(isalnum((unsigned char)p[-1]) || p[-1] == '-')))
            {
                MP m; float r; m.p = p; m.fs = s->fs; m.bad = 0; m.base = -1; r = mp_prim(&m);
                if (!m.bad) { k += (size_t)snprintf(tmp + k, 40, "%.2fpx", r); p = m.p; continue; }
            }
            tmp[k++] = *p++;
        }
        tmp[k] = 0; memcpy(out, tmp, k + 1 > max ? max - 1 : k + 1); out[max - 1] = 0; return out;
    }
    return v;
}

static const char *expand_value(const Style *s, const char *v, char *out, size_t max) { return expand_value2(s, v, out, max, 1); }
/* a custom property's own var() references are resolved where it is declared, so a descendant that redefines the referenced name does not change it (CSS Variables 1, computed-value time) */
static const char *cvar_resolved(Arena *a, const Style *s, const char *v)
{
    char out[2048]; const char *r;
    if (!strstr(v, "var(")) return v;
    r = expand_value2(s, v, out, sizeof out, 0);
    if (!out[0] && r == out) return v;                    /* a reference that cannot be resolved here: keep it for the use site */
    return arena_strndup(a, r, strlen(r));
}
/* expands the 1-4 value box shorthands */
static int box4(const char *v, float fs, float out[4], u8 *autoL, u8 *autoR)
{
    float vals[4]; int n = 0, isauto[4] = { 0, 0, 0, 0 };
    while (n < 4)
    {
        float px; int pc; v = skipws(v); if (!*v) break;
        if (!strncasecmp(v, "auto", 4)) { isauto[n] = 1; vals[n++] = 0; v += 4; }
        else if (parse_len(v, fs, &px, &pc)) { vals[n++] = pc ? px * 0.0f : px; while (*v && !isspace((unsigned char)*v)) v++; }
        else break;
    }
    if (!n) return 0;
    if (n == 1) { vals[1] = vals[2] = vals[3] = vals[0]; isauto[1] = isauto[2] = isauto[3] = isauto[0]; }
    else if (n == 2) { vals[2] = vals[0]; vals[3] = vals[1]; isauto[2] = isauto[0]; isauto[3] = isauto[1]; }
    else if (n == 3) { vals[3] = vals[1]; isauto[3] = isauto[1]; }
    memcpy(out, vals, sizeof vals);
    if (autoL) *autoL = (u8)isauto[3];
    if (autoR) *autoR = (u8)isauto[1];
    return 1;
}


/* font-family: the first family in the list that Meridien has a face for decides (Firefox walks the list the same way, falling to the next family when one is missing) */
static int fam_of(const char *v, int *out)
{
    static const char *const sans[] = { "sans-serif", "arial", "helvetica", "helvetica neue", "system-ui", "-apple-system", "blinkmacsystemfont", "segoe ui", "roboto", "verdana", "tahoma", "trebuchet ms", "liberation sans", "dejavu sans", "ui-sans-serif", "-moz-field", "-moz-button", "-moz-window", "-moz-document", "-moz-desktop", "-moz-list", "message-box", "caption", "icon", "menu", "small-caption", "status-bar", NULL };
    static const char *const serif[] = { "serif", "times", "times new roman", "georgia", "palatino", "palatino linotype", "garamond", "cambria", "book antiqua", "ui-serif", "liberation serif", "dejavu serif", "cursive", "fantasy", "math", "emoji", NULL };
    static const char *const mono[] = { "monospace", "courier", "courier new", "consolas", "menlo", "monaco", "ui-monospace", "sf mono", "sfmono-regular", "lucida console", "liberation mono", "dejavu sans mono", "-moz-fixed", NULL };
    const char *p = v;
    while (*p)
    {
        char tok[64]; size_t L = 0; int k;
        while (*p == ' ' || *p == ',' || *p == '\t') p++;
        if (*p == '"' || *p == '\'') { char q = *p++; while (*p && *p != q && L < 62) { tok[L++] = (char)tolower((unsigned char)*p); p++; } if (*p) p++; }
        else while (*p && *p != ',' && L < 62) { tok[L++] = (char)tolower((unsigned char)*p); p++; }
        while (L && tok[L - 1] == ' ') L--; tok[L] = 0;
        for (k = 0; mono[k]; k++) if (!strcmp(tok, mono[k])) { *out = 2; return 1; }
        for (k = 0; serif[k]; k++) if (!strcmp(tok, serif[k])) { *out = 1; return 1; }
        for (k = 0; sans[k]; k++) if (!strcmp(tok, sans[k])) { *out = 0; return 1; }
    }
    return 0;
}

/* an angle: deg, rad, turn or grad -> degrees */
static float ang_deg(const char *v)
{   float f = (float)atof(v); const char *u = v; while (*u && (isdigit((unsigned char)*u) || *u == '.' || *u == '-' || *u == '+')) u++;
    if (!strncasecmp(u, "rad", 3)) return f * 57.29578f; if (!strncasecmp(u, "turn", 4)) return f * 360.0f; if (!strncasecmp(u, "grad", 4)) return f * 0.9f; return f; }
static void apply_decl(Style *s, const Style *par, const char *name, const char *v);
/* logical properties (horizontal-tb, ltr): start/end -> left/right, block -> top/bottom */
static int logical_decl(Style *s, const Style *par, const char *name, const char *v)
{
    static const struct { const char *l; const char *a; const char *b; } M[] = {
        { "margin-inline", "margin-left", "margin-right" }, { "margin-block", "margin-top", "margin-bottom" },
        { "padding-inline", "padding-left", "padding-right" }, { "padding-block", "padding-top", "padding-bottom" },
        { "inset-inline", "left", "right" }, { "inset-block", "top", "bottom" },
        { "border-inline-width", "border-left-width", "border-right-width" }, { "border-block-width", "border-top-width", "border-bottom-width" },
        { "border-inline-color", "border-left-color", "border-right-color" }, { "border-block-color", "border-top-color", "border-bottom-color" },
        { "border-inline-style", "border-left-style", "border-right-style" }, { "border-block-style", "border-top-style", "border-bottom-style" },
        { "border-inline", "border-left", "border-right" }, { "border-block", "border-top", "border-bottom" }, { NULL, NULL, NULL } };
    static const struct { const char *l; const char *p; } S[] = {
        { "margin-inline-start", "margin-left" }, { "margin-inline-end", "margin-right" }, { "margin-block-start", "margin-top" }, { "margin-block-end", "margin-bottom" },
        { "padding-inline-start", "padding-left" }, { "padding-inline-end", "padding-right" }, { "padding-block-start", "padding-top" }, { "padding-block-end", "padding-bottom" },
        { "inset-inline-start", "left" }, { "inset-inline-end", "right" }, { "inset-block-start", "top" }, { "inset-block-end", "bottom" },
        { "border-inline-start", "border-left" }, { "border-inline-end", "border-right" }, { "border-block-start", "border-top" }, { "border-block-end", "border-bottom" },
        { "border-inline-start-width", "border-left-width" }, { "border-inline-end-width", "border-right-width" }, { "border-block-start-width", "border-top-width" }, { "border-block-end-width", "border-bottom-width" },
        { "border-inline-start-color", "border-left-color" }, { "border-inline-end-color", "border-right-color" }, { "border-block-start-color", "border-top-color" }, { "border-block-end-color", "border-bottom-color" },
        { "border-start-start-radius", "border-top-left-radius" }, { "border-start-end-radius", "border-top-right-radius" }, { "border-end-start-radius", "border-bottom-left-radius" }, { "border-end-end-radius", "border-bottom-right-radius" },
        { "inline-size", "width" }, { "block-size", "height" }, { "min-inline-size", "min-width" }, { "max-inline-size", "max-width" }, { "min-block-size", "min-height" }, { "max-block-size", "max-height" },
        { "overflow-inline", "overflow-x" }, { "overflow-block", "overflow-y" }, { NULL, NULL } };
    int i;
    if (s->rtl && strstr(name, "inline-") && (strstr(name, "inline-start") || strstr(name, "inline-end")) && !strstr(name, "radius"))
    {   /* direction: rtl - inline-start is the right edge */
        for (i = 0; S[i].l; i++) if (!strcmp(name, S[i].l)) { const char *pn = S[i].p; char fl[80]; const char *q = strstr(pn, "left") ? strstr(pn, "left") : strstr(pn, "right");
            if (q) { size_t pre = (size_t)(q - pn); snprintf(fl, sizeof fl, "%.*s%s%s", (int)pre, pn, !strncmp(q, "left", 4) ? "right" : "left", q + (!strncmp(q, "left", 4) ? 4 : 5)); apply_decl(s, par, fl, v); return 1; } } }
    for (i = 0; S[i].l; i++) if (!strcmp(name, S[i].l)) { apply_decl(s, par, S[i].p, v); return 1; }
    for (i = 0; M[i].l; i++) if (!strcmp(name, M[i].l))
    {   char a[200], b[200]; const char *p = skipws(v), *q = p; int d = 0; size_t L;
        while (*q && (d || !isspace((unsigned char)*q))) { if (*q == '(') d++; else if (*q == ')') d--; q++; }
        L = (size_t)(q - p); if (L > 199) L = 199; memcpy(a, p, L); a[L] = 0; q = skipws(q);
        if (*q) snprintf(b, sizeof b, "%s", q); else snprintf(b, sizeof b, "%s", a);
        if (!strncmp(name, "border-", 7) && !strstr(name, "-width") && !strstr(name, "-color") && !strstr(name, "-style")) { apply_decl(s, par, M[i].a, v); apply_decl(s, par, M[i].b, v); }      /* border-inline: 1px solid red -> both sides */
        else if (s->rtl && strstr(name, "-inline")) { apply_decl(s, par, M[i].a, b); apply_decl(s, par, M[i].b, a); }
        else { apply_decl(s, par, M[i].a, a); apply_decl(s, par, M[i].b, b); }
        return 1; }
    return 0;
}
static void apply_decl(Style *s, const Style *par, const char *name, const char *v)
{
    float px; int pc; u32 c; v = skipws(v);
    if (name[0] == 'm' || name[0] == 'p' || name[0] == 'i' || name[0] == 'b' || name[0] == 'o') { if (logical_decl(s, par, name, v)) return; }
    if (!strcmp(name, "display"))
    {
        if (ieq(v, "none")) s->display = D_NONE;
        else if (ieq(v, "inherit")) { s->display = par->display; s->ib = par->ib; }
        else if (!strncasecmp(v, "contents", 8)) { s->display = D_CONTENTS; s->ib = 0; }
        else if (!strncasecmp(v, "flex", 4)) { s->display = D_FLEX; s->ib = 0; }
        else if (!strncasecmp(v, "grid", 4)) { s->display = D_GRID; s->ib = 0; }
        else if (!strncasecmp(v, "inline-flex", 11)) { s->display = D_FLEX; s->ib = 2; }
        else if (!strncasecmp(v, "inline-grid", 11)) { s->display = D_GRID; s->ib = 2; }
        else if (!strncasecmp(v, "block", 5) || !strncasecmp(v, "flow-root", 9)) { s->display = D_BLOCK; s->ib = 0; }
        else if (!strncasecmp(v, "inline-block", 12) || !strncasecmp(v, "inline-flex", 11) || !strncasecmp(v, "inline-grid", 11)) { s->display = D_INLINE; s->ib = 1; }
        else if (!strncasecmp(v, "inline", 6)) { s->display = D_INLINE; s->ib = 0; }
        else if (!strncasecmp(v, "list-item", 9)) s->display = D_LISTITEM;
        else if (!strncasecmp(v, "table-row", 9)) s->display = D_TROW;
        else if (!strncasecmp(v, "table-cell", 10)) s->display = D_TCELL;
        else if (!strncasecmp(v, "table", 5)) s->display = D_TABLE;
    }
    else if (!strcmp(name, "color")) { if (parse_color(v, &c)) s->color = c; }
    else if (!strcmp(name, "mask-image") || !strcmp(name, "-webkit-mask-image") || !strcmp(name, "mask") || !strcmp(name, "-webkit-mask"))
    {   /* mask-image: url(...) - the element's background is painted through the picture's alpha (Firefox: nsCSSRendering mask layers) */
        const char *u = strstr(v, "url("); int sh = name[strlen(name) - 1] == 'k';
        if (u) { const char *q = u + 4; size_t L; while (*q == ' ') q++; { char qc = (*q == '"' || *q == '\'') ? *q++ : 0; const char *e2 = q; while (*e2 && !(qc ? *e2 == qc : (*e2 == ')' || *e2 == ' '))) e2++; L = (size_t)(e2 - q); }
                 if (L > 0 && L < 1900) { s->mkurl = q; s->mkulen = (unsigned short)L; } }
        else if (!sh || strstr(v, "none")) s->mkurl = NULL;
        if (sh && u)
        {   s->mkrep = strstr(v, "no-repeat") ? 1 : strstr(v, "repeat-x") ? 2 : strstr(v, "repeat-y") ? 3 : 0;
            s->mksize = strstr(v, "cover") ? 1 : strstr(v, "contain") ? 2 : 0;
            s->mkpx = strstr(v, "right") ? 100 : strstr(v, "left") ? 0 : strstr(v, "center") ? 50 : 0;
            s->mkpy = strstr(v, "bottom") ? 100 : strstr(v, "top") ? 0 : strstr(v, "center") ? 50 : 0; }
    }
    else if (!strcmp(name, "mask-size") || !strcmp(name, "-webkit-mask-size")) s->mksize = strstr(v, "cover") ? 1 : strstr(v, "contain") ? 2 : 0;
    else if (!strcmp(name, "mask-repeat") || !strcmp(name, "-webkit-mask-repeat")) s->mkrep = strstr(v, "no-repeat") ? 1 : strstr(v, "repeat-x") ? 2 : strstr(v, "repeat-y") ? 3 : 0;
    else if (!strcmp(name, "mask-position") || !strcmp(name, "-webkit-mask-position"))
    {   s->mkpx = strstr(v, "right") ? 100 : strstr(v, "left") ? 0 : strstr(v, "center") ? 50 : 0; s->mkpy = strstr(v, "bottom") ? 100 : strstr(v, "top") ? 0 : strstr(v, "center") ? 50 : 0;
        if (strstr(v, "center") && !strstr(v, "left") && !strstr(v, "right")) s->mkpx = 50; if (strstr(v, "center") && !strstr(v, "top") && !strstr(v, "bottom")) s->mkpy = 50; }
    else if (!strcmp(name, "background-image") || !strcmp(name, "background"))
    {
        const char *u = strstr(v, "url(");
        if (u) { const char *q = u + 4; size_t L; while (*q == ' ') q++; { char qc = (*q == '"' || *q == '\'') ? *q++ : 0; const char *e2 = q; while (*e2 && !(qc ? *e2 == qc : (*e2 == ')' || *e2 == ' '))) e2++; L = (size_t)(e2 - q); }
                 if (L > 0 && L < 1900) { s->bgurl = q; s->bgulen = (unsigned short)L; } }   /* points into the declaration text, which outlives the style */
        else if (!imgset_str(v, s)) s->bgurl = NULL;      /* image-set("a.jpg" 1x, "b.jpg" 2x): the first picture */
        {   const char *gp = find_gradient(v);       /* a gradient: keep a copy of its text in the style arena (v may be a temporary buffer) */
            if (gp && g_ga) { const char *ge = gp + strlen(gp), *q = strchr(gp, '('); if (q) { int dp = 0; for (; *q; q++) { if (*q == '(') dp++; else if (*q == ')' && --dp == 0) { ge = q + 1; break; } } }
                { size_t L = (size_t)(ge - gp); char *cp = (char *)arena_alloc(g_ga, L + 1); memcpy(cp, gp, L); cp[L] = 0; s->grad = cp; s->gradtop = (!u || gp < u); } }
            else s->grad = NULL; }
        if (!strcmp(name, "background-image")) goto bg_done;
        if (u || s->bgurl)   /* shorthand: the other parts that matter for a picture */
        {
            s->bgrep = strstr(v, "no-repeat") ? 1 : strstr(v, "repeat-x") ? 2 : strstr(v, "repeat-y") ? 3 : 0;
            s->bgsize = strstr(v, "cover") ? 1 : strstr(v, "contain") ? 2 : 0;
            s->bgpx = strstr(v, "right") ? 100 : strstr(v, "left") ? 0 : strstr(v, "center") ? 50 : 0;
            s->bgpy = strstr(v, "bottom") ? 100 : strstr(v, "top") ? 0 : strstr(v, "center") ? 50 : 0;
        }
    }
    if (!strcmp(name, "background-size")) { s->bgsize = ieq(v, "cover") ? 1 : ieq(v, "contain") ? 2 : 0; }
    else if (!strcmp(name, "background-repeat")) { s->bgrep = ieq(v, "no-repeat") ? 1 : ieq(v, "repeat-x") ? 2 : ieq(v, "repeat-y") ? 3 : 0; }
    else if (!strcmp(name, "background-position"))
    {
        int px_ = 0, py_ = 0; if (strstr(v, "right")) px_ = 100; else if (strstr(v, "left")) px_ = 0; else px_ = 50; if (strstr(v, "bottom")) py_ = 100; else if (strstr(v, "top")) py_ = 0; else py_ = 50;
        if (!strstr(v, "center") && !strstr(v, "right") && !strstr(v, "left") && !strstr(v, "top") && !strstr(v, "bottom")) { px_ = atoi(v); const char *sp = strchr(v, ' '); py_ = sp ? atoi(sp + 1) : 50; if (px_ < 0) px_ = 0; if (py_ < 0) py_ = 0; if (px_ > 100) px_ = 100; if (py_ > 100) py_ = 100; }
        s->bgpx = (u8)px_; s->bgpy = (u8)py_;
    }
    else
bg_done: ;
    if (!strcmp(name, "background-color") || !strcmp(name, "background"))
    {   /* background shorthand: take the first colour token */
        char tmp[96]; const char *p = v; int done = 0;
        if (ieq(skipws(v), "inherit")) { s->bg = par->bg; done = 1; }
        while (*p && !done) { size_t L = 0; int dp = 0; p = skipws(p); while (p[L] && (dp > 0 || !isspace((unsigned char)p[L])) && L < 4000) { if (p[L] == '(') dp++; else if (p[L] == ')') dp--; L++; } if (L >= sizeof tmp) { p += L; continue; } memcpy(tmp, p, L); tmp[L] = 0; if (L && parse_color(tmp, &c)) { s->bg = c; done = 1; } p += L; }
        if (!done && !strcmp(name, "background-color")) { if (parse_color(v, &c)) s->bg = c; }
        if (!done && !strcmp(name, "background")) s->bg = 0;       /* the shorthand resets the colour too: "background:none", "background:0 0" */
    }
    else if (!strcmp(name, "font-size"))
    {
        if (ieq(v, "small")) s->fs = 13; else if (ieq(v, "medium")) s->fs = 16; else if (ieq(v, "large")) s->fs = 18; else if (ieq(v, "x-large")) s->fs = 24; else if (ieq(v, "xx-large")) s->fs = 32;
        else if (ieq(v, "smaller")) s->fs = par->fs * 0.83f; else if (ieq(v, "larger")) s->fs = par->fs * 1.2f;
        else if (parse_len(v, par->fs, &px, &pc)) s->fs = pc ? par->fs * px / 100.0f : px;
        if (s->fs < 1) s->fs = 1;
    }
    else if (!strcmp(name, "font-weight")) { s->bold = (ieq(v, "bold") || ieq(v, "bolder") || atoi(v) >= 600); }
    else if (!strcmp(name, "font-family")) { int f; if (fam_of(v, &f)) s->fam = (u8)f; s->wfam = (unsigned short)mer_webfam(v); }
    else if (!strcmp(name, "font-style")) s->italic = (!strncasecmp(v, "italic", 6) || !strncasecmp(v, "oblique", 7));
    else if (!strcmp(name, "font"))
    {   /* [style] [weight] size[/lh] family */
        const char *p = v; char tok[40];
        while (*p)
        {
            size_t L = 0; p = skipws(p); while (p[L] && !isspace((unsigned char)p[L]) && L < 38) L++; memcpy(tok, p, L); tok[L] = 0; p += L;
            if (ieq(tok, "bold") || atoi(tok) >= 600) s->bold = 1; else if (ieq(tok, "italic")) s->italic = 1;
            else if (parse_len(tok, par->fs, &px, &pc)) { char *sl = strchr(tok, '/'); { int f; if (fam_of(skipws(p), &f)) s->fam = (u8)f; s->wfam = (unsigned short)mer_webfam(skipws(p)); } s->fs = pc ? par->fs * px / 100.0f : px; if (sl && parse_len(sl + 1, s->fs, &px, &pc)) { int unitless = !pc && !(strchr(sl + 1, 'x') || isalpha((unsigned char)sl[strlen(sl) - 1])); s->lh = pc ? s->fs * px / 100 : (unitless ? px * s->fs : px); s->lhk = unitless && px > 0 ? px : 0; } break; }
        }
    }
    else if (!strcmp(name, "line-height")) { if (ieq(v, "normal")) { s->lh = 0; s->lhk = 0; } else if (parse_len(v, s->fs, &px, &pc)) { char *e; (void)strtod(v, &e); s->lh = pc ? s->fs * px / 100 : (isalpha((unsigned char)*e) ? px : px * s->fs); s->lhk = (!pc && !isalpha((unsigned char)*e) && px > 0) ? px : 0; } }
    else if (!strcmp(name, "text-align")) { s->mozc = (u8)(!strncasecmp(v, "-moz-", 5)); if (s->mozc) v += 5; s->align = ieq(v, "center") ? 1 : (ieq(v, "right") ? 2 : (ieq(v, "end") ? 5 : (ieq(v, "justify") ? 3 : (ieq(v, "left") ? 6 : 0)))); }
    else if (!strcmp(name, "direction")) s->rtl = (u8)ieq(v, "rtl");
    else if (!strcmp(name, "border-spacing")) { float a1 = 0, b1 = 0; int p1; const char *q = skipws(v); if (parse_len(q, s->fs, &a1, &p1)) { const char *q2 = q; while (*q2 && !isspace((unsigned char)*q2)) q2++; q2 = skipws(q2); b1 = a1; if (*q2) parse_len(q2, s->fs, &b1, &p1); s->bsx = a1; s->bsy = b1; } }
    else if (!strcmp(name, "border-collapse")) s->bcollapse = (u8)ieq(v, "collapse");
    else if (!strcmp(name, "table-layout")) s->tfixed = (u8)ieq(v, "fixed");
    else if (!strcmp(name, "text-decoration") || !strcmp(name, "text-decoration-line") || !strcmp(name, "text-decoration-style") || !strcmp(name, "text-decoration-color"))
    {   int isl = strcmp(name, "text-decoration-style") && strcmp(name, "text-decoration-color"), full = !strcmp(name, "text-decoration");
        const char *p = v; u32 col;
        if (isl) { s->underline = strstr(v, "underline") != NULL; s->strike = strstr(v, "line-through") != NULL; }
        if (full) { s->udk = 0; s->udc = 0; }
        while (*p)
        {   char tk[48]; size_t L = 0; p = skipws(p); while (p[L] && !isspace((unsigned char)p[L]) && L < 46) { if (p[L] == '(') while (p[L] && p[L] != ')') L++; if (p[L]) L++; } if (!L) break; memcpy(tk, p, L); tk[L] = 0; p += L;
            if (ieq(tk, "wavy")) s->udk = 2; else if (ieq(tk, "dotted") || ieq(tk, "dashed")) s->udk = 3; else if (ieq(tk, "solid") || ieq(tk, "double")) { if (s->udk < 2) s->udk = s->udc ? 1 : 0; }
            else if (ieq(tk, "underline") || ieq(tk, "line-through") || ieq(tk, "overline") || ieq(tk, "none") || ieq(tk, "blink")) continue;
            else if (!ieq(tk, "currentcolor") && parse_color(tk, &col)) { s->udc = col; if (s->udk == 0) s->udk = 1; }
        }
    }
    else if (!strcmp(name, "filter") || !strcmp(name, "-webkit-filter"))
    {   const char *p = v; s->hasfilt = 0; s->fgray = 0; s->fbri = 1; s->fcon = 1; s->finv = 0; s->fsep = 0; s->fsat = 1;
        while ((p = strchr(p, '(')))
        {   const char *nm = p; float a1 = 1; char *e; int pct = 0; char fn[24]; size_t L = 0;
            while (nm > v && (isalpha((unsigned char)nm[-1]) || nm[-1] == '-')) nm--; L = (size_t)(p - nm); if (L > 23) L = 23; memcpy(fn, nm, L); fn[L] = 0;
            a1 = (float)strtod(p + 1, &e); if (*e == '%') pct = 1; if (e == p + 1) a1 = 1; else if (pct) a1 /= 100.0f;
            if (!strcasecmp(fn, "grayscale")) { s->fgray = a1 > 1 ? 1 : a1; s->hasfilt = 1; }
            else if (!strcasecmp(fn, "brightness")) { s->fbri = a1; s->hasfilt = 1; }
            else if (!strcasecmp(fn, "contrast")) { s->fcon = a1; s->hasfilt = 1; }
            else if (!strcasecmp(fn, "invert")) { s->finv = a1 > 1 ? 1 : a1; s->hasfilt = 1; }
            else if (!strcasecmp(fn, "sepia")) { s->fsep = a1 > 1 ? 1 : a1; s->hasfilt = 1; }
            else if (!strcasecmp(fn, "saturate")) { s->fsat = a1; s->hasfilt = 1; }
            else if (!strcasecmp(fn, "opacity")) { s->opac *= a1 > 1 ? 1 : a1; }
            p++;
        }
    }
    else if (!strcmp(name, "-webkit-line-clamp") || !strcmp(name, "line-clamp")) { int n = atoi(v); s->clamp = (u8)(ieq(v, "none") || n < 0 ? 0 : (n > 200 ? 200 : n)); }
    else if (!strcmp(name, "text-shadow"))
    {   float a1[3] = {0, 0, 0}; int n = 0, p1; const char *p = v; u32 col = 0; int hc = 0;
        if (ieq(v, "none")) s->hassh = 0;
        else
        {   while (*p && *p != ',')
            {   char tk[56]; size_t L = 0; p = skipws(p); while (p[L] && !isspace((unsigned char)p[L]) && p[L] != ',' && L < 54) { if (p[L] == '(') while (p[L] && p[L] != ')') L++; if (p[L]) L++; } if (!L) break; memcpy(tk, p, L); tk[L] = 0; p += L;
                if (n < 3 && (isdigit((unsigned char)tk[0]) || tk[0] == '-' || tk[0] == '.' || tk[0] == '+') && parse_len(tk, s->fs, &a1[n], &p1)) n++;
                else if (parse_color(tk, &col)) hc = 1;
            }
            if (n >= 2) { s->hassh = 1; s->tshx = (short)a1[0]; s->tshy = (short)a1[1]; s->tshc = hc ? col : s->color; }
        }
    }
    else if (!strcmp(name, "white-space")) { s->pre = (!strncasecmp(v, "pre", 3)); s->nowrap = (s->pre || !strncasecmp(v, "nowrap", 6)); }
    else if (!strcmp(name, "clip-path") && !strncasecmp(v, "inset(", 6))
    {   /* the screen-reader-only pattern: inset(0 0 99.9% 99.9%) clips everything away */
        float q[4] = {0, 0, 0, 0}; int n = 0; const char *p = v + 6;
        while (*p && *p != ')' && n < 4) { char *e; float f = strtof(p, &e); if (e == p) break; q[n++] = f; p = e; if (*p == '%') p++; while (*p == ' ' || *p == ',') p++; }
        if (n == 2) { q[2] = q[0]; q[3] = q[1]; } else if (n == 1) q[1] = q[2] = q[3] = q[0]; else if (n == 3) q[3] = q[1];
        if (strchr(v, '%') && (q[0] + q[2] >= 99 || q[1] + q[3] >= 99)) s->vis = 1;
    }
    else if (!strcmp(name, "clip") && !strncasecmp(v, "rect(", 5) && (strstr(v, "1px, 1px") || strstr(v, "1px,1px") || strstr(v, "0, 0, 0, 0") || strstr(v, "0 0 0 0"))) s->vis = 1;
    else if (!strcmp(name, "visibility")) s->vis = ieq(v, "hidden") || ieq(v, "collapse");
    else if (!strcmp(name, "flex-direction")) s->fdir = (u8)(!strncasecmp(v, "column", 6) ? 1 : 0) | (u8)(strstr(v, "reverse") ? 2 : 0);
    else if (!strcmp(name, "flex-wrap")) s->fwrap = (u8)(!strncasecmp(v, "wrap-reverse", 12) ? 2 : !strncasecmp(v, "wrap", 4));
    else if (!strcmp(name, "flex-flow")) { s->fdir = (u8)(strstr(v, "column") ? 1 : 0); s->fwrap = (u8)(strstr(v, "wrap-reverse") ? 2 : (strstr(v, "wrap") && !strstr(v, "nowrap"))); }
    else if (!strcmp(name, "justify-content")) s->justify = (u8)(ieq(v, "center") ? 1 : (!strcmp(v, "flex-end") || !strcmp(v, "end") || !strcmp(v, "right") ? 2 : (!strcmp(v, "space-between") ? 3 : (!strcmp(v, "space-around") ? 4 : (!strcmp(v, "space-evenly") ? 5 : 0)))));
    else if (!strcmp(name, "align-content")) s->alignc = (u8)(ieq(v, "center") ? 1 : (!strcmp(v, "flex-end") || !strcmp(v, "end") ? 2 : (!strcmp(v, "space-between") ? 3 : (!strcmp(v, "space-around") ? 4 : (!strcmp(v, "space-evenly") ? 5 : (!strcmp(v, "flex-start") || !strcmp(v, "start") ? 6 : 0))))));
    else if (!strcmp(name, "align-items")) s->alignit = (u8)(ieq(v, "center") ? 2 : (!strcmp(v, "flex-end") || !strcmp(v, "end") ? 3 : (!strcmp(v, "flex-start") || !strcmp(v, "start") || strstr(v, "baseline") ? 1 : 0)));
    else if (!strcmp(name, "align-self")) s->alignself = (u8)(ieq(v, "center") ? 2 : (!strcmp(v, "flex-end") || !strcmp(v, "end") ? 3 : (!strcmp(v, "flex-start") || !strcmp(v, "start") ? 1 : (ieq(v, "stretch") ? 4 : 0))));
    else if (!strcmp(name, "gap") || !strcmp(name, "grid-gap")) { float a1, a2; int p1, p2; const char *sp = v; if (parse_len(sp, s->fs, &a1, &p1)) { s->gapr = s->gapc = a1; while (*sp && !isspace((unsigned char)*sp)) sp++; sp = skipws(sp); if (*sp && parse_len(sp, s->fs, &a2, &p2)) s->gapc = a2; } }
    else if (!strcmp(name, "row-gap")) { float a1; int p1; if (parse_len(v, s->fs, &a1, &p1)) s->gapr = a1; }
    else if (!strcmp(name, "content")) { if (ieq(v, "none") || ieq(v, "normal") || !*v) s->content = NULL; else s->content = g_ca ? arena_strndup(g_ca, v, strlen(v)) : NULL; }
    else if (!strcmp(name, "overflow") || !strcmp(name, "overflow-y") || !strcmp(name, "overflow-x")) { if (ieq(v, "hidden") || ieq(v, "clip") || strstr(v, "hidden") == v) s->ovh = 1; else if (ieq(v, "auto") || ieq(v, "scroll")) { if (s->ovh != 1) s->ovh = 2; } else if (ieq(v, "visible")) s->ovh = 0; }
    else if (!strcmp(name, "object-fit")) { s->ofit = !strncmp(v, "contain", 7) ? 1 : !strncmp(v, "cover", 5) ? 2 : !strncmp(v, "scale-down", 10) ? 4 : !strncmp(v, "none", 4) ? 3 : 0; }
    else if (!strcmp(name, "object-position")) { float a1 = 50, b1 = 50; int pc; const char *q = v; if (!strncmp(q, "left", 4)) a1 = 0; else if (!strncmp(q, "right", 5)) a1 = 100; else if (parse_len(q, s->fs, &a1, &pc) && !pc) a1 = 50; { const char *sp = strchr(q, ' '); if (sp) { while (*sp == ' ') sp++; if (!strncmp(sp, "top", 3)) b1 = 0; else if (!strncmp(sp, "bottom", 6)) b1 = 100; else { float t; int pc2; if (parse_len(sp, s->fs, &t, &pc2) && pc2) b1 = t; } } } if (!strncmp(q, "top", 3)) { a1 = 50; b1 = 0; } else if (!strncmp(q, "bottom", 6)) { a1 = 50; b1 = 100; } else { float t; int pc3; if (parse_len(q, s->fs, &t, &pc3) && pc3) a1 = t; } s->opx = (u8)(a1 < 0 ? 0 : a1 > 100 ? 100 : a1); s->opy = (u8)(b1 < 0 ? 0 : b1 > 100 ? 100 : b1); }
    else if (!strcmp(name, "aspect-ratio")) { const char *q = v; float a1 = 0, b1 = 1; while (*q == ' ') q++; if (!strncmp(q, "auto", 4)) { q += 4; while (*q == ' ') q++; } if (*q) { a1 = (float)atof(q); { const char *sl = strchr(q, '/'); if (sl) b1 = (float)atof(sl + 1); } s->ratio = (a1 > 0 && b1 > 0) ? a1 / b1 : 0; } else s->ratio = 0; }
    else if (!strcmp(name, "max-height")) { if (ieq(v, "none")) s->maxh = 0; else if (parse_len(v, s->fs, &px, &pc) && !pc) s->maxh = px; }
    else if (!strcmp(name, "transform"))
    {   const char *p = v; s->trk[0] = s->trk[1] = 0; s->tr[0] = s->tr[1] = 0; s->trot = 0; s->tsc = 0; s->tsx = s->tsy = 1; s->zi = 0;
        while (*p)
        {   char fn[24]; size_t L = 0; char args[96]; size_t A = 0; float px2; int pc2;
            while (*p == ' ') p++; while (*p && *p != '(' && *p != ' ' && L < 23) fn[L++] = *p++; fn[L] = 0; while (*p && *p != '(') p++; if (*p != '(') break; p++;
            while (*p && *p != ')' && A < 95) args[A++] = *p++; args[A] = 0; if (*p) p++;
            if (!strcmp(fn, "rotate") || !strcmp(fn, "rotateZ")) s->trot += ang_deg(args);
            else if (!strcmp(fn, "scale") || !strcmp(fn, "scaleX") || !strcmp(fn, "scaleY") || !strcmp(fn, "scale3d"))
            {   char *comma = strchr(args, ','); float sx = (float)atof(args), sy = comma ? (float)atof(comma + 1) : sx;
                if (!strcmp(fn, "scaleX")) sy = 1; else if (!strcmp(fn, "scaleY")) { sy = sx; sx = 1; }
                s->tsx *= sx; s->tsy *= sy; s->tsc = 1; }
            else             if (!strcmp(fn, "translate") || !strcmp(fn, "translateX") || !strcmp(fn, "translateY") || !strcmp(fn, "translate3d"))
            {   char *a1 = args, *comma = strchr(args, ','); int ax = 0;
                if (!strcmp(fn, "translateY")) ax = 1;
                if (comma) *comma = 0;
                if (parse_len(a1, s->fs, &px2, &pc2)) { s->tr[ax] = px2; s->trk[ax] = pc2 ? 2 : 1; }
                if (comma && strcmp(fn, "translateX") && strcmp(fn, "translateY")) { char *a2 = comma + 1, *c2 = strchr(a2, ','); if (c2) *c2 = 0; while (*a2 == ' ') a2++; if (parse_len(a2, s->fs, &px2, &pc2)) { s->tr[1] = px2; s->trk[1] = pc2 ? 2 : 1; } }
            }
        }
    }
    else if (!strcmp(name, "rotate")) s->trot += ang_deg(v);
    else if (!strcmp(name, "scale")) { const char *sp = strchr(v, ' '); float sx = (float)atof(v), sy = sp ? (float)atof(sp + 1) : sx; if (!ieq(v, "none")) { s->tsx *= sx; s->tsy *= sy; s->tsc = 1; } }
    else if (!strcmp(name, "container-type")) s->ctype = ieq(v, "normal") ? 0 : 1;
    else if (!strcmp(name, "container-name")) s->cname = ieq(v, "none") || !g_ca ? NULL : arena_strndup(g_ca, v, strlen(v));
    else if (!strcmp(name, "container"))
    {   const char *sl = strchr(v, '/'); if (sl) { s->ctype = ieq(skipws(sl + 1), "normal") ? 0 : 1; if (g_ca) { size_t nl = (size_t)(sl - v); while (nl && isspace((unsigned char)v[nl - 1])) nl--; s->cname = arena_strndup(g_ca, v, nl); } } else { s->ctype = 0; if (g_ca) s->cname = arena_strndup(g_ca, v, strlen(v)); } }
    else if (!strcmp(name, "counter-reset")) s->creset = ieq(v, "none") || !g_ca ? NULL : arena_strndup(g_ca, v, strlen(v));
    else if (!strcmp(name, "counter-increment")) s->cinc = ieq(v, "none") || !g_ca ? NULL : arena_strndup(g_ca, v, strlen(v));
    else if (!strcmp(name, "fill") || !strcmp(name, "stroke"))
    {   int f = name[0] == 'f'; u32 col = 0; int k;
        if (ieq(v, "none")) k = 2; else if (!strncasecmp(v, "url(", 4)) k = 3; else if (ieq(v, "currentcolor")) k = 4;
        else if (ieq(v, "inherit")) { k = f ? par->svgfk : par->svgsk; col = f ? par->svgfill : par->svgstroke; }
        else if (parse_color(v, &col)) k = 1; else return;
        if (f) { s->svgfk = (u8)k; s->svgfill = col; s->svgown |= 1; } else { s->svgsk = (u8)k; s->svgstroke = col; s->svgown |= 2; }
    }
    else if (!strcmp(name, "stroke-width")) { float px; int pc; if (parse_len(v, s->fs, &px, &pc) && !pc) { s->svgsw = px; s->svgown |= 4; } }
    else if (!strcmp(name, "order")) s->order = atoi(v);
    else if (!strcmp(name, "word-break")) s->wbreak = ieq(v, "break-all") || ieq(v, "break-word") ? 1 : (ieq(v, "normal") ? 0 : s->wbreak);
    else if (!strcmp(name, "overflow-wrap") || !strcmp(name, "word-wrap")) s->wbreak = ieq(v, "break-word") || ieq(v, "anywhere") ? 1 : (ieq(v, "normal") ? 0 : s->wbreak);
    else if (!strcmp(name, "letter-spacing")) { if (ieq(v, "normal")) s->lspace = 0; else if (parse_len(v, s->fs, &px, &pc) && !pc) s->lspace = px; }
    else if (!strcmp(name, "text-overflow")) s->tellip = strstr(v, "ellipsis") != NULL;
    else if (!strcmp(name, "text-indent")) { if (parse_len(v, s->fs, &px, &pc) && !pc) s->tindent = px; }
    else if (!strcmp(name, "vertical-align")) { s->valign = ieq(v, "sub") ? 1 : (ieq(v, "super") || ieq(v, "text-top") ? -1 : 0); if (ieq(v, "inherit")) s->tva = par->tva; else s->tva = ieq(v, "top") || ieq(v, "text-top") ? 1 : ieq(v, "middle") ? 2 : ieq(v, "bottom") || ieq(v, "text-bottom") ? 3 : 0; }
    else if (!strcmp(name, "z-index")) s->zi = ieq(v, "auto") ? 0 : (short)atoi(v);
    else if (!strcmp(name, "opacity")) { float o = (float)atof(v); if (strchr(v, '%')) o /= 100.0f; s->opac = o < 0 ? 0 : (o > 1 ? 1 : o); }
    else if (!strcmp(name, "box-shadow"))
    {   const char *p = v; int best_a = -1; s->shcol = 0;
        if (ieq(v, "none")) return;
        while (*p)      /* several shadows: the paint draws one, so keep the most visible outer one */
        {   float n[4]; int cnt = 0, inset = 0, d0 = 0; u32 col = 0x66000000;
            while (*p && (*p != ',' || d0)) { char tok[64]; size_t L = 0; while (*p == ' ') p++; if (!*p || (*p == ',' && !d0)) break;
                { int d = 0; while (*p && (d || (*p != ' ' && *p != ',')) && L < 63) { if (*p == '(') d++; else if (*p == ')') d--; tok[L++] = *p++; } tok[L] = 0; }
                if (!strcmp(tok, "inset")) { inset = 1; continue; }
                { float px2; int pc2; u32 cc; if (parse_color(tok, &cc) && !(isdigit((unsigned char)tok[0]) || tok[0] == '-' || tok[0] == '.')) col = cc; else if (parse_len(tok, s->fs, &px2, &pc2) && cnt < 4) n[cnt++] = px2; } }
            if (*p == ',') p++;
            if (!inset && cnt >= 2 && (int)(col >> 24) > best_a) { best_a = (int)(col >> 24); s->shx = n[0]; s->shy = n[1]; s->shblur = cnt > 2 ? n[2] : 0; s->shspread = cnt > 3 ? n[3] : 0; s->shcol = col ? col : 0x66000000; }
        }
    }
    else if (!strcmp(name, "columns") || !strcmp(name, "column-count") || !strcmp(name, "column-width"))
    {   const char *p = v; int any = 0;
        if (ieq(v, "auto")) { if (strcmp(name, "column-width")) s->ncol = 0; if (strcmp(name, "column-count")) s->colw = 0; }
        else while (*p)
        {   char tk[40]; size_t L = 0; float a1; int p1; p = skipws(p); while (p[L] && !isspace((unsigned char)p[L]) && L < 38) L++; if (!L) break; memcpy(tk, p, L); tk[L] = 0; p += L; (void)any;
            if (ieq(tk, "auto")) continue;
            if (strspn(tk, "0123456789") == strlen(tk)) { if (strcmp(name, "column-width")) { int n = atoi(tk); s->ncol = (u8)(n > 1 ? (n > 20 ? 20 : n) : 0); } }
            else if (parse_len(tk, s->fs, &a1, &p1) && !p1) { if (strcmp(name, "column-count")) s->colw = a1; }
        }
    }
    else if (!strcmp(name, "column-gap")) { float a1; int p1; if (ieq(v, "normal")) s->colgap = -1; else if (parse_len(v, s->fs, &a1, &p1) && !p1) s->colgap = a1; }
    else if (!strcmp(name, "column-rule") || !strcmp(name, "column-rule-width") || !strcmp(name, "column-rule-color"))
    {   const char *p = v; u32 col; float a1; int p1;
        while (*p) { char tk[48]; size_t L = 0; p = skipws(p); while (p[L] && !isspace((unsigned char)p[L]) && L < 46) { if (p[L] == '(') while (p[L] && p[L] != ')') L++; if (p[L]) L++; } if (!L) break; memcpy(tk, p, L); tk[L] = 0; p += L;
            if (ieq(tk, "none") || ieq(tk, "hidden")) s->crw = 0;
            else if (ieq(tk, "solid") || ieq(tk, "dotted") || ieq(tk, "dashed") || ieq(tk, "double")) { if (s->crw <= 0) s->crw = 1; }
            else if (ieq(tk, "thin")) s->crw = 1; else if (ieq(tk, "medium")) s->crw = 3; else if (ieq(tk, "thick")) s->crw = 5;
            else if (parse_color(tk, &col)) s->crc = col;
            else if (parse_len(tk, s->fs, &a1, &p1) && !p1) s->crw = a1; }
    }
    else if (!strcmp(name, "border-radius"))
    {   if (ieq(v, "inherit")) { s->rad = par->rad; s->hasrc = par->hasrc; memcpy(s->radc, par->radc, sizeof s->radc); }
        else
        {   float q[4]; int n = 0; const char *p = v;
            while (*p && *p != '/' && n < 4) { char tok[40]; size_t L = 0; float a1; int p1; p = skipws(p); while (p[L] && !isspace((unsigned char)p[L]) && p[L] != '/' && L < 38) L++; if (!L) break; memcpy(tok, p, L); tok[L] = 0; p += L; if (!parse_len(tok, s->fs, &a1, &p1)) { n = 0; break; } q[n++] = p1 ? -a1 : a1; }
            if (n >= 1)
            {   float r4[4]; int k; r4[0] = q[0]; r4[1] = n > 1 ? q[1] : q[0]; r4[2] = n > 2 ? q[2] : q[0]; r4[3] = n > 3 ? q[3] : (n > 1 ? q[1] : q[0]);
                for (k = 0; k < 4; k++) s->radc[k] = r4[k];
                s->hasrc = !(r4[0] == r4[1] && r4[1] == r4[2] && r4[2] == r4[3]);
                { float mx = r4[0]; for (k = 1; k < 4; k++) if (fabsf(r4[k]) > fabsf(mx)) mx = r4[k]; s->rad = mx; }
            }
        }
    }
    else if (!strcmp(name, "border-top-left-radius") || !strcmp(name, "border-top-right-radius") || !strcmp(name, "border-bottom-right-radius") || !strcmp(name, "border-bottom-left-radius"))
    {   int k = name[7] == 't' ? (name[11] == 'l' ? 0 : 1) : (name[14] == 'r' ? 2 : 3); float a1; int p1, i; char tok[40]; size_t L = 0;
        const char *p = skipws(v); while (p[L] && !isspace((unsigned char)p[L]) && L < 38) L++; memcpy(tok, p, L); tok[L] = 0;
        if (parse_len(tok, s->fs, &a1, &p1))
        {   if (!s->hasrc) for (i = 0; i < 4; i++) s->radc[i] = s->rad;
            s->radc[k] = p1 ? -a1 : a1; s->hasrc = 1;
            { float mx = s->radc[0]; for (i = 1; i < 4; i++) if (fabsf(s->radc[i]) > fabsf(mx)) mx = s->radc[i]; s->rad = mx; }
        }
    }
    else if (!strcmp(name, "text-transform")) s->ttrans = ieq(v, "uppercase") ? 1 : (ieq(v, "lowercase") ? 2 : (ieq(v, "capitalize") ? 3 : 0));
    else if (!strcmp(name, "min-height")) { if (parse_len(v, s->fs, &px, &pc) && !pc) s->minh = px; }
    else if (!strcmp(name, "column-gap")) { float a1; int p1; if (parse_len(v, s->fs, &a1, &p1)) s->gapc = a1; }
    else if (!strcmp(name, "flex-grow")) s->grow = (float)atof(v);
    else if (!strcmp(name, "flex-shrink")) s->shrink = (float)atof(v);
    else if (!strcmp(name, "flex-basis")) { float a1; int p1; if (ieq(v, "auto") || ieq(v, "content")) s->basis = -1; else if (parse_len(v, s->fs, &a1, &p1)) s->basis = p1 ? -(1000.0f + a1) : a1; }
    else if (!strcmp(name, "flex"))
    {   /* the flex shorthand, as Firefox's ParseFlex: <grow> [<shrink>] [<basis>], with the keyword forms */
        const char *p = v; float g = 0, sh = 1, bs = -1; int nnum = 0, hasb = 0;
        if (ieq(v, "none")) { g = 0; sh = 0; hasb = 1; }
        else if (ieq(v, "auto")) { g = 1; sh = 1; hasb = 1; }
        else if (ieq(v, "initial")) { g = 0; sh = 1; hasb = 1; }
        else while (*p)
        {   char tok[48]; size_t L = 0; p = skipws(p); while (p[L] && !isspace((unsigned char)p[L]) && L < 46) { if (p[L] == '(') while (p[L] && p[L] != ')') L++; if (p[L]) L++; } memcpy(tok, p, L); tok[L] = 0; p += L; if (!tok[0]) break;
            if (ieq(tok, "auto") || ieq(tok, "content")) { bs = -1; hasb = 1; }
            else if ((isdigit((unsigned char)tok[0]) || tok[0] == '.') && strspn(tok, "0123456789.") == strlen(tok)) { if (nnum == 0) g = (float)atof(tok); else if (nnum == 1) sh = (float)atof(tok); nnum++; }
            else { float a1; int p1; if (parse_len(tok, s->fs, &a1, &p1)) { bs = p1 ? -(1000.0f + a1) : a1; hasb = 1; } }
        }
        if (nnum == 1 && !hasb) { sh = 1; bs = 0; }                       /* flex: <grow> means <grow> 1 0% */
        else if (nnum >= 1 && !hasb) { bs = 0; }                          /* flex: <grow> <shrink> means basis 0% */
        s->grow = g; s->shrink = sh; s->basis = bs;
    }
    else if (!strcmp(name, "box-sizing")) { if (ieq(v, "inherit")) s->bbox = par ? par->bbox : 0; else s->bbox = (u8)ieq(v, "border-box"); }
    else if (!strcmp(name, "min-width")) { float a1; int p1; if (parse_len(v, s->fs, &a1, &p1) && !p1) s->minw = a1; }
    else if (!strcmp(name, "position")) { s->pos = ieq(v, "relative") ? 1 : ieq(v, "absolute") ? 2 : ieq(v, "fixed") ? 3 : ieq(v, "sticky") || ieq(v, "-webkit-sticky") ? 4 : 0; s->posabs = (u8)(s->pos == 2 || s->pos == 3); }
    else if (!strcmp(name, "top") || !strcmp(name, "right") || !strcmp(name, "bottom") || !strcmp(name, "left") || !strcmp(name, "inset"))
    {   int w0 = !strcmp(name, "top") ? 0 : !strcmp(name, "right") ? 1 : !strcmp(name, "bottom") ? 2 : !strcmp(name, "left") ? 3 : -1; int w1;
        if (w0 < 0)
        {   /* inset: 1-4 values, top right bottom left like margin */
            char tk[4][48]; int n = 0; const char *p = v;
            while (*p && n < 4) { size_t L = 0; p = skipws(p); while (p[L] && !isspace((unsigned char)p[L]) && L < 46) { if (p[L] == '(') while (p[L] && p[L] != ')') L++; if (p[L]) L++; } if (!L) break; memcpy(tk[n], p, L); tk[n][L] = 0; p += L; n++; }
            if (n)
            {   static const int pick[4][4] = {{0,0,0,0},{0,1,0,1},{0,1,2,1},{0,1,2,3}};
                for (w1 = 0; w1 < 4; w1++) { const char *t = tk[pick[n - 1][w1]]; if (ieq(t, "auto")) s->offk[w1] = 0; else if (parse_len(t, s->fs, &px, &pc)) { s->off[w1] = px; s->offk[w1] = pc ? 2 : 1; } }
            }
        }
        else for (w1 = 0; w1 < 4; w1++) if (w1 == w0) { if (ieq(v, "auto")) s->offk[w1] = 0; else if (parse_len(v, s->fs, &px, &pc)) { s->off[w1] = px; s->offk[w1] = pc ? 2 : 1; } }
    }
    else if (!strcmp(name, "grid-template-rows")) s->gtr = (ieq(v, "none") || !g_ca) ? NULL : arena_strndup(g_ca, v, strlen(v));
    else if (!strcmp(name, "grid-template-areas")) s->gta = (ieq(v, "none") || !g_ca) ? NULL : arena_strndup(g_ca, v, strlen(v));
    else if (!strcmp(name, "grid-auto-columns")) s->gac = g_ca ? arena_strndup(g_ca, v, strlen(v)) : NULL;
    else if (!strcmp(name, "grid-auto-rows")) s->gar = g_ca ? arena_strndup(g_ca, v, strlen(v)) : NULL;
    else if (!strcmp(name, "grid-auto-flow")) s->gflow = (u8)(strstr(v, "column") != NULL);
    else if (!strcmp(name, "grid-column")) s->gcs = g_ca ? arena_strndup(g_ca, v, strlen(v)) : NULL;
    else if (!strcmp(name, "grid-row")) s->grs = g_ca ? arena_strndup(g_ca, v, strlen(v)) : NULL;
    else if (!strcmp(name, "grid-area")) s->garea = g_ca ? arena_strndup(g_ca, v, strlen(v)) : NULL;
    else if (!strcmp(name, "grid-column-start") || !strcmp(name, "grid-column-end") || !strcmp(name, "grid-row-start") || !strcmp(name, "grid-row-end"))
    {   int col = !strncmp(name, "grid-column", 11), end = strstr(name, "-end") != NULL; const char *cur = col ? s->gcs : s->grs; char a1[64] = "auto", b1[64] = "auto", buf[160];
        if (cur) { const char *sl = strchr(cur, '/'); size_t L = sl ? (size_t)(sl - cur) : strlen(cur); if (L > 63) L = 63; memcpy(a1, cur, L); a1[L] = 0; if (sl) snprintf(b1, sizeof b1, "%s", skipws(sl + 1)); }
        if (end) snprintf(b1, sizeof b1, "%.60s", v); else snprintf(a1, sizeof a1, "%.60s", v);
        snprintf(buf, sizeof buf, "%s / %s", a1, b1); if (g_ca) { if (col) s->gcs = arena_strndup(g_ca, buf, strlen(buf)); else s->grs = arena_strndup(g_ca, buf, strlen(buf)); } }
    else if (!strcmp(name, "grid-template"))
    {   const char *sl = strchr(v, '/'); char rows[600] = "", areas[600] = ""; const char *p = v; size_t ra = 0, aa = 0; const char *cols = NULL; int q = 0;
        for (; *p && (!sl || p < sl); p++) { if (*p == '"' || *p == '\'') { q = !q; areas[aa < 590 ? aa++ : aa] = *p; } else if (q) areas[aa < 590 ? aa++ : aa] = *p; else { rows[ra < 590 ? ra++ : ra] = *p; if (*p == '\n') ; } }
        areas[aa] = 0; rows[ra] = 0; if (sl) cols = skipws(sl + 1);
        if (g_ca) { if (aa) { char *t = arena_strndup(g_ca, areas, aa); s->gta = t; } if (strchr(rows, '1') || strstr(rows, "auto") || strstr(rows, "px") || strstr(rows, "fr") || strstr(rows, "(")) s->gtr = arena_strndup(g_ca, rows, strlen(rows)); if (cols) { s->gtc = arena_strndup(g_ca, cols, strlen(cols)); } } }
    else if (!strcmp(name, "justify-items")) s->jitems = (u8)(ieq(v, "center") ? 2 : (!strcmp(v, "end") || !strcmp(v, "flex-end") || !strcmp(v, "self-end") || !strcmp(v, "right") ? 3 : (!strcmp(v, "start") || !strcmp(v, "flex-start") || !strcmp(v, "self-start") || !strcmp(v, "left") ? 1 : 0)));
    else if (!strcmp(name, "justify-self")) s->jself = (u8)(ieq(v, "center") ? 2 : (!strcmp(v, "end") || !strcmp(v, "flex-end") || !strcmp(v, "self-end") || !strcmp(v, "right") ? 3 : (!strcmp(v, "start") || !strcmp(v, "flex-start") || !strcmp(v, "self-start") || !strcmp(v, "left") ? 1 : (ieq(v, "stretch") ? 4 : 0))));
    else if (!strcmp(name, "place-items")) { const char *sp = strchr(v, ' '); s->alignit = (u8)(!strncmp(v, "center", 6) ? 2 : (!strncmp(v, "end", 3) || !strncmp(v, "flex-end", 8) ? 3 : (!strncmp(v, "start", 5) || !strncmp(v, "flex-start", 10) ? 1 : 0))); { const char *j = sp ? skipws(sp) : v; s->jitems = (u8)(!strncmp(j, "center", 6) ? 2 : (!strncmp(j, "end", 3) || !strncmp(j, "flex-end", 8) ? 3 : (!strncmp(j, "start", 5) || !strncmp(j, "flex-start", 10) ? 1 : 0))); } }
    else if (!strcmp(name, "place-self")) { const char *sp = strchr(v, ' '); s->alignself = (u8)(!strncmp(v, "center", 6) ? 2 : (!strncmp(v, "end", 3) ? 3 : (!strncmp(v, "start", 5) ? 1 : (!strncmp(v, "stretch", 7) ? 4 : 0)))); { const char *j = sp ? skipws(sp) : v; s->jself = (u8)(!strncmp(j, "center", 6) ? 2 : (!strncmp(j, "end", 3) ? 3 : (!strncmp(j, "start", 5) ? 1 : (!strncmp(j, "stretch", 7) ? 4 : 0)))); } }
    else if (!strcmp(name, "place-content")) { const char *sp = strchr(v, ' '); const char *j = sp ? skipws(sp) : v; s->justify = (u8)(!strncmp(j, "center", 6) ? 1 : (!strncmp(j, "end", 3) || !strncmp(j, "flex-end", 8) ? 2 : (!strncmp(j, "space-between", 13) ? 3 : (!strncmp(j, "space-around", 12) ? 4 : (!strncmp(j, "space-evenly", 12) ? 5 : 0))))); }
    else if (!strcmp(name, "grid-template-columns"))
    {
        const char *p = v; s->gcn = 0; s->gmin = 0; s->gtc = (ieq(v, "none") || !g_ca) ? NULL : arena_strndup(g_ca, v, strlen(v));
        if (strstr(v, "auto-fit") || strstr(v, "auto-fill")) { const char *m = strstr(v, "minmax("); float a1 = 200; int p1; if (m && parse_len(m + 7, s->fs, &a1, &p1)) {} s->gmin = a1 > 20 ? a1 : 20; s->gfit = (u8)(strstr(v, "auto-fit") != NULL); return; }
        while (*p && s->gcn < 12)
        {
            const char *e; int depth = 0; char tok[160]; size_t tl; int reps = 1, isrep = 0;
            p = skipws(p); if (!*p) break;
            e = p; while (*e && (depth > 0 || !isspace((unsigned char)*e))) { if (*e == '(') depth++; else if (*e == ')') depth--; e++; }
            tl = (size_t)(e - p); if (tl >= sizeof tok) tl = sizeof tok - 1; memcpy(tok, p, tl); tok[tl] = 0; p = e;
            { const char *t = tok;
              if (!strncasecmp(t, "repeat(", 7)) { reps = atoi(t + 7); if (reps < 1) reps = 1; if (reps > 12) reps = 12; t = strchr(t, ','); if (!t) continue; t = skipws(t + 1); isrep = 1; }
              { int i2; for (i2 = 0; i2 < reps && s->gcn < 12; i2++)
                {   /* a track: Nfr | minmax(a,b) | length | auto | percent */
                    const char *u = t; float a1 = 0; int p1 = 0, fr = 0; 
                    if (!strncasecmp(u, "minmax(", 7)) { const char *cm = strchr(u, ','); if (cm) u = skipws(cm + 1); else u += 7; }
                    { const char *z = u; while (*z && *z != ')' && *z != ' ' && *z != ',') z++; if (z > u && z[-1] == 'r' && z - 2 >= u && z[-2] == 'f') { fr = 1; a1 = (float)atof(u); } }
                    if (!fr) { if (parse_len(u, s->fs, &a1, &p1) && !p1 && a1 > 0) { } else { fr = 1; a1 = 1; } }
                    s->gcol[s->gcn] = fr ? (a1 > 0 ? a1 : 1) : a1; s->gcfr[s->gcn++] = (u8)fr; }
              }
              (void)isrep; }
        }
    }
    else if (!strcmp(name, "clear")) s->clear = ieq(v, "both") ? 3 : (ieq(v, "left") ? 1 : (ieq(v, "right") ? 2 : 0));
    else if (!strcmp(name, "float")) s->float_ = ieq(v, "left") ? 1 : (ieq(v, "right") ? 2 : 0);
    else if (!strcmp(name, "list-style-type") || !strcmp(name, "list-style"))
    {   /* counter styles as in Firefox's counterstyles.css */
        s->listtype = strstr(v, "none") ? 0 : strstr(v, "disclosure-open") ? 12 : strstr(v, "disclosure") ? 11 : strstr(v, "decimal-leading-zero") ? 9 : strstr(v, "decimal") ? 2 : strstr(v, "square") ? 3 : strstr(v, "circle") ? 4
            : (strstr(v, "lower-alpha") || strstr(v, "lower-latin")) ? 5 : (strstr(v, "upper-alpha") || strstr(v, "upper-latin")) ? 6 : strstr(v, "lower-roman") ? 7 : strstr(v, "upper-roman") ? 8 : strstr(v, "lower-greek") ? 10 : 1;
    }
    else if (!strcmp(name, "margin"))
    {   box4(v, s->fs, s->margin, &s->mauto_l, &s->mauto_r); char tk[4][24]; int n = 0; const char *q = v; while (*q && n < 4) { size_t L = 0; while (isspace((unsigned char)*q)) q++; if (!*q) break; while (*q && !isspace((unsigned char)*q) && L < 23) tk[n][L++] = *q++; tk[n][L] = 0; while (*q && !isspace((unsigned char)*q)) q++; n++; }
        if (n) { int t = !strcmp(tk[0], "auto"), bt = n == 1 ? t : (n == 2 ? t : (!strcmp(tk[2], "auto"))); s->mauto_t = (u8)t; s->mauto_b = (u8)bt; } }
    else if (!strcmp(name, "padding")) box4(v, s->fs, s->padding, NULL, NULL);
    else if (!strncmp(name, "margin-", 7) || !strncmp(name, "padding-", 8))
    {
        int pm = (name[0] == 'm'); const char *side = name + (pm ? 7 : 8); int k = !strcmp(side, "top") ? 0 : !strcmp(side, "right") ? 1 : !strcmp(side, "bottom") ? 2 : !strcmp(side, "left") ? 3 : -1;
        if (k >= 0)
        {
            if (!strncasecmp(v, "auto", 4)) { if (k == 3) s->mauto_l = 1; if (k == 1) s->mauto_r = 1; if (pm && k == 0) s->mauto_t = 1; if (pm && k == 2) s->mauto_b = 1; }
            else if (parse_len(v, s->fs, &px, &pc)) { if (!pc) { if (pm) s->margin[k] = px; else s->padding[k] = px; if (pm && k == 3) s->mauto_l = 0; if (pm && k == 1) s->mauto_r = 0; } }
        }
    }
    else if (!strcmp(name, "border") || !strcmp(name, "border-top") || !strcmp(name, "border-bottom") || !strcmp(name, "border-left") || !strcmp(name, "border-right"))
    {
        const char *p = v; float w = 3; u32 col = s->color; int none = 0;
        while (*p)
        {
            char tok[40]; size_t L = 0; p = skipws(p); while (p[L] && !isspace((unsigned char)p[L]) && L < 38) { if (p[L] == '(') while (p[L] && p[L] != ')') L++; if (p[L]) L++; } memcpy(tok, p, L); tok[L] = 0; p += L;
            if (!tok[0]) break;
            if (ieq(tok, "none") || ieq(tok, "hidden")) none = 1; else if (ieq(tok, "thin")) w = 1; else if (ieq(tok, "medium")) w = 3; else if (ieq(tok, "thick")) w = 5;
            else if (parse_len(tok, s->fs, &px, &pc)) w = px; else if (parse_color(tok, &c)) col = c;
        }
        if (none) w = 0;
        if (!strcmp(name, "border")) { int k; for (k = 0; k < 4; k++) s->bw[k] = w; } else s->bw[!strcmp(name, "border-top") ? 0 : !strcmp(name, "border-right") ? 1 : !strcmp(name, "border-bottom") ? 2 : 3] = w;
        if (!strcmp(name, "border")) { s->bc = col; s->bco = 0; } else { int k = !strcmp(name, "border-top") ? 0 : !strcmp(name, "border-right") ? 1 : !strcmp(name, "border-bottom") ? 2 : 3; s->bcs[k] = col; s->bco |= (u8)(1 << k); }
    }
    else if (!strncmp(name, "border-", 7) && (strstr(name, "-width") || strstr(name, "-style") || strstr(name, "-color")) && (!strncmp(name + 7, "top", 3) || !strncmp(name + 7, "right", 5) || !strncmp(name + 7, "bottom", 6) || !strncmp(name + 7, "left", 4)))
    {   int k = name[7] == 't' ? 0 : name[7] == 'r' ? 1 : name[7] == 'b' ? 2 : 3;
        if (strstr(name, "-width")) { if (ieq(v, "thin")) s->bw[k] = 1; else if (ieq(v, "medium")) s->bw[k] = 3; else if (ieq(v, "thick")) s->bw[k] = 5; else if (parse_len(v, s->fs, &px, &pc)) s->bw[k] = px; }
        else if (strstr(name, "-style")) { if (ieq(v, "none") || ieq(v, "hidden")) s->bw[k] = 0; }
        else if (parse_color(v, &c)) { s->bcs[k] = c; s->bco |= (u8)(1 << k); } }
    else if (!strcmp(name, "border-width")) { float t[4]; if (box4(v, s->fs, t, NULL, NULL)) memcpy(s->bw, t, sizeof t); }
    else if (!strcmp(name, "border-color"))
    {   u32 t[4]; int n = 0; const char *p = v;
        while (*p && n < 4) { char tok[48]; size_t L = 0; p = skipws(p); while (p[L] && !isspace((unsigned char)p[L]) && L < 46) { if (p[L] == '(') while (p[L] && p[L] != ')') L++; if (p[L]) L++; } memcpy(tok, p, L); tok[L] = 0; p += L; if (!tok[0]) break; if (!parse_color(tok, &t[n])) { n = 0; break; } n++; }
        if (n == 1) { s->bc = t[0]; s->bco = 0; }
        else if (n >= 2) { int k; u32 o[4]; o[0] = t[0]; o[1] = t[1]; o[2] = n > 2 ? t[2] : t[0]; o[3] = n > 3 ? t[3] : t[1]; for (k = 0; k < 4; k++) s->bcs[k] = o[k]; s->bco = 15; }
    }
    else if (!strcmp(name, "width")) { s->wx = NULL; s->wfit = 0; if (ieq(v, "auto")) s->width = -1; else if (!strncasecmp(v, "fit-content", 11) || !strncasecmp(v, "-moz-fit-content", 16) || !strncasecmp(v, "max-content", 11) || !strncasecmp(v, "-moz-max-content", 16) || !strncasecmp(v, "min-content", 11) || !strncasecmp(v, "-moz-min-content", 16)) { s->width = -1; s->wfit = 1; } else if (parse_len(v, s->fs, &px, &pc)) s->width = pc ? -(1000.0f + px) : px; else if (is_pct_math(v)) { s->wx = arena_strndup(g_ca, v, strlen(v)); s->width = -1000.0f; } }
    else if (!strcmp(name, "max-width")) { s->mwx = NULL; if (ieq(v, "none")) s->maxw = -1; else if (parse_len(v, s->fs, &px, &pc)) s->maxw = pc ? -(1000.0f + px) : px; else if (is_pct_math(v)) { s->mwx = arena_strndup(g_ca, v, strlen(v)); s->maxw = -1000.0f; } }
    else if (!strcmp(name, "height")) { if (ieq(v, "auto")) s->height = -1; s->hcont = (u8)(!strncasecmp(v, "min-content", 11) || !strncasecmp(v, "max-content", 11) || !strncasecmp(v, "fit-content", 11) || !strncasecmp(v, "-moz-fit-content", 16) || !strncasecmp(v, "-moz-min-content", 16) || !strncasecmp(v, "-moz-max-content", 16)); if (parse_len(v, s->fs, &px, &pc)) { s->height = pc ? -1000 - px : px; s->hcont = 0; } }
}

/* ------------------------------------------------------------------ parse */
/* @layer: rank of each named layer by first appearance; rules outside any layer beat every layer */
#define LAYER_NONE (1 << 20)
static int g_curlayer = LAYER_NONE, g_nlayers = 0; static char g_lnames[64][80]; static char g_lpath[160];
int g_cq_changed;
static const char *g_cq;     /* the @container condition the rules being parsed sit under */
static int layer_rank(const char *nm) { int i; for (i = 0; i < g_nlayers; i++) if (!strcmp(g_lnames[i], nm)) return i; if (g_nlayers >= 64) return 63; snprintf(g_lnames[g_nlayers], 80, "%s", nm); return g_nlayers++; }
static void sheet_add(Arena *a, Sheet *sh, Rule *r)
{
    (void)a;
    if (sh->n == sh->cap) { sh->cap = sh->cap ? sh->cap * 2 : 256; sh->rules = (Rule *)realloc(sh->rules, (size_t)sh->cap * sizeof(Rule)); }
    r->order = sh->order++; r->ua = g_in_ua; r->layer = g_curlayer; r->cq = g_cq; sh->rules[sh->n++] = *r;
}

/* CSS identifier with escapes (\: \[ \31 23 ...) and non-ASCII bytes, as nsCSSScanner::GatherEscape; returns the new index, writes the decoded name to out */
static size_t read_ident(const char *s, size_t i, size_t len, char *out, size_t max)
{
    size_t k = 0;
    while (i < len)
    {
        unsigned char c = (unsigned char)s[i];
        if (c == '\\' && i + 1 < len)
        {
            i++;
            if (isxdigit((unsigned char)s[i]))
            {   unsigned long cp = 0; int nd = 0;
                while (i < len && nd < 6 && isxdigit((unsigned char)s[i])) { cp = cp * 16 + (unsigned long)(isdigit((unsigned char)s[i]) ? s[i] - '0' : (tolower((unsigned char)s[i]) - 'a' + 10)); i++; nd++; }
                if (i < len && isspace((unsigned char)s[i])) i++;
                if (!cp || cp > 0x10FFFF) cp = 0xFFFD;
                if (k + 4 < max)
                {   if (cp < 0x80) out[k++] = (char)cp;
                    else if (cp < 0x800) { out[k++] = (char)(0xC0 | (cp >> 6)); out[k++] = (char)(0x80 | (cp & 63)); }
                    else if (cp < 0x10000) { out[k++] = (char)(0xE0 | (cp >> 12)); out[k++] = (char)(0x80 | ((cp >> 6) & 63)); out[k++] = (char)(0x80 | (cp & 63)); }
                    else { out[k++] = (char)(0xF0 | (cp >> 18)); out[k++] = (char)(0x80 | ((cp >> 12) & 63)); out[k++] = (char)(0x80 | ((cp >> 6) & 63)); out[k++] = (char)(0x80 | (cp & 63)); }
                }
            }
            else { if (k + 1 < max) out[k++] = s[i]; i++; }
            continue;
        }
        if (isalnum(c) || c == '-' || c == '_' || c >= 0x80) { if (k + 1 < max) out[k++] = (char)c; i++; continue; }
        break;
    }
    out[k] = 0; return i;
}
static int parse_selector(Arena *a, const char *s, size_t len, Simple **out, int *nout, int *spec)
{
    Simple tmp[12]; int n = 0; size_t i = 0; char comb = 0, pend = 0; *spec = 0;
    while (i < len)
    {
        Simple *sp; size_t j;
        while (i < len && isspace((unsigned char)s[i])) { if (n) comb = comb ? comb : ' '; i++; }
        if (i < len && (s[i] == '>' || s[i] == '+' || s[i] == '~')) { comb = s[i]; i++; while (i < len && isspace((unsigned char)s[i])) i++; }
        if (i >= len) break;
        if (n >= 12) return 0;
        sp = &tmp[n]; memset(sp, 0, sizeof *sp); sp->comb = n ? (comb ? comb : ' ') : 0; comb = 0;
        for (;;)
        {
            if (i >= len || isspace((unsigned char)s[i]) || s[i] == '>' || s[i] == '+' || s[i] == '~') break;
            if (s[i] == '*') { i++; continue; }
            if (s[i] == '#') { char nb[256]; j = read_ident(s, i + 1, len, nb, sizeof nb); sp->id = arena_strndup(a, nb, strlen(nb)); *spec += 10000; i = j; continue; }
            if (s[i] == '.') { char nb[256]; j = read_ident(s, i + 1, len, nb, sizeof nb); if (sp->ncls < 6) sp->cls[sp->ncls++] = arena_strndup(a, nb, strlen(nb)); *spec += 100; i = j; continue; }
            if (s[i] == '[')
            {
                j = i + 1; while (j < len && s[j] != ']') j++;
                { const char *b = s + i + 1; size_t L = j - i - 1; const char *eq = (const char *)memchr(b, '=', L);
                  size_t nl = eq ? (size_t)(eq - b) : L; u8 op = 0; if (eq && nl && (b[nl - 1] == '~' || b[nl - 1] == '^' || b[nl - 1] == '$' || b[nl - 1] == '*' || b[nl - 1] == '|')) { op = (u8)b[nl - 1]; nl--; }
                  sp->aname = arena_strndup(a, b, nl);
                  if (eq) { const char *v = eq + 1; size_t vl = (size_t)(b + L - v); if (vl && (*v == '"' || *v == '\'')) { v++; vl -= 2; if ((long)vl < 0) vl = 0; } { size_t tl = vl; while (tl && isspace((unsigned char)v[tl - 1])) tl--; if (tl >= 2 && (v[tl - 1] == 'i' || v[tl - 1] == 'I') && isspace((unsigned char)v[tl - 2]) && (vl == (size_t)(b + L - v))) { /* [a=b i] */ } }
                  { size_t tl = (size_t)(b + L - eq - 1); const char *vv = eq + 1; int ci = 0; while (tl && isspace((unsigned char)vv[tl - 1])) tl--; if (tl >= 3 && (vv[tl - 1] == 'i' || vv[tl - 1] == 'I') && isspace((unsigned char)vv[tl - 2])) { ci = 1; tl -= 2; while (tl && isspace((unsigned char)vv[tl - 1])) tl--; } if (ci) { size_t z; char *lv; if (tl && (*vv == '"' || *vv == '\'')) { vv++; tl -= 2; if ((long)tl < 0) tl = 0; } lv = arena_strndup(a, vv, tl); for (z = 0; lv[z]; z++) lv[z] = (char)tolower((unsigned char)lv[z]); sp->aval = lv; sp->aci = 1; vl = 0; v = NULL; } }
                  if (v) sp->aval = arena_strndup(a, v, vl); sp->aop = op ? op : '='; } }
                *spec += 100; i = j + 1; continue;
            }
            if (s[i] == ':')
            {
                {   size_t k = i + 1; int w = 0; if (k < len && s[k] == ':') k++;
                    if (k + 6 <= len && !strncasecmp(s + k, "before", 6) && !(k + 6 < len && (isalnum((unsigned char)s[k + 6]) || s[k + 6] == '-'))) w = 1;
                    else if (k + 5 <= len && !strncasecmp(s + k, "after", 5) && !(k + 5 < len && (isalnum((unsigned char)s[k + 5]) || s[k + 5] == '-'))) w = 2;
                    if (w) { pend = w; i = k + (w == 1 ? 6 : 5); continue; }
                }
                j = i + 1; if (j < len && s[j] == ':') { sp->never = 1; j++; }
                while (j < len && (isalnum((unsigned char)s[j]) || s[j] == '-')) j++;
                { size_t L = j - i; const char *nm = s + i; int fn = (j < len && s[j] == '(');
                  size_t as = 0, ae = 0;
                  if (fn) { int d = 1; size_t t = j + 1; as = t; while (t < len && d) { if (s[t] == '(') d++; else if (s[t] == ')') d--; t++; } ae = t - 1; }
                  if (L == 12 && !strncmp(nm, ":first-child", 12)) sp->firstchild = 1;
                  else if (L == 11 && !strncmp(nm, ":last-child", 11)) sp->lastchild = 1;
                  else if (L == 11 && !strncmp(nm, ":only-child", 11)) sp->onlychild = 1;
                  else if (L == 14 && !strncmp(nm, ":first-of-type", 14)) sp->firsttype = 1;
                  else if (L == 13 && !strncmp(nm, ":last-of-type", 13)) sp->lasttype = 1;
                  else if (L == 6 && !strncmp(nm, ":empty", 6)) sp->empty = 1;
                  else if (L == 5 && !strncmp(nm, ":root", 5)) sp->tag = "html";
                  else if (L == 8 && !strncmp(nm, ":checked", 8)) sp->pc = 1;
                  else if (L == 13 && !strncmp(nm, ":popover-open", 13)) sp->pc = 6;
                  else if (L == 9 && !strncmp(nm, ":required", 9)) sp->pc = 7;
                  else if (L == 9 && !strncmp(nm, ":optional", 9)) sp->pc = 8;
                  else if (L == 9 && !strncmp(nm, ":disabled", 9)) sp->pc = 2;
                  else if (L == 8 && !strncmp(nm, ":enabled", 8)) sp->pc = 3;
                  else if ((L == 5 && !strncmp(nm, ":link", 5)) || (L == 9 && !strncmp(nm, ":any-link", 9))) sp->pc = 4;
                  else if ((L == 11 && !strncmp(nm, ":read-write", 11)) || (L == 7 && !strncmp(nm, ":active", 7) && 0)) sp->pc = 5;
                  else if (L == 5 && !strncmp(nm, ":lang", 5) && fn) { if (!(as + 1 < len && (s[as] == 'e' || s[as] == 'E') && (s[as + 1] == 'n' || s[as + 1] == 'N'))) sp->never = 1; }
                  else if (fn && ((L == 4 && !strncmp(nm, ":not", 4)) || (L == 3 && !strncmp(nm, ":is", 3)) || (L == 6 && !strncmp(nm, ":where", 6)) || (L == 8 && !strncmp(nm, ":matches", 8))))
                  {   size_t p0 = as; int par = 0; sp->submode = (u8)(L == 4 ? 1 : 2);
                      while (p0 <= ae && sp->nsub < 24)
                      {   size_t q0 = p0; par = 0; while (q0 < ae && (par || s[q0] != ',')) { if (s[q0] == '(') par++; else if (s[q0] == ')') par--; q0++; }
                          { Simple *ss = NULL; int sn = 0, sspec = 0; if (parse_selector(a, s + p0, q0 - p0, &ss, &sn, &sspec)) { sp->sub[sp->nsub] = ss; sp->subn[sp->nsub] = sn; sp->nsub++; } else if (sp->submode == 2) { /* unparsable alternative never matches */ } }
                          p0 = q0 + 1; }
                      if (sp->submode == 2 && !sp->nsub) sp->never = 1;
                  }
                  else if (fn && L == 4 && !strncmp(nm, ":has", 4))
                  {   size_t p0 = as; sp->submode = 3;
                      while (p0 <= ae && sp->nsub < 24)
                      {   size_t q0 = p0, r0; int par = 0; char rc = ' '; while (q0 < ae && (par || s[q0] != ',')) { if (s[q0] == '(') par++; else if (s[q0] == ')') par--; q0++; }
                          r0 = p0; while (r0 < q0 && isspace((unsigned char)s[r0])) r0++; if (r0 < q0 && (s[r0] == '>' || s[r0] == '+' || s[r0] == '~')) { rc = s[r0]; r0++; }
                          { Simple *ss = NULL; int sn = 0, sspec = 0; if (parse_selector(a, s + r0, q0 - r0, &ss, &sn, &sspec)) { sp->sub[sp->nsub] = ss; sp->subn[sp->nsub] = sn; sp->subc[sp->nsub] = rc; sp->nsub++; } }
                          p0 = q0 + 1; }
                      if (!sp->nsub) sp->never = 1;
                  }
                  else if (fn && ((L == 10 && !strncmp(nm, ":nth-child", 10)) || (L == 15 && !strncmp(nm, ":nth-last-child", 15)) || (L == 12 && !strncmp(nm, ":nth-of-type", 12)) || (L == 17 && !strncmp(nm, ":nth-last-of-type", 17))))
                  {   char buf[40]; size_t bl = ae - as > 39 ? 39 : ae - as, z, w = 0; int A = 0, B = 0; memcpy(buf, s + as, bl); buf[bl] = 0;
                      for (z = 0; buf[z]; z++) if (!isspace((unsigned char)buf[z])) buf[w++] = (char)tolower((unsigned char)buf[z]); buf[w] = 0;
                      if (!strcmp(buf, "odd")) { A = 2; B = 1; } else if (!strcmp(buf, "even")) { A = 2; B = 0; }
                      else { char *n = strchr(buf, 'n'); if (n) { *n = 0; A = !buf[0] ? 1 : (!strcmp(buf, "-") ? -1 : (!strcmp(buf, "+") ? 1 : atoi(buf))); B = atoi(n + 1); } else { A = 0; B = atoi(buf); } }
                      sp->nth = (u8)(L == 10 ? 1 : (L == 15 ? 2 : (L == 17 ? 4 : 3))); sp->na = A; sp->nb = B;
                  }
                  else sp->never = 1;
                  if (fn) j = ae + 1; }
                *spec += 100; i = j; continue;
            }
            if (isalpha((unsigned char)s[i])) { j = i; while (j < len && (isalnum((unsigned char)s[j]) || s[j] == '-')) j++; { char *t = arena_strndup(a, s + i, j - i); size_t q; for (q = 0; t[q]; q++) t[q] = (char)tolower((unsigned char)t[q]); sp->tag = t; } *spec += 1; i = j; continue; }
            return 0;
        }
        n++;
        if (pend)
        {   Simple *q; if (n >= 12) return 0; q = &tmp[n]; memset(q, 0, sizeof *q); q->comb = '>'; q->tag = pend == 1 ? "::before" : "::after"; *spec += 1; n++; pend = 0; g_sawpseudo = 1; }
    }
    if (!n) return 0;
    *out = (Simple *)arena_alloc(a, (size_t)n * sizeof(Simple)); memcpy(*out, tmp, (size_t)n * sizeof(Simple)); *nout = n; return 1;
}

/* ---- media queries (Level 4 syntax: and / or / not, parenthesised conditions, range features) ---- */
static int mq_feature(const char *f, size_t L)
{
    char b[120]; const char *c, *cn; float px; int pc; int vw = g_vw, vh = g_vh; size_t k;
    if (L > 119) L = 119; memcpy(b, f, L); b[L] = 0; for (k = 0; k < L; k++) b[k] = (char)tolower((unsigned char)b[k]);
    for (c = b; *c && isspace((unsigned char)*c); c++) ;
    { const char *e = b + L; while (e > c && isspace((unsigned char)e[-1])) e--; b[e - b] = 0; }
    if (!strncmp(c, "min-width", 9) && (cn = strchr(c, ':'))) return parse_len(cn + 1, 16, &px, &pc) ? vw >= px : 1;
    if (!strncmp(c, "max-width", 9) && (cn = strchr(c, ':'))) return parse_len(cn + 1, 16, &px, &pc) ? vw <= px : 1;
    if (!strncmp(c, "min-height", 10) && (cn = strchr(c, ':'))) { g_usedvh = 1; return parse_len(cn + 1, 16, &px, &pc) ? vh >= px : 1; }
    if (!strncmp(c, "max-height", 10) && (cn = strchr(c, ':'))) { g_usedvh = 1; return parse_len(cn + 1, 16, &px, &pc) ? vh <= px : 1; }
    if (!strncmp(c, "width", 5) && (cn = strchr(c, ':'))) return parse_len(cn + 1, 16, &px, &pc) ? vw == (int)px : 1;
    if (!strncmp(c, "height", 6) && (cn = strchr(c, ':'))) { g_usedvh = 1; return parse_len(cn + 1, 16, &px, &pc) ? vh == (int)px : 1; }
    if (strstr(c, "width") || strstr(c, "height"))      /* range syntax: (400px <= width <= 800px), (width >= 600px) */
    {   int isw = strstr(c, "width") != NULL; float cur = (float)(isw ? vw : vh); const char *w = strstr(c, isw ? "width" : "height"); int ok = 1;
        const char *op; float v;
        for (op = c; op < w; op++) if (*op == '<' || *op == '>' || *op == '=')   /* left of the name:  value <op> width */
        {   int lt = *op == '<', eq = op[1] == '='; const char *vv = op + 1 + eq; if (!parse_len(c, 16, &v, &pc)) break;
            ok = ok && (lt ? (eq ? v <= cur : v < cur) : (eq ? v >= cur : v > cur)); break; }
        for (op = w + (isw ? 5 : 6); *op; op++) if (*op == '<' || *op == '>' || *op == '=')   /* right: width <op> value */
        {   int lt = *op == '<', eq = op[1] == '='; const char *vv = op + 1 + eq; if (!parse_len(vv, 16, &v, &pc)) break;
            if (*op == '=' && !eq) ok = ok && cur == v; else ok = ok && (lt ? (eq ? cur <= v : cur < v) : (eq ? cur >= v : cur > v)); break; }
        return ok; }
    if (strstr(c, "prefers-color-scheme")) return strstr(c, "dark") ? 0 : 1;
    if (strstr(c, "prefers-contrast")) return strstr(c, "no-preference") ? 1 : 0;
    if (strstr(c, "prefers-reduced-motion")) return strstr(c, "reduce") ? 0 : 1;
    if (strstr(c, "prefers-reduced-transparency") || strstr(c, "prefers-reduced-data")) return strstr(c, "no-preference") ? 1 : 0;
    if (strstr(c, "forced-colors") || strstr(c, "inverted-colors")) return strstr(c, "none") ? 1 : 0;
    if (strstr(c, "hover") || strstr(c, "pointer")) return strstr(c, "none") || strstr(c, "coarse") ? 0 : 1;
    if (strstr(c, "orientation")) return strstr(c, "portrait") ? vw < vh : vw >= vh;
    if (strstr(c, "display-mode")) return strstr(c, "browser") ? 1 : 0;
    if (strstr(c, "scripting")) return strstr(c, "none") ? 0 : 1;
    if (strstr(c, "min-resolution") || strstr(c, "min-device-pixel-ratio")) { const char *q = strchr(c, ':'); float r = q ? (float)atof(q + 1) : 1; return strstr(c, "dpi") ? r <= 96 : (strstr(c, "dppx") || strstr(c, "device-pixel-ratio") ? r <= 1 : 1); }
    if (strstr(c, "max-resolution") || strstr(c, "max-device-pixel-ratio")) return 1;
    if (strstr(c, "monochrome")) return 0;
    if (strstr(c, "-webkit-transform-3d") || strstr(c, "color") || strstr(c, "grid") || strstr(c, "update")) return 1;
    return 0;
}
static int mq_cond(const char *q, size_t L);
/* one "(...)" or a media type word; *used = chars consumed */
static int mq_term(const char *q, size_t L, size_t *used)
{
    size_t i = 0; while (i < L && isspace((unsigned char)q[i])) i++;
    if (i < L && q[i] == '(')
    {   size_t s = i + 1; int d = 1; i++; while (i < L && d) { if (q[i] == '(') d++; else if (q[i] == ')') d--; i++; }
        *used = i; { size_t e = i - 1; /* inner */
            { size_t k = s; while (k < e && isspace((unsigned char)q[k])) k++;
              if (k < e && (q[k] == '(' || !strncasecmp(q + k, "not", 3))) return mq_cond(q + s, e - s); }
            return mq_feature(q + s, e - s); } }
    { size_t s = i; while (i < L && (isalnum((unsigned char)q[i]) || q[i] == '-')) i++; *used = i;
      if (i - s == 6 && !strncasecmp(q + s, "screen", 6)) return 1; if (i - s == 3 && !strncasecmp(q + s, "all", 3)) return 1;
      if (i - s == 5 && !strncasecmp(q + s, "print", 5)) return 0; if (i - s == 6 && !strncasecmp(q + s, "speech", 6)) return 0;
      return 0; }
}
static int mq_cond(const char *q, size_t L)
{
    size_t i = 0, u; int neg = 0, r, first = 1, res = 1;
    while (i < L && isspace((unsigned char)q[i])) i++;
    if (L - i >= 3 && !strncasecmp(q + i, "not", 3) && !isalnum((unsigned char)q[i + 3])) { neg = 1; i += 3; }
    else if (L - i >= 4 && !strncasecmp(q + i, "only", 4) && !isalnum((unsigned char)q[i + 4])) i += 4;
    r = mq_term(q + i, L - i, &u); i += u; res = r;
    for (;;)
    {   int isor;
        while (i < L && isspace((unsigned char)q[i])) i++;
        if (i >= L) break;
        if (L - i >= 3 && !strncasecmp(q + i, "and", 3) && !isalnum((unsigned char)q[i + 3])) { isor = 0; i += 3; }
        else if (L - i >= 2 && !strncasecmp(q + i, "or", 2) && !isalnum((unsigned char)q[i + 2])) { isor = 1; i += 2; }
        else break;
        r = mq_term(q + i, L - i, &u); i += u; res = isor ? (res || r) : (res && r); first = 0;
    }
    (void)first; return neg ? !res : res;
}
static int media_ok(const char *q, size_t L)
{
    size_t i = 0, s = 0; int d = 0, any = 0;
    while (L && isspace((unsigned char)*q)) { q++; L--; }
    if (!L) return 1;
    for (i = 0; i <= L; i++)
    {   if (i < L && q[i] == '(') d++; else if (i < L && q[i] == ')') d--;
        if (i == L || (q[i] == ',' && !d)) { if (mq_cond(q + s, i - s)) any = 1; s = i + 1; } }
    return any;
}


/* ---- @font-face (cf. gfx/thebes gfxUserFontSet / FontFaceSet): faces are registered while sheets are parsed, the platform fetches the
   font files once (mer_each_face), mer_face_loaded() hands over the decoded font, and styles pick a face by family / weight / italic ---- */
typedef struct WFace { char fam[64]; char *url; u8 bold, italic, req; int famid, fontid; } WFace;
#define MAXFACE 96
static WFace faces[MAXFACE]; static int nfaces, nfamn; static char famn[MAXFACE][64];
static int famid_of(const char *nm, int create)
{
    int i; for (i = 0; i < nfamn; i++) if (!strcmp(famn[i], nm)) return i + 1;
    if (!create || nfamn >= MAXFACE) return 0;
    snprintf(famn[nfamn], 64, "%s", nm); return ++nfamn;
}
/* the SanpOS interface font: Open Sans Regular and Bold (SIL OFL 1.1, core/fonts/LICENSE-OpenSans.txt) is built in as the family "Open Sans",
   so Meridien's own pages (start, settings, history, bookmarks) use it with no download; a site that asks for "Open Sans" gets it too */
#include "uifonts_data.h"
static int ui_fid[2];
static void builtin_faces(void)
{
    static int done; int k, id = famid_of("open sans", 1);
    if (done) return; done = 1;
    for (k = 0; k < 2 && id && nfaces < MAXFACE; k++)
    {
        const unsigned char *d = k ? mer_osans_bold : mer_osans_reg; size_t n = k ? sizeof mer_osans_bold : sizeof mer_osans_reg; int fid = mer_webfont_add(d, n); WFace *f;
        if (!fid) continue;
        ui_fid[k] = fid;
        f = &faces[nfaces++]; memset(f, 0, sizeof *f); snprintf(f->fam, sizeof f->fam, "open sans"); f->url = strdup(k ? "#builtin:open sans:bold" : "#builtin:open sans:regular");
        f->bold = (u8)k; f->italic = 0; f->famid = id; f->fontid = fid; f->req = 1;
    }
}
int mer_ui_style(int bold) { builtin_faces(); return (ui_fid[bold ? 1 : 0] << 8) | (bold ? 1 : 0); }     /* style code for mer_draw_text: the built-in Open Sans */
int mer_webfam(const char *v)
{
    const char *p = v; builtin_faces(); if (!nfaces) return 0;
    while (*p)
    {
        char tok[64]; size_t L = 0; int id;
        while (*p == ' ' || *p == ',' || *p == '\t') p++;
        if (*p == '"' || *p == '\'') { char q = *p++; while (*p && *p != q && L < 62) { tok[L++] = (char)tolower((unsigned char)*p); p++; } if (*p) p++; }
        else while (*p && *p != ',' && L < 62) { if (*p == '\\' && p[1]) p++; tok[L++] = (char)tolower((unsigned char)*p); p++; }    /* an unquoted name may escape its spaces: Font Awesome\ 7\ Free */
        while (L && tok[L - 1] == ' ') L--; tok[L] = 0;
        if ((id = famid_of(tok, 0)) != 0) return id;
        while (*p && *p != ',') p++;
    }
    return 0;
}
int mer_face_pick(int famid, int bold, int italic)
{
    int i, best = 0, bs = 99;
    for (i = 0; i < nfaces; i++)
    {
        int sc; if (faces[i].famid != famid || !faces[i].fontid) continue;
        sc = (faces[i].bold == 2 ? 0 : (faces[i].bold != (bold != 0)) * 2) + (faces[i].italic != (italic != 0));
        if (sc < bs) { bs = sc; best = faces[i].fontid; }
    }
    return best;
}
void mer_each_face(void (*cb)(int idx, const char *url, void *u), void *u)
{
    int i; for (i = 0; i < nfaces; i++) if (!faces[i].fontid && !faces[i].req && faces[i].url) { faces[i].req = 1; cb(i, faces[i].url, u); }
}
void mer_face_loaded(int idx, int fontid) { if (idx >= 0 && idx < nfaces) faces[idx].fontid = fontid; }
static int b64v(int c) { if (c >= 'A' && c <= 'Z') return c - 'A'; if (c >= 'a' && c <= 'z') return c - 'a' + 26; if (c >= '0' && c <= '9') return c - '0' + 52; if (c == '+' || c == '-') return 62; if (c == '/' || c == '_') return 63; return -1; }

static void parse_sheet(Arena *a, Sheet *sh, const char *css, size_t n);

static Decl *parse_decls(Arena *a, const char *s, size_t len, int *nout)
{
    int cap = 8, n = 0; Decl *d = (Decl *)arena_alloc(a, (size_t)cap * sizeof(Decl)); size_t i = 0;
    {   size_t k; int has = 0; for (k = 0; k + 1 < len; k++) if (s[k] == '/' && s[k + 1] == '*') { has = 1; break; }
        if (has)        /* comments may sit anywhere in a block: blank them out first (strings keep their /* untouched) */
        {   char *cp = (char *)arena_alloc(a, len + 1); char q = 0; memcpy(cp, s, len); cp[len] = 0;
            for (k = 0; k < len; k++)
            {   if (q) { if (cp[k] == '\\' && k + 1 < len) k++; else if (cp[k] == q) q = 0; continue; }
                if (cp[k] == '"' || cp[k] == '\'') { q = cp[k]; continue; }
                if (k + 1 < len && cp[k] == '/' && cp[k + 1] == '*') { size_t e = k + 2; while (e + 1 < len && !(cp[e] == '*' && cp[e + 1] == '/')) e++; e = e + 1 < len ? e + 2 : len; while (k < e) cp[k++] = ' '; k--; } }
            s = cp; } }
    while (i < len)
    {
        size_t ns, ne, vs, ve; int imp = 0;
        while (i < len && (isspace((unsigned char)s[i]) || s[i] == ';')) i++;
        if (i >= len) break;
        ns = i; while (i < len && s[i] != ':' && s[i] != ';') i++;
        if (i >= len || s[i] != ':') continue;
        ne = i; while (ne > ns && isspace((unsigned char)s[ne - 1])) ne--;
        i++; vs = i; { int par = 0; char q = 0; while (i < len && (par || q || s[i] != ';')) { if (q) { if (s[i] == q) q = 0; } else if (s[i] == '"' || s[i] == '\'') q = s[i]; else if (s[i] == '(') par++; else if (s[i] == ')' && par) par--; i++; } }
        ve = i; while (ve > vs && isspace((unsigned char)s[ve - 1])) ve--;
        if (ve - vs >= 10 && !strncasecmp(s + ve - 10, "!important", 10)) { imp = 1; ve -= 10; while (ve > vs && isspace((unsigned char)s[ve - 1])) ve--; }
        if (n == cap) { Decl *nd = (Decl *)arena_alloc(a, (size_t)cap * 2 * sizeof(Decl)); memcpy(nd, d, (size_t)n * sizeof(Decl)); d = nd; cap *= 2; }
        { char *nm = arena_strndup(a, s + ns, ne - ns); size_t q; if (!(nm[0] == '-' && nm[1] == '-')) for (q = 0; nm[q]; q++) nm[q] = (char)tolower((unsigned char)nm[q]); d[n].name = nm; }       /* custom property names are case-sensitive */
        d[n].value = arena_strndup(a, s + vs, ve - vs); d[n].imp = (u8)imp; n++;
    }
    *nout = n; return d;
}


static void parse_sheet(Arena *a, Sheet *sh, const char *css, size_t n);
/* CSS nesting: split a rule body into its own declarations and its nested rules; each nested rule is rewritten against the parent
   selector ("&" replaced, otherwise "parent child") and parsed as an ordinary rule. */
static void nest_join(char **out, size_t *len, size_t *cap, const char *s, size_t n)
{ if (*len + n + 1 > *cap) { *cap = (*len + n + 1) * 2; *out = (char *)realloc(*out, *cap); } memcpy(*out + *len, s, n); *len += n; (*out)[*len] = 0; }
static void nest_rewrite(char **out, size_t *len, size_t *cap, const char *par, size_t pn, const char *child, size_t cn)
{
    size_t p = 0;
    while (p < pn)
    {   size_t q = p, k; int pd = 0; while (q < pn && (pd || par[q] != ',')) { if (par[q] == '(') pd++; else if (par[q] == ')' && pd) pd--; q++; }
        { size_t cp = 0;
          while (cp < cn)
          {   size_t cq = cp; int cd = 0; int amp = 0; while (cq < cn && (cd || child[cq] != ',')) { if (child[cq] == '(') cd++; else if (child[cq] == ')' && cd) cd--; if (child[cq] == '&') amp = 1; cq++; }
              if (*len) nest_join(out, len, cap, ",", 1);
              if (amp) { for (k = cp; k < cq; k++) { if (child[k] == '&') nest_join(out, len, cap, par + p, q - p); else nest_join(out, len, cap, child + k, 1); } }
              else { nest_join(out, len, cap, par + p, q - p); nest_join(out, len, cap, " ", 1); nest_join(out, len, cap, child + cp, cq - cp); }
              cp = cq + 1; } }
        p = q + 1; }
}
static void parse_nested(Arena *a, Sheet *sh, const char *sel, size_t sn, const char *body, size_t bn, const char **dtxt, size_t *dlen)
{
    char *dec = (char *)arena_alloc(a, bn + 2); size_t dl = 0, i = 0;
    while (i < bn)
    {
        size_t st = i; int pd = 0; char qt = 0;
        while (i < bn && isspace((unsigned char)body[i])) i++;
        st = i;
        while (i < bn)
        {   char ch = body[i];
            if (qt) { if (ch == qt) qt = 0; i++; continue; }
            if (ch == '"' || ch == '\'') { qt = ch; i++; continue; }
            if (ch == '(') pd++; else if (ch == ')' && pd) pd--;
            if (!pd && (ch == ';' || ch == '{')) break;
            i++;
        }
        if (i < bn && body[i] == '{')
        {   size_t hs = st, he = i, bs2, be2; int depth = 1; bs2 = ++i; while (i < bn && depth) { if (body[i] == '{') depth++; else if (body[i] == '}') depth--; i++; } be2 = i - 1;
            { char *out = NULL; size_t ol = 0, oc = 0;
              while (he > hs && isspace((unsigned char)body[he - 1])) he--;
              if (body[hs] == '@')
              {   nest_join(&out, &ol, &oc, body + hs, he - hs); nest_join(&out, &ol, &oc, "{", 1);
                  { char *sl = NULL; size_t sll = 0, slc = 0; nest_rewrite(&sl, &sll, &slc, sel, sn, "&", 1); nest_join(&out, &ol, &oc, sl, sll); free(sl); }
                  nest_join(&out, &ol, &oc, "{", 1); nest_join(&out, &ol, &oc, body + bs2, be2 - bs2); nest_join(&out, &ol, &oc, "}}", 2); }
              else
              {   nest_rewrite(&out, &ol, &oc, sel, sn, body + hs, he - hs); nest_join(&out, &ol, &oc, "{", 1); nest_join(&out, &ol, &oc, body + bs2, be2 - bs2); nest_join(&out, &ol, &oc, "}", 1); }
              { char *keep = arena_strndup(a, out, ol); free(out); parse_sheet(a, sh, keep, ol); } }
        }
        else { size_t e = i < bn ? i + 1 : i; memcpy(dec + dl, body + st, e - st); dl += e - st; if (i < bn) i++; }
    }
    dec[dl] = 0; *dtxt = dec; *dlen = dl;
}

static void face_register(Arena *a, const char *blk, size_t len)
{
    int nd, i, bold = 0, italic = 0, famid = 0; Decl *d = parse_decls(a, blk, len, &nd); char fam[64] = ""; const char *src = NULL;
    for (i = 0; i < nd; i++)
    {
        const char *nm = d[i].name, *v = d[i].value;
        if (!strcasecmp(nm, "font-family")) { const char *p = skipws(v); char q = (*p == '"' || *p == '\'') ? *p++ : 0; size_t L = 0; while (*p && L < 62 && ((q && *p != q) || (!q && *p != ',' && *p != ';'))) { if (*p == '\\' && p[1]) p++; fam[L++] = (char)tolower((unsigned char)*p); p++; } while (L && fam[L - 1] == ' ') L--; fam[L] = 0; }
        else if (!strcasecmp(nm, "font-weight")) { int n1 = 0, n2 = 0; const char *p = v; if (strcasestr(v, "bold")) bold = 1; else { while (*p && !isdigit((unsigned char)*p)) p++; if (*p) { n1 = atoi(p); while (isdigit((unsigned char)*p)) p++; while (*p == ' ') p++; if (isdigit((unsigned char)*p)) n2 = atoi(p); } if (n2 && n2 != n1) bold = 2; else if (n1 >= 600) bold = 1; } }
        else if (!strcasecmp(nm, "font-style")) italic = strcasestr(v, "italic") || strcasestr(v, "oblique");
        else if (!strcasecmp(nm, "src")) src = v;
    }
    if (!fam[0] || !src) return;
    famid = famid_of(fam, 1); if (!famid) return;
    {   const char *p = src;
        while ((p = strcasestr(p, "url(")) != NULL)
        {
            char q = 0; const char *u0, *u1, *after; char hint[24] = ""; size_t ul, hl = 0; int ok = 1;
            p += 4; while (*p == ' ') p++;
            if (*p == '"' || *p == '\'') q = *p++;
            u0 = p; while (*p && (q ? *p != q : (*p != ')' && *p != ' '))) p++; u1 = p; if (q && *p) p++; while (*p == ' ') p++; if (*p == ')') p++;
            ul = (size_t)(u1 - u0); after = p; while (*after == ' ') after++;
            if (!strncasecmp(after, "format(", 7)) { const char *h = after + 7; while (*h == ' ' || *h == '"' || *h == '\'') h++; while (*h && *h != '"' && *h != '\'' && *h != ')' && hl < 22) hint[hl++] = (char)tolower((unsigned char)*h++); hint[hl] = 0; }
            if (strstr(hint, "embedded") || strstr(hint, "svg")) ok = 0;
            { size_t k = ul; while (k > 0 && u0[k - 1] != '?' && u0[k - 1] != '#' && u0[k - 1] != '.') k--; if (k && u0[k - 1] != '.') { size_t e = k - 1; while (e > 0 && u0[e - 1] != '.') e--; k = e; }
              if (k > 0 && u0[k - 1] == '.') { const char *ex = u0 + k; size_t el = ul - k; { size_t z; for (z = 0; z < el; z++) if (ex[z] == '?' || ex[z] == '#') { el = z; break; } }
                  if (el == 3 && (!strncasecmp(ex, "eot", 3) || !strncasecmp(ex, "svg", 3))) ok = 0; } }
            if (!ok || !ul) continue;
            if (nfaces >= MAXFACE) return;
            {   char *key; WFace *f; int fontid = 0, k;
                if (ul > 5 && !strncasecmp(u0, "data:", 5))
                {
                    const char *comma = (const char *)memchr(u0, ',', ul); size_t bl, z, kk = 0; unsigned char *buf; int acc = 0, bits = 0;
                    if (!comma || !memchr(u0, ';', (size_t)(comma - u0))) return;
                    bl = ul - (size_t)(comma + 1 - u0); key = (char *)malloc(96); if (!key) return;
                    snprintf(key, 96, "#data:%lu:%.30s:%.24s", (unsigned long)bl, comma + 1 + (bl > 30 ? 40 : 0), comma + 1 + (bl > 24 ? bl - 24 : 0));
                    for (k = 0; k < nfaces; k++) if (faces[k].famid == famid && faces[k].url && !strcmp(faces[k].url, key)) { free(key); return; }
                    buf = (unsigned char *)malloc(bl * 3 / 4 + 8); if (!buf) { free(key); return; }
                    for (z = 0; z < bl; z++) { int vv = b64v((unsigned char)comma[1 + z]); if (vv < 0) continue; acc = (acc << 6) | vv; bits += 6; if (bits >= 8) { bits -= 8; buf[kk++] = (unsigned char)(acc >> bits); acc &= (1 << bits) - 1; } }
                    fontid = mer_webfont_add(buf, kk); free(buf);
                    if (!fontid) { free(key); continue; }
                }
                else { key = (char *)malloc(ul + 1); if (!key) return; memcpy(key, u0, ul); key[ul] = 0;
                    for (k = 0; k < nfaces; k++) if (faces[k].famid == famid && faces[k].bold == bold && faces[k].italic == italic && faces[k].url && !strcmp(faces[k].url, key)) { free(key); return; } }
                f = &faces[nfaces++]; memset(f, 0, sizeof *f); snprintf(f->fam, sizeof f->fam, "%s", fam); f->url = key; f->bold = (u8)bold; f->italic = (u8)italic; f->famid = famid; f->fontid = fontid; f->req = fontid ? 1 : 0;
                return;
            }
        }
    }
}

static void parse_sheet(Arena *a, Sheet *sh, const char *css, size_t n)
{
    size_t i = 0;
    while (i < n)
    {
        size_t ss, se, bs, be; int depth;
        while (i < n && isspace((unsigned char)css[i])) i++;
        if (i + 1 < n && css[i] == '/' && css[i + 1] == '*') { const char *e = strstr(css + i + 2, "*/"); i = e ? (size_t)(e - css) + 2 : n; continue; }
        if (i + 3 < n && !strncmp(css + i, "<!--", 4)) { i += 4; continue; }
        if (i + 2 < n && !strncmp(css + i, "-->", 3)) { i += 3; continue; }
        if (i >= n) break;
        ss = i;
        if (css[i] == '@')
        {
            size_t hs = i; while (i < n && css[i] != '{' && css[i] != ';') i++;
            if (i >= n) break;
            if (css[i] == ';')
            {
                if (!strncasecmp(css + hs, "@layer", 6)) { size_t p = hs + 6; while (p < i) { size_t q; char nm[80]; while (p < i && (isspace((unsigned char)css[p]) || css[p] == ',')) p++; q = p; while (q < i && css[q] != ',' && !isspace((unsigned char)css[q])) q++; if (q > p && q - p < 70) { snprintf(nm, sizeof nm, "%s%s%.*s", g_lpath, g_lpath[0] ? "." : "", (int)(q - p), css + p); layer_rank(nm); } p = q; } }
                i++; continue;
            }
            se = i; bs = ++i; depth = 1; while (i < n && depth) { if (css[i] == '{') depth++; else if (css[i] == '}') depth--; i++; } be = i - 1;
            if (!strncasecmp(css + hs, "@layer", 6))
            {   char nm[80], sv[160]; int svl = g_curlayer; size_t p = hs + 6, q; while (p < se && isspace((unsigned char)css[p])) p++; q = p; while (q < se && !isspace((unsigned char)css[q])) q++;
                snprintf(sv, sizeof sv, "%s", g_lpath);
                if (q > p && q - p < 70) snprintf(nm, sizeof nm, "%s%s%.*s", g_lpath, g_lpath[0] ? "." : "", (int)(q - p), css + p); else snprintf(nm, sizeof nm, "%s%s#anon%d", g_lpath, g_lpath[0] ? "." : "", sh->n);
                g_curlayer = layer_rank(nm); snprintf(g_lpath, sizeof g_lpath, "%s", nm);
                parse_sheet(a, sh, css + bs, be - bs);
                g_curlayer = svl; snprintf(g_lpath, sizeof g_lpath, "%s", sv);
            }
            else if (!strncasecmp(css + hs, "@container", 10))
            {   const char *sv = g_cq; size_t L = se - hs - 10; char *cp = (char *)arena_alloc(a, L + 1); memcpy(cp, css + hs + 10, L); cp[L] = 0; g_cq = cp;
                parse_sheet(a, sh, css + bs, be - bs); g_cq = sv; }
            else if (!strncasecmp(css + hs, "@font-face", 10)) face_register(a, css + bs, be - bs);
            else if (!strncasecmp(css + hs, "@media", 6) && media_ok(css + hs + 6, se - hs - 6)) parse_sheet(a, sh, css + bs, be - bs);
            else if (!strncasecmp(css + hs, "@supports", 9) && strncasecmp(skipws(css + hs + 9), "not", 3)) parse_sheet(a, sh, css + bs, be - bs);
            continue;
        }
        while (i < n && css[i] != '{') i++;
        if (i >= n) break;
        se = i; bs = ++i; depth = 1; while (i < n && depth) { if (css[i] == '{') depth++; else if (css[i] == '}') depth--; i++; } be = i - 1;
        {   /* selector groups */
            Rule r; int nd; Decl *ds; size_t p = ss;
            if (memchr(css + bs, '{', be - bs)) { const char *dtxt; size_t dlen; parse_nested(a, sh, css + ss, se - ss, css + bs, be - bs, &dtxt, &dlen); ds = parse_decls(a, dtxt, dlen, &nd); }
            else ds = parse_decls(a, css + bs, be - bs, &nd);
            while (p < se)
            {
                size_t q = p; int pd = 0; while (q < se && (pd || css[q] != ',')) { if (css[q] == '(') pd++; else if (css[q] == ')' && pd) pd--; q++; }
                memset(&r, 0, sizeof r);
                if (parse_selector(a, css + p, q - p, &r.sel, &r.nsel, &r.spec)) { r.decls = ds; r.ndecls = nd; sheet_add(a, sh, &r); }
                p = q + 1;
            }
        }
    }
}

/* ------------------------------------------------------------------ matching */
static int has_class(const MNode *e, const char *c)
{
    const char *v = node_attr(e, "class"); size_t L = strlen(c); if (!v) return 0;
    while (*v) { const char *w; v = skipws(v); w = v; while (*v && !isspace((unsigned char)*v)) v++; if ((size_t)(v - w) == L && !strncmp(w, c, L)) return 1; }
    return 0;
}

/* @container: a size query against the nearest ancestor that is a container (Firefox evaluates these during reflow, restyling when the container's width changes) */
static float cq_len(const char *p, const char **end)
{   char *e; float v = (float)strtod(p, &e); if (!strncasecmp(e, "rem", 3) || !strncasecmp(e, "em", 2)) { v *= 16; e += (e[1] == 'e' ? 2 : 3); } else if (!strncasecmp(e, "px", 2)) e += 2; else if (!strncasecmp(e, "vw", 2)) e += 2; if (end) *end = e; return v; }
static int cq_one(const char *q, size_t L, float w)
{   char b[160]; const char *p; int res = 1; if (L > 150) L = 150; memcpy(b, q, L); b[L] = 0; p = b;
    for (;;)
    {   const char *o = strchr(p, '('), *cl; char t[100]; size_t n; int ok = 1;
        if (!o) break; cl = strchr(o, ')'); if (!cl) break; n = (size_t)(cl - o - 1); if (n > 98) n = 98; memcpy(t, o + 1, n); t[n] = 0;
        { char *x = t; while (*x == ' ') x++;
          if (!strncasecmp(x, "min-width", 9) || !strncasecmp(x, "min-inline-size", 15)) { char *cc = strchr(x, ':'); if (cc) ok = w >= cq_len(skipws(cc + 1), NULL); }
          else if (!strncasecmp(x, "max-width", 9) || !strncasecmp(x, "max-inline-size", 15)) { char *cc = strchr(x, ':'); if (cc) ok = w <= cq_len(skipws(cc + 1), NULL); }
          else if (!strncasecmp(x, "width", 5) || !strncasecmp(x, "inline-size", 11))
          {   char *r = x + (x[0] == 'w' ? 5 : 11); r = (char *)skipws(r);
              if (*r == ':') ok = w == cq_len(skipws(r + 1), NULL);
              else { int ge = r[0] == '>', le = r[0] == '<', eq = r[1] == '='; float v = cq_len(skipws(r + 1 + eq), NULL); ok = ge ? (eq ? w >= v : w > v) : le ? (eq ? w <= v : w < v) : w == v; } }
          else if (isdigit((unsigned char)*x) || *x == '.')
          {   const char *e1; float lo = cq_len(x, &e1); const char *r = skipws(e1); int le = r[0] == '<', eq = r[1] == '='; const char *wd = skipws(r + 1 + eq);
              if (!strncasecmp(wd, "width", 5) || !strncasecmp(wd, "inline-size", 11))
              {   const char *r2 = wd + (wd[0] == 'w' ? 5 : 11); r2 = skipws(r2); ok = le ? (eq ? lo <= w : lo < w) : (eq ? lo >= w : lo > w);
                  if (*r2 == '<' || *r2 == '>') { int le2 = r2[0] == '<', eq2 = r2[1] == '='; float hi = cq_len(skipws(r2 + 1 + eq2), NULL); ok = ok && (le2 ? (eq2 ? w <= hi : w < hi) : (eq2 ? w >= hi : w > hi)); } } }
        }
        if (!ok) { res = 0; }
        p = cl + 1;
    }
    { const char *nt = skipws(q); if (!strncasecmp(nt, "not", 3) && !isalnum((unsigned char)nt[3]) && nt[3] != '-') res = !res; }
    return res;
}
static int cq_ok(const MNode *e, const char *cq)
{   const MNode *a; const char *q = skipws(cq); char name[64]; size_t nl = 0;
    while (*q && *q != '(' && !isspace((unsigned char)*q) && nl < 63) name[nl++] = *q++; name[nl] = 0;
    if (!strcasecmp(name, "not") || !strcasecmp(name, "and")) { name[0] = 0; q = skipws(cq); }
    for (a = e->parent; a; a = a->parent)
    {   if (a->type != 1 || !a->style || !a->style->ctype) continue;
        if (name[0] && !(a->style->cname && strstr(a->style->cname, name))) continue;
        { float w = a->cqw > 0 ? (float)a->cqw : 1000.0f; return cq_one(q, strlen(q), w); } }
    return 0;
}

static int match_from(const Rule *r, int k, const MNode *e);
static int nth_ok(const Simple *s, const MNode *e)
{
    int idx = 1; const MNode *p;
    if (s->nth == 2) { for (p = e->next; p; p = p->next) if (p->type == 1) idx++; }
    else if (s->nth == 4) { for (p = e->next; p; p = p->next) if (p->type == 1 && !strcmp(p->tag, e->tag)) idx++; }
    else for (p = e->prev; p; p = p->prev) if (p->type == 1 && (s->nth != 3 || !strcmp(p->tag, e->tag))) idx++;
    if (s->na == 0) return idx == s->nb;
    { int d = idx - s->nb; if (d % s->na) return 0; return d / s->na >= 0; }
}
static int match_from(const Rule *r, int k, const MNode *e);
static int has_match(const Simple *s, const MNode *e)
{   int i, budget = 3000;
    for (i = 0; i < s->nsub; i++)
    {   Rule rr; const MNode *c; char rc = s->subc[i]; memset(&rr, 0, sizeof rr); rr.sel = s->sub[i]; rr.nsel = s->subn[i];
        if (rc == '+' || rc == '~')
        {   for (c = e->next; c; c = c->next) { if (c->type != 1 || c->pseudo) continue; if (match_from(&rr, rr.nsel - 1, c)) return 1; if (rc == '+') break; }
            continue; }
        {   const MNode *n = e->first;    /* depth-first over the descendants (children only for '>' with a single compound) */
            while (n && budget-- > 0)
            {   if (n->type == 1 && !n->pseudo && match_from(&rr, rr.nsel - 1, n)) return 1;
                if (rc == '>' && rr.nsel == 1) { n = n->next; continue; }
                if (n->first) n = n->first; else { while (n && n != e && !n->next) n = n->parent; if (!n || n == e) break; n = n->next; } }
        }
    }
    return 0;
}
static int match_simple(const Simple *s, const MNode *e)
{
    int i;
    if (s->never) return 0;
    if (e->pseudo && !s->tag) return 0;
    if (s->tag && strcmp(s->tag, e->tag)) return 0;
    if (s->id) { const char *v = node_attr(e, "id"); if (!v || strcmp(v, s->id)) return 0; }
    for (i = 0; i < s->ncls; i++) if (!has_class(e, s->cls[i])) return 0;
    if (s->aname)
    {
        const char *v = node_attr(e, s->aname); size_t vl, al; char lowv[512];
        if (!v) return 0;
        if (s->aci) { size_t z; for (z = 0; v[z] && z < sizeof lowv - 1; z++) lowv[z] = (char)tolower((unsigned char)v[z]); lowv[z] = 0; v = lowv; }
        if (s->aval)
        {
            vl = strlen(v); al = strlen(s->aval);
            switch (s->aop)
            {
                case '=': if (strcmp(v, s->aval)) return 0; break;
                case '^': if (strncmp(v, s->aval, al)) return 0; break;
                case '$': if (vl < al || strcmp(v + vl - al, s->aval)) return 0; break;
                case '*': if (!strstr(v, s->aval)) return 0; break;
                case '~': { int ok = 0; const char *p = v; while (*p) { const char *w; p = skipws(p); w = p; while (*p && !isspace((unsigned char)*p)) p++; if ((size_t)(p - w) == al && !strncmp(w, s->aval, al)) ok = 1; } if (!ok) return 0; break; }
                case '|': if (strncmp(v, s->aval, al) || (v[al] && v[al] != '-')) return 0; break;
            }
        }
    }
    if (s->nsub && s->submode == 3) { if (!has_match(s, e)) return 0; }
    else if (s->nsub)
    {   int hit = 0; for (i = 0; i < s->nsub && !hit; i++) { Rule rr; memset(&rr, 0, sizeof rr); rr.sel = s->sub[i]; rr.nsel = s->subn[i]; hit = match_from(&rr, rr.nsel - 1, e); }
        if (s->submode == 1 ? hit : !hit) return 0; }
    if (s->nth && !nth_ok(s, e)) return 0;
    if (s->pc == 1 && !node_attr(e, "checked")) return 0;
    if (s->pc == 2 && !node_attr(e, "disabled")) return 0;
    if (s->pc == 3 && node_attr(e, "disabled")) return 0;
    if (s->pc == 6 && !node_attr(e, "data-mer-popover-open")) return 0;
    if (s->pc == 7 && !((!strcmp(e->tag, "input") || !strcmp(e->tag, "select") || !strcmp(e->tag, "textarea")) && node_attr(e, "required"))) return 0;
    if (s->pc == 8 && !((!strcmp(e->tag, "input") || !strcmp(e->tag, "select") || !strcmp(e->tag, "textarea")) && !node_attr(e, "required"))) return 0;
    if (s->pc == 4 && !((!strcmp(e->tag, "a") || !strcmp(e->tag, "area")) && node_attr(e, "href"))) return 0;
    if (s->pc == 5 && !(!strcmp(e->tag, "textarea") || (!strcmp(e->tag, "input") && !node_attr(e, "readonly") && !node_attr(e, "disabled")))) return 0;
    if (s->onlychild) { const MNode *p; for (p = e->prev; p; p = p->prev) if (p->type == 1) return 0; for (p = e->next; p; p = p->next) if (p->type == 1) return 0; }
    if (s->firsttype) { const MNode *p; for (p = e->prev; p; p = p->prev) if (p->type == 1 && !p->pseudo && !strcmp(p->tag, e->tag)) return 0; }
    if (s->lasttype) { const MNode *p; for (p = e->next; p; p = p->next) if (p->type == 1 && !p->pseudo && !strcmp(p->tag, e->tag)) return 0; }
    if (s->empty) { const MNode *p; for (p = e->first; p; p = p->next) if ((p->type == 1 && !p->pseudo) || (p->type == 3 && p->tlen)) return 0; }
    if (s->firstchild) { const MNode *p = e->prev; while (p && (p->type != 1 || p->pseudo)) p = p->prev; if (p) return 0; }
    if (s->lastchild) { const MNode *p = e->next; while (p && (p->type != 1 || p->pseudo)) p = p->next; if (p) return 0; }
    return 1;
}
static int match_from(const Rule *r, int k, const MNode *e)
{
    const Simple *s = &r->sel[k];
    if (!match_simple(s, e)) return 0;
    if (k == 0) return 1;
    switch (s->comb)
    {
        case '>': return e->parent && e->parent->tag && match_from(r, k - 1, e->parent);
        case '~': { const MNode *p; for (p = e->prev; p; p = p->prev) if (p->type == 1 && match_from(r, k - 1, p)) return 1; return 0; }
        case '+': { const MNode *p = e->prev; while (p && p->type != 1) p = p->prev; return p && match_from(r, k - 1, p); }
        default: { const MNode *p; for (p = e->parent; p; p = p->parent) if (p->tag && match_from(r, k - 1, p)) return 1; return 0; }
    }
}

/* ------------------------------------------------------------------ UA sheet + cascade */
#include "ua_firefox.inc"
/* what Meridien adds to Firefox's defaults: its own link/form-control look, since Firefox draws those natively */
static const char UA_TAIL[] =
"noscript,option,datalist,[hidden]{display:none}html,body{font-family:serif}pre,code,kbd,samp,tt,listing,plaintext,xmp,textarea{font-family:monospace}input,button,select,option{font-family:sans-serif}"
"body{color:#000}a:link,a[href]{color:#0000ee;text-decoration:underline}th{text-align:-moz-center}center{text-align:-moz-center}thead,tfoot{vertical-align:middle}td,th{vertical-align:inherit}mark{background:#ff0;color:#000}"
"hr{display:block;margin:8px 0;border-top:1px solid #9a9a9a;height:0}img{display:inline}code,kbd,samp,tt{font-size:13px}pre{font-size:13px}"
"details>summary:first-of-type{display:list-item}details:not([open])>*:not(summary){display:none}summary::before{content:\"\\25BA  \"}details[open]>summary::before{content:\"\\25BC  \"}"
"button,input,select,textarea{display:inline;border:1px solid #767676;padding:2px 6px;background:#fff}button,input[type=submit],input[type=button],input[type=reset]{background:#f1f3f4}input[type=hidden]{display:none}";
static int g_quirks;
/* Firefox layout/style/res/quirk.css (the parts this engine can express) */
static const char UA_QUIRKS[] =
    "table{text-align:start;white-space:normal;line-height:normal;font-size:16px;font-weight:400;font-style:normal;font-variant:normal}"
    "td>p:first-child,th>p:first-child,body>p:first-child,body>h1:first-child,body>h2:first-child,body>h3:first-child,body>ul:first-child,body>ol:first-child,body>pre:first-child,body>blockquote:first-child,body>dl:first-child{margin-top:0}"
    "td>p:last-child,th>p:last-child{margin-bottom:0}"
    "img[align=left]{margin-right:3px}img[align=right]{margin-left:3px}"
    "input:not([type=image]),textarea{box-sizing:border-box}"
    "form{margin-bottom:1em}";
static void parse_ua(Arena *a, Sheet *sh) { g_in_ua = 1; parse_sheet(a, sh, UA_FIREFOX, strlen(UA_FIREFOX)); parse_sheet(a, sh, UA_TAIL, strlen(UA_TAIL)); if (g_quirks) parse_sheet(a, sh, UA_QUIRKS, strlen(UA_QUIRKS)); g_in_ua = 0; }
int html_is_quirks(const char *s, size_t n)
{
    size_t i = 0; char low[160]; size_t k;
    for (;;)
    {   while (i < n && (isspace((unsigned char)s[i]) || (unsigned char)s[i] == 0xEF || (unsigned char)s[i] == 0xBB || (unsigned char)s[i] == 0xBF)) i++;
        if (i + 3 < n && !strncmp(s + i, "<!--", 4)) { const char *e = strstr(s + i + 4, "-->"); if (!e || (size_t)(e - s) >= n) return 1; i = (size_t)(e - s) + 3; continue; }
        break; }
    if (i + 9 > n || strncasecmp(s + i, "<!doctype", 9)) return 1;                 /* no DOCTYPE */
    for (k = 0; k < sizeof low - 1 && i + k < n && s[i + k] != '>'; k++) low[k] = (char)tolower((unsigned char)s[i + k]); low[k] = 0;
    if (!strstr(low, "public") && !strstr(low, "system")) return 0;                /* <!DOCTYPE html> */
    if (strstr(low, "xhtml") || strstr(low, "html 4.01//en") || strstr(low, "iso/iec 15445")) { if (strstr(low, "transitional") || strstr(low, "frameset")) return strstr(low, "http") ? 0 : 1; return 0; }
    return 1;                                                                       /* HTML 3.2, 2.0, 4.0, IBM... */
}

typedef struct { const Rule *r; } Match;
static int cmp_rule(const void *x, const void *y)
{
    const Rule *a = ((const Match *)x)->r, *b = ((const Match *)y)->r;
    if (a->ua != b->ua) return b->ua - a->ua;                        /* user-agent rules first: author rules override them whatever the specificity */
    if (a->layer != b->layer) return a->layer - b->layer;
    if (a->spec != b->spec) return a->spec - b->spec;
    return a->order - b->order;
}



/* ---- CSS counters (counter-reset / counter-increment / counter()): evaluated in document order while styles are computed ---- */
static struct { char name[32]; int val; } g_ctr[24]; static int g_nctr;
static int ctr_find(const char *nm, int make) { int i; for (i = 0; i < g_nctr; i++) if (!strcmp(g_ctr[i].name, nm)) return i; if (!make || g_nctr >= 24) return -1; snprintf(g_ctr[g_nctr].name, 32, "%s", nm); g_ctr[g_nctr].val = 0; return g_nctr++; }
static void ctr_apply(const char *raw, int reset)
{
    const char *p = raw;
    while (*p)
    {
        char nm[32]; size_t L = 0; int val = reset ? 0 : 1, i;
        while (*p == ' ') p++; if (!*p) break;
        while (*p && *p != ' ' && L < 31) nm[L++] = *p++; nm[L] = 0;
        while (*p == ' ') p++;
        if (*p == '-' || isdigit((unsigned char)*p)) { val = atoi(p); while (*p && *p != ' ') p++; }
        i = ctr_find(nm, 1); if (i >= 0) { if (reset) g_ctr[i].val = val; else g_ctr[i].val += val; }
    }
}

/* ---- generated content: ::before / ::after are real (hidden-from-script) child nodes, cached per element and linked only when `content` is set ---- */
static int utf8_put(char *o, unsigned cp)
{
    if (cp < 0x80) { o[0] = (char)cp; return 1; }
    if (cp < 0x800) { o[0] = (char)(0xC0 | (cp >> 6)); o[1] = (char)(0x80 | (cp & 63)); return 2; }
    if (cp < 0x10000) { o[0] = (char)(0xE0 | (cp >> 12)); o[1] = (char)(0x80 | ((cp >> 6) & 63)); o[2] = (char)(0x80 | (cp & 63)); return 3; }
    o[0] = (char)(0xF0 | (cp >> 18)); o[1] = (char)(0x80 | ((cp >> 12) & 63)); o[2] = (char)(0x80 | ((cp >> 6) & 63)); o[3] = (char)(0x80 | (cp & 63)); return 4;
}
static int content_resolve(const char *raw, const MNode *host, char *out, size_t cap)
{
    size_t n = 0; const char *p = raw;
    while (*p)
    {
        while (*p && isspace((unsigned char)*p)) p++;
        if (!*p) break;
        if (*p == '"' || *p == '\'')
        {
            char q = *p++;
            while (*p && *p != q)
            {
                if (*p == '\\' && p[1])
                {
                    p++;
                    if (isxdigit((unsigned char)*p)) { unsigned cp = 0; int k = 0; while (k < 6 && isxdigit((unsigned char)*p)) { cp = cp * 16 + (unsigned)(isdigit((unsigned char)*p) ? *p - '0' : (tolower((unsigned char)*p) - 'a' + 10)); p++; k++; } if (*p == ' ') p++; if (n + 5 < cap) n += (size_t)utf8_put(out + n, cp ? cp : 0xFFFD); continue; }
                    if (*p == '\n') { p++; continue; }
                }
                if (n + 1 < cap) out[n++] = *p; p++;
            }
            if (*p) p++;
        }
        else if (!strncasecmp(p, "attr(", 5))
        {
            char nm[64]; size_t k = 0; const char *v; p += 5; while (*p && *p != ')' && k < 63) { if (!isspace((unsigned char)*p)) nm[k++] = *p; p++; } nm[k] = 0; if (*p) p++;
            v = host ? node_attr(host, nm) : NULL; if (v) while (*v && n + 1 < cap) out[n++] = *v++;
        }
        else if (!strncasecmp(p, "counter(", 8) || !strncasecmp(p, "counters(", 9))
        {
            char nm[32]; size_t k = 0; int i; p += (p[7] == 's') ? 9 : 8; while (*p == ' ') p++;
            while (*p && *p != ')' && *p != ',' && *p != ' ' && k < 31) nm[k++] = *p++; nm[k] = 0; while (*p && *p != ')') p++; if (*p) p++;
            i = ctr_find(nm, 0); { char num[16]; snprintf(num, sizeof num, "%d", i >= 0 ? g_ctr[i].val : 0); { const char *q = num; while (*q && n + 1 < cap) out[n++] = *q++; } }
        }
        else if (!strncasecmp(p, "open-quote", 10)) { if (n + 4 < cap) n += (size_t)utf8_put(out + n, 0x201C); p += 10; }
        else if (!strncasecmp(p, "close-quote", 11)) { if (n + 4 < cap) n += (size_t)utf8_put(out + n, 0x201D); p += 11; }
        else if (*p == '/') { break; }                                  /* alt-text part: ignore */
        else { int d = 0; while (*p && (d || !isspace((unsigned char)*p))) { if (*p == '(') d++; else if (*p == ')') d--; p++; } }
    }
    out[n] = 0; return (int)n;
}
static void compute(Arena *a, MNode *e, const Style *par, const Sheet *sh, Match **mbuf, int *mcap);
static void do_pseudo(Arena *a, MNode *e, const Style *s, const Sheet *sh, Match **mbuf, int *mcap)
{
    int w;
    for (w = 0; w < 2; w++)
    {
        MNode **slot = w ? &e->pa : &e->pb, *n = *slot, *tc; char buf[1024]; int len;
        if (!n) { n = (MNode *)arena_alloc(g_darena, sizeof *n); n->type = 1; n->tag = w ? "::after" : "::before"; n->pseudo = 1; *slot = n; }
        else if (n->parent == e && (n->prev || n->next || e->first == n || e->last == n))        /* unlink the stale placement */
        {
            if (n->prev) n->prev->next = n->next; else e->first = n->next;
            if (n->next) n->next->prev = n->prev; else e->last = n->prev;
        }
        n->prev = n->next = NULL; n->parent = e;
        compute(a, n, s, sh, mbuf, mcap);
        if (!n->style || !n->style->content || n->style->display == D_NONE || (!w && !strcmp(e->tag, "summary") && (s->listtype == 0 || s->display != D_LISTITEM))) { n->parent = NULL; continue; }     /* a summary whose list-style is none has no triangle */
        len = content_resolve(n->style->content, e, buf, sizeof buf);
        if (!len) n->first = n->last = NULL;
        else
        {
            tc = n->first;
            if (!tc) { tc = (MNode *)arena_alloc(g_darena, sizeof *tc); tc->type = 3; tc->parent = n; n->first = n->last = tc; }
            if (tc->tlen != len || !tc->text || memcmp(tc->text, buf, (size_t)len)) { tc->text = arena_strndup(g_darena, buf, (size_t)len); tc->tlen = len; }
        }
        if (!w) { n->next = e->first; if (e->first) e->first->prev = n; else e->last = n; e->first = n; }
        else { n->prev = e->last; if (e->last) e->last->next = n; else e->first = n; e->last = n; }
    }
}


static const MNode *up_table(const MNode *e) { const MNode *p = e->parent; while (p && strcmp(p->tag ? p->tag : "", "table")) p = p->parent; return p; }
static int hint_len(const char *v, float *px, int *pct) { int n = atoi(v); if (n <= 0 && !(v[0] == '0')) return 0; *pct = strchr(v, '%') != NULL; *px = (float)n; return 1; }
/* HTML presentational attributes -> style (Firefox maps these as author-level rules below real author CSS) */
static void apply_hints(Style *s, const Style *par, MNode *e)
{
    const Attr *at; const char *tg = e->tag; int cell = !strcmp(tg, "td") || !strcmp(tg, "th");
    (void)par;
    for (at = e->attrs; at; at = at->next)
    {
        const char *nm = at->name, *v = at->value; u32 c2; float px; int pc;
        if (!strcmp(nm, "bgcolor")) { if (parse_color(v, &c2)) s->bg = c2; else if (v[0] && v[0] != '#' && strlen(v) == 6) { char tmp[8]; snprintf(tmp, sizeof tmp, "#%s", v); if (parse_color(tmp, &c2)) s->bg = c2; } }
        else if (!strcmp(nm, "background") && (cell || !strcmp(tg, "table") || !strcmp(tg, "body")) && v[0]) { s->bgurl = v; s->bgulen = (unsigned short)strlen(v); }
        else if (!strcmp(nm, "text") && !strcmp(tg, "body")) { if (parse_color(v, &c2)) s->color = c2; }
        else if (!strcmp(nm, "color") && !strcmp(tg, "font")) { if (parse_color(v, &c2)) s->color = c2; }
        else if (!strcmp(nm, "size") && !strcmp(tg, "font"))
        {   static const float F[] = { 10, 13, 16, 18, 24, 32, 48 }; int n = atoi(v), rel = (v[0] == '+' || v[0] == '-');
            if (rel) n = 3 + n; if (n < 1) n = 1; if (n > 7) n = 7; s->fs = F[n - 1]; }
        else if (!strcmp(nm, "align") && (!strcmp(tg, "div") || cell || !strcmp(tg, "tr") || !strcmp(tg, "p") || !strcmp(tg, "tbody") || !strcmp(tg, "thead") || !strcmp(tg, "tfoot") || !strcmp(tg, "caption") || (tg[0] == 'h' && tg[1] >= '1' && tg[1] <= '6' && !tg[2])))
        {   s->align = !strcasecmp(v, "center") || !strcasecmp(v, "middle") ? 1 : (!strcasecmp(v, "right") ? 2 : 0); s->mozc = (u8)(s->align != 0); }
        else if (!strcmp(nm, "align") && !strcmp(tg, "table")) { if (!strcasecmp(v, "center")) s->mauto_l = s->mauto_r = 1; else if (!strcasecmp(v, "right")) s->mauto_l = 1; else if (!strcasecmp(v, "left")) s->float_ = 1; }
        else if (!strcmp(nm, "align") && !strcmp(tg, "img")) { if (!strcasecmp(v, "left")) s->float_ = 1; else if (!strcasecmp(v, "right")) s->float_ = 2; }
        else if (!strcmp(nm, "dir")) { if (!strcasecmp(v, "rtl")) s->rtl = 1; else if (!strcasecmp(v, "ltr")) s->rtl = 0; }
        else if (!strcmp(nm, "valign") && (cell || !strcmp(tg, "tr") || !strcmp(tg, "tbody") || !strcmp(tg, "thead") || !strcmp(tg, "tfoot")))
            s->tva = !strcasecmp(v, "top") ? 1 : !strcasecmp(v, "middle") ? 2 : !strcasecmp(v, "bottom") ? 3 : !strcasecmp(v, "baseline") ? 0 : s->tva;
        else if (!strcmp(nm, "width") && s->width == -1 && (!strcmp(tg, "table") || cell || !strcmp(tg, "col") || !strcmp(tg, "colgroup") || !strcmp(tg, "hr")))
        { if (hint_len(v, &px, &pc) && px > 0) s->width = pc ? -(1000.0f + px) : px; }
        else if (!strcmp(nm, "height") && s->height < 0 && (!strcmp(tg, "table") || cell || !strcmp(tg, "tr")))
        { if (hint_len(v, &px, &pc) && px > 0 && !pc) s->height = px; }
        else if (!strcmp(nm, "nowrap") && cell) s->nowrap = 1;
        else if (!strcmp(nm, "cellspacing") && !strcmp(tg, "table")) { if (hint_len(v, &px, &pc)) s->bsx = s->bsy = px; }
        else if (!strcmp(nm, "border") && !strcmp(tg, "table")) { int n = atoi(v); if (!v[0]) n = 1; if (n > 0) { int k; for (k = 0; k < 4; k++) s->bw[k] = (float)n; if (!s->bc || 1) s->bc = 0xFF808080; } }
        else if (!strcmp(nm, "bordercolor") && (!strcmp(tg, "table") || cell)) { if (parse_color(v, &c2)) s->bc = c2; }
        else if (!strcmp(nm, "hspace") && !strcmp(tg, "img")) { if (hint_len(v, &px, &pc)) s->margin[1] = s->margin[3] = px; }
        else if (!strcmp(nm, "vspace") && !strcmp(tg, "img")) { if (hint_len(v, &px, &pc)) s->margin[0] = s->margin[2] = px; }
    }
    if (cell)       /* cellpadding / table border=N reach the cells through the table element */
    {   const MNode *t = up_table(e);
        if (t)
        {   const char *cp = node_attr((MNode *)t, "cellpadding"), *bd = node_attr((MNode *)t, "border"); float px; int pc, k;
            if (cp && hint_len(cp, &px, &pc)) for (k = 0; k < 4; k++) s->padding[k] = px;
            if (bd && atoi(bd) > 0) { for (k = 0; k < 4; k++) s->bw[k] = 1; s->bc = 0xFF808080; }
            else if (bd && !bd[0]) { for (k = 0; k < 4; k++) s->bw[k] = 1; s->bc = 0xFF808080; } }
    }
}
static void compute(Arena *a, MNode *e, const Style *par, const Sheet *sh, Match **mbuf, int *mcap)
{
    g_ga = a;
    Style *s = (Style *)arena_alloc(a, sizeof *s); int i, nm = 0, pass; const Attr *at; const char *st; MNode *c;
    g_ca = a; *s = *par; s->content = NULL; s->minh = 0; s->maxh = 0; s->ratio = 0; s->wx = s->mwx = NULL; s->ofit = 0; s->opx = s->opy = 50; s->rad = 0; s->hasrc = 0; s->ncol = 0; s->colw = 0; s->colgap = -1; s->crw = 0; s->clamp = 0; s->hasfilt = 0; s->hcont = 0; s->valign = 0; s->opac = 1; s->order = 0; s->creset = s->cinc = NULL; s->tellip = 0; s->trk[0] = s->trk[1] = 0; s->trot = 0; s->tsc = 0; s->tsx = s->tsy = 1; s->ctype = 0; s->cname = NULL; s->tva = 0; s->zi = 0; s->tfixed = 0; s->gtc = s->gtr = s->gta = s->gac = s->gar = s->gcs = s->grs = s->garea = NULL; s->jitems = s->jself = 0; s->gflow = 0; s->pos = 0; s->offk[0] = s->offk[1] = s->offk[2] = s->offk[3] = 0; s->shcol = 0;                          /* inherit everything, then reset the non-inherited ones */
    s->mkurl = NULL; s->mkulen = 0; s->mksize = s->mkrep = s->mkpx = s->mkpy = 0; s->display = D_INLINE; s->ib = 0; s->bco = 0; s->bg = 0; s->bgurl = NULL; s->grad = NULL; s->gradtop = 0; s->bgulen = 0; s->bgsize = s->bgrep = s->bgpx = s->bgpy = 0; s->width = -1; s->maxw = -1; s->height = -1; s->float_ = 0; s->clear = 0; s->mauto_l = s->mauto_r = s->mauto_t = s->mauto_b = 0; s->svgown = 0;
    s->fdir = s->fwrap = s->justify = s->alignit = s->alignself = s->alignc = s->gcn = 0; s->gapr = s->gapc = 0; s->gfit = 0; s->grow = 0; s->shrink = 1; s->basis = -1; s->minw = 0; s->posabs = 0; s->ovh = 0; s->bbox = 0; s->gmin = 0;
    memset(s->margin, 0, sizeof s->margin); memset(s->padding, 0, sizeof s->padding); memset(s->bw, 0, sizeof s->bw);
    {
        Sheet *msh = (Sheet *)sh; unsigned stamp = ++msh->stamp; int slots[40], ns = 0, q; const char *cl = node_attr(e, "class"), *idv = node_attr(e, "id");
        slots[ns++] = HSIZE; slots[ns++] = (int)hstr(3, e->tag, strlen(e->tag));
        if (idv && *idv) slots[ns++] = (int)hstr(1, idv, strlen(idv));
        if (cl) { const char *p = cl; while (*p && ns < 38) { const char *b; while (*p && isspace((unsigned char)*p)) p++; b = p; while (*p && !isspace((unsigned char)*p)) p++; if (p > b) slots[ns++] = (int)hstr(2, b, (size_t)(p - b)); } }
        for (q = 0; q < ns; q++)
        {
            int ri; for (ri = sh->head[slots[q]]; ri >= 0; ri = sh->nxt[ri])
            {
                Rule *r = &msh->rules[ri]; const Simple *last = &r->sel[r->nsel - 1];
                if (r->seen == stamp) continue; r->seen = stamp;
                if (last->tag && strcmp(last->tag, e->tag)) continue;
                if (match_from(r, r->nsel - 1, e) && (!r->cq || cq_ok(e, r->cq))) { if (nm == *mcap) { *mcap *= 2; *mbuf = (Match *)realloc(*mbuf, (size_t)*mcap * sizeof(Match)); } (*mbuf)[nm++].r = r; }
            }
        }
    }
    if (nm > 1) qsort(*mbuf, (size_t)nm, sizeof(Match), cmp_rule);
    {   char ex[2048];
        for (pass = 0; pass < 2; pass++)
            for (i = 0; i < nm; i++) { const Rule *r = (*mbuf)[i].r; int k; for (k = 0; k < r->ndecls; k++) if (r->decls[k].imp == pass && r->decls[k].name[0] == '-' && r->decls[k].name[1] == '-') { struct CVar *cv = (struct CVar *)arena_alloc(a, sizeof *cv); cv->name = r->decls[k].name; cv->val = cvar_resolved(a, s, r->decls[k].value); cv->next = s->vars; s->vars = cv; } }
        st = node_attr(e, "style"); 
        if (st && strstr(st, "--")) { int nd; Decl *ds = parse_decls(a, st, strlen(st), &nd); for (i = 0; i < nd; i++) if (ds[i].name[0] == '-' && ds[i].name[1] == '-') { struct CVar *cv = (struct CVar *)arena_alloc(a, sizeof *cv); cv->name = ds[i].name; cv->val = cvar_resolved(a, s, ds[i].value); cv->next = s->vars; s->vars = cv; } }
        for (pass = 0; pass < 2; pass++)
        {   int hd = pass;
            for (i = 0; i < nm; i++) { const Rule *r = (*mbuf)[i].r; int k; if (!hd && !r->ua) { apply_hints(s, par, e); hd = 1; } for (k = 0; k < r->ndecls; k++) if (r->decls[k].imp == pass && !(r->decls[k].name[0] == '-' && r->decls[k].name[1] == '-')) { const char *xv = expand_value(s, r->decls[k].value, ex, sizeof ex); if (*xv || !*r->decls[k].value) apply_decl(s, par, r->decls[k].name, xv); } }
            if (!hd) apply_hints(s, par, e);
        }
        if (st)
        {
            int nd; Decl *ds = parse_decls(a, st, strlen(st), &nd);
            for (pass = 0; pass < 2; pass++) for (i = 0; i < nd; i++) if (ds[i].imp == pass && !(ds[i].name[0] == '-' && ds[i].name[1] == '-')) { const char *xv = expand_value(s, ds[i].value, ex, sizeof ex); if (*xv || !*ds[i].value) apply_decl(s, par, ds[i].name, xv); }
        }
    }
    if (css_noscript_visible && e->tag && !strcmp(e->tag, "noscript")) s->display = D_BLOCK;      /* scripts are off: the <noscript> fallback is the page */
    if ((!strcmp(e->tag, "textarea") || !strcmp(e->tag, "input") || !strcmp(e->tag, "select") || !strcmp(e->tag, "button")) && s->display != D_NONE && s->display != D_INLINE && !(!strcmp(e->tag, "button") && (s->display == D_FLEX || s->display == D_GRID) && !s->ib)) { s->display = D_INLINE; s->ib = 1; }       /* a button whose display is block-level flex/grid keeps it: its content is laid out by the flex algorithm */   /* form controls are inline replaced boxes whatever display says (Firefox computes them to block-ish but lays them out as widgets) */
    if (s->lhk > 0) s->lh = s->fs * s->lhk;                    /* a unitless line-height follows the element's own font size */
    e->style = s;
    if (s->creset) ctr_apply(s->creset, 1);
    if (s->cinc) ctr_apply(s->cinc, 0);
    if (sh->haspseudo && !e->pseudo && s->display != D_NONE && strcmp(e->tag, "img") && strcmp(e->tag, "input") && strcmp(e->tag, "br") && strcmp(e->tag, "hr") && strcmp(e->tag, "textarea") && strcmp(e->tag, "select") && strcmp(e->tag, "button") && strcmp(e->tag, "svg") && strcmp(e->tag, "iframe") && e->tag[0] != '#')
        do_pseudo(a, e, s, sh, mbuf, mcap);
    for (c = e->first; c; c = c->next) if (c->type == 1 && !c->pseudo) compute(a, c, s, sh, mbuf, mcap);
}

static void collect(MNode *n, char **buf, size_t *len, size_t *cap)
{
    MNode *c;
    if (n->type == 1 && !css_noscript_visible && !strcmp(n->tag, "noscript")) return;      /* scripts run: <noscript> contents (incl. its <style>) do not apply */
    if (n->type == 1 && !strcmp(n->tag, "style")) { for (c = n->first; c; c = c->next) if (c->type == 3) { if (*len + (size_t)c->tlen + 2 > *cap) { *cap = (*len + (size_t)c->tlen + 2) * 2; *buf = (char *)realloc(*buf, *cap); } memcpy(*buf + *len, c->text, (size_t)c->tlen); *len += (size_t)c->tlen; (*buf)[(*len)++] = '\n'; } return; }
    for (c = n->first; c; c = c->next) if (c->type == 1) collect(c, buf, len, cap);
}
char *css_collect_styles(Arena *a, MNode *root)
{
    char *buf = (char *)malloc(1024), *out; size_t len = 0, cap = 1024;
    collect(root, &buf, &len, &cap); out = arena_strndup(a, buf, len); free(buf); return out;
}

static void wrap_details(Arena *a, MNode *e)    /* bare text directly inside <details> becomes a <span>, so the closed-state rule can hide it */
{
    MNode *k, *nx;
    for (k = e->first; k; k = nx)
    {
        nx = k->next;
        if (k->type == 3 && e->tag && !strcmp(e->tag, "details"))
        {
            int i, blank = 1; MNode *sp;
            for (i = 0; i < k->tlen; i++) if (!isspace((unsigned char)k->text[i])) { blank = 0; break; }
            if (blank) continue;
            sp = (MNode *)arena_alloc(a, sizeof *sp); memset(sp, 0, sizeof *sp);
            sp->type = 1; sp->tag = "span"; sp->parent = e; sp->first = sp->last = k;
            sp->prev = k->prev; sp->next = k->next;
            if (k->prev) k->prev->next = sp; else e->first = sp;
            if (k->next) k->next->prev = sp; else e->last = sp;
            k->parent = sp; k->prev = k->next = NULL;
        }
        else if (k->type == 1 && !k->pseudo) wrap_details(a, k);
    }
}
void css_apply(Arena *a, MNode *root, const char *author)
{
    Sheet sh; Match *mbuf; int mcap = 64; Style rs; MNode *c;
    memset(&sh, 0, sizeof sh);
    g_darena = a; g_sawpseudo = 0; wrap_details(a, root); parse_ua(a, &sh);
    if (author) parse_sheet(a, &sh, author, strlen(author));
    sh.haspseudo = g_sawpseudo;
    build_index(&sh);
    mbuf = (Match *)malloc((size_t)mcap * sizeof(Match));
    style_init_root(&rs);
    root->style = &rs;
    g_nctr = 0; for (c = root->first; c; c = c->next) if (c->type == 1) compute(a, c, &rs, &sh, &mbuf, &mcap);
    root->style = (Style *)arena_alloc(a, sizeof(Style)); *root->style = rs;
    free(mbuf); free(sh.rules); free(sh.head); free(sh.nxt);
}
void css_restyle(struct Doc *d)
{
    g_quirks = d->quirks;
    char *buf = (char *)malloc(1024); size_t len = 0, cap = 1024, i; unsigned long hh = 5381; Match *mbuf; int mcap = 64; Style rs; MNode *c; Sheet *sh;
    if (!buf) return;
    wrap_details(d->arena, d->root);
    collect(d->root, &buf, &len, &cap);
    for (i = 0; i < len; i++) hh = hh * 33 + (unsigned char)buf[i];
    if (!d->sheet || hh != d->csshash || len != d->csslen)
    {
        if (!d->carena) d->carena = arena_new();
        arena_reset(d->carena); if (d->sheet) { free(((Sheet *)d->sheet)->rules); free(((Sheet *)d->sheet)->head); free(((Sheet *)d->sheet)->nxt); free(d->sheet); }
        sh = (Sheet *)calloc(1, sizeof *sh); d->sheet = sh;
        g_sawpseudo = 0; g_nlayers = 0; g_curlayer = LAYER_NONE; g_lpath[0] = 0; parse_ua(d->carena, sh); parse_sheet(d->carena, sh, buf, len); sh->haspseudo = g_sawpseudo; build_index(sh);
        d->csshash = hh; d->csslen = len;
    }
    free(buf);
    sh = (Sheet *)d->sheet; g_darena = d->arena;
    if (!d->sarena) d->sarena = arena_new();
    arena_reset(d->sarena);
    mbuf = (Match *)malloc((size_t)mcap * sizeof(Match));
    style_init_root(&rs); d->root->style = &rs;
    g_nctr = 0; for (c = d->root->first; c; c = c->next) if (c->type == 1) compute(d->sarena, c, &rs, sh, &mbuf, &mcap);
    d->root->style = (Style *)arena_alloc(d->sarena, sizeof(Style)); *d->root->style = rs;
    free(mbuf);
}
void css_set_viewport(int w) { g_vw = w; }
void css_set_viewport_h(int h) { g_vh = h > 0 ? h : 600; }
int css_used_vh(void) { return g_usedvh; }
void css_reset_used_vh(void) { g_usedvh = 0; }
int css_len(const char *v, float fs, float *px, int *pct) { return parse_len(v, fs, px, pct); }

int css_matches(Arena *a, const char *selector, const MNode *e)
{
    const char *p = selector;
    while (*p)
    {
        const char *q = p; int depth = 0; Simple *sel = NULL; int nsel = 0, spec = 0;
        while (*q && !(*q == ',' && depth == 0)) { if (*q == '(' || *q == '[') depth++; if (*q == ')' || *q == ']') depth--; q++; }
        if (parse_selector(a, p, (size_t)(q - p), &sel, &nsel, &spec) && nsel > 0)
        { Rule r; memset(&r, 0, sizeof r); r.sel = sel; r.nsel = nsel; if (match_from(&r, nsel - 1, e)) return 1; }
        p = *q ? q + 1 : q;
    }
    return 0;
}

/* ---- external stylesheets: the platform fetches <link rel=stylesheet> and turns each into an inline <style> in place (document order kept) ---- */
static void each_sheet(MNode *n, void (*cb)(const char *, MNode *, void *), void *u)
{
    MNode *c;
    if (n->type == 1 && !css_noscript_visible && !strcmp(n->tag, "noscript")) return;
    for (c = n->first; c; c = c->next)
    {
        if (c->type != 1) continue;
        if (!strcmp(c->tag, "link"))
        {
            const char *rel = node_attr(c, "rel"), *href = node_attr(c, "href"), *med = node_attr(c, "media");
            if (rel && href && *href && strcasestr(rel, "stylesheet") && !strcasestr(rel, "alternate") && (!med || media_ok(med, strlen(med)))) cb(href, c, u);
        }
        else each_sheet(c, cb, u);
    }
}
void doc_each_stylesheet(Doc *d, void (*cb)(const char *, MNode *, void *), void *u) { each_sheet(d->root, cb, u); }
void doc_inline_stylesheet(Doc *d, MNode *n, const char *css, size_t len)
{
    MNode *t = (MNode *)arena_alloc(d->arena, sizeof(MNode));
    memset(t, 0, sizeof *t); t->type = 3; t->text = arena_strndup(d->arena, css, len); t->tlen = (int)len; t->parent = n;
    n->tag = "style"; n->first = n->last = t;
}
void css_free_sheet(struct Doc *d) { if (d->sheet) { free(((Sheet *)d->sheet)->rules); free(((Sheet *)d->sheet)->head); free(((Sheet *)d->sheet)->nxt); free(d->sheet); d->sheet = NULL; } }

static const char *fndb(const char *h, size_t n, const char *nd) { size_t L = strlen(nd), i; if (n < L) return NULL; for (i = 0; i + L <= n; i++) if (h[i] == nd[0] && !memcmp(h + i, nd, L)) return h + i; return NULL; }
/* make the url() of every @font-face absolute against the stylesheet that declared it (the sheet is inlined later, so the base would be lost) */
char *mer_css_abs_fonts(const char *css, size_t n, const char *base)
{
    size_t cp = 0, pos = 0, cap = n + 4096, o = 0; char *out = (char *)malloc(cap);
    if (!out) return NULL;
#define PUT(p, l) do { size_t l_ = (l); while (o + l_ + 1 > cap) { cap *= 2; out = (char *)realloc(out, cap); if (!out) return NULL; } memcpy(out + o, (p), l_); o += l_; } while (0)
    while (pos < n)
    {
        const char *ff = fndb(css + pos, n - pos, "@font-face"), *ob, *cb; size_t bstart, bend, j;
        if (!ff) break;
        ob = (const char *)memchr(ff, '{', n - (size_t)(ff - css)); if (!ob) break;
        bstart = (size_t)(ob - css) + 1; cb = (const char *)memchr(css + bstart, '}', n - bstart); bend = cb ? (size_t)(cb - css) : n;
        for (j = bstart; j < bend; )
        {
            const char *u = fndb(css + j, bend - j, "url("); size_t k, re; char q = 0;
            if (!u) break;
            k = (size_t)(u - css) + 4; while (k < bend && css[k] == ' ') k++;
            if (k < bend && (css[k] == '"' || css[k] == '\'')) q = css[k++];
            re = k; while (re < bend && (q ? css[re] != q : (css[re] != ')' && css[re] != ' '))) re++;
            if (re > k && re - k < 2000 && strncasecmp(css + k, "data:", 5) && strncasecmp(css + k, "http", 4))
            {   char ref[2048], ab[2048]; memcpy(ref, css + k, re - k); ref[re - k] = 0; url_resolve(base, ref, ab, sizeof ab);
                PUT(css + cp, k - cp); PUT(ab, strlen(ab)); cp = re; }
            j = re > j ? re : j + 1;
        }
        pos = bend;
    }
    PUT(css + cp, n - cp); out[o] = 0;
#undef PUT
    return out;
}
