/* woff2.c - WOFF 2.0 -> plain sfnt (W3C WOFF2 spec; same pipeline as Firefox's OTS + google/woff2): Brotli-decompress the table stream,
   undo the glyf/loca (and hmtx) transforms, write a TrueType file that stb_truetype can read. */
#include "mer.h"
#include <stdlib.h>
#include <string.h>
#include <brotli/decode.h>

static const char *const KNOWN[63] = { "cmap", "head", "hhea", "hmtx", "maxp", "name", "OS/2", "post", "cvt ", "fpgm", "glyf", "loca", "prep", "CFF ", "VORG", "EBDT", "EBLC", "gasp", "hdmx", "kern", "LTSH", "PCLT", "VDMX", "vhea", "vmtx", "BASE", "GDEF", "GPOS", "GSUB", "EBSC", "JSTF", "MATH", "CBDT", "CBLC", "COLR", "CPAL", "SVG ", "sbix", "acnt", "avar", "bdat", "bloc", "bsln", "cvar", "fdsc", "feat", "fmtx", "fvar", "gvar", "hsty", "just", "lcar", "mort", "morx", "opbd", "prop", "trak", "Zapf", "Silf", "Glat", "Gloc", "Feat", "Sill" };
typedef struct { unsigned char tag[4]; unsigned flags, orig, tlen, off; int transformed; unsigned char *out; size_t outlen; } Tab;
typedef struct { const unsigned char *p, *e; } Rd;
static int u8r(Rd *r) { return r->p < r->e ? *r->p++ : -1; }
static int u16r(Rd *r) { int a = u8r(r), b = u8r(r); return (a < 0 || b < 0) ? -1 : (a << 8) | b; }
static long b128(Rd *r) { unsigned long v = 0; int i; for (i = 0; i < 5; i++) { int c = u8r(r); if (c < 0) return -1; if (i == 0 && c == 0x80) return -1; v = (v << 7) | (c & 0x7f); if (!(c & 0x80)) return (long)v; } return -1; }
static int r255(Rd *r) { int c = u8r(r); if (c < 0) return -1; if (c == 253) return u16r(r); if (c == 255) { int d = u8r(r); return d < 0 ? -1 : d + 253; } if (c == 254) { int d = u8r(r); return d < 0 ? -1 : d + 506; } return c; }
static void w16(unsigned char *p, unsigned v) { p[0] = (unsigned char)(v >> 8); p[1] = (unsigned char)v; }
static void w32(unsigned char *p, unsigned v) { p[0] = (unsigned char)(v >> 24); p[1] = (unsigned char)(v >> 16); p[2] = (unsigned char)(v >> 8); p[3] = (unsigned char)v; }
static unsigned r16(const unsigned char *p) { return ((unsigned)p[0] << 8) | p[1]; }
static unsigned r32(const unsigned char *p) { return ((unsigned)p[0] << 24) | ((unsigned)p[1] << 16) | ((unsigned)p[2] << 8) | p[3]; }
static int sgn(int flag, int v) { return (flag & 1) ? v : -v; }

/* glyf+loca reconstruction. Returns 1 on success; fills glyf/loca (malloc) */
static int rebuild_glyf(const unsigned char *d, size_t n, unsigned char **glyf, size_t *glen, unsigned char **loca, size_t *llen, int *numGlyphs)
{
    const unsigned char *h = d; unsigned ng, nCS, nPS, fS, gS, cS, bS, iS; Rd nc, np, fl, gl, co, bb, in; const unsigned char *q; unsigned i; size_t cap, o = 0; unsigned char *g, *lc; const unsigned char *bmp; size_t bmpl;
    if (n < 36 || r16(h) != 0) return 0;
    ng = r16(h + 4); nCS = r32(h + 8); nPS = r32(h + 12); fS = r32(h + 16); gS = r32(h + 20); cS = r32(h + 24); bS = r32(h + 28); iS = r32(h + 32);
    q = h + 36;
    if ((size_t)nCS + nPS + fS + gS + cS + bS + iS + 36 > n) return 0;
    nc.p = q; nc.e = q + nCS; q += nCS; np.p = q; np.e = q + nPS; q += nPS; fl.p = q; fl.e = q + fS; q += fS; gl.p = q; gl.e = q + gS; q += gS;
    co.p = q; co.e = q + cS; q += cS; bb.p = q; bb.e = q + bS; q += bS; in.p = q; in.e = q + iS;
    bmpl = ((ng + 31) / 32) * 4; if (bmpl > bS) return 0; bmp = bb.p; bb.p += bmpl;
    cap = (size_t)ng * 64 + 4096 + (size_t)(fS + gS + cS + iS) * 6; g = (unsigned char *)malloc(cap); lc = (unsigned char *)malloc((size_t)(ng + 1) * 4); if (!g || !lc) { free(g); free(lc); return 0; }
#define NEED(k) do { if (o + (k) + 8 > cap) { cap = cap * 2 + (k); g = (unsigned char *)realloc(g, cap); if (!g) { free(lc); return 0; } } } while (0)
    for (i = 0; i < ng; i++)
    {
        int ncont = u16r(&nc), hasbb = (bmp[i >> 3] >> (7 - (i & 7))) & 1; short sc; w32(lc + 4 * i, (unsigned)o);
        if (ncont < 0) goto fail; sc = (short)ncont;
        if (sc == 0) { continue; }
        if (sc == -1)
        {   /* composite: copy components verbatim */
            const unsigned char *cs = co.p; int more = 1, hasinstr = 0; size_t clen; unsigned char *start;
            if (!hasbb) goto fail;
            while (more)
            {   int fl2 = u16r(&co); size_t skip; if (fl2 < 0 || u16r(&co) < 0) goto fail;
                skip = (fl2 & 1) ? 4 : 2; if (fl2 & 8) skip += 2; else if (fl2 & 0x40) skip += 4; else if (fl2 & 0x80) skip += 8;
                if (co.p + skip > co.e) goto fail; co.p += skip; more = fl2 & 0x20; if (fl2 & 0x100) hasinstr = 1; }
            clen = (size_t)(co.p - cs); NEED(clen + 16 + iS);
            start = g + o; w16(start, 0xFFFF); if (bb.p + 8 > bb.e) goto fail; memcpy(start + 2, bb.p, 8); bb.p += 8; memcpy(start + 10, cs, clen); o += 10 + clen;
            if (hasinstr) { int il = r255(&gl); if (il < 0 || in.p + il > in.e) goto fail; NEED((size_t)il + 2); w16(g + o, (unsigned)il); memcpy(g + o + 2, in.p, (size_t)il); in.p += il; o += 2 + (size_t)il; }
        }
        else
        {
            unsigned *end = NULL; int npts = 0, c, k; unsigned char *flg; int *xs, *ys; unsigned char *on; int x = 0, y = 0; int xmin = 32767, xmax = -32768, ymin = 32767, ymax = -32768; int il;
            end = (unsigned *)malloc((size_t)sc * sizeof(unsigned)); if (!end) goto fail;
            for (c = 0; c < sc; c++) { int pc = r255(&np); if (pc < 0) { free(end); goto fail; } npts += pc; end[c] = (unsigned)(npts - 1); }
            if (npts <= 0 || fl.p + npts > fl.e) { free(end); goto fail; }
            xs = (int *)malloc((size_t)npts * sizeof(int) * 2); on = (unsigned char *)malloc((size_t)npts); if (!xs || !on) { free(end); free(xs); free(on); goto fail; } ys = xs + npts; flg = (unsigned char *)fl.p;
            for (k = 0; k < npts; k++)
            {
                int f = flg[k], idx, dx, dy; const unsigned char *b = gl.p; int nb;
                on[k] = !(f >> 7); f &= 0x7f; idx = f;
                if (idx < 10) { nb = 1; dx = 0; dy = sgn(f, ((f & 14) << 7) + b[0]); }
                else if (idx < 20) { nb = 1; dx = sgn(f, (((f - 10) & 14) << 7) + b[0]); dy = 0; }
                else if (idx < 84) { int b0 = f - 20, b1 = b[0]; nb = 1; dx = sgn(f, 1 + (b0 & 0x30) + (b1 >> 4)); dy = sgn(f >> 1, 1 + ((b0 & 0x0c) << 2) + (b1 & 0x0f)); }
                else if (idx < 120) { int b0 = f - 84; nb = 2; dx = sgn(f, 1 + ((b0 / 12) << 8) + b[0]); dy = sgn(f >> 1, 1 + (((b0 % 12) >> 2) << 8) + b[1]); }
                else if (idx < 124) { int b2 = b[1]; nb = 3; dx = sgn(f, (b[0] << 4) + (b2 >> 4)); dy = sgn(f >> 1, ((b2 & 0x0f) << 8) + b[2]); }
                else { nb = 4; dx = sgn(f, (b[0] << 8) + b[1]); dy = sgn(f >> 1, (b[2] << 8) + b[3]); }
                if (gl.p + nb > gl.e) { free(end); free(xs); free(on); goto fail; }
                gl.p += nb; x += dx; y += dy; xs[k] = x; ys[k] = y;
                if (x < xmin) xmin = x; if (x > xmax) xmax = x; if (y < ymin) ymin = y; if (y > ymax) ymax = y;
            }
            fl.p += npts;
            il = r255(&gl); if (il < 0 || in.p + il > in.e) { free(end); free(xs); free(on); goto fail; }
            NEED((size_t)npts * 5 + (size_t)sc * 2 + (size_t)il + 32);
            { unsigned char *s = g + o; w16(s, (unsigned)sc);
              if (hasbb) { if (bb.p + 8 > bb.e) { free(end); free(xs); free(on); goto fail; } memcpy(s + 2, bb.p, 8); bb.p += 8; } else { w16(s + 2, (unsigned)(xmin & 0xffff)); w16(s + 4, (unsigned)(ymin & 0xffff)); w16(s + 6, (unsigned)(xmax & 0xffff)); w16(s + 8, (unsigned)(ymax & 0xffff)); }
              s += 10; for (c = 0; c < sc; c++) { w16(s, end[c]); s += 2; }
              w16(s, (unsigned)il); s += 2; memcpy(s, in.p, (size_t)il); s += il; in.p += il;
              for (k = 0; k < npts; k++) *s++ = on[k] ? 1 : 0;      /* no short vectors, no repeats: every delta is an int16 */
              { int px = 0; for (k = 0; k < npts; k++) { w16(s, (unsigned)((xs[k] - px) & 0xffff)); px = xs[k]; s += 2; } }
              { int py = 0; for (k = 0; k < npts; k++) { w16(s, (unsigned)((ys[k] - py) & 0xffff)); py = ys[k]; s += 2; } }
              o = (size_t)(s - g); }
            free(end); free(xs); free(on);
        }
        while (o & 3) { NEED(4); g[o++] = 0; }
        continue;
    fail: free(g); free(lc); return 0;
    }
    /* loca (long format), offsets recorded above are start offsets; empty glyphs share the next start */
    w32(lc + 4 * ng, (unsigned)o);
    *glyf = g; *glen = o; *loca = lc; *llen = (size_t)(ng + 1) * 4; *numGlyphs = (int)ng; return 1;
#undef NEED
}

unsigned char *mer_woff2_to_sfnt(const unsigned char *d, size_t n, size_t *outlen)
{
    unsigned nt, i, flavor; Rd r; Tab *T; size_t totalU = 0, comp; unsigned char *dec = NULL, *out = NULL; size_t decl, off, o, dirpos; int gi = -1, li = -1, hi = -1, hh = -1, hd = -1, ng = 0;
    unsigned char *glyf = NULL, *loca = NULL; size_t glen = 0, llen = 0; long cl;
    if (n < 48 || memcmp(d, "wOF2", 4)) return NULL;
    flavor = r32(d + 4); nt = r16(d + 12); comp = r32(d + 20);
    if (!nt || nt > 64) return NULL;
    T = (Tab *)calloc(nt, sizeof(Tab)); if (!T) return NULL;
    r.p = d + 48; r.e = d + n;
    for (i = 0; i < nt; i++)
    {
        int fl = u8r(&r), ti; long ol, tl;
        if (fl < 0) goto bad; ti = fl & 63; T[i].flags = (unsigned)fl;
        if (ti == 63) { int k; for (k = 0; k < 4; k++) { int c = u8r(&r); if (c < 0) goto bad; T[i].tag[k] = (unsigned char)c; } } else memcpy(T[i].tag, KNOWN[ti], 4);
        ol = b128(&r); if (ol < 0) goto bad; T[i].orig = (unsigned)ol;
        { int ver = fl >> 6; int isg = !memcmp(T[i].tag, "glyf", 4) || !memcmp(T[i].tag, "loca", 4); T[i].transformed = isg ? (ver == 0) : (ver != 0); }
        if (T[i].transformed) { tl = b128(&r); if (tl < 0) goto bad; T[i].tlen = (unsigned)tl; } else T[i].tlen = T[i].orig;
        if (!memcmp(T[i].tag, "glyf", 4)) gi = (int)i; else if (!memcmp(T[i].tag, "loca", 4)) li = (int)i; else if (!memcmp(T[i].tag, "hmtx", 4)) hi = (int)i; else if (!memcmp(T[i].tag, "hhea", 4)) hh = (int)i; else if (!memcmp(T[i].tag, "head", 4)) hd = (int)i;
        T[i].off = (unsigned)totalU; totalU += T[i].tlen; if (totalU > (96u << 20)) goto bad;
    }
    if ((size_t)(r.p - d) + comp > n) goto bad;
    decl = totalU; dec = (unsigned char *)malloc(decl + 1); if (!dec) goto bad;
    if (BrotliDecoderDecompress(comp, r.p, &decl, dec) != BROTLI_DECODER_RESULT_SUCCESS || decl != totalU) goto bad;
    cl = 0; (void)cl;
    if (gi >= 0 && T[gi].transformed)
    {
        if (!rebuild_glyf(dec + T[gi].off, T[gi].tlen, &glyf, &glen, &loca, &llen, &ng)) goto bad;
        T[gi].out = glyf; T[gi].outlen = glen; if (li >= 0) { T[li].out = loca; T[li].outlen = llen; } else free(loca);
    }
    for (i = 0; i < nt; i++) if (!T[i].out) { T[i].out = dec + T[i].off; T[i].outlen = T[i].tlen; }
    /* head.indexToLocFormat = 1 (we always write long offsets) */
    if (hd >= 0 && gi >= 0 && T[gi].transformed && T[hd].outlen >= 54) { unsigned char *hp = (unsigned char *)malloc(T[hd].outlen); if (!hp) goto bad; memcpy(hp, T[hd].out, T[hd].outlen); w16(hp + 50, 1); T[hd].out = hp; T[hd].off = 0xFFFFFFFFu; }
    /* hmtx transform: lsb values recovered from glyph xMin */
    if (hi >= 0 && T[hi].transformed)
    {
        const unsigned char *s = dec + T[hi].off; unsigned nh, k; int fl2; size_t need; unsigned char *hm; size_t hl; int nglyphs = ng; const unsigned char *gp = (gi >= 0) ? T[gi].out : NULL, *lp = (li >= 0) ? T[li].out : NULL;
        if (hh < 0 || T[hh].outlen < 36 || !gp || !lp || T[hi].tlen < 1) goto bad;
        nh = r16(T[hh].out + 34); fl2 = s[0]; need = 1 + (size_t)nh * 2 + ((fl2 & 1) ? 0 : (size_t)nh * 2) + ((fl2 & 2) ? 0 : (size_t)(nglyphs - nh) * 2);
        if (nh > (unsigned)nglyphs || need > T[hi].tlen) goto bad;
        hl = (size_t)nh * 4 + (size_t)(nglyphs - nh) * 2; hm = (unsigned char *)malloc(hl); if (!hm) goto bad;
        { const unsigned char *adv = s + 1, *lsb1 = adv + nh * 2, *lsb2 = lsb1 + ((fl2 & 1) ? 0 : nh * 2);
          for (k = 0; k < (unsigned)nglyphs; k++)
          {   int lsb; unsigned go = r32(lp + 4 * k), ge = r32(lp + 4 * (k + 1));
              if (k < nh ? (fl2 & 1) : (fl2 & 2)) lsb = (ge > go) ? (short)r16(gp + go + 2) : 0; else lsb = (short)(k < nh ? r16(lsb1 + 2 * k) : r16(lsb2 + 2 * (k - nh)));
              if (k < nh) { w16(hm + 4 * k, r16(adv + 2 * k)); w16(hm + 4 * k + 2, (unsigned)(lsb & 0xffff)); } else w16(hm + (size_t)nh * 4 + 2 * (size_t)(k - nh), (unsigned)(lsb & 0xffff)); } }
        T[hi].out = hm; T[hi].outlen = hl; T[hi].off = 0xFFFFFFFFu;
    }
    /* assemble the sfnt */
    off = 12 + 16 * (size_t)nt; o = off; for (i = 0; i < nt; i++) o += (T[i].outlen + 3) & ~(size_t)3;
    out = (unsigned char *)calloc(1, o + 16); if (!out) goto bad;
    w32(out, flavor); w16(out + 4, nt); { unsigned sr = 1, es = 0; while (sr * 2 <= nt) { sr *= 2; es++; } w16(out + 6, sr * 16); w16(out + 8, es); w16(out + 10, nt * 16 - sr * 16); }
    dirpos = 12; o = off;
    for (i = 0; i < nt; i++) { memcpy(out + dirpos, T[i].tag, 4); w32(out + dirpos + 8, (unsigned)o); w32(out + dirpos + 12, (unsigned)T[i].outlen); memcpy(out + o, T[i].out, T[i].outlen); o += (T[i].outlen + 3) & ~(size_t)3; dirpos += 16; }
    *outlen = o;
    for (i = 0; i < nt; i++) if (T[i].out && !(T[i].out >= dec && T[i].out < dec + totalU)) free(T[i].out);
    free(dec); free(T); return out;
bad:
    if (T) { for (i = 0; i < nt; i++) if (T[i].out && !(dec && T[i].out >= dec && T[i].out < dec + totalU)) free(T[i].out); }
    free(dec); free(T); free(out); (void)hd; return NULL;
}
