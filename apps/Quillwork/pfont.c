/* pfont.c - embedded fonts and a glyph cache (stb_truetype rasteriser) */
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include "gfx.h"
#include "parch.h"
#define STB_TRUETYPE_IMPLEMENTATION
#include "stb_truetype.h"
#include "fonts_data.h"
#include "uifonts_data.h"

static stbtt_fontinfo fi[14]; static int fiOk[14];          /* 0..11 the document fonts, 12 / 13 the interface font (Open Sans, Open Sans Bold) */

int PF_Face(int fam, int bold, int italic)
{
    if (fam < 0 || fam >= NFAM) fam = 0;
    return fam * 4 + (bold ? 1 : 0) + (italic ? 2 : 0);
}

static stbtt_fontinfo *Face(int face)
{
    if (face < 0 || face > 13) face = 0;
    if (!fiOk[face]) {
        if (!stbtt_InitFont(&fi[face], face < 12 ? pf_files[face].d : pf_ui_files[face - 12].d, 0)) { if (face != 0) return Face(0); return NULL; }
        fiOk[face] = 1;
    }
    return &fi[face];
}

void PF_Metrics(int face, float em, float *asc, float *desc, float *lineh)
{
    stbtt_fontinfo *f = Face(face); int a, d, g; float s;
    if (!f) { *asc = em * 0.9f; *desc = em * 0.25f; *lineh = em * 1.2f; return; }
    stbtt_GetFontVMetrics(f, &a, &d, &g);
    s = stbtt_ScaleForMappingEmToPixels(f, em);
    *asc = a * s; *desc = -d * s; *lineh = (a - d + g) * s;
}

/* advances: a small cache per (face, size) for the Latin range so layout is fast */
#define ADVSLOTS 24
static struct { int face, emq; float adv[0x180]; unsigned char have[0x180]; } advc[ADVSLOTS]; static int advn, advNext;

float PF_Adv(int face, float em, u32 cp)
{
    stbtt_fontinfo *f = Face(face); int emq = (int)(em * 16.0f + 0.5f), i, slot = -1, a, l;
    if (!f) return em * 0.5f;
    if (cp < 0x180) {
        for (i = 0; i < advn; i++) if (advc[i].face == face && advc[i].emq == emq) { slot = i; break; }
        if (slot < 0) {
            if (advn < ADVSLOTS) slot = advn++; else { slot = advNext; advNext = (advNext + 1) % ADVSLOTS; }
            advc[slot].face = face; advc[slot].emq = emq; memset(advc[slot].have, 0, sizeof advc[slot].have);
        }
        if (advc[slot].have[cp]) return advc[slot].adv[cp];
    }
    stbtt_GetCodepointHMetrics(f, (int)cp, &a, &l);
    { float v = a * stbtt_ScaleForMappingEmToPixels(f, em);
      if (slot >= 0) { advc[slot].adv[cp] = v; advc[slot].have[cp] = 1; }
      return v; }
}

/* glyph bitmaps */
#define GN 4096
static struct { u32 k1, k2; PFGlyph g; int used; } gc[GN]; static int gcount;
static unsigned char gamma_lut[256]; static int gammaOk;

static void FlushGlyphs(void)
{
    int i;
    for (i = 0; i < GN; i++) if (gc[i].used) { if (gc[i].g.cov) free((void *)gc[i].g.cov); gc[i].used = 0; gc[i].g.cov = NULL; }
    gcount = 0;
}

const PFGlyph *PF_Glyph(int face, float em, u32 cp)
{
    stbtt_fontinfo *f = Face(face); u32 k1 = ((u32)face << 16) | (u32)(em * 8.0f + 0.5f), h, tries;
    float s; int w, hh, xo, yo; unsigned char *bm; static PFGlyph none;
    if (!f) return &none;
    if (!gammaOk) { int i; for (i = 0; i < 256; i++) gamma_lut[i] = (unsigned char)(255.0 * pow(i / 255.0, 0.82) + 0.5); gammaOk = 1; }
    h = (k1 * 2654435761u) ^ (cp * 40503u); h %= GN;
    for (tries = 0; tries < GN; tries++, h = (h + 1) % GN) {
        if (!gc[h].used) break;
        if (gc[h].k1 == k1 && gc[h].k2 == cp) return &gc[h].g;
    }
    if (gcount > GN * 3 / 4) { FlushGlyphs(); h = ((k1 * 2654435761u) ^ (cp * 40503u)) % GN; }
    s = stbtt_ScaleForMappingEmToPixels(f, em);
    {   int gi = stbtt_FindGlyphIndex(f, (int)cp);
        u32 use = cp; if (!gi && cp != ' ' && cp != '\t') use = '?';
        bm = stbtt_GetCodepointBitmap(f, s, s, (int)use, &w, &hh, &xo, &yo); }
    gc[h].used = 1; gc[h].k1 = k1; gc[h].k2 = cp; gcount++;
    gc[h].g.w = w; gc[h].g.h = hh; gc[h].g.xo = xo; gc[h].g.yo = yo; gc[h].g.cov = NULL;
    if (bm && w > 0 && hh > 0) {
        unsigned char *own = (unsigned char *)malloc((size_t)w * hh); int i;
        if (own) { for (i = 0; i < w * hh; i++) own[i] = gamma_lut[bm[i]]; gc[h].g.cov = own; }
    }
    if (bm) stbtt_FreeBitmap(bm, NULL);
    return &gc[h].g;
}

void PF_DrawGlyph(float x, int baseline, int face, float em, u32 cp, u32 col, int alpha)
{
    const PFGlyph *g;
    if (cp == ' ' || cp == '\t' || cp == '\n') return;
    x *= G_Scale; baseline = (int)floorf(baseline * G_Scale + 0.5f); em *= G_Scale;          /* layout is in logical pixels, the glyph is drawn at the real size */
    g = PF_Glyph(face, em, cp);
    if (g->cov) G_Mask((int)floorf(x + 0.5f) + g->xo, baseline + g->yo, g->w, g->h, g->cov, col, alpha);
}

int PF_Utf8(const char *s, u32 *cp)
{
    const unsigned char *u = (const unsigned char *)s;
    if (u[0] < 0x80) { *cp = u[0]; return 1; }
    if ((u[0] & 0xE0) == 0xC0 && (u[1] & 0xC0) == 0x80) { *cp = ((u32)(u[0] & 0x1F) << 6) | (u[1] & 0x3F); return 2; }
    if ((u[0] & 0xF0) == 0xE0 && (u[1] & 0xC0) == 0x80 && (u[2] & 0xC0) == 0x80) { *cp = ((u32)(u[0] & 0x0F) << 12) | ((u32)(u[1] & 0x3F) << 6) | (u[2] & 0x3F); return 3; }
    if ((u[0] & 0xF8) == 0xF0 && (u[1] & 0xC0) == 0x80 && (u[2] & 0xC0) == 0x80 && (u[3] & 0xC0) == 0x80) { *cp = ((u32)(u[0] & 7) << 18) | ((u32)(u[1] & 0x3F) << 12) | ((u32)(u[2] & 0x3F) << 6) | (u[3] & 0x3F); return 4; }
    *cp = u[0]; return 1;                                   /* not UTF-8: take the byte as Latin-1 */
}

float PF_TextW(int face, float em, const char *s, int len)
{
    float w = 0; int i = 0; u32 cp;
    if (len < 0) len = (int)strlen(s);
    while (i < len) { i += PF_Utf8(s + i, &cp); w += PF_Adv(face, em, cp); }
    return w;
}

void PF_DrawUI(float x, int baseline, int face, float em, const char *s, u32 col, int alpha)
{
    int i = 0; u32 cp;
    while (s[i]) { i += PF_Utf8(s + i, &cp); PF_DrawGlyph(x, baseline, face, em, cp, col, alpha); x += PF_Adv(face, em, cp); }
}
