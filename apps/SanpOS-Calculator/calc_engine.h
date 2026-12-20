/* calc_engine.h - SanpOS Calculator maths engine.
   Own code, no external dependencies besides libm. Pure C: the same file is unit-tested on the host.
   Everything is done in double precision; results are shown with 15 significant digits. */
#ifndef CALC_ENGINE_H
#define CALC_ENGINE_H

#include <math.h>
#include <string.h>
#include <float.h>

#define CE_PI       3.14159265358979323846
#define CE_MAXARGS  24
#define CE_NEST     36          /* maximum bracket / function nesting (keeps stack use small) */
#define CE_DEPTH    6           /* maximum nesting of sum()/int()/solve() inside each other */
#define CE_BUF      1100

enum { ANG_DEG = 0, ANG_RAD = 1, ANG_GRAD = 2 };

typedef struct CalcCtx
{
    int            angle;
    double         var[26];
    unsigned char  vset[26];
    double         ans;
    int            hasAns;
    double         mem;
    unsigned long  steps;
    unsigned long  budget;          /* 0 = unlimited; otherwise abort silently after this many steps */
    int          (*tick)(void *);   /* called every 1024 steps; return non-zero to abort */
    void          *tickUser;
    int            stopped;         /* 0 running, 1 aborted by tick, 2 budget exhausted */
    int            depth, nest;
    unsigned long long seed;
    char           err[120];
    int            errpos;          /* index into the ORIGINAL text, or -1 */
} CalcCtx;

typedef struct Parser
{
    CalcCtx    *c;
    const char *s;
    int         pos, end;
    int         pct;                /* last term was a bare "NN%" */
} Parser;

static const double ce_p10[23] = { 1e0, 1e1, 1e2, 1e3, 1e4, 1e5, 1e6, 1e7, 1e8, 1e9, 1e10, 1e11, 1e12, 1e13, 1e14, 1e15,
                                   1e16, 1e17, 1e18, 1e19, 1e20, 1e21, 1e22 };

static int    ce_isdig(int c) { return c >= '0' && c <= '9'; }
static int    ce_isalp(int c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z'); }
static int    ce_low(int c)   { return (c >= 'A' && c <= 'Z') ? c + 32 : c; }
static int    ce_isfin(double x) { return x == x && x <= DBL_MAX && x >= -DBL_MAX; }
/* exact powers of ten in long double (x87 80-bit): exact up to 1e27, used so decimal <-> binary rounding is right */
static long double ce_p10l(int n)
{
    long double r = 1.0L, b = 10.0L;
    if (n < 0) n = 0;
    if (n > 4000) n = 4000;
    while (n) { if (n & 1) r *= b; b *= b; n >>= 1; }
    return r;
}
static double ce_pow10(int e)
{
    if (e >= 0 && e <= 22)  return ce_p10[e];
    if (e < 0 && e >= -22)  return 1.0 / ce_p10[-e];
    return pow(10.0, (double)e);
}

/* ---------- small string helpers (no libc printf needed) ---------- */
static void ce_cat(char *d, int max, const char *s)
{
    int n = (int)strlen(d);
    while (*s && n < max - 1) d[n++] = *s++;
    d[n] = 0;
}
static void ce_catc(char *d, int max, char ch)
{
    int n = (int)strlen(d);
    if (n < max - 1) { d[n] = ch; d[n + 1] = 0; }
}
static void ce_cati(char *d, int max, long v)
{
    char t[24]; int n = 0;
    unsigned long u = v < 0 ? (unsigned long)(-v) : (unsigned long)v;
    if (v < 0) ce_catc(d, max, '-');
    do { t[n++] = (char)('0' + u % 10); u /= 10; } while (u && n < 22);
    while (n) ce_catc(d, max, t[--n]);
}

/* ---------- errors ---------- */
static int ce_fail(Parser *p, int pos, const char *a, const char *b)
{
    CalcCtx *c = p->c;
    if (c->err[0] == 0)
    {
        c->err[0] = 0;
        ce_cat(c->err, (int)sizeof c->err, a);
        if (b) ce_cat(c->err, (int)sizeof c->err, b);
        c->errpos = (c->depth <= 1) ? pos : -1;
    }
    return 0;
}
#define CE_ERR(p) ((p)->c->err[0] != 0)

static int ce_check(Parser *p)
{
    CalcCtx *c = p->c;
    c->steps++;
    if (c->budget && c->steps > c->budget) { c->stopped = 2; ce_fail(p, p->pos, "Too long for a live preview", 0); return 1; }
    if ((c->steps & 1023UL) == 0 && c->tick && c->tick(c->tickUser))
    {
        c->stopped = 1; ce_fail(p, p->pos, "Stopped: the calculation took too long", 0); return 1;
    }
    return c->err[0] != 0;
}

static void ce_skip(Parser *p) { while (p->pos < p->end && (p->s[p->pos] == ' ' || p->s[p->pos] == '\t')) p->pos++; }
static int  ce_cur(Parser *p) { return p->pos < p->end ? (unsigned char)p->s[p->pos] : 0; }

/* does the word 'w' (lowercase) start at the current position, as a whole word? */
static int ce_kw(Parser *p, const char *w)
{
    int i = 0, k = p->pos;
    while (w[i])
    {
        if (k >= p->end || ce_low((unsigned char)p->s[k]) != w[i]) return 0;
        i++; k++;
    }
    if (k < p->end && (ce_isalp((unsigned char)p->s[k]) || ce_isdig((unsigned char)p->s[k]))) return 0;
    return 1;
}

static double ce_or(Parser *p);
static double ce_unary(Parser *p);

/* evaluate s[from,to) with a fresh parser sharing the context */
static int ce_range(CalcCtx *c, const char *s, int from, int to, double *out)
{
    Parser q;
    q.c = c; q.s = s; q.pos = from; q.end = to; q.pct = 0;
    *out = 0;
    if (c->depth >= CE_DEPTH) { ce_fail(&q, from, "Calculation nested too deeply", 0); return 0; }
    c->depth++;
    *out = ce_or(&q);
    c->depth--;
    if (!c->err[0])
    {
        ce_skip(&q);
        if (q.pos < q.end) { char t[2]; t[0] = (char)q.s[q.pos]; t[1] = 0; ce_fail(&q, q.pos, "Unexpected '", t); ce_cat(c->err, (int)sizeof c->err, "'"); }
    }
    return c->err[0] == 0;
}

/* ---------- numbers ---------- */
static int ce_digval(int ch)
{
    if (ch >= '0' && ch <= '9') return ch - '0';
    if (ch >= 'a' && ch <= 'f') return ch - 'a' + 10;
    if (ch >= 'A' && ch <= 'F') return ch - 'A' + 10;
    return -1;
}

static double ce_number(Parser *p)
{
    const char *s = p->s;
    int i = p->pos, e = p->end;
    unsigned long long m = 0;
    int nd = 0, dexp = 0, anyd = 0, ex, exv = 0;
    double v;

    if (s[i] == '0' && i + 1 < e)
    {
        int ch = ce_low((unsigned char)s[i + 1]);
        int base = ch == 'x' ? 16 : ch == 'b' ? 2 : ch == 'o' ? 8 : 0;
        if (base)
        {
            int j = i + 2, cnt = 0; double r = 0;
            while (j < e)
            {
                int d = ce_digval((unsigned char)s[j]);
                if (d < 0 || d >= base) break;
                r = r * base + d; j++; cnt++;
            }
            if (cnt) { p->pos = j; return r; }
        }
    }
    while (i < e && ce_isdig((unsigned char)s[i]))
    {
        int d = s[i] - '0'; anyd = 1;
        if (nd < 18) { m = m * 10 + (unsigned)d; if (m) nd++; } else dexp++;
        i++;
    }
    if (i < e && s[i] == '.')
    {
        i++;
        while (i < e && ce_isdig((unsigned char)s[i]))
        {
            int d = s[i] - '0'; anyd = 1;
            if (nd < 18) { m = m * 10 + (unsigned)d; if (m) nd++; dexp--; }
            i++;
        }
    }
    if (!anyd) { ce_fail(p, p->pos, "Bad number", 0); return 0; }
    if (i < e && (s[i] == 'e' || s[i] == 'E'))
    {
        int j = i + 1, neg = 0, any = 0;
        if (j < e && (s[j] == '+' || s[j] == '-')) { neg = s[j] == '-'; j++; }
        while (j < e && ce_isdig((unsigned char)s[j])) { if (exv < 9999) exv = exv * 10 + (s[j] - '0'); any = 1; j++; }
        if (any) { if (neg) exv = -exv; i = j; } else exv = 0;
    }
    p->pos = i;
    v = (double)m;
    ex = dexp + exv;
    if (m == 0) return 0.0;
    if (ex > 400) return DBL_MAX * 4.0;
    if (ex < -400) return 0.0;
    if (ex > 0) v = (double)((long double)m * ce_p10l(ex));
    else if (ex < 0) v = (double)((long double)m / ce_p10l(-ex));
    return v;
}

/* ---------- maths helpers ---------- */
static double ce_gamma(double z)
{
    static const double c[9] = { 0.99999999999980993, 676.5203681218851, -1259.1392167224028, 771.32342877765313,
                                 -176.61502916214059, 12.507343278686905, -0.13857109526572012,
                                 9.9843695780195716e-6, 1.5056327351493116e-7 };
    double x, t, p1; int i;
    if (z < 0.5) return CE_PI / (sin(CE_PI * z) * ce_gamma(1.0 - z));
    z -= 1.0;
    x = c[0];
    for (i = 1; i < 9; i++) x += c[i] / (z + i);
    t = z + 7.5;
    p1 = pow(t, (z + 0.5) / 2.0);
    return sqrt(2.0 * CE_PI) * p1 * exp(-t) * p1 * x;
}

static double ce_cbrt(double x)
{
    double y, r;
    if (x == 0) return 0;
    y = pow(fabs(x), 1.0 / 3.0);
    y = y - (y * y * y - fabs(x)) / (3.0 * y * y);
    r = floor(y + 0.5);
    if (r * r * r == fabs(x)) y = r;
    return x < 0 ? -y : y;
}

static double ce_ipow(double b, double e)         /* b^e for integer e, exact where doubles allow */
{
    double r = 1.0; unsigned long n = (unsigned long)fabs(e);
    while (n) { if (n & 1) r *= b; b *= b; n >>= 1; }
    return e < 0 ? 1.0 / r : r;
}

static double ce_toRad(CalcCtx *c, double x)
{
    if (c->angle == ANG_DEG)  return x * (CE_PI / 180.0);
    if (c->angle == ANG_GRAD) return x * (CE_PI / 200.0);
    return x;
}
static double ce_fromRad(CalcCtx *c, double x)
{
    if (c->angle == ANG_DEG)  return x * (180.0 / CE_PI);
    if (c->angle == ANG_GRAD) return x * (200.0 / CE_PI);
    return x;
}

/* quadrant snapping so sin(180°) = 0 exactly, cos(pi/2) = 0 ... returns 1 and q = k mod 4 if x is a multiple of a right angle */
static int ce_quad(CalcCtx *c, double x, int *q)
{
    double full = c->angle == ANG_DEG ? 360.0 : c->angle == ANG_GRAD ? 400.0 : 2.0 * CE_PI, r, quarter = full / 4.0, k, d;
    if (c->angle != ANG_RAD)
    {
        r = fmod(x, full); if (r < 0) r += full;
        if (r == 0) { *q = 0; return 1; }
        if (r == quarter) { *q = 1; return 1; }
        if (r == 2 * quarter) { *q = 2; return 1; }
        if (r == 3 * quarter) { *q = 3; return 1; }
        return 0;
    }
    if (x == 0) { *q = 0; return 1; }
    if (fabs(x) >= 1e6) return 0;
    k = floor(x / quarter + 0.5);
    if (k == 0) return 0;
    d = x - k * quarter;
    if (fabs(d) <= 2.0 * DBL_EPSILON * fabs(x))
    {
        long kk = (long)k % 4; if (kk < 0) kk += 4;
        *q = (int)kk; return 1;
    }
    return 0;
}

static double ce_sin(CalcCtx *c, double x)
{
    int q;
    if (ce_quad(c, x, &q)) return q == 1 ? 1.0 : q == 3 ? -1.0 : 0.0;
    if (c->angle == ANG_DEG) { double r = fmod(x, 360.0); if (r < 0) r += 360.0; if (r == 30 || r == 150) return 0.5; if (r == 210 || r == 330) return -0.5; }
    return sin(ce_toRad(c, x));
}
static double ce_cos(CalcCtx *c, double x)
{
    int q;
    if (ce_quad(c, x, &q)) return q == 0 ? 1.0 : q == 2 ? -1.0 : 0.0;
    if (c->angle == ANG_DEG) { double r = fmod(x, 360.0); if (r < 0) r += 360.0; if (r == 60 || r == 300) return 0.5; if (r == 120 || r == 240) return -0.5; }
    return cos(ce_toRad(c, x));
}
/* returns 0 on "undefined" */
static int ce_tan(CalcCtx *c, double x, double *out)
{
    int q;
    if (ce_quad(c, x, &q)) { if (q == 1 || q == 3) return 0; *out = 0.0; return 1; }
    if (c->angle == ANG_DEG)
    {
        double r = fmod(x, 180.0); if (r < 0) r += 180.0;
        if (r == 45) { *out = 1.0; return 1; }
        if (r == 135) { *out = -1.0; return 1; }
    }
    *out = tan(ce_toRad(c, x));
    return 1;
}

static int ce_isint(double x) { return x == floor(x) && fabs(x) < 9007199254740992.0; }

/* ---------- function table ---------- */
enum
{
    F_SIN, F_COS, F_TAN, F_SEC, F_CSC, F_COT, F_ASIN, F_ACOS, F_ATAN, F_ATAN2,
    F_SINH, F_COSH, F_TANH, F_ASINH, F_ACOSH, F_ATANH,
    F_LN, F_LOG, F_LOG2, F_LOG10, F_EXP, F_SQRT, F_CBRT, F_NROOT, F_POW, F_HYPOT,
    F_ABS, F_SIGN, F_FLOOR, F_CEIL, F_ROUND, F_TRUNC, F_FRAC,
    F_FACT, F_GAMMA, F_NCR, F_NPR, F_GCD, F_LCM, F_MOD,
    F_MIN, F_MAX, F_MEAN, F_MEDIAN, F_STDEV, F_TOTAL,
    F_DEG, F_RAD, F_RAND, F_RANDINT, F_FIB, F_ISPRIME,
    F_SUM, F_PROD, F_INT, F_DERIV, F_SOLVE,
    F_COUNT
};
typedef struct { const char *name; int id; } CeFn;
static const CeFn ce_fns[] =
{
    {"sin", F_SIN}, {"cos", F_COS}, {"tan", F_TAN}, {"sec", F_SEC}, {"csc", F_CSC}, {"cot", F_COT},
    {"asin", F_ASIN}, {"arcsin", F_ASIN}, {"acos", F_ACOS}, {"arccos", F_ACOS}, {"atan", F_ATAN}, {"arctan", F_ATAN},
    {"atan2", F_ATAN2}, {"sinh", F_SINH}, {"cosh", F_COSH}, {"tanh", F_TANH},
    {"asinh", F_ASINH}, {"acosh", F_ACOSH}, {"atanh", F_ATANH},
    {"ln", F_LN}, {"log", F_LOG}, {"log2", F_LOG2}, {"log10", F_LOG10}, {"lg", F_LOG10}, {"exp", F_EXP},
    {"sqrt", F_SQRT}, {"cbrt", F_CBRT}, {"nroot", F_NROOT}, {"pow", F_POW}, {"hypot", F_HYPOT},
    {"abs", F_ABS}, {"sign", F_SIGN}, {"floor", F_FLOOR}, {"ceil", F_CEIL}, {"round", F_ROUND}, {"trunc", F_TRUNC}, {"frac", F_FRAC},
    {"fact", F_FACT}, {"gamma", F_GAMMA}, {"ncr", F_NCR}, {"npr", F_NPR}, {"gcd", F_GCD}, {"lcm", F_LCM}, {"mod", F_MOD},
    {"min", F_MIN}, {"max", F_MAX}, {"mean", F_MEAN}, {"median", F_MEDIAN}, {"stdev", F_STDEV}, {"total", F_TOTAL},
    {"deg", F_DEG}, {"rad", F_RAD}, {"rand", F_RAND}, {"randint", F_RANDINT}, {"fib", F_FIB}, {"isprime", F_ISPRIME},
    {"sum", F_SUM}, {"prod", F_PROD}, {"int", F_INT}, {"deriv", F_DERIV}, {"solve", F_SOLVE},
    {0, 0}
};
static int ce_findfn(const char *n)
{
    int i;
    for (i = 0; ce_fns[i].name; i++) if (strcmp(ce_fns[i].name, n) == 0) return i;
    return -1;
}

static double ce_rand01(CalcCtx *c)
{
    c->seed = c->seed * 6364136223846793005ULL + 1442695040888963407ULL;
    return (double)((c->seed >> 11) & 0x1FFFFFFFFFFFFFULL) / 9007199254740992.0;
}

static int ce_cmpd(const void *a, const void *b)
{
    double x = *(const double *)a, y = *(const double *)b;
    return x < y ? -1 : x > y ? 1 : 0;
}

/* ---------- function of x helpers (sum / integral / derivative / solve) ---------- */
typedef struct { CalcCtx *c; const char *s; int f0, f1; } CeFx;

static double ce_fx(CeFx *f, double x)
{
    CalcCtx *c = f->c; double old = c->var[23], r = 0; unsigned char os = c->vset[23];
    c->var[23] = x; c->vset[23] = 1;
    ce_range(c, f->s, f->f0, f->f1, &r);
    c->var[23] = old; c->vset[23] = os;
    if (!c->err[0] && !ce_isfin(r))
    {
        Parser q; q.c = c; q.s = f->s; q.pos = f->f0; q.end = f->f1; q.pct = 0;
        ce_fail(&q, f->f0, "The function is not finite for some x in the range", 0);
    }
    return r;
}

static const double ce_xgk[8] = { 0.991455371120812639206854697526329, 0.949107912342758524526189684047851, 0.864864423359769072789712788640926,
    0.741531185599394439863864773280788, 0.586087235467691130294144838258730, 0.405845151377397166906606412076961,
    0.207784955007898467600689403773245, 0.0 };
static const double ce_wgk[8] = { 0.022935322010529224963732008058970, 0.063092092629978553290700663189204, 0.104790010322250183839876322541518,
    0.140653259715525918745189590510238, 0.169004726639267902826583426598550, 0.190350578064785409913256402421014,
    0.204432940075298892414161999234649, 0.209482141084727828012999174891714 };
static const double ce_wg[4] = { 0.129484966168869693270611432679082, 0.279705391489276667901467771423780,
    0.381830050505118944950369775488975, 0.417959183673469387755102040816327 };

/* Gauss-Kronrod 7/15 on [a,b]: returns the Kronrod value, *err = |K15 - G7| */
static double ce_gk15(CeFx *f, double a, double b, double *err)
{
    double c = (a + b) / 2, h = (b - a) / 2, fc, resk, resg, fv1[7], fv2[7];
    int j;
    fc = ce_fx(f, c);
    if (f->c->err[0]) { *err = 0; return 0; }
    resg = fc * ce_wg[3]; resk = fc * ce_wgk[7];
    for (j = 0; j < 7; j++)
    {
        double dx = h * ce_xgk[j];
        fv1[j] = ce_fx(f, c - dx); fv2[j] = ce_fx(f, c + dx);
        if (f->c->err[0]) { *err = 0; return 0; }
        resk += ce_wgk[j] * (fv1[j] + fv2[j]);
        if (j & 1) resg += ce_wg[j / 2] * (fv1[j] + fv2[j]);
    }
    *err = fabs((resk - resg) * h);
    return resk * h;
}

static double ce_adapt(CeFx *f, double a, double b, double tol, int depth)
{
    double err, v, m;
    Parser q;
    if (f->c->err[0]) return 0;
    q.c = f->c; q.s = f->s; q.pos = f->f0; q.end = f->f1; q.pct = 0;
    if (ce_check(&q)) return 0;
    v = ce_gk15(f, a, b, &err);
    if (f->c->err[0]) return 0;
    if (err <= tol || depth <= 0 || (b - a) < 1e-12 * (fabs(a) + fabs(b) + 1e-300)) return v;
    m = (a + b) / 2;
    return ce_adapt(f, a, m, tol / 2, depth - 1) + ce_adapt(f, m, b, tol / 2, depth - 1);
}

static double ce_integrate(CeFx *f, double a, double b)
{
    int i, n = 4; double sign = 1, tot = 0, h, rough = 0, e0;
    if (a == b) return 0;
    if (a > b) { double t = a; a = b; b = t; sign = -1; }
    h = (b - a) / n;
    for (i = 0; i < n && !f->c->err[0]; i++) { rough += fabs(ce_gk15(f, a + h * i, a + h * (i + 1), &e0)); }
    if (f->c->err[0]) return 0;
    for (i = 0; i < n && !f->c->err[0]; i++)
        tot += ce_adapt(f, a + h * i, (i == n - 1) ? b : a + h * (i + 1), 1e-15 * (rough > 1e-300 ? rough : 1.0) / n, 24);
    return sign * tot;
}

static void ce_digits(double a, int nsig, char *dg, int *ex);
static double ce_derivative(CeFx *f, double x)
{
    double h = 1e-3 * (fabs(x) > 1.0 ? fabs(x) : 1.0);
    double f1 = ce_fx(f, x + h), f2 = ce_fx(f, x - h), f3 = ce_fx(f, x + 2 * h), f4 = ce_fx(f, x - 2 * h);
    double r = (8.0 * (f1 - f2) - (f3 - f4)) / (12.0 * h);
    if (r != 0 && ce_isfin(r))
    {
        char d[20]; int ex, i; long long m = 0; long double v;
        ce_digits(fabs(r), 12, d, &ex);                 /* the stencil is only good to ~12 digits: round there */
        for (i = 0; i < 12; i++) m = m * 10 + (d[i] - '0');
        v = (long double)m;
        if (ex - 11 >= 0) v *= ce_p10l(ex - 11); else v /= ce_p10l(11 - ex);
        r = r < 0 ? -(double)v : (double)v;
    }
    return r;
}

static double ce_solve(CeFx *f, double guess, int *found)
{
    double x = guess, fx; int i; Parser q;
    q.c = f->c; q.s = f->s; q.pos = f->f0; q.end = f->f1; q.pct = 0;
    *found = 0;
    for (i = 0; i < 100 && !f->c->err[0]; i++)
    {
        double h, d, xn;
        if (ce_check(&q)) return 0;
        fx = ce_fx(f, x);
        if (f->c->err[0]) return 0;
        if (fabs(fx) < 1e-14) { *found = 1; return x; }
        h = 1e-6 * (fabs(x) > 1.0 ? fabs(x) : 1.0);
        d = (ce_fx(f, x + h) - ce_fx(f, x - h)) / (2 * h);
        if (f->c->err[0]) return 0;
        if (d == 0 || !ce_isfin(d)) break;
        xn = x - fx / d;
        if (!ce_isfin(xn)) break;
        if (fabs(xn - x) <= 1e-15 * (fabs(xn) > 1.0 ? fabs(xn) : 1.0)) { x = xn; if (fabs(ce_fx(f, x)) < 1e-9) { *found = 1; return x; } break; }
        x = xn;
    }
    if (f->c->err[0]) return 0;
    if (fabs(ce_fx(f, x)) < 1e-9 && !f->c->err[0]) { *found = 1; return x; }
    /* bracket search around the guess, then bisection */
    {
        double r = 0.5;
        for (; r < 1e7 && !f->c->err[0]; r *= 2)
        {
            int k, steps = 400; double prev = 0, px = 0; int have = 0;
            for (k = 0; k <= steps; k++)
            {
                double xx = guess - r + (2 * r) * k / steps, v;
                if (ce_check(&q)) return 0;
                v = ce_fx(f, xx);
                if (f->c->err[0]) { f->c->err[0] = 0; have = 0; continue; }   /* skip points outside the domain */
                if (have && ((prev < 0 && v >= 0) || (prev > 0 && v <= 0)))
                {
                    double lo = px, hi = xx, flo = prev; int it;
                    for (it = 0; it < 200; it++)
                    {
                        double mid = (lo + hi) / 2, fm = ce_fx(f, mid);
                        if (f->c->err[0]) return 0;
                        if (fm == 0) { lo = hi = mid; break; }
                        if ((flo < 0) == (fm < 0)) { lo = mid; flo = fm; } else hi = mid;
                    }
                    *found = 1; return (lo + hi) / 2;
                }
                prev = v; px = xx; have = 1;
            }
        }
    }
    return 0;
}

/* split the raw argument text of f(a,b,c) that begins right after '(' at pos; fills starts/ends, returns count or -1 */
static int ce_rawargs(Parser *p, int *st, int *en, int maxn, int *closepos)
{
    int i = p->pos, depth = 0, n = 0, start = i;
    for (; i < p->end; i++)
    {
        char ch = p->s[i];
        if (ch == '(') depth++;
        else if (ch == ')')
        {
            if (depth == 0) { if (n < maxn) { st[n] = start; en[n] = i; n++; } *closepos = i; return n; }
            depth--;
        }
        else if ((ch == ',' || ch == ';') && depth == 0)
        {
            if (n >= maxn) return -1;
            st[n] = start; en[n] = i; n++; start = i + 1;
        }
    }
    return -2;
}

/* ---------- apply a normal (value) function ---------- */
#define DOMAIN(msg) do { ce_fail(p, p->pos, msg, 0); return 0; } while (0)

static double ce_apply(Parser *p, int fid, double *a, int n)
{
    CalcCtx *c = p->c;
    double r = 0, x = n > 0 ? a[0] : 0, y = n > 1 ? a[1] : 0;
    int i;
    switch (fid)
    {
    case F_SIN: return ce_sin(c, x);
    case F_COS: return ce_cos(c, x);
    case F_TAN: if (!ce_tan(c, x, &r)) DOMAIN("tan is undefined here"); return r;
    case F_SEC: r = ce_cos(c, x); if (r == 0) DOMAIN("sec is undefined here"); return 1.0 / r;
    case F_CSC: r = ce_sin(c, x); if (r == 0) DOMAIN("csc is undefined here"); return 1.0 / r;
    case F_COT: if (!ce_tan(c, x, &r)) return 0.0; if (r == 0) DOMAIN("cot is undefined here"); return 1.0 / r;
    case F_ASIN: if (x < -1 || x > 1) DOMAIN("asin needs a value between -1 and 1"); if (x == 1) return ce_fromRad(c, CE_PI / 2); if (x == -1) return ce_fromRad(c, -CE_PI / 2); return ce_fromRad(c, asin(x));
    case F_ACOS: if (x < -1 || x > 1) DOMAIN("acos needs a value between -1 and 1"); if (x == 1) return 0.0; if (x == -1) return ce_fromRad(c, CE_PI); return ce_fromRad(c, acos(x));
    case F_ATAN: return ce_fromRad(c, atan(x));
    case F_ATAN2: if (x == 0 && y == 0) DOMAIN("atan2(0,0) is undefined"); return ce_fromRad(c, atan2(x, y));
    case F_SINH: return sinh(x);
    case F_COSH: return cosh(x);
    case F_TANH: return tanh(x);
    case F_ASINH: return x < 0 ? -log(-x + sqrt(x * x + 1.0)) : log(x + sqrt(x * x + 1.0));
    case F_ACOSH: if (x < 1) DOMAIN("acosh needs a value of at least 1"); return log(x + sqrt(x * x - 1.0));
    case F_ATANH: if (x <= -1 || x >= 1) DOMAIN("atanh needs a value between -1 and 1"); return 0.5 * log((1.0 + x) / (1.0 - x));
    case F_LN: if (x <= 0) DOMAIN("ln needs a positive value"); return log(x);
    case F_LOG:
        if (n == 2)
        {
            if (x <= 0 || y <= 0 || y == 1) DOMAIN("log needs a positive value and a base above 0 (not 1)");
            r = log(x) / log(y); { double rr = floor(r + 0.5); if (fabs(r - rr) < 1e-12 && ce_ipow(y, rr) == x) r = rr; }
            return r;
        }
        /* fall through */
    case F_LOG10: if (x <= 0) DOMAIN("log needs a positive value"); r = log10(x); { double rr = floor(r + 0.5); if (fabs(r - rr) < 1e-12 && ce_ipow(10.0, rr) == x) r = rr; } return r;
    case F_LOG2: if (x <= 0) DOMAIN("log2 needs a positive value"); r = log(x) / log(2.0); { double rr = floor(r + 0.5); if (fabs(r - rr) < 1e-12 && ce_ipow(2.0, rr) == x) r = rr; } return r;
    case F_EXP: if (x > 709.78) DOMAIN("Overflow"); return exp(x);
    case F_SQRT: if (x < 0) DOMAIN("sqrt needs a value of 0 or more"); r = sqrt(x); return r;
    case F_CBRT: return ce_cbrt(x);
    case F_NROOT:
        if (x == 0 || !ce_isint(x)) DOMAIN("nroot needs a whole, non-zero root number");
        if (y < 0 && fmod(x, 2.0) == 0) DOMAIN("An even root of a negative number is not real");
        if (y < 0) { r = pow(-y, 1.0 / x); return -r; }
        if (y == 0) { if (x < 0) DOMAIN("Division by zero"); return 0; }
        r = pow(y, 1.0 / x); { double rr = floor(r + 0.5); if (fabs(r - rr) < 1e-9 && ce_ipow(rr, x) == y) r = rr; } return r;
    case F_POW:
        if (y == floor(y) && fabs(y) <= 1024) { if (x == 0 && y < 0) DOMAIN("Division by zero"); return ce_ipow(x, y); }
        if (x < 0) DOMAIN("A negative number to a fractional power is not real");
        if (x == 0) { if (y < 0) DOMAIN("Division by zero"); return 0; }
        return pow(x, y);
    case F_HYPOT: return sqrt(x * x + y * y);
    case F_ABS: return fabs(x);
    case F_SIGN: return x > 0 ? 1.0 : x < 0 ? -1.0 : 0.0;
    case F_FLOOR: return floor(x);
    case F_CEIL: return ceil(x);
    case F_TRUNC: return x < 0 ? ceil(x) : floor(x);
    case F_FRAC: return x - (x < 0 ? ceil(x) : floor(x));
    case F_ROUND:
        if (n == 2)
        {
            double sc; if (!ce_isint(y) || y < -15 || y > 15) DOMAIN("round: digits must be a whole number from -15 to 15");
            sc = ce_pow10((int)y); r = fabs(x) * sc * (1.0 + 1e-15);
            r = floor(r + 0.5) / sc; return x < 0 ? -r : r;
        }
        r = floor(fabs(x) + 0.5); return x < 0 ? -r : r;
    case F_FACT:
        if (x < 0 && x == floor(x)) DOMAIN("Factorial of a negative whole number is undefined");
        if (x == floor(x)) { if (x > 170) DOMAIN("Overflow (n! is too large)"); r = 1; for (i = 2; i <= (int)x; i++) r *= i; return r; }
        if (x + 1 > 171.6) DOMAIN("Overflow (n! is too large)");
        return ce_gamma(x + 1.0);
    case F_GAMMA:
        if (x <= 0 && x == floor(x)) DOMAIN("gamma is undefined for 0 and negative whole numbers");
        if (x > 171.6) DOMAIN("Overflow");
        return ce_gamma(x);
    case F_NCR: case F_NPR:
    {
        double k;
        if (!ce_isint(x) || !ce_isint(y) || x < 0 || y < 0) DOMAIN("nCr / nPr need whole numbers (0 or more)");
        if (y > x) DOMAIN("nCr / nPr need r not larger than n");
        k = y; r = 1;
        if (fid == F_NCR && k > x - k) k = x - k;
        for (i = 1; i <= (int)k; i++)
        {
            if (fid == F_NCR) r = r * (x - k + i) / i; else r = r * (x - i + 1);
            if (!ce_isfin(r)) DOMAIN("Overflow");
            if ((i & 4095) == 0 && ce_check(p)) return 0;
        }
        return fid == F_NCR ? floor(r + 0.5) : r;
    }
    case F_GCD: case F_LCM:
    {
        double g, b;
        if (n < 2) DOMAIN("gcd / lcm need at least two numbers");
        r = fabs(a[0]); if (!ce_isint(a[0])) DOMAIN("gcd / lcm need whole numbers");
        for (i = 1; i < n; i++)
        {
            double t; if (!ce_isint(a[i])) DOMAIN("gcd / lcm need whole numbers");
            b = fabs(a[i]); g = r; t = b;
            while (t != 0) { double m = fmod(g, t); g = t; t = m; }
            r = fid == F_GCD ? g : (g == 0 ? 0 : r / g * b);
            if (!ce_isfin(r)) DOMAIN("Overflow");
        }
        return r;
    }
    case F_MOD:
        if (y == 0) DOMAIN("Division by zero");
        r = x - y * floor(x / y); if (ce_isint(x) && ce_isint(y)) r = fmod(fmod(x, y) + y, y);
        return r;
    case F_MIN: if (n < 1) DOMAIN("min needs at least one value"); r = a[0]; for (i = 1; i < n; i++) if (a[i] < r) r = a[i]; return r;
    case F_MAX: if (n < 1) DOMAIN("max needs at least one value"); r = a[0]; for (i = 1; i < n; i++) if (a[i] > r) r = a[i]; return r;
    case F_TOTAL: case F_MEAN:
        if (n < 1) DOMAIN("Needs at least one value");
        for (i = 0; i < n; i++) r += a[i];
        return fid == F_MEAN ? r / n : r;
    case F_MEDIAN:
    {
        double t[CE_MAXARGS];
        if (n < 1) DOMAIN("median needs at least one value");
        for (i = 0; i < n; i++) t[i] = a[i];
        qsort(t, (size_t)n, sizeof(double), ce_cmpd);
        return (n & 1) ? t[n / 2] : (t[n / 2 - 1] + t[n / 2]) / 2.0;
    }
    case F_STDEV:
    {
        double mean = 0, s2 = 0;
        if (n < 2) DOMAIN("stdev needs at least two values");
        for (i = 0; i < n; i++) mean += a[i];
        mean /= n;
        for (i = 0; i < n; i++) s2 += (a[i] - mean) * (a[i] - mean);
        return sqrt(s2 / (n - 1));
    }
    case F_DEG: return x * (180.0 / CE_PI);
    case F_RAD: return x * (CE_PI / 180.0);
    case F_RAND: return ce_rand01(c);
    case F_RANDINT:
        if (!ce_isint(x) || !ce_isint(y) || y < x) DOMAIN("randint(a,b) needs whole numbers with a <= b");
        return x + floor(ce_rand01(c) * (y - x + 1));
    case F_FIB:
    {
        double f0 = 0, f1 = 1, t;
        if (!ce_isint(x) || x < 0) DOMAIN("fib needs a whole number, 0 or more");
        if (x > 1476) DOMAIN("Overflow (fib is too large)");
        for (i = 0; i < (int)x; i++) { t = f0 + f1; f0 = f1; f1 = t; }
        return f0;
    }
    case F_ISPRIME:
    {
        double d;
        if (!ce_isint(x) || x < 0) DOMAIN("isprime needs a whole number, 0 or more");
        if (x < 2) return 0.0;
        if (x < 4) return 1.0;
        if (fmod(x, 2.0) == 0 || fmod(x, 3.0) == 0) return 0.0;
        for (d = 5.0; d * d <= x; d += 6.0)
        {
            if (fmod(x, d) == 0 || fmod(x, d + 2.0) == 0) return 0.0;
            if (ce_check(p)) return 0;
        }
        return 1.0;
    }
    default: break;
    }
    DOMAIN("Unknown function");
}

static const int ce_argmin[F_COUNT] =
{ 1,1,1,1,1,1,1,1,1,2, 1,1,1,1,1,1, 1,1,1,1,1,1,1,2,2,2, 1,1,1,1,1,1,1, 1,1,2,2,2,2,2, 1,1,1,1,2,1, 1,1,0,2,1,1, 3,3,3,2,2 };
static const int ce_argmax[F_COUNT] =
{ 1,1,1,1,1,1,1,1,1,2, 1,1,1,1,1,1, 1,2,1,1,1,1,1,2,2,2, 1,1,1,1,2,1,1, 1,1,2,2,CE_MAXARGS,CE_MAXARGS,2, CE_MAXARGS,CE_MAXARGS,CE_MAXARGS,CE_MAXARGS,CE_MAXARGS,CE_MAXARGS, 1,1,0,2,1,1, 3,3,3,2,2 };

/* ---------- identifiers: functions, constants, variables ---------- */
static double ce_ident(Parser *p)
{
    CalcCtx *c = p->c;
    char id[24]; int n = 0, i = p->pos, start = p->pos, fi, k;
    const char *s = p->s;

    while (i < p->end && ce_isalp((unsigned char)s[i]) && n < 20) id[n++] = (char)ce_low((unsigned char)s[i++]);
    id[n] = 0;
    if (i < p->end && ce_isalp((unsigned char)s[i])) { while (i < p->end && ce_isalp((unsigned char)s[i])) i++; ce_fail(p, start, "Unknown name", 0); return 0; }
    if (i < p->end && ce_isdig((unsigned char)s[i]))
    {
        char t[28]; int j = i, m = n;
        strcpy(t, id);
        while (j < p->end && ce_isdig((unsigned char)s[j]) && m < 24) t[m++] = s[j++];
        t[m] = 0;
        if (ce_findfn(t) >= 0) { strcpy(id, t); n = m; i = j; }
    }
    p->pos = i;

    fi = ce_findfn(id);
    if (fi >= 0)
    {
        int fid = ce_fns[fi].id;
        double a[CE_MAXARGS]; int na = 0;
        if (c->nest >= CE_NEST) { ce_fail(p, start, "Expression nested too deeply", 0); return 0; }
        ce_skip(p);
        if (ce_cur(p) == '(')
        {
            p->pos++;
            if (fid >= F_SUM)
            {
                int st[6], en[6], cl = 0, cnt; double lo = 0, hi = 0, v = 0; CeFx fx;
                cnt = ce_rawargs(p, st, en, 6, &cl);
                if (cnt == -2) { ce_fail(p, start, "Missing ) after ", id); return 0; }
                if (cnt < ce_argmin[fid] || cnt > ce_argmax[fid]) { ce_fail(p, start, id, " needs a different number of arguments"); return 0; }
                fx.c = c; fx.s = s; fx.f0 = st[0]; fx.f1 = en[0];
                p->pos = cl + 1;
                c->nest++;
                if (fid == F_SUM || fid == F_PROD || fid == F_INT)
                {
                    if (!ce_range(c, s, st[1], en[1], &lo) || !ce_range(c, s, st[2], en[2], &hi)) { c->nest--; return 0; }
                }
                if (fid == F_SUM || fid == F_PROD)
                {
                    double k2, acc = (fid == F_SUM) ? 0.0 : 1.0;
                    if (!ce_isint(lo) || !ce_isint(hi)) { c->nest--; ce_fail(p, start, id, ": the limits must be whole numbers"); return 0; }
                    if (hi - lo > 2e7) { c->nest--; ce_fail(p, start, id, ": too many terms (limit 20 million)"); return 0; }
                    for (k2 = lo; k2 <= hi; k2 += 1.0)
                    {
                        double t;
                        if (ce_check(p)) break;
                        t = ce_fx(&fx, k2);
                        if (c->err[0]) break;
                        if (fid == F_SUM) acc += t; else acc *= t;
                        if (!ce_isfin(acc)) { ce_fail(p, start, "Overflow", 0); break; }
                    }
                    v = acc;
                }
                else if (fid == F_INT) v = ce_integrate(&fx, lo, hi);
                else if (fid == F_DERIV) { double x0 = 0; if (!ce_range(c, s, st[1], en[1], &x0)) { c->nest--; return 0; } v = ce_derivative(&fx, x0); }
                else
                {
                    double g = 0; int found = 0;
                    if (!ce_range(c, s, st[1], en[1], &g)) { c->nest--; return 0; }
                    v = ce_solve(&fx, g, &found);
                    if (!c->err[0] && !found) ce_fail(p, start, "No solution found near the starting guess", 0);
                }
                c->nest--;
                if (!c->err[0] && !ce_isfin(v)) ce_fail(p, start, "Overflow", 0);
                return c->err[0] ? 0 : v;
            }
            ce_skip(p);
            if (ce_cur(p) == ')') p->pos++;
            else
            {
                c->nest++;
                for (;;)
                {
                    if (na >= CE_MAXARGS) { ce_fail(p, p->pos, "Too many arguments", 0); break; }
                    a[na++] = ce_or(p);
                    if (CE_ERR(p)) break;
                    ce_skip(p);
                    if (ce_cur(p) == ',' || ce_cur(p) == ';') { p->pos++; continue; }
                    if (ce_cur(p) == ')') { p->pos++; break; }
                    ce_fail(p, p->pos, "Expected , or ) in ", id); break;
                }
                c->nest--;
                if (CE_ERR(p)) return 0;
            }
        }
        else
        {
            if (fid >= F_SUM || ce_argmin[fid] >= 2) { ce_fail(p, start, id, " needs brackets, e.g. with (a, b)"); return 0; }
            if (ce_argmax[fid] == 0) na = 0;
            else
            {
                c->nest++;
                a[0] = ce_unary(p); na = 1;
                c->nest--;
                if (CE_ERR(p)) return 0;
            }
        }
        if (na < ce_argmin[fid] || na > ce_argmax[fid])
        {
            char m[40]; m[0] = 0;
            ce_cat(m, sizeof m, " needs ");
            ce_cati(m, sizeof m, ce_argmin[fid]);
            if (ce_argmax[fid] != ce_argmin[fid]) { if (ce_argmax[fid] >= CE_MAXARGS) ce_cat(m, sizeof m, " or more"); else { ce_cat(m, sizeof m, "-"); ce_cati(m, sizeof m, ce_argmax[fid]); } }
            ce_cat(m, sizeof m, " argument(s)");
            ce_fail(p, start, id, m);
            return 0;
        }
        {
            double r = ce_apply(p, fid, a, na);
            if (CE_ERR(p)) return 0;
            if (r != r) { ce_fail(p, start, "Undefined result", 0); return 0; }
            if (!ce_isfin(r)) { ce_fail(p, start, "Overflow", 0); return 0; }
            return r;
        }
    }

    if (strcmp(id, "pi") == 0)  return CE_PI;
    if (strcmp(id, "e") == 0)   return 2.71828182845904523536;
    if (strcmp(id, "tau") == 0) return 2.0 * CE_PI;
    if (strcmp(id, "phi") == 0) return 1.61803398874989484820;
    if (strcmp(id, "ans") == 0) { if (!c->hasAns) { ce_fail(p, start, "There is no previous answer yet", 0); return 0; } return c->ans; }
    if (strcmp(id, "mem") == 0) return c->mem;
    if (n == 1)
    {
        k = id[0] - 'a';
        if (k >= 0 && k < 26)
        {
            if (!c->vset[k]) { char t[2]; t[0] = id[0]; t[1] = 0; ce_fail(p, start, "'", t); ce_cat(c->err, (int)sizeof c->err, "' has no value yet (give it one, e.g.  a = 5)"); return 0; }
            return c->var[k];
        }
    }
    else
    {
        /* a run of single-letter variables, e.g. "xy" = x*y */
        double r = 1;
        for (k = 0; k < n; k++)
        {
            int v = id[k] - 'a';
            if (v < 0 || v > 25 || !c->vset[v]) { ce_fail(p, start, "Unknown name '", id); ce_cat(c->err, (int)sizeof c->err, "'"); return 0; }
            r *= c->var[v];
        }
        return r;
    }
    ce_fail(p, start, "Unknown name '", id); ce_cat(c->err, (int)sizeof c->err, "'");
    return 0;
}

/* ---------- grammar ---------- */
static double ce_primary(Parser *p)
{
    int ch;
    if (ce_check(p)) return 0;
    ce_skip(p);
    if (p->pos >= p->end) { ce_fail(p, p->pos, "Unexpected end of the expression", 0); return 0; }
    ch = ce_cur(p);
    if (ch == '(')
    {
        double v;
        if (p->c->nest >= CE_NEST) { ce_fail(p, p->pos, "Expression nested too deeply", 0); return 0; }
        p->pos++; p->c->nest++;
        v = ce_or(p);
        p->c->nest--;
        if (CE_ERR(p)) return 0;
        ce_skip(p);
        if (ce_cur(p) == ')') p->pos++; else { ce_fail(p, p->pos, "Missing )", 0); return 0; }
        return v;
    }
    if (ce_isdig(ch) || (ch == '.' && p->pos + 1 < p->end && ce_isdig((unsigned char)p->s[p->pos + 1]))) return ce_number(p);
    if (ce_isalp(ch)) return ce_ident(p);
    { char t[2]; t[0] = (char)ch; t[1] = 0; ce_fail(p, p->pos, "Unexpected '", t); ce_cat(p->c->err, (int)sizeof p->c->err, "'"); }
    return 0;
}

static int ce_starts_operand(Parser *p, int pos)
{
    int ch;
    while (pos < p->end && (p->s[pos] == ' ' || p->s[pos] == '\t')) pos++;
    if (pos >= p->end) return 0;
    ch = (unsigned char)p->s[pos];
    return ce_isdig(ch) || ch == '.' || ch == '(' || ce_isalp(ch);
}

static double ce_postfix(Parser *p)
{
    double v = ce_primary(p);
    p->pct = 0;
    while (!CE_ERR(p))
    {
        ce_skip(p);
        if (ce_cur(p) == '!' )
        {
            double a[1]; a[0] = v;
            p->pos++; v = ce_apply(p, F_FACT, a, 1); p->pct = 0;
            if (!CE_ERR(p) && !ce_isfin(v)) ce_fail(p, p->pos, "Overflow", 0);
        }
        else if (ce_cur(p) == '%' && !ce_starts_operand(p, p->pos + 1)) { p->pos++; v = v / 100.0; p->pct = 1; }
        else break;
    }
    return v;
}

static double ce_power(Parser *p)
{
    double b = ce_postfix(p), e;
    if (CE_ERR(p)) return 0;
    ce_skip(p);
    if (ce_cur(p) == '^')
    {
        double a[2], r;
        int at = p->pos;
        p->pos++;
        if (p->c->nest >= CE_NEST) { ce_fail(p, p->pos, "Expression nested too deeply", 0); return 0; }
        p->c->nest++;
        e = ce_unary(p);
        p->c->nest--;
        if (CE_ERR(p)) return 0;
        a[0] = b; a[1] = e;
        { int save = p->pos; p->pos = at; r = ce_apply(p, F_POW, a, 2); p->pos = save; }
        if (CE_ERR(p)) return 0;
        if (!ce_isfin(r)) { ce_fail(p, at, "Overflow", 0); return 0; }
        p->pct = 0;
        return r;
    }
    return b;
}

static double ce_unary(Parser *p)
{
    int ch;
    ce_skip(p);
    ch = ce_cur(p);
    if (ch == '-' || ch == '+')
    {
        double v;
        if (p->c->nest >= CE_NEST) { ce_fail(p, p->pos, "Expression nested too deeply", 0); return 0; }
        p->pos++; p->c->nest++;
        v = ce_unary(p);
        p->c->nest--;
        return ch == '-' ? -v : v;
    }
    if (ce_kw(p, "not"))
    {
        double v;
        p->pos += 3; v = ce_unary(p);
        if (CE_ERR(p)) return 0;
        if (!ce_isint(v)) { ce_fail(p, p->pos, "'not' needs a whole number", 0); return 0; }
        p->pct = 0;
        return -v - 1.0;
    }
    return ce_power(p);
}

static int ce_opword(Parser *p)
{
    return ce_kw(p, "mod") || ce_kw(p, "and") || ce_kw(p, "or") || ce_kw(p, "xor") || ce_kw(p, "shl") || ce_kw(p, "shr");
}

static double ce_mul(Parser *p)
{
    double v = ce_unary(p);
    int flag = p->pct;
    while (!CE_ERR(p))
    {
        int ch, at;
        ce_skip(p);
        ch = ce_cur(p); at = p->pos;
        if (ch == '*' || ch == '/' || (ch == '%' && ce_starts_operand(p, p->pos + 1)) || ce_kw(p, "mod"))
        {
            double r;
            if (ch == '*' || ch == '/' || ch == '%') p->pos++; else p->pos += 3;
            r = ce_unary(p);
            if (CE_ERR(p)) return 0;
            if (ch == '*') v *= r;
            else
            {
                if (r == 0) { ce_fail(p, at, "Division by zero", 0); return 0; }
                if (ch == '/') v /= r;
                else { double a[2]; a[0] = v; a[1] = r; v = ce_apply(p, F_MOD, a, 2); if (CE_ERR(p)) return 0; }
            }
            if (!ce_isfin(v)) { ce_fail(p, at, "Overflow", 0); return 0; }
            flag = 0;
        }
        else if ((ce_isdig(ch) || ch == '.' || ch == '(' || ce_isalp(ch)) && !ce_opword(p))
        {
            double r = ce_unary(p);                    /* implicit multiplication: 2pi, 3(4+1), 2sin(x) */
            if (CE_ERR(p)) return 0;
            v *= r;
            if (!ce_isfin(v)) { ce_fail(p, at, "Overflow", 0); return 0; }
            flag = 0;
        }
        else break;
    }
    p->pct = flag;
    return v;
}

static double ce_add(Parser *p)
{
    double v = ce_mul(p);
    while (!CE_ERR(p))
    {
        int ch;
        ce_skip(p);
        ch = ce_cur(p);
        if (ch == '+' || ch == '-')
        {
            double r; int pc;
            p->pos++;
            r = ce_mul(p); pc = p->pct;
            if (CE_ERR(p)) return 0;
            if (pc) r = v * r;                           /* 200 + 10%  ->  200 + 20 */
            v = ch == '+' ? v + r : v - r;
            if (!ce_isfin(v)) { ce_fail(p, p->pos, "Overflow", 0); return 0; }
            p->pct = 0;
        }
        else break;
    }
    return v;
}

static int ce_wholecheck(Parser *p, double a, double b)
{
    if (!ce_isint(a) || !ce_isint(b) || fabs(a) >= 4611686018427387904.0 || fabs(b) >= 4611686018427387904.0)
    { ce_fail(p, p->pos, "Bit operators need whole numbers", 0); return 0; }
    return 1;
}

static double ce_shift(Parser *p)
{
    double v = ce_add(p);
    while (!CE_ERR(p))
    {
        int left = 0, right = 0; (void)right;
        ce_skip(p);
        if (ce_cur(p) == '<' && p->pos + 1 < p->end && p->s[p->pos + 1] == '<') { left = 1; p->pos += 2; }
        else if (ce_cur(p) == '>' && p->pos + 1 < p->end && p->s[p->pos + 1] == '>') { right = 1; p->pos += 2; }
        else if (ce_kw(p, "shl")) { left = 1; p->pos += 3; }
        else if (ce_kw(p, "shr")) { right = 1; p->pos += 3; }
        else break;
        {
            double r = ce_add(p);
            if (CE_ERR(p)) return 0;
            if (!ce_wholecheck(p, v, r)) return 0;
            if (r < 0 || r > 1023) { ce_fail(p, p->pos, "Shift amount must be 0 to 1023", 0); return 0; }
            if (left) v = v * ce_ipow(2.0, r); else v = floor(v / ce_ipow(2.0, r));
            if (!ce_isfin(v)) { ce_fail(p, p->pos, "Overflow", 0); return 0; }
            p->pct = 0;
        }
    }
    return v;
}

static double ce_and(Parser *p)
{
    double v = ce_shift(p);
    while (!CE_ERR(p))
    {
        ce_skip(p);
        if (ce_kw(p, "and") || ce_cur(p) == '&')
        {
            double r;
            p->pos += ce_cur(p) == '&' ? 1 : 3;
            r = ce_shift(p);
            if (CE_ERR(p)) return 0;
            if (!ce_wholecheck(p, v, r)) return 0;
            v = (double)((long long)v & (long long)r); p->pct = 0;
        }
        else break;
    }
    return v;
}

static double ce_or(Parser *p)
{
    double v = ce_and(p);
    while (!CE_ERR(p))
    {
        int kind = 0;
        ce_skip(p);
        if (ce_kw(p, "xor")) { kind = 2; p->pos += 3; }
        else if (ce_kw(p, "or")) { kind = 1; p->pos += 2; }
        else if (ce_cur(p) == '|') { kind = 1; p->pos += 1; }
        else break;
        {
            double r = ce_and(p);
            if (CE_ERR(p)) return 0;
            if (!ce_wholecheck(p, v, r)) return 0;
            v = (double)(kind == 1 ? ((long long)v | (long long)r) : ((long long)v ^ (long long)r)); p->pct = 0;
        }
    }
    return v;
}

/* ---------- normalise user text (unicode / Latin-1 symbols, brackets) ---------- */
static int ce_normalize(const char *in, char *out, int *map, int max)
{
    int i = 0, n = 0;
    #define EMIT(str, src) do { const char *z_ = (str); while (*z_ && n < max - 1) { out[n] = *z_++; map[n] = (src); n++; } } while (0)
    while (in[i])
    {
        unsigned char a = (unsigned char)in[i], b = (unsigned char)in[i + 1], d = b ? (unsigned char)in[i + 2] : 0;
        if (a == 0xC3 && b == 0x97) { EMIT("*", i); i += 2; }
        else if (a == 0xC3 && b == 0xB7) { EMIT("/", i); i += 2; }
        else if (a == 0xC2 && b == 0xB2) { EMIT("^2", i); i += 2; }
        else if (a == 0xC2 && b == 0xB3) { EMIT("^3", i); i += 2; }
        else if (a == 0xC2 && b == 0xB7) { EMIT("*", i); i += 2; }
        else if (a == 0xC2 && b == 0xA0) { EMIT(" ", i); i += 2; }
        else if (a == 0xCF && b == 0x80) { EMIT("pi", i); i += 2; }
        else if (a == 0xE2 && b == 0x88 && d == 0x92) { EMIT("-", i); i += 3; }
        else if (a == 0xE2 && b == 0x88 && d == 0x9A) { EMIT("sqrt", i); i += 3; }
        else if (a == 0xE2 && b == 0x80 && (d == 0x93 || d == 0x94)) { EMIT("-", i); i += 3; }
        else if (a == 0xD7) { EMIT("*", i); i++; }
        else if (a == 0xF7) { EMIT("/", i); i++; }
        else if (a == 0xB2) { EMIT("^2", i); i++; }
        else if (a == 0xB3) { EMIT("^3", i); i++; }
        else if (a == 0xB7) { EMIT("*", i); i++; }
        else if (a == '[' || a == '{') { EMIT("(", i); i++; }
        else if (a == ']' || a == '}') { EMIT(")", i); i++; }
        else if (a == '\t' || a == '\n' || a == '\r') { EMIT(" ", i); i++; }
        else { if (n < max - 1) { out[n] = (char)a; map[n] = i; n++; } i++; }
    }
    out[n] = 0;
    #undef EMIT
    return n;
}

/* returns 1 and sets *out on success; on failure returns 0 with c->err / c->errpos filled */
static int ce_eval(CalcCtx *c, const char *expr, double *out)
{
    char buf[CE_BUF]; int map[CE_BUF], n, i, open = 0, assign = -1, st = 0;
    Parser p; double v = 0;

    c->err[0] = 0; c->errpos = -1; c->stopped = 0; c->depth = 0; c->nest = 0; c->steps = 0;
    n = ce_normalize(expr, buf, map, CE_BUF - 40);
    while (n > 0 && buf[n - 1] == ' ') n--;
    buf[n] = 0;
    for (i = 0; i < n; i++) { if (buf[i] == '(') open++; else if (buf[i] == ')' && open > 0) open--; }
    while (open > 0 && n < CE_BUF - 2) { buf[n] = ')'; map[n] = -1; n++; open--; }
    buf[n] = 0;
    /* variable assignment:  a = expression */
    while (st < n && buf[st] == ' ') st++;
    if (st + 1 < n && ce_isalp((unsigned char)buf[st]))
    {
        int k = st + 1;
        while (k < n && buf[k] == ' ') k++;
        if (k < n && buf[k] == '=' && !(k + 1 < n && buf[k + 1] == '='))
        {
            int letter = ce_low((unsigned char)buf[st]) - 'a';
            int after = st + 1;
            if (after < n && (ce_isalp((unsigned char)buf[after]) || ce_isdig((unsigned char)buf[after]))) letter = -1;
            if (letter >= 0 && letter < 26 && letter != 4) { assign = letter; st = k + 1; }
            else if (letter == 4) { p.c = c; p.s = buf; p.pos = st; p.end = n; p.pct = 0; ce_fail(&p, st, "'e' is the constant 2.718... and cannot be changed", 0); c->errpos = map[st]; return 0; }
        }
    }
    if (assign < 0) st = 0;
    if (st >= n) { p.c = c; p.s = buf; p.pos = 0; p.end = n; p.pct = 0; ce_fail(&p, 0, "Nothing to calculate", 0); return 0; }
    p.c = c; p.s = buf; p.pos = st; p.end = n; p.pct = 0;
    c->depth = 1;
    v = ce_or(&p);
    c->depth = 0;
    if (!c->err[0])
    {
        ce_skip(&p);
        if (p.pos < p.end) { char t[2]; t[0] = buf[p.pos]; t[1] = 0; c->depth = 1; ce_fail(&p, p.pos, "Unexpected '", t); c->depth = 0; ce_cat(c->err, (int)sizeof c->err, "'"); }
    }
    if (c->err[0])
    {
        if (c->errpos >= 0)
        {
            int m = (c->errpos < n) ? map[c->errpos] : -1;
            c->errpos = (m >= 0) ? m : (int)strlen(expr);
        }
        return 0;
    }
    if (!ce_isfin(v)) { c->errpos = -1; ce_cat(c->err, (int)sizeof c->err, "Overflow"); return 0; }
    if (assign >= 0) { c->var[assign] = v; c->vset[assign] = 1; }
    *out = v;
    return 1;
}

/* ---------- number formatting ---------- */
enum { FMT_AUTO = 0, FMT_FIXED = 1, FMT_SCI = 2, FMT_ENG = 3 };

static unsigned long long ce_p10ull(int n) { unsigned long long r = 1; while (n-- > 0) r *= 10ULL; return r; }

/* nsig (1..15) significant digits of a > 0, rounded half up; *ex = decimal exponent of the first digit */
static void ce_digits(double a, int nsig, char *dg, int *ex)
{
    int e = (int)floor(log10(a)), tries;
    unsigned long long r = 0, lo = ce_p10ull(nsig - 1), hi = lo * 10ULL;
    for (tries = 0; tries < 4; tries++)
    {
        int sh = nsig - 1 - e; long double x = (long double)a;
        if (sh >= 0) x *= ce_p10l(sh); else x /= ce_p10l(-sh);
        r = (unsigned long long)(long long)(x + 0.5L);
        if (r >= hi) { if (r == hi) { r = lo; e++; break; } e++; continue; }
        if (r < lo) { e--; continue; }
        break;
    }
    if (r < lo) r = lo;
    if (r >= hi) r = hi - 1;
    { int i; for (i = nsig - 1; i >= 0; i--) { dg[i] = (char)('0' + (int)(r % 10ULL)); r /= 10ULL; } dg[nsig] = 0; }
    *ex = e;
}

static void ce_fmt_auto(double a, char *out, int max)
{
    char d[20]; int ex, nd = 15, i;
    ce_digits(a, 15, d, &ex);
    while (nd > 1 && d[nd - 1] == '0') nd--;
    if (ex >= -5 && ex < 15)
    {
        if (ex >= 0)
        {
            for (i = 0; i <= ex; i++) ce_catc(out, max, i < nd ? d[i] : '0');
            if (nd > ex + 1) { ce_catc(out, max, '.'); for (i = ex + 1; i < nd; i++) ce_catc(out, max, d[i]); }
        }
        else
        {
            ce_cat(out, max, "0.");
            for (i = 0; i < -ex - 1; i++) ce_catc(out, max, '0');
            for (i = 0; i < nd; i++) ce_catc(out, max, d[i]);
        }
    }
    else
    {
        ce_catc(out, max, d[0]);
        if (nd > 1) { ce_catc(out, max, '.'); for (i = 1; i < nd; i++) ce_catc(out, max, d[i]); }
        ce_catc(out, max, 'e'); ce_cati(out, max, ex);
    }
}

/* fmt: FMT_*, dec: digits after the point (fixed) / significant digits - 1 (sci, eng) */
static void ce_format(double v, int fmt, int dec, char *out, int max)
{
    double a = fabs(v);
    out[0] = 0;
    if (v != v) { ce_cat(out, max, "Undefined"); return; }
    if (!ce_isfin(v)) { ce_cat(out, max, v < 0 ? "-Overflow" : "Overflow"); return; }
    if (a == 0) { ce_cat(out, max, fmt == FMT_FIXED && dec > 0 ? "0." : "0"); if (fmt == FMT_FIXED) { int i; for (i = 0; i < dec; i++) ce_catc(out, max, '0'); } return; }
    if (dec < 0) dec = 0;
    if (dec > 14) dec = 14;
    if (fmt == FMT_FIXED && a < 1e15 && a * ce_pow10(dec) < 9e15)
    {
        unsigned long long r = (unsigned long long)(long long)((long double)a * ce_p10l(dec) * (1.0L + 1e-15L) + 0.5L), ip, fp, sc = ce_p10ull(dec);
        char t[24]; int n = 0, i;
        ip = r / sc; fp = r % sc;
        if (v < 0 && r != 0) ce_catc(out, max, '-');
        { unsigned long long u = ip; do { t[n++] = (char)('0' + (int)(u % 10ULL)); u /= 10ULL; } while (u && n < 22); while (n) ce_catc(out, max, t[--n]); }
        if (dec > 0)
        {
            ce_catc(out, max, '.');
            for (i = dec - 1; i >= 0; i--) { unsigned long long q = fp / ce_p10ull(i); ce_catc(out, max, (char)('0' + (int)(q % 10ULL))); }
        }
        return;
    }
    if (v < 0) ce_catc(out, max, '-');
    if (fmt == FMT_SCI)
    {
        char d[20]; int ex, i, nsig = dec + 1;
        ce_digits(a, nsig, d, &ex);
        ce_catc(out, max, d[0]);
        if (nsig > 1) { ce_catc(out, max, '.'); for (i = 1; i < nsig; i++) ce_catc(out, max, d[i]); }
        ce_catc(out, max, 'e'); ce_cati(out, max, ex);
        return;
    }
    if (fmt == FMT_ENG)
    {
        char d[20]; int ex, i, nsig, ex3, ic, pass;
        ce_digits(a, 15, d, &ex);
        for (pass = 0; pass < 3; pass++)
        {
            ex3 = (int)floor(ex / 3.0) * 3; ic = ex - ex3 + 1;
            nsig = ic + dec; if (nsig > 15) nsig = 15; if (nsig < ic) nsig = ic;
            { int ex2; ce_digits(a, nsig, d, &ex2); if (ex2 == ex) break; ex = ex2; }
        }
        for (i = 0; i < ic; i++) ce_catc(out, max, d[i]);
        if (nsig > ic) { ce_catc(out, max, '.'); for (i = ic; i < nsig; i++) ce_catc(out, max, d[i]); }
        ce_catc(out, max, 'e'); ce_cati(out, max, ex3);
        return;
    }
    ce_fmt_auto(a, out + strlen(out), max - (int)strlen(out));
}

/* rational approximation of a non-integer value: returns 1 and num/den if it is an exact-looking fraction */
static int ce_fraction(double v, long *num, long *den)
{
    double a = fabs(v), x = a;
    long long h0 = 0, h1 = 1, k0 = 1, k1 = 0;
    int i;
    if (!(a == a) || a > 1e9 || a == floor(a) || a < 1e-9) return 0;
    for (i = 0; i < 24; i++)
    {
        double ai = floor(x), frac;
        long long h = (long long)ai * h1 + h0, k = (long long)ai * k1 + k0;
        if (k > 1000000LL || h > 4000000000LL) break;
        h0 = h1; h1 = h; k0 = k1; k1 = k;
        if (fabs(a - (double)h1 / (double)k1) <= 1e-13 * (a > 1.0 ? a : 1.0)) break;
        frac = x - ai;
        if (frac < 1e-13) break;
        x = 1.0 / frac;
    }
    if (k1 > 1 && k1 <= 100000LL && fabs(a - (double)h1 / (double)k1) <= 1e-13 * (a > 1.0 ? a : 1.0))
    {
        *num = (long)(v < 0 ? -h1 : h1); *den = (long)k1; return 1;
    }
    return 0;
}

/* "HEX 1F  OCT 37  BIN 1 1111" for whole values, else the fraction if there is one; out is empty otherwise */
static void ce_info(double v, char *out, int max)
{
    out[0] = 0;
    if (!ce_isfin(v)) return;
    if (v == floor(v) && fabs(v) < 9.2e18)
    {
        unsigned long long u = (unsigned long long)(long long)v; char t[72]; int n = 0, i, any = 0;
        static const char hx[] = "0123456789ABCDEF";
        ce_cat(out, max, "HEX ");
        { int sh; for (sh = 60; sh >= 0; sh -= 4) { int dgt = (int)((u >> sh) & 15ULL); if (dgt || any || sh == 0) { ce_catc(out, max, hx[dgt]); any = 1; } } }
        ce_cat(out, max, "   OCT ");
        any = 0;
        { int sh; for (sh = 63; sh >= 0; sh -= 3) { int dgt = (int)((u >> sh) & 7ULL); if (dgt || any || sh == 0) { ce_catc(out, max, (char)('0' + dgt)); any = 1; } } }
        ce_cat(out, max, "   BIN ");
        any = 0; n = 0;
        { int sh; for (sh = 63; sh >= 0; sh--) { int bit = (int)((u >> sh) & 1ULL); if (bit || any || sh == 0) { t[n++] = (char)('0' + bit); any = 1; } } }
        for (i = 0; i < n; i++) { if (i && ((n - i) % 4) == 0) ce_catc(out, max, ' '); ce_catc(out, max, t[i]); }
        return;
    }
    {
        long nu, de;
        if (ce_fraction(v, &nu, &de)) { ce_cat(out, max, "Fraction  "); ce_cati(out, max, nu); ce_catc(out, max, '/'); ce_cati(out, max, de); }
    }
}

static void ce_init(CalcCtx *c)
{
    memset(c, 0, sizeof *c);
    c->angle = ANG_DEG; c->errpos = -1; c->seed = 88172645463325252ULL;
}

#endif
