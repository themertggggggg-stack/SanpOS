/* Meridien engine core: CSS gradients (linear-, radial-, conic-gradient and the repeating forms).
 * Parsing and colour-stop resolution follow the CSS Images 3/4 rules that Firefox implements (stop fix-up, colour hints,
 * premultiplied interpolation, "to <corner>" magic corners, closest/farthest-side/corner radial sizes, repeating gradients).
 * Original code, written against the specification. */
#include "mer.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <strings.h>

#define MAXST 24

typedef struct { float pf, pp; int has; } GPos;      /* position = pf * length + pp px (has = 0: unset) */

struct Grad {
    int type, rep;                 /* 0 linear 1 radial 2 conic ; repeating */
    float angle;                   /* linear: CSS angle in radians (0 = to top); conic: start angle */
    int cx, cy;                    /* linear corner: 0 none, else +1/-1 for x and y */
    int shape;                     /* radial: 0 ellipse 1 circle */
    int size;                      /* radial: 0 farthest-corner 1 closest-corner 2 farthest-side 3 closest-side 4 explicit */
    GPos rx, ry;                   /* radial explicit radii (px or percent) */
    GPos px, py;                   /* centre (percent / px), default 50% 50% */
    int nst;
    u32 col[MAXST];
    GPos pos[MAXST];
    float hint[MAXST];             /* colour hint before this stop, fraction of the span (0..1), < 0 = none */
    int hint_set[MAXST];
    GPos hint_pos[MAXST];
};

static const char *sw(const char *p) { while (*p && isspace((unsigned char)*p)) p++; return p; }

/* the end of a balanced (...) group that starts at p[0] == '(' ; returns pointer to the char after ')' */
static const char *grp_end(const char *p)
{
    int d = 0;
    for (; *p; p++) { if (*p == '(') d++; else if (*p == ')') { if (--d == 0) return p + 1; } }
    return p;
}

/* split "a, b(c,d), e" at top-level commas: fills s[],e[] ; returns the count */
static int split_args(const char *a, const char *z, const char **s, const char **e, int max)
{
    int n = 0, d = 0; const char *st = a, *p;
    for (p = a; p < z; p++)
    {
        if (*p == '(') d++; else if (*p == ')') d--;
        else if (*p == ',' && d == 0) { if (n < max) { s[n] = st; e[n] = p; n++; } st = p + 1; }
    }
    if (n < max) { s[n] = st; e[n] = z; n++; }
    return n;
}

/* a length / percentage token -> GPos */
static int parse_pos(const char *t, const char *z, GPos *o)
{
    char b[48]; size_t L; char *e; double v;
    while (t < z && isspace((unsigned char)*t)) t++;
    while (z > t && isspace((unsigned char)z[-1])) z--;
    L = (size_t)(z - t); if (L == 0 || L >= sizeof b) return 0;
    memcpy(b, t, L); b[L] = 0;
    if (!isdigit((unsigned char)b[0]) && b[0] != '.' && b[0] != '-' && b[0] != '+') return 0;
    v = strtod(b, &e); if (e == b) return 0;
    o->has = 1; o->pf = 0; o->pp = 0;
    if (*e == '%') o->pf = (float)v / 100.0f;
    else if (!strncasecmp(e, "px", 2) || !*e) o->pp = (float)v;
    else if (!strncasecmp(e, "rem", 3) || !strncasecmp(e, "em", 2)) o->pp = (float)v * 16.0f;
    else if (!strncasecmp(e, "pt", 2)) o->pp = (float)v * 4.0f / 3.0f;
    else if (!strncasecmp(e, "vw", 2) || !strncasecmp(e, "vh", 2)) o->pp = (float)v * 8.0f;
    else if (!strncasecmp(e, "cm", 2)) o->pp = (float)v * 37.795f;
    else if (!strncasecmp(e, "mm", 2)) o->pp = (float)v * 3.7795f;
    else if (!strncasecmp(e, "in", 2)) o->pp = (float)v * 96.0f;
    else return 0;
    return 1;
}

/* an angle token (deg, grad, rad, turn) -> radians; plain 0 allowed */
static int parse_angle(const char *t, const char *z, float *rad)
{
    char b[40]; size_t L; char *e; double v;
    while (t < z && isspace((unsigned char)*t)) t++;
    while (z > t && isspace((unsigned char)z[-1])) z--;
    L = (size_t)(z - t); if (L == 0 || L >= sizeof b) return 0;
    memcpy(b, t, L); b[L] = 0;
    v = strtod(b, &e); if (e == b) return 0;
    if (!strncasecmp(e, "deg", 3)) *rad = (float)(v * M_PI / 180.0);
    else if (!strncasecmp(e, "grad", 4)) *rad = (float)(v * M_PI / 200.0);
    else if (!strncasecmp(e, "rad", 3)) *rad = (float)v;
    else if (!strncasecmp(e, "turn", 4)) *rad = (float)(v * 2.0 * M_PI);
    else if (!*e && v == 0) *rad = 0;
    else return 0;
    return 1;
}

static int is_kw(const char *t, const char *z, const char *kw)
{
    size_t n = strlen(kw); while (t < z && isspace((unsigned char)*t)) t++;
    return (size_t)(z - t) >= n && !strncasecmp(t, kw, n) && (t + n == z || isspace((unsigned char)t[n]));
}

/* "left 20% top 10px", "center", "30% 30%", "right" ... -> centre position; returns the number of tokens used */
static void parse_position(const char *t, const char *z, GPos *x, GPos *y)
{
    const char *w[4]; size_t wl[4]; int n = 0, i;
    x->pf = .5f; x->pp = 0; x->has = 1; y->pf = .5f; y->pp = 0; y->has = 1;
    while (t < z && n < 4)
    {
        const char *s; while (t < z && isspace((unsigned char)*t)) t++; if (t >= z) break;
        s = t; while (t < z && !isspace((unsigned char)*t)) t++;
        w[n] = s; wl[n] = (size_t)(t - s); n++;
    }
    if (n == 0) return;
    {   int xset = 0, yset = 0;
        for (i = 0; i < n; i++)
        {
            const char *s = w[i]; size_t L = wl[i]; GPos p;
            int isx = L == 4 && !strncasecmp(s, "left", 4), isxr = L == 5 && !strncasecmp(s, "right", 5), isy = L == 3 && !strncasecmp(s, "top", 3), isyb = L == 6 && !strncasecmp(s, "bottom", 6), isc = L == 6 && !strncasecmp(s, "center", 6);
            if (isx) { x->pf = 0; x->pp = 0; xset = 1; }
            else if (isxr) { x->pf = 1; x->pp = 0; xset = 1; }
            else if (isy) { y->pf = 0; y->pp = 0; yset = 1; }
            else if (isyb) { y->pf = 1; y->pp = 0; yset = 1; }
            else if (isc) { if (!xset && (i == 0 || yset)) xset = 1; else yset = 1; }
            else if (parse_pos(s, s + L, &p))
            {   /* an offset after a keyword moves from that edge; a bare value is x then y */
                if (i > 0 && (wl[i - 1] == 4 || wl[i - 1] == 5 || wl[i - 1] == 3 || wl[i - 1] == 6) && (!strncasecmp(w[i - 1], "left", 4) || !strncasecmp(w[i - 1], "right", 5) || !strncasecmp(w[i - 1], "top", 3) || !strncasecmp(w[i - 1], "bottom", 6)))
                {   int right = wl[i - 1] == 5, bottom = wl[i - 1] == 6;
                    if (wl[i - 1] == 4 || right) { if (right) { x->pf = 1 - p.pf; x->pp = -p.pp; } else { x->pf = p.pf; x->pp = p.pp; } }
                    else { if (bottom) { y->pf = 1 - p.pf; y->pp = -p.pp; } else { y->pf = p.pf; y->pp = p.pp; } }
                }
                else if (!xset) { *x = p; xset = 1; } else { *y = p; yset = 1; }
            }
        }
    }
}

Grad *grad_parse(const char *t, size_t cap_unused)
{
    Grad *g; const char *open, *close, *s[MAXST + 4], *e[MAXST + 4]; int n, i, first = 0, rep = 0, type = -1;
    (void)cap_unused;
    if (!t) return NULL;
    if (!strncasecmp(t, "repeating-", 10)) { rep = 1; t += 10; }
    if (!strncasecmp(t, "linear-gradient", 15)) type = 0; else if (!strncasecmp(t, "radial-gradient", 15)) type = 1; else if (!strncasecmp(t, "conic-gradient", 14)) type = 2;
    if (type < 0) return NULL;
    open = strchr(t, '('); if (!open) return NULL;
    close = grp_end(open); if (close <= open + 1) return NULL; close--;     /* the ')' */
    n = split_args(open + 1, close, s, e, MAXST + 4); if (n < 2) return NULL;
    g = (Grad *)calloc(1, sizeof *g); if (!g) return NULL;
    g->type = type; g->rep = rep; g->px.pf = g->py.pf = .5f; g->px.has = g->py.has = 1; g->angle = type == 0 ? (float)M_PI : 0;
    /* ---- the first argument may be a configuration ---- */
    {   const char *a = sw(s[0]), *z = e[0]; int cfg = 0;
        if (type == 0)
        {   float r;
            if (is_kw(a, z, "to"))
            {   const char *q = a + 2; int hx = 0, hy = 0;
                while (q < z) { q = sw(q); if (q >= z) break;
                    if (!strncasecmp(q, "left", 4)) { hx = -1; q += 4; } else if (!strncasecmp(q, "right", 5)) { hx = 1; q += 5; }
                    else if (!strncasecmp(q, "top", 3)) { hy = -1; q += 3; } else if (!strncasecmp(q, "bottom", 6)) { hy = 1; q += 6; } else break; }
                if (hx && hy) { g->cx = hx; g->cy = hy; } else if (hx) g->angle = hx > 0 ? (float)(M_PI / 2) : (float)(3 * M_PI / 2); else if (hy) g->angle = hy < 0 ? 0 : (float)M_PI;
                cfg = 1;
            }
            else if (parse_angle(a, z, &r)) { g->angle = r; cfg = 1; }
        }
        else if (type == 1)
        {   const char *at = NULL, *q; int hit = 0;
            for (q = a; q + 1 < z; q++) if ((q == a || isspace((unsigned char)q[-1])) && !strncasecmp(q, "at", 2) && (q + 2 >= z || isspace((unsigned char)q[2]))) { at = q; break; }
            { const char *cz = at ? at : z, *w = a;
              while (w < cz)
              {   const char *ws; size_t L; w = sw(w); if (w >= cz) break; ws = w; while (w < cz && !isspace((unsigned char)*w)) w++; L = (size_t)(w - ws);
                  if (L == 6 && !strncasecmp(ws, "circle", 6)) { g->shape = 1; hit = 1; }
                  else if (L == 7 && !strncasecmp(ws, "ellipse", 7)) { g->shape = 0; hit = 1; }
                  else if (L == 12 && !strncasecmp(ws, "closest-side", 12)) { g->size = 3; hit = 1; }
                  else if (L == 14 && !strncasecmp(ws, "closest-corner", 14)) { g->size = 1; hit = 1; }
                  else if (L == 12 && !strncasecmp(ws, "farthest-side", 12)) { g->size = 2; hit = 1; }
                  else if (L == 14 && !strncasecmp(ws, "farthest-corner", 14)) { g->size = 0; hit = 1; }
                  else { GPos p; if (parse_pos(ws, ws + L, &p)) { if (!g->rx.has) { g->rx = p; g->size = 4; } else g->ry = p; hit = 1; } } }
              if (g->size == 4 && g->rx.has && !g->ry.has) { g->shape = 1; }
              else if (g->size == 4 && g->ry.has) g->shape = 0; }
            if (at) { parse_position(at + 2, z, &g->px, &g->py); hit = 1; }
            cfg = hit;
        }
        else
        {   const char *q = a; int hit = 0;
            if (is_kw(q, z, "from")) { float r; const char *fe = q + 4; const char *ae = sw(fe); const char *k = ae; while (k < z && !isspace((unsigned char)*k)) k++; if (parse_angle(ae, k, &r)) g->angle = r; hit = 1; q = k; }
            { const char *at = NULL, *k; for (k = q; k + 1 < z; k++) if ((k == q || isspace((unsigned char)k[-1])) && !strncasecmp(k, "at", 2) && (k + 2 >= z || isspace((unsigned char)k[2]))) { at = k; break; }
              if (at) { parse_position(at + 2, z, &g->px, &g->py); hit = 1; } }
            cfg = hit;
        }
        first = cfg ? 1 : 0;
    }
    /* ---- stops ---- */
    for (i = first; i < n && g->nst < MAXST; i++)
    {
        const char *a = sw(s[i]), *z = e[i], *ce; char tmp[96]; size_t L; GPos p1, p2; u32 c; int hasc;
        while (z > a && isspace((unsigned char)z[-1])) z--;
        if (z <= a) continue;
        /* a bare length/percentage between two stops is a colour hint */
        if (parse_pos(a, z, &p1) && g->nst > 0 && !(a[0] == '#' || isalpha((unsigned char)a[0])))
        { g->hint_set[g->nst] = 1; g->hint_pos[g->nst] = p1; continue; }
        /* colour token: ends at the first top-level space after it */
        ce = a; { int d = 0; while (ce < z) { if (*ce == '(') d++; else if (*ce == ')') d--; else if (isspace((unsigned char)*ce) && d == 0) break; ce++; } }
        L = (size_t)(ce - a); if (L >= sizeof tmp) { continue; }
        memcpy(tmp, a, L); tmp[L] = 0;
        hasc = css_parse_color(tmp, &c);
        if (!hasc) { if (!strncasecmp(tmp, "currentcolor", 12)) { c = 0xFF000000u; hasc = 1; } else continue; }
        g->col[g->nst] = c;
        g->pos[g->nst].has = 0;
        {   const char *q = sw(ce); GPos pp;
            if (q < z)
            {   const char *k = q; while (k < z && !isspace((unsigned char)*k)) k++;
                if (g->type == 2 ? 0 : 1) { if (parse_pos(q, k, &pp)) { g->pos[g->nst] = pp; q = sw(k); if (q < z) { const char *k2 = q; while (k2 < z && !isspace((unsigned char)*k2)) k2++; if (parse_pos(q, k2, &p2)) { /* two positions: two stops with the same colour */
                        if (g->nst + 1 < MAXST) { g->col[g->nst + 1] = c; g->pos[g->nst + 1] = p2; g->nst++; } } } } }
                else { float r; if (parse_angle(q, k, &r)) { g->pos[g->nst].has = 1; g->pos[g->nst].pf = r / (float)(2 * M_PI); g->pos[g->nst].pp = 0; q = sw(k); if (q < z) { const char *k2 = q; while (k2 < z && !isspace((unsigned char)*k2)) k2++; if (parse_angle(q, k2, &r) && g->nst + 1 < MAXST) { g->col[g->nst + 1] = c; g->pos[g->nst + 1].has = 1; g->pos[g->nst + 1].pf = r / (float)(2 * M_PI); g->pos[g->nst + 1].pp = 0; g->nst++; } } }
                       else if (parse_pos(q, k, &pp)) g->pos[g->nst] = pp; }
            }
        }
        g->nst++;
    }
    if (g->nst < 1) { free(g); return NULL; }
    if (g->nst == 1) { g->col[1] = g->col[0]; g->pos[1] = g->pos[0]; g->nst = 2; g->pos[0].has = 0; g->pos[1].has = 0; }
    return g;
}

void grad_free(Grad *g) { free(g); }

/* ---- resolved colour stops for one box ---- */
typedef struct { int n; float t[MAXST]; float c[MAXST][4]; /* premultiplied r,g,b,a 0..1 */ float hm[MAXST]; /* mid-hint (fraction) or -1 */ } Ramp;

static void ramp_build(const Grad *g, float len, Ramp *r)
{
    int i, n = g->nst; float prev;
    if (len < 1) len = 1;
    r->n = n;
    for (i = 0; i < n; i++)
    {
        u32 c = g->col[i]; float a = (float)(c >> 24) / 255.0f;
        r->c[i][0] = (float)((c >> 16) & 255) / 255.0f * a; r->c[i][1] = (float)((c >> 8) & 255) / 255.0f * a; r->c[i][2] = (float)(c & 255) / 255.0f * a; r->c[i][3] = a;
        r->t[i] = g->pos[i].has ? g->pos[i].pf + g->pos[i].pp / len : -1e9f;
        r->hm[i] = -1;
    }
    if (r->t[0] < -1e8f) r->t[0] = 0;
    if (r->t[n - 1] < -1e8f) r->t[n - 1] = 1;
    prev = r->t[0];
    for (i = 1; i < n; i++) if (r->t[i] > -1e8f) { if (r->t[i] < prev) r->t[i] = prev; prev = r->t[i]; }
    for (i = 1; i < n - 1; i++)
    {
        if (r->t[i] < -1e8f)
        {   int j = i + 1, k; float a = r->t[i - 1], b; while (r->t[j] < -1e8f) j++; b = r->t[j];
            for (k = i; k < j; k++) r->t[k] = a + (b - a) * (float)(k - i + 1) / (float)(j - i + 1);
            i = j - 1;
        }
    }
    if (r->t[n - 1] < r->t[n - 2]) r->t[n - 1] = r->t[n - 2];
    for (i = 1; i < n; i++)
        if (g->hint_set[i])
        {   float h = g->hint_pos[i].pf + g->hint_pos[i].pp / len, a = r->t[i - 1], b = r->t[i];
            if (b > a) { float f = (h - a) / (b - a); if (f < 0) f = 0; if (f > 1) f = 1; r->hm[i] = f; }
        }
}

/* colour at gradient coordinate t (fraction of the gradient line); out premultiplied */
static void ramp_at(const Ramp *r, float t, float *o)
{
    int i, n = r->n;
    if (t <= r->t[0]) { memcpy(o, r->c[0], 16); return; }
    if (t >= r->t[n - 1]) { memcpy(o, r->c[n - 1], 16); return; }
    for (i = 1; i < n; i++)
        if (t < r->t[i])
        {   float a = r->t[i - 1], b = r->t[i], f = b > a ? (t - a) / (b - a) : 1; int k;
            if (r->hm[i] >= 0)
            {   float h = r->hm[i]; if (h <= 0.0001f) f = 1; else if (h >= 0.9999f) f = 0; else f = powf(f, logf(.5f) / logf(h)); }
            for (k = 0; k < 4; k++) o[k] = r->c[i - 1][k] + (r->c[i][k] - r->c[i - 1][k]) * f;
            return;
        }
    memcpy(o, r->c[n - 1], 16);
}

/* paint into a w x h box of the destination at (x,y). cover(i,j) is supplied by the caller through the clip callback. */
void grad_paint(const Grad *g, int w, int h, int i0, int i1, int j0, int j1, void *ctx, void (*put)(void *ctx, int i, int j, u32 argb))
{
    Ramp r; int i, j; float dx = 0, dy = 0, len = 1, cx, cy, rx = 1, ry = 1;
    if (w <= 0 || h <= 0) return;
    if (i0 < 0) i0 = 0; if (j0 < 0) j0 = 0; if (i1 > w) i1 = w; if (j1 > h) j1 = h; if (i0 >= i1 || j0 >= j1) return;
    cx = g->px.pf * (float)w + g->px.pp; cy = g->py.pf * (float)h + g->py.pp;
    if (g->type == 0)
    {
        if (g->cx) { dx = (float)g->cx * (float)h; dy = (float)g->cy * (float)w; { float m = sqrtf(dx * dx + dy * dy); dx /= m; dy /= m; } }
        else { dx = sinf(g->angle); dy = -cosf(g->angle); }
        len = fabsf((float)w * dx) + fabsf((float)h * dy); if (len < 1) len = 1;
        cx = (float)w / 2; cy = (float)h / 2;
    }
    else if (g->type == 1)
    {
        float l = cx, rr = (float)w - cx, t = cy, b = (float)h - cy;
        float cs_x = l < rr ? l : rr, cs_y = t < b ? t : b, fs_x = l > rr ? l : rr, fs_y = t > b ? t : b;
        if (g->size == 4)
        {   rx = g->rx.pf * (float)w + g->rx.pp; ry = g->shape ? rx : (g->ry.has ? g->ry.pf * (float)h + g->ry.pp : rx);
            if (g->shape && g->rx.pf != 0) rx = ry = g->rx.pf * (float)w;       /* a circle cannot take a percentage; use the width as the reference */
        }
        else if (g->shape)
        {   float rc;
            if (g->size == 3) rc = cs_x < cs_y ? cs_x : cs_y; else if (g->size == 2) rc = fs_x > fs_y ? fs_x : fs_y;
            else if (g->size == 1) rc = sqrtf(cs_x * cs_x + cs_y * cs_y); else rc = sqrtf(fs_x * fs_x + fs_y * fs_y);
            rx = ry = rc;
        }
        else
        {   if (g->size == 3) { rx = cs_x; ry = cs_y; } else if (g->size == 2) { rx = fs_x; ry = fs_y; }
            else { float k = g->size == 1 ? sqrtf(2.0f) / 2.0f * 1.0f : sqrtf(2.0f); float bx = g->size == 1 ? cs_x : fs_x, by = g->size == 1 ? cs_y : fs_y; rx = bx * (g->size == 1 ? 1.4142136f : k); ry = by * (g->size == 1 ? 1.4142136f : k); }
        }
        if (rx < 0.5f) rx = 0.5f; if (ry < 0.5f) ry = 0.5f;
        len = rx;
    }
    else len = 1;
    ramp_build(g, g->type == 2 ? 1.0f : len, &r);
    {   float t0 = r.t[0], t1 = r.t[r.n - 1], per = t1 - t0;
        for (j = j0; j < j1; j++)
        {
            float py = (float)j + .5f - cy;
            for (i = i0; i < i1; i++)
            {
                float px = (float)i + .5f - cx, t, o[4]; u32 a, rr, gg, bb;
                if (g->type == 0) t = (px * dx + py * dy) / len + .5f;
                else if (g->type == 1) { float u = px / rx, v = py / ry; t = sqrtf(u * u + v * v); }
                else { float an = atan2f(px, -py) - g->angle; t = an / (float)(2 * M_PI); t -= floorf(t); }
                if (g->rep && per > 0.00001f) { t = t0 + fmodf(t - t0, per); if (t < t0) t += per; }
                ramp_at(&r, t, o);
                a = (u32)(o[3] * 255.0f + .5f); if (a > 255) a = 255;
                if (a == 0) { put(ctx, i, j, 0); continue; }
                rr = (u32)(o[0] / o[3] * 255.0f + .5f); gg = (u32)(o[1] / o[3] * 255.0f + .5f); bb = (u32)(o[2] / o[3] * 255.0f + .5f);
                if (rr > 255) rr = 255; if (gg > 255) gg = 255; if (bb > 255) bb = 255;
                put(ctx, i, j, a << 24 | rr << 16 | gg << 8 | bb);
            }
        }
    }
}
