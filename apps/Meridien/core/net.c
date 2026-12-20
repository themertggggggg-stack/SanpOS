/* net.c - URL handling + HTTP/1.1 response parsing (status, headers, chunked, redirects). Transport is supplied by the platform. */
#include "mer.h"
#include <stdio.h>
#include <stdlib.h>
#include <ctype.h>
#include <strings.h>
#include <string.h>
#include <brotli/decode.h>
/* the one identity Meridien shows to sites: HTTP User-Agent, navigator.userAgent and the worker navigator all use it (prelude.js carries the same text) */
int net_navigation = 0;   /* set by the GUI while it loads a page itself (not an image/script/XHR): adds the headers Firefox sends on a top-level load */
int net_mobile = 0;       /* set by the GUI: 1 = ask sites for their mobile pages */
#define MER_UA "Mozilla/5.0 (X11; Linux x86_64) Meridien/57"
#define MER_UA_MOBILE "Mozilla/5.0 (Linux; SanpOS) Meridien/57 Mobile"
extern unsigned char *stbi_zlib_decode_malloc_guesssize_headerflag(const unsigned char *buffer, int len, int initial_size, int *outlen, int parse_header);

int url_parse(const char *s, Url *u)
{
    const char *p = strstr(s, "://"), *h, *e; size_t n;
    memset(u, 0, sizeof *u); if (!p || p - s > 7) return 0;
    memcpy(u->scheme, s, (size_t)(p - s)); for (n = 0; u->scheme[n]; n++) u->scheme[n] = (char)tolower((unsigned char)u->scheme[n]);
    h = p + 3; e = h; while (*e && *e != '/' && *e != '?' && *e != '#') e++;
    { const char *at = memchr(h, '@', (size_t)(e - h)); if (at) h = at + 1; }
    { const char *col = NULL, *q; for (q = h; q < e; q++) if (*q == ':') col = q; n = (size_t)((col ? col : e) - h); if (n == 0 || n > 255) return 0; memcpy(u->host, h, n); u->port = col ? atoi(col + 1) : (!strcmp(u->scheme, "https") ? 443 : 80); }
    { const char *f = strchr(e, '#'); size_t pl = f ? (size_t)(f - e) : strlen(e); if (pl > 2000) pl = 2000; if (pl == 0 || *e == '?') { u->path[0] = '/'; memcpy(u->path + 1, e, pl); u->path[pl + 1] = 0; } else { memcpy(u->path, e, pl); u->path[pl] = 0; } }
    return 1;
}

static void collapse(char *path)   /* remove ./ and ../ segments (path only, before '?') */
{
    char *q = strchr(path, '?'), tail[2048]; char out[2048]; size_t o = 0; char *seg, *p; tail[0] = 0;
    if (q) { snprintf(tail, sizeof tail, "%s", q); *q = 0; }
    out[0] = 0; p = path;
    while (*p)
    {
        size_t l; while (*p == '/') p++; if (!*p) break; seg = p; while (*p && *p != '/') p++; l = (size_t)(p - seg);
        if (l == 1 && seg[0] == '.') continue;
        if (l == 2 && seg[0] == '.' && seg[1] == '.') { while (o > 0 && out[o - 1] != '/') o--; if (o > 0) o--; continue; }
        if (o + l + 2 < sizeof out) { out[o++] = '/'; memcpy(out + o, seg, l); o += l; }
    }
    if (o == 0) out[o++] = '/'; else if (path[strlen(path) - 1] == '/') out[o++] = '/';
    out[o] = 0; snprintf(path, 2048, "%s%s", out, tail);
}

void url_resolve(const char *base, const char *ref, char *out, size_t max)
{
    Url b; char path[2048], pre[300];
    while (isspace((unsigned char)*ref)) ref++;
    if (strstr(ref, "://") && strstr(ref, "://") - ref < 8) { snprintf(out, max, "%s", ref); return; }
    if (!url_parse(base, &b)) { snprintf(out, max, "%s", ref); return; }
    if (b.port == (!strcmp(b.scheme, "https") ? 443 : 80)) snprintf(pre, sizeof pre, "%s://%s", b.scheme, b.host); else snprintf(pre, sizeof pre, "%s://%s:%d", b.scheme, b.host, b.port);
    if (ref[0] == '/' && ref[1] == '/') { snprintf(out, max, "%s:%s", b.scheme, ref); return; }
    if (ref[0] == '#') { char *h = strchr(b.path, '#'); (void)h; snprintf(out, max, "%s%s%s", pre, b.path, ref); return; }
    if (ref[0] == '/') snprintf(path, sizeof path, "%s", ref);
    else if (ref[0] == '?') { char *q = strchr(b.path, '?'); if (q) *q = 0; snprintf(path, sizeof path, "%s%s", b.path, ref); }
    else { char *sl = strrchr(b.path, '/'), *q = strchr(b.path, '?'); if (q) *q = 0; sl = strrchr(b.path, '/'); if (sl) sl[1] = 0; snprintf(path, sizeof path, "%s%s", b.path, ref); }
    { char *f = strchr(path, '#'); if (f) *f = 0; }
    collapse(path); snprintf(out, max, "%s%s", pre, path);
}

static int hdr(const char *h, const char *hend, const char *name, char *out, size_t max)
{
    size_t nl = strlen(name); const char *p = h;
    while (p < hend)
    {
        const char *e = memchr(p, '\n', (size_t)(hend - p)); if (!e) e = hend;
        if ((size_t)(e - p) > nl + 1 && !strncasecmp(p, name, nl) && p[nl] == ':')
        { const char *v = p + nl + 1; size_t l; while (v < e && (*v == ' ' || *v == '\t')) v++; l = (size_t)(e - v); while (l && (v[l - 1] == '\r' || v[l - 1] == ' ')) l--; if (l >= max) l = max - 1; memcpy(out, v, l); out[l] = 0; return 1; }
        p = e + 1;
    }
    out[0] = 0; return 0;
}

static size_t dechunk(char *b, size_t n)
{
    size_t r = 0, w = 0;
    while (r < n)
    {
        char *e; unsigned long sz = strtoul(b + r, &e, 16); if (e == b + r) break;
        while (r < n && b[r] != '\n') r++; r++;
        if (sz == 0) break; if (r + sz > n) sz = n - r;
        memmove(b + w, b + r, sz); w += sz; r += sz; if (r < n && b[r] == '\r') r++; if (r < n && b[r] == '\n') r++;
    }
    return w;
}

size_t net_max_response = 12u * 1024 * 1024;
void net_free(NetResp *r) { free(r->body); r->body = NULL; r->blen = 0; }

/* ---- cookies: a jar with Domain / Path / Secure / Max-Age / Expires and an optional file, so logins survive a restart ---- */
#include <time.h>
typedef struct Cookie { char dom[100], path[100], name[64], val[480]; u8 secure, hostonly; long exp; } Cookie;      /* exp 0 = session cookie, else seconds since 1970 */
#define NCOOKIES 320
static Cookie jar[NCOOKIES]; static int njar; static char jar_file[200]; static int jar_dirty;
void (*net_lock_fn)(int lock) = 0;
#define JLOCK() do { if (net_lock_fn) net_lock_fn(1); } while (0)
#define JUNLOCK() do { if (net_lock_fn) net_lock_fn(0); } while (0)
static long jar_now(void) { return (long)time(NULL); }
/* "Sun, 06 Nov 1994 08:49:37 GMT" or "Sunday, 06-Nov-94 08:49:37 GMT" -> seconds since 1970 (0 if it cannot be read) */
static long cookie_date(const char *s)
{
    static const char *mn[12] = { "jan", "feb", "mar", "apr", "may", "jun", "jul", "aug", "sep", "oct", "nov", "dec" };
    int day = 0, mon = -1, yr = 0, hh = 0, mi = 0, ss = 0, i; const char *p = s; long days; int y;
    while (*p && *p != ',') p++; if (*p == ',') p++; while (*p == ' ') p++;
    if (!isdigit((unsigned char)*p)) return -1;
    day = atoi(p); while (isdigit((unsigned char)*p)) p++; while (*p == ' ' || *p == '-') p++;
    for (i = 0; i < 12; i++) if (!strncasecmp(p, mn[i], 3)) { mon = i; break; }
    if (mon < 0) return -1; p += 3; while (*p == ' ' || *p == '-') p++;
    yr = atoi(p); while (isdigit((unsigned char)*p)) p++; while (*p == ' ') p++;
    if (yr < 70) yr += 2000; else if (yr < 100) yr += 1900;
    if (isdigit((unsigned char)*p)) { hh = atoi(p); p = strchr(p, ':'); if (p) { mi = atoi(p + 1); p = strchr(p + 1, ':'); if (p) ss = atoi(p + 1); } }
    if (yr < 1970 || yr > 2200) return yr < 1970 ? 0 : -1;
    days = 0; for (y = 1970; y < yr; y++) days += (y % 4 == 0 && (y % 100 != 0 || y % 400 == 0)) ? 366 : 365;
    { static const int md[12] = { 31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31 }; int m; for (m = 0; m < mon; m++) days += md[m] + (m == 1 && yr % 4 == 0 && (yr % 100 != 0 || yr % 400 == 0)); }
    days += day - 1; return days * 86400L + hh * 3600L + mi * 60L + ss;
}
static void jar_save_now(void)
{
    FILE *f; int i; long now = jar_now(); char tmp[220];
    if (!jar_file[0]) return;
    snprintf(tmp, sizeof tmp, "%s.tmp", jar_file); f = fopen(tmp, "wb"); if (!f) return;
    for (i = 0; i < njar; i++) if (jar[i].exp > now)
        fprintf(f, "%s\t%s\t%s\t%s\t%d\t%d\t%ld\n", jar[i].dom, jar[i].path, jar[i].name, jar[i].val, jar[i].secure, jar[i].hostonly, jar[i].exp);
    fclose(f); remove(jar_file); rename(tmp, jar_file); jar_dirty = 0;
}
void net_cookies_file(const char *path)             /* where the persistent cookies live; loads what is there */
{
    FILE *f; char ln[760]; long now = jar_now();
    JLOCK(); snprintf(jar_file, sizeof jar_file, "%s", path ? path : "");
    if (jar_file[0] && (f = fopen(jar_file, "rb")))
    {
        while (fgets(ln, sizeof ln, f) && njar < NCOOKIES)
        {
            char *fld[7]; int n = 0; char *p = ln; Cookie *c = &jar[njar]; size_t l = strlen(ln);
            while (l && (ln[l - 1] == '\n' || ln[l - 1] == '\r')) ln[--l] = 0;
            fld[n++] = p; while (*p && n < 7) { if (*p == '\t') { *p = 0; fld[n++] = p + 1; } p++; }
            if (n < 7 || atol(fld[6]) <= now) continue;
            memset(c, 0, sizeof *c);
            snprintf(c->dom, sizeof c->dom, "%s", fld[0]); snprintf(c->path, sizeof c->path, "%s", fld[1]); snprintf(c->name, sizeof c->name, "%s", fld[2]); snprintf(c->val, sizeof c->val, "%s", fld[3]);
            c->secure = (u8)atoi(fld[4]); c->hostonly = (u8)atoi(fld[5]); c->exp = atol(fld[6]); njar++;
        }
        fclose(f);
    }
    JUNLOCK();
}
void net_cookies_flush(void) { JLOCK(); if (jar_dirty) jar_save_now(); JUNLOCK(); }
void net_cookies_clear(void) { JLOCK(); njar = 0; jar_dirty = 1; jar_save_now(); JUNLOCK(); }
static void jar_set(const char *host, const char *rpath, const char *line)
{
    char nm[64], vl[480], dom[100], path[100]; const char *p = line, *eq, *sc; size_t l; int del = 0, secure = 0, i, hostonly = 1; long exp = 0; int haveMax = 0;
    eq = strchr(p, '='); sc = strchr(p, ';'); if (!eq || (sc && sc < eq)) return;
    { const char *ns = p; while (*ns == ' ') ns++; l = (size_t)(eq - ns); while (l && ns[l - 1] == ' ') l--; if (l == 0 || l >= sizeof nm) return; memcpy(nm, ns, l); nm[l] = 0; }
    { const char *e = sc ? sc : p + strlen(p); size_t vlen = (size_t)(e - (eq + 1)); if (vlen >= sizeof vl) vlen = sizeof vl - 1; memcpy(vl, eq + 1, vlen); vl[vlen] = 0; }
    snprintf(dom, sizeof dom, "%s", host);
    { const char *q = rpath ? rpath : "/"; size_t pl = strlen(q); const char *ls = strrchr(q, '/'); pl = ls && ls != q ? (size_t)(ls - q) : 1; if (pl >= sizeof path) pl = sizeof path - 1; memcpy(path, q, pl); path[pl] = 0; if (!path[0]) strcpy(path, "/"); }   /* default-path: the directory of the request */
    while (sc)
    {
        const char *a = sc + 1; const char *e2; while (*a == ' ') a++; e2 = strchr(a, ';'); { size_t al = e2 ? (size_t)(e2 - a) : strlen(a);
          if (al > 7 && !strncasecmp(a, "domain=", 7)) { size_t dl = al - 7; const char *dv = a + 7; if (*dv == '.') { dv++; dl--; } if (dl < sizeof dom) { memcpy(dom, dv, dl); dom[dl] = 0; hostonly = 0; } }
          else if (al > 5 && !strncasecmp(a, "path=", 5) && a[5] == '/') { size_t pl = al - 5; if (pl < sizeof path) { memcpy(path, a + 5, pl); path[pl] = 0; } }
          else if (al > 8 && !strncasecmp(a, "max-age=", 8)) { long m = atol(a + 8); haveMax = 1; if (m <= 0) del = 1; else exp = jar_now() + m; }
          else if (al >= 6 && !strncasecmp(a, "secure", 6)) secure = 1;
          else if (al > 8 && !strncasecmp(a, "expires=", 8) && !haveMax) { char dt[64]; size_t dl = al - 8; long t; if (dl >= sizeof dt) dl = sizeof dt - 1; memcpy(dt, a + 8, dl); dt[dl] = 0; t = cookie_date(dt); if (t >= 0) { if (t <= jar_now()) del = 1; else exp = t; } } }
        sc = e2;
    }
    JLOCK();
    for (i = 0; i < njar; i++) if (!strcmp(jar[i].dom, dom) && !strcmp(jar[i].name, nm) && !strcmp(jar[i].path, path)) break;
    if (del) { if (i < njar) { jar[i] = jar[njar - 1]; njar--; jar_dirty = 1; } }
    else
    {   if (i == njar) { if (njar == NCOOKIES) { i = 0; } else njar++; }
        snprintf(jar[i].dom, sizeof jar[i].dom, "%s", dom); snprintf(jar[i].path, sizeof jar[i].path, "%s", path); snprintf(jar[i].name, sizeof jar[i].name, "%s", nm); snprintf(jar[i].val, sizeof jar[i].val, "%s", vl);
        jar[i].secure = (u8)secure; jar[i].hostonly = (u8)hostonly; jar[i].exp = exp; if (exp) jar_dirty = 1;
    }
    if (jar_dirty) jar_save_now();
    JUNLOCK();
}
static void jar_store(const char *host, const char *rpath, const char *hdrs, const char *hend)
{
    const char *p = hdrs;
    while (p < hend)
    {
        const char *e = memchr(p, '\n', (size_t)(hend - p)); char line[700]; size_t l; if (!e) e = hend;
        if ((size_t)(e - p) > 11 && !strncasecmp(p, "Set-Cookie:", 11))
        { const char *v = p + 11; while (v < e && *v == ' ') v++; l = (size_t)(e - v); while (l && (v[l - 1] == '\r')) l--; if (l >= sizeof line) l = sizeof line - 1; memcpy(line, v, l); line[l] = 0; jar_set(host, rpath, line); }
        p = e + 1;
    }
}
static int jar_header(const char *host, const char *rpath, int https, char *out, size_t max)
{
    int i, pass; size_t l = 0; size_t hl = strlen(host); long now = jar_now(); const char *rp = rpath && *rpath ? rpath : "/";
    JLOCK();
    for (pass = 1; pass >= 0; pass--)                                          /* longer paths first, as the browsers do */
    for (i = 0; i < njar; i++)
    {
        size_t dl = strlen(jar[i].dom), pl = strlen(jar[i].path); int ok, pok;
        if ((pl > 1) != pass) continue;
        ok = !strcmp(host, jar[i].dom) || (!jar[i].hostonly && hl > dl && host[hl - dl - 1] == '.' && !strcmp(host + hl - dl, jar[i].dom));
        pok = !strncmp(rp, jar[i].path, pl) && (pl == 1 || rp[pl] == 0 || rp[pl] == '/' || rp[pl] == '?' || jar[i].path[pl - 1] == '/');
        if (!ok || !pok || (jar[i].secure && !https) || (jar[i].exp && jar[i].exp <= now)) continue;
        if (l + strlen(jar[i].name) + strlen(jar[i].val) + 4 >= max) break;
        l += (size_t)snprintf(out + l, max - l, "%s%s=%s", l ? "; " : "", jar[i].name, jar[i].val);
    }
    JUNLOCK();
    return (int)l;
}

/* Content-Encoding: gzip / deflate / br -> the plain bytes (malloc'd; NULL if it cannot be decoded) */
static char *body_decode(const char *enc, const unsigned char *in, size_t n, size_t *outn, size_t cap)
{
    unsigned char *o = NULL; int ol = 0;
    if (!strcasecmp(enc, "gzip") || !strcasecmp(enc, "x-gzip"))
    {   size_t p = 10; unsigned flg; if (n < 18 || in[0] != 0x1f || in[1] != 0x8b) return NULL; flg = in[3];
        if (flg & 4) { if (p + 2 > n) return NULL; p += 2 + (size_t)(in[p] | in[p + 1] << 8); }
        if (flg & 8) { while (p < n && in[p]) p++; p++; } if (flg & 16) { while (p < n && in[p]) p++; p++; } if (flg & 2) p += 2;
        if (p >= n - 8) return NULL;
        o = stbi_zlib_decode_malloc_guesssize_headerflag((const unsigned char *)in + p, (int)(n - p - 8), (int)(n * 4), &ol, 0);
        if (!o) return NULL; *outn = (size_t)ol; return (char *)o; }
    if (!strcasecmp(enc, "deflate"))
    {   o = stbi_zlib_decode_malloc_guesssize_headerflag(in, (int)n, (int)(n * 4), &ol, 1); if (!o) o = stbi_zlib_decode_malloc_guesssize_headerflag(in, (int)n, (int)(n * 4), &ol, 0);
        if (!o) return NULL; *outn = (size_t)ol; return (char *)o; }
    if (!strcasecmp(enc, "br"))
    {   BrotliDecoderState *st = BrotliDecoderCreateInstance(NULL, NULL, NULL); size_t cp = n * 5 + 4096, used = 0; unsigned char *b = (unsigned char *)malloc(cp); const uint8_t *ni = in; size_t ai = n; BrotliDecoderResult rc;
        if (!st || !b) { if (st) BrotliDecoderDestroyInstance(st); free(b); return NULL; }
        for (;;)
        {   size_t ao = cp - used; uint8_t *no = b + used; rc = BrotliDecoderDecompressStream(st, &ai, &ni, &ao, &no, NULL); used = (size_t)(no - b);
            if (rc == BROTLI_DECODER_RESULT_NEEDS_MORE_OUTPUT) { unsigned char *nb; if (cp >= cap) break; cp *= 2; if (cp > cap) cp = cap + 1; nb = (unsigned char *)realloc(b, cp); if (!nb) break; b = nb; continue; }
            break; }
        BrotliDecoderDestroyInstance(st);
        if (rc != BROTLI_DECODER_RESULT_SUCCESS) { free(b); return NULL; }
        *outn = used; return (char *)b; }
    return NULL;
}

int net_request_ex(NetXfer x, const char *method, const char *url, const char *body, size_t blen, const char *net_req_ctype, const char *net_req_extra, NetResp *r, char *err, size_t errmax)
{
    char cur[2048]; int hop; const size_t MAXR = net_max_response; char meth[8];
    snprintf(meth, sizeof meth, "%s", method);
    char *buf = (char *)malloc(MAXR + 1);
    memset(r, 0, sizeof *r); if (!buf) { snprintf(err, errmax, "out of memory"); return -1; }
    snprintf(cur, sizeof cur, "%s", url);
    for (hop = 0; hop < 9; hop++)
    {
        Url u; char *req = (char *)malloc(7000 + blen); int rl, n; char *he, tmp[2048], te[64], ck[1700];
        if (!req) { snprintf(err, errmax, "out of memory"); goto fail; }
        if (!url_parse(cur, &u)) { free(req); snprintf(err, errmax, "bad address"); goto fail; }
        if (strcmp(u.scheme, "http") && strcmp(u.scheme, "https")) { free(req); snprintf(err, errmax, "unsupported scheme %s", u.scheme); goto fail; }
        ck[0] = 0; jar_header(u.host, u.path, !strcmp(u.scheme, "https"), ck, sizeof ck);
                rl = snprintf(req, 6990, "%s %s HTTP/1.1\r\nHost: %s\r\nUser-Agent: %s\r\nAccept: text/html,application/xhtml+xml,application/xml;q=0.9,image/png,image/jpeg,image/gif,*/*;q=0.8\r\nAccept-Language: en-US,en;q=0.5\r\nAccept-Encoding: gzip, deflate, br\r\nConnection: close\r\n", meth, u.path, u.host, net_mobile ? MER_UA_MOBILE : MER_UA);
        if (net_navigation) rl += snprintf(req + rl, 6990 - (size_t)rl, "Upgrade-Insecure-Requests: 1\r\nSec-Fetch-Dest: document\r\nSec-Fetch-Mode: navigate\r\nSec-Fetch-Site: none\r\nSec-Fetch-User: ?1\r\n");
        if (ck[0]) rl += snprintf(req + rl, 6990 - (size_t)rl, "Cookie: %s\r\n", ck);
        if (net_req_extra && *net_req_extra && rl < 5500) rl += snprintf(req + rl, 6990 - (size_t)rl, "%.1400s", net_req_extra);
        if (strcmp(meth, "GET") && strcmp(meth, "HEAD")) { rl += snprintf(req + rl, 6990 - (size_t)rl, "Content-Type: %.200s\r\nContent-Length: %lu\r\n\r\n", net_req_ctype && *net_req_ctype ? net_req_ctype : "application/x-www-form-urlencoded", (unsigned long)blen); memcpy(req + rl, body, blen); rl += (int)blen; }
        else rl += snprintf(req + rl, 6990 - (size_t)rl, "\r\n");
        n = x(!strcmp(u.scheme, "https"), u.host, u.port, req, (size_t)rl, buf, MAXR, err, errmax);
        free(req);
        if (n < 0) goto fail;
        buf[n] = 0; he = strstr(buf, "\r\n\r\n"); if (!he) { snprintf(err, errmax, "bad response"); goto fail; }
        r->status = atoi(buf + 9);
        jar_store(u.host, u.path, buf, he);
        if ((r->status == 301 || r->status == 302 || r->status == 303 || r->status == 307 || r->status == 308) && hdr(buf, he, "Location", tmp, sizeof tmp))
        { char nu[2048]; url_resolve(cur, tmp, nu, sizeof nu); snprintf(cur, sizeof cur, "%s", nu); if (r->status != 307 && r->status != 308) { snprintf(meth, sizeof meth, "GET"); blen = 0; } continue; }
        hdr(buf, he, "Content-Type", r->ctype, sizeof r->ctype); snprintf(r->final_url, sizeof r->final_url, "%s", cur);
        { size_t bl = (size_t)n - (size_t)(he + 4 - buf);
          if (hdr(buf, he, "Transfer-Encoding", te, sizeof te) && strstr(te, "chunked")) bl = dechunk(he + 4, bl);
          { char ce[40]; if (hdr(buf, he, "Content-Encoding", ce, sizeof ce) && strcasecmp(ce, "identity"))
            {   size_t dn = 0; char *dd = body_decode(ce, (const unsigned char *)(he + 4), bl, &dn, MAXR);
                if (dd) { r->body = (char *)realloc(dd, dn + 1); if (!r->body) { free(dd); goto fail; } r->body[dn] = 0; r->blen = dn; free(buf); return r->status; }
                snprintf(err, errmax, "could not decode %s content", ce); goto fail; } }
          r->body = (char *)malloc(bl + 1); if (!r->body) goto fail; memcpy(r->body, he + 4, bl); r->body[bl] = 0; r->blen = bl; }
        free(buf); return r->status;
    }
    snprintf(err, errmax, "too many redirects");
fail:
    free(buf); return -1;
}

int net_request(NetXfer x, const char *method, const char *url, const char *body, size_t blen, NetResp *r, char *err, size_t errmax) { return net_request_ex(x, method, url, body, blen, NULL, NULL, r, err, errmax); }
int net_get(NetXfer x, const char *url, NetResp *r, char *err, size_t errmax) { return net_request(x, "GET", url, NULL, 0, r, err, errmax); }
