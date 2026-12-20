/* font.c - anti-aliased TrueType text (stb_truetype, public domain). Fonts: Liberation Sans (SIL OFL) + DejaVu Sans fallback (free licence). */
#include "mer.h"
#include <stdlib.h>
#define STB_TRUETYPE_IMPLEMENTATION
#define STBTT_STATIC
#include "third_party/stb_truetype.h"
extern const unsigned char f_reg_data[], f_bold_data[], f_fallback_data[], f_it_data[], f_bi_data[], f_se_data[], f_seb_data[], f_sei_data[], f_sebi_data[], f_mo_data[], f_mob_data[], f_moi_data[], f_mobi_data[];
/* a font is chosen by a style code: bit0 bold, bit1 italic, bits 2-3 family (0 sans, 1 serif, 2 mono); slot 12 is the DejaVu fallback */
#define NFONT 13
#define FB 12

static stbtt_fontinfo FI[NFONT]; static int inited;
typedef struct Glyph { unsigned key; int font; unsigned short px; unsigned cp; unsigned char *bm; int w, h, xo, yo; float adv; int used; const stbtt_fontinfo *fi; int gi; float sc; } Glyph;
/* pair kerning from the font's 'kern' table (what gfxFont::GetKerning does for fonts without OpenType layout) */
static float kernpair(const Glyph *a, const Glyph *b)
{ if (!a || !b || a->fi != b->fi || !a->fi || a->cp == ' ' || b->cp == ' ' || a->cp == 0xA0 || b->cp == 0xA0) return 0; return (float)stbtt_GetGlyphKernAdvance(a->fi, a->gi, b->gi) * a->sc; }
#define HS 4096
static Glyph tab[HS];

static void init(void)
{
    if (inited) return; inited = 1;
    { static const unsigned char *const D[NFONT] = { f_reg_data, f_bold_data, f_it_data, f_bi_data, f_se_data, f_seb_data, f_sei_data, f_sebi_data, f_mo_data, f_mob_data, f_moi_data, f_mobi_data, f_fallback_data }; int i;
      for (i = 0; i < NFONT; i++) stbtt_InitFont(&FI[i], D[i], stbtt_GetFontOffsetForIndex(D[i], 0)); }
}
static unsigned utf8(const char *s, int n, int *i)
{
    unsigned char c = (unsigned char)s[*i]; unsigned cp; int k;
    if (c < 0x80) { (*i)++; return c; }
    if (c >= 0xF0 && *i + 3 < n) { cp = c & 7; k = 3; } else if (c >= 0xE0 && *i + 2 < n) { cp = c & 15; k = 2; } else if (c >= 0xC0 && *i + 1 < n) { cp = c & 31; k = 1; } else { (*i)++; return 0xFFFD; }
    (*i)++; while (k--) cp = (cp << 6) | ((unsigned char)s[(*i)++] & 63);
    return cp;
}
/* ---- web fonts: raw TrueType/OpenType, or WOFF 1 (zlib tables, rebuilt into a plain sfnt as the OTS sanitiser would) ---- */
extern unsigned char *stbi_zlib_decode_malloc_guesssize_headerflag(const unsigned char *buffer, int len, int initial_size, int *outlen, int parse_header);
unsigned char *mer_woff2_to_sfnt(const unsigned char *d, size_t n, size_t *outlen);
#define MAXWF 48
static stbtt_fontinfo WFI[MAXWF + 1]; static int nwf;
static unsigned be32(const unsigned char *p) { return ((unsigned)p[0] << 24) | ((unsigned)p[1] << 16) | ((unsigned)p[2] << 8) | p[3]; }
static unsigned be16(const unsigned char *p) { return ((unsigned)p[0] << 8) | p[1]; }
int mer_webfont_add(const unsigned char *d, size_t n)
{
    unsigned char *buf = NULL; size_t bl = 0;
    if (n < 64 || nwf >= MAXWF) return 0;
    if (!memcmp(d, "wOFF", 4))
    {
        unsigned nt = be16(d + 12), i; size_t dirend = 12 + 16 * (size_t)nt, off, total; unsigned char *o;
        if (!nt || nt > 64 || n < 44 + 20 * (size_t)nt) return 0;
        total = be32(d + 16); if (total < dirend || total > (64u << 20)) return 0;
        o = (unsigned char *)calloc(1, total + 16); if (!o) return 0;
        memcpy(o, d + 4, 4); o[4] = (unsigned char)(nt >> 8); o[5] = (unsigned char)nt;
        { unsigned sr = 1, es = 0; while (sr * 2 <= nt) { sr *= 2; es++; } o[6] = (unsigned char)((sr * 16) >> 8); o[7] = (unsigned char)(sr * 16); o[8] = (unsigned char)(es >> 8); o[9] = (unsigned char)es; o[10] = (unsigned char)((nt * 16 - sr * 16) >> 8); o[11] = (unsigned char)(nt * 16 - sr * 16); }
        off = dirend;
        for (i = 0; i < nt; i++)
        {
            const unsigned char *e = d + 44 + 20 * (size_t)i; unsigned to = be32(e + 4), cl = be32(e + 8), ol = be32(e + 12); unsigned char *dst = o + 12 + 16 * (size_t)i;
            if ((size_t)to + cl > n || off + ol > total) { free(o); return 0; }
            memcpy(dst, e, 4); memcpy(dst + 4, e + 16, 4); dst[8] = (unsigned char)(off >> 24); dst[9] = (unsigned char)(off >> 16); dst[10] = (unsigned char)(off >> 8); dst[11] = (unsigned char)off; memcpy(dst + 12, e + 12, 4);
            if (cl == ol) memcpy(o + off, d + to, ol);
            else { int outl = 0; unsigned char *z = stbi_zlib_decode_malloc_guesssize_headerflag(d + to, (int)cl, (int)ol, &outl, 1); if (!z || (unsigned)outl != ol) { free(z); free(o); return 0; } memcpy(o + off, z, ol); free(z); }
            off += (ol + 3) & ~3u;
        }
        buf = o; bl = total;
    }
    else if (!memcmp(d, "wOF2", 4)) { buf = mer_woff2_to_sfnt(d, n, &bl); if (!buf) return 0; }
    else { buf = (unsigned char *)malloc(n); if (!buf) return 0; memcpy(buf, d, n); bl = n; }
    (void)bl;
    { int off = stbtt_GetFontOffsetForIndex(buf, 0); if (off < 0 || !stbtt_InitFont(&WFI[nwf + 1], buf, off)) { free(buf); return 0; } }
    return ++nwf;
}
/* CJK / wide-symbol fallback: WenQuanYi Micro Hei (Apache-2.0) is read from disk the first time a character no built-in font has is needed */
#include <stdio.h>
static stbtt_fontinfo CJK; static int cjk_state;
static stbtt_fontinfo *cjk_font(void)
{
    static const char *const P[] = { NULL, "ENVARC:SanpOS/cjk.ttc", "PROGDIR:cjk.ttc", "SYS:Utilities/cjk.ttc", "fonts/wqy-microhei.ttc", "core/fonts/wqy-microhei.ttc", NULL }; int i;
    if (cjk_state) return cjk_state == 1 ? &CJK : NULL;
    cjk_state = 2;
    for (i = 0; i < 6; i++)
    {
        const char *p = i == 0 ? getenv("MER_CJK") : P[i]; FILE *fp; long sz; unsigned char *buf; int off;
        if (!p) continue; fp = fopen(p, "rb"); if (!fp) continue;
        fseek(fp, 0, SEEK_END); sz = ftell(fp); fseek(fp, 0, SEEK_SET); if (sz < 1000 || sz > 40000000L) { fclose(fp); continue; }
        buf = (unsigned char *)malloc((size_t)sz); if (!buf) { fclose(fp); continue; }
        if (fread(buf, 1, (size_t)sz, fp) != (size_t)sz) { free(buf); fclose(fp); continue; } fclose(fp);
        off = stbtt_GetFontOffsetForIndex(buf, 0); if (off < 0 || !stbtt_InitFont(&CJK, buf, off)) { free(buf); continue; }
        cjk_state = 1; return &CJK;
    }
    return NULL;
}
static Glyph *glyph(int font, int px, unsigned cp, int need_bitmap)
{
    unsigned key = (cp * 2654435761u) ^ ((unsigned)px << 3) ^ (unsigned)font * 40503u; unsigned h = key & (HS - 1), probe; Glyph *g;
    for (probe = 0; probe < 32; probe++)
    {
        g = &tab[(h + probe) & (HS - 1)];
        if (g->used && g->font == font && g->px == px && g->cp == cp) { if (need_bitmap && !g->bm && g->w > 0) break; else return g; }
        if (!g->used) break;
    }
    if (probe == 32) { g = &tab[h]; free(g->bm); memset(g, 0, sizeof *g); }
    {
        int wfid = font >> 8, gi = 0; stbtt_fontinfo *fi; float sc; int x0, y0, x1, y1;
        init(); fi = &FI[font & 15];  /* bit 0x10: page text, sized by the em square */
        if (wfid > 0 && wfid <= nwf) { gi = stbtt_FindGlyphIndex(&WFI[wfid], (int)(cp == 0xA0 ? ' ' : cp)); if (gi) fi = &WFI[wfid]; }
        if (!gi) gi = stbtt_FindGlyphIndex(fi, (int)cp);
        if (gi == 0 && cp != ' ' && cp != 0xA0) { int g2 = stbtt_FindGlyphIndex(&FI[FB], (int)cp); if (g2) { fi = &FI[FB]; gi = g2; } }
        if (gi == 0 && cp >= 0x2000) { stbtt_fontinfo *cj = cjk_font(); if (cj) { int g3 = stbtt_FindGlyphIndex(cj, (int)cp); if (g3) { fi = cj; gi = g3; } } }
        if (cp == 0xA0 && fi != &WFI[wfid > 0 && wfid <= nwf ? wfid : 0]) gi = stbtt_FindGlyphIndex(fi, ' ');
        sc = (font & 0x10) ? stbtt_ScaleForMappingEmToPixels(fi, (float)px) : stbtt_ScaleForPixelHeight(fi, (float)px);
        { int adv, lsb; stbtt_GetGlyphHMetrics(fi, gi, &adv, &lsb); g->adv = adv * sc; g->fi = fi; g->gi = gi; g->sc = sc; }
        stbtt_GetGlyphBitmapBox(fi, gi, sc, sc, &x0, &y0, &x1, &y1);
        g->used = 1; g->font = font; g->px = (unsigned short)px; g->cp = cp; g->w = x1 - x0; g->h = y1 - y0; g->xo = x0; g->yo = y0; g->key = key;
        if (need_bitmap && g->w > 0 && g->h > 0) { g->bm = (unsigned char *)calloc(1, (size_t)g->w * g->h); stbtt_MakeGlyphBitmap(fi, g->bm, g->w, g->h, g->w, sc, sc, gi); }
        return g;
    }
}
static int ascent_px(int px) { int a, d, l; float sc; init(); stbtt_GetFontVMetrics(&FI[0], &a, &d, &l); sc = stbtt_ScaleForPixelHeight(&FI[0], (float)px); return (int)(a * sc + 0.5f); }
int mer_font_height(int px) { int a, d, l; float sc; init(); stbtt_GetFontVMetrics(&FI[0], &a, &d, &l); sc = stbtt_ScaleForPixelHeight(&FI[0], (float)px); return (int)((a - d) * sc + 0.99f); }
/* CSS font-size is the em square; stb's "pixel height" is ascent+descent, about 12% smaller. Page content goes through these *_em versions so 16px text is 16px, as in every other browser;
   the browser's own chrome keeps calling the plain functions. */
int mer_text_width(const char *s, int n, int px, int bold);
void mer_draw_text(u32 *px, int pw, int ph, int x, int y, const char *s, int n, int fsz, int bold, u32 col);
int mer_text_width_em(const char *s, int n, int px, int bold) { return mer_text_width(s, n, px, bold | 0x10); }
int mer_font_height_em(int px) { int a, d, l; float sc; init(); stbtt_GetFontVMetrics(&FI[0], &a, &d, &l); sc = stbtt_ScaleForMappingEmToPixels(&FI[0], (float)px); return (int)((a - d) * sc + 0.99f); }
void mer_draw_text_em(u32 *p, int pw, int ph, int x, int y, const char *s, int n, int fsz, int bold, u32 col) { mer_draw_text(p, pw, ph, x, y, s, n, fsz, bold | 0x10, col); }
int mer_text_width(const char *s, int n, int px, int bold)
{
    int i = 0; float w = 0; if (px < 1) px = 1; if (px > 400) px = 400;
    { Glyph *pv = NULL; while (i < n) { unsigned cp = utf8(s, n, &i); Glyph *g = glyph((bold & 0x1F) | (bold & 0x7F00), px, cp, 0); w += g->adv + kernpair(pv, g); pv = g; } }
    return (int)(w + 0.5f);
}
void mer_draw_text(u32 *px, int pw, int ph, int x, int y, const char *s, int n, int fsz, int bold, u32 col)
{
    int i = 0, base = y + ascent_px(fsz); float pen = (float)x; unsigned cr = (col >> 16) & 255, cg = (col >> 8) & 255, cb = col & 255, ca = (col >> 24) ? (col >> 24) : 255;
    if (fsz < 1) return; if (fsz > 400) fsz = 400;
    if (y > ph || y + fsz * 2 < 0) return;
    while (i < n)
    {
        unsigned cp = utf8(s, n, &i); Glyph *g = glyph((bold & 0x1F) | (bold & 0x7F00), fsz, cp, 1); int gx = (int)(pen + 0.5f) + g->xo, gy = base + g->yo, a, b;
        if (g->bm)
            for (b = 0; b < g->h; b++)
            {
                int yy = gy + b; unsigned char *row = g->bm + (size_t)b * g->w; if (yy < 0 || yy >= ph) continue;
                for (a = 0; a < g->w; a++)
                {
                    unsigned al = row[a], xx = (unsigned)(gx + a); u32 d; unsigned ia;
                    if (!al || (int)xx < 0 || (int)xx >= pw) continue;
                    al = al * ca / 255; ia = 255 - al; d = px[(size_t)yy * pw + xx];
                    px[(size_t)yy * pw + xx] = 0xFF000000u | ((cr * al + ((d >> 16) & 255) * ia) / 255) << 16 | ((cg * al + ((d >> 8) & 255) * ia) / 255) << 8 | ((cb * al + (d & 255) * ia) / 255);
                }
            }
        pen += g->adv; if (i < n) { int i2 = i; unsigned cn = utf8(s, n, &i2); pen += kernpair(g, glyph((bold & 0x1F) | (bold & 0x7F00), fsz, cn, 0)); }
    }
}
