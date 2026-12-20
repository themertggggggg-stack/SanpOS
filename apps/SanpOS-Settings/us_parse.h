/* Wikimedia Commons search results -> wallpaper items (pure C, host-tested) */
#ifndef US_PARSE_H
#define US_PARSE_H
#include <string.h>
#include <stdlib.h>
#include <stdio.h>
struct WpItem { char title[100]; char who[80]; char lic[40]; char thumb[320]; char url[320]; long w, h; char file[300]; };

static int us_jstr(const char *p, const char *end, const char *key, char *out, int n)
{
    char pat[40]; size_t kl = strlen(key); const char *q; int o = 0;
    pat[0] = '"'; memcpy(pat + 1, key, kl); pat[kl + 1] = '"'; pat[kl + 2] = 0;
    for (q = p; q + kl + 2 < end; q++) if (!strncmp(q, pat, kl + 2)) break;
    if (q + kl + 2 >= end) return 0;
    q += kl + 2;
    while (q < end && (*q == ' ' || *q == ':' || *q == '\t' || *q == '\n' || *q == '\r')) q++;
    if (q < end && *q == '"')
    {
        q++;
        while (q < end && *q != '"' && o < n - 1)
        {
            if (*q == '\\' && q + 1 < end)
            {
                q++;
                if (*q == 'u' && q + 4 < end)
                {
                    char h[5]; long v; memcpy(h, q + 1, 4); h[4] = 0; v = strtol(h, NULL, 16);
                    out[o++] = (v >= 32 && v < 127) ? (char)v : (v >= 0xc0 && v <= 0xc5 ? 'A' : (v >= 0xe0 && v <= 0xe5 ? 'a' : (v >= 0xe8 && v <= 0xeb ? 'e' : (v >= 0xf2 && v <= 0xf6 ? 'o' : (v >= 0xf9 && v <= 0xfc ? 'u' : '?')))));
                    q += 5; continue;
                }
                out[o++] = (*q == 'n' || *q == 't') ? ' ' : *q; q++; continue;
            }
            if ((unsigned char)*q >= 128) { out[o++] = '?'; q++; while (q < end && ((unsigned char)*q & 0xC0) == 0x80) q++; continue; }
            out[o++] = *q++;
        }
    }
    else { while (q < end && *q != ',' && *q != '}' && o < n - 1) out[o++] = *q++; }
    out[o] = 0;
    return o > 0;
}
/* "key":{"value":"..."} */
static int us_jnest(const char *p, const char *end, const char *key, char *out, int n)
{
    char pat[48]; size_t kl = strlen(key); const char *q;
    pat[0] = '"'; memcpy(pat + 1, key, kl); pat[kl + 1] = '"'; pat[kl + 2] = 0;
    for (q = p; q + kl + 2 < end; q++) if (!strncmp(q, pat, kl + 2)) break;
    if (q + kl + 2 >= end) return 0;
    return us_jstr(q, end, "value", out, n);
}
/* drop <tags>, decode a few &entities;, squeeze spaces */
static void us_plain(char *s)
{
    char *r = s, *w = s; int intag = 0, sp = 1;
    for (; *r; r++)
    {
        if (*r == '<') { intag = 1; continue; }
        if (*r == '>') { intag = 0; continue; }
        if (intag) continue;
        if (*r == '&')
        {
            if (!strncmp(r, "&amp;", 5)) { *w++ = '&'; r += 4; sp = 0; continue; }
            if (!strncmp(r, "&quot;", 6)) { *w++ = '"'; r += 5; sp = 0; continue; }
            if (!strncmp(r, "&#039;", 6) || !strncmp(r, "&apos;", 6)) { *w++ = '\''; r += 5; sp = 0; continue; }
            if (!strncmp(r, "&nbsp;", 6)) { if (!sp) *w++ = ' '; sp = 1; r += 5; continue; }
        }
        if (*r == ' ' || *r == '\n' || *r == '\t') { if (!sp) *w++ = ' '; sp = 1; continue; }
        *w++ = *r; sp = 0;
    }
    while (w > s && w[-1] == ' ') w--;
    *w = 0;
}
/* API error message ("info") if the answer is an error object; returns 1 if it was one */
static int us_apierr(const char *buf, long len, char *out, int n)
{
    if (!memchr(buf, '{', (size_t)len) || !strstr(buf, "\"error\"")) return 0;
    if (!us_jstr(strstr(buf, "\"error\""), buf + len, "info", out, n)) snprintf(out, n, "the server returned an error");
    return 1;
}
/* title "File:Night in Paris.jpg" -> "Night in Paris" */
static void us_cleantitle(char *t)
{
    char *dot;
    if (!strncmp(t, "File:", 5)) memmove(t, t + 5, strlen(t + 4));
    dot = strrchr(t, '.'); if (dot && strlen(dot) <= 5) *dot = 0;
    { char *u; for (u = t; *u; u++) if (*u == '_') *u = ' '; }
}
/* fills it[0..max) with landscape pictures (width >= 1.25 x height); returns the count.  Pages come in the order they appear. */
static int us_parse(const char *buf, long len, struct WpItem *it, int max)
{
    const char *end = buf + len, *p = buf; int n = 0;
    while (n < max)
    {
        const char *s = strstr(p, "\"title\"");
        const char *nx; char w[24], h[24];
        while (s && !(s + 7 < end && strstr(s, "\"File:") && (size_t)(strstr(s, "\"File:") - s) < 12)) s = strstr(s + 7, "\"title\"");
        if (!s) break;
        nx = strstr(s + 7, "\"title\""); if (!nx || nx > end) nx = end;
        memset(&it[n], 0, sizeof it[n]);
        if (us_jstr(s, nx, "title", it[n].title, sizeof it[n].title) && us_jstr(s, nx, "thumburl", it[n].thumb, sizeof it[n].thumb) && us_jstr(s, nx, "url", it[n].url, sizeof it[n].url)
            && us_jstr(s, nx, "width", w, sizeof w) && us_jstr(s, nx, "height", h, sizeof h))
        {
            it[n].w = atol(w); it[n].h = atol(h);
            if (it[n].w * 4 >= it[n].h * 5 && !strncmp(it[n].thumb, "https://", 8))
            {
                us_cleantitle(it[n].title);
                if (!us_jnest(s, nx, "Artist", it[n].who, sizeof it[n].who)) strcpy(it[n].who, "unknown");
                us_plain(it[n].who); if (!it[n].who[0]) strcpy(it[n].who, "unknown");
                if (!us_jnest(s, nx, "LicenseShortName", it[n].lic, sizeof it[n].lic)) strcpy(it[n].lic, "see Wikimedia Commons");
                us_plain(it[n].lic);
                n++;
            }
        }
        p = nx;
    }
    return n;
}
/* percent-encode for a URL query value (space -> +) */
static void us_urlenc(char *out, int n, const char *s)
{
    int o = 0;
    for (; *s && o + 4 < n; s++)
    {
        unsigned char c = (unsigned char)*s;
        if ((c >= '0' && c <= '9') || (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || c == '-' || c == '_' || c == '.') out[o++] = (char)c;
        else if (c == ' ') out[o++] = '+';
        else o += snprintf(out + o, n - o, "%%%02X", c);
    }
    out[o] = 0;
}
/* the Commons search URL for a term; featured = restrict to Featured pictures (best quality) */
static void us_searchurl(char *out, int n, const char *term, int featured, long offset)
{
    char q[300], e[700];
    snprintf(q, sizeof q, "%s filetype:bitmap filew:>1900 fileh:>1000%s", term, featured ? " incategory:\"Featured pictures on Wikimedia Commons\"" : "");
    us_urlenc(e, sizeof e, q);
    snprintf(out, n, "https://commons.wikimedia.org/w/api.php?action=query&format=json&formatversion=2&generator=search&gsrnamespace=6&gsrlimit=30&gsroffset=%ld&gsrsearch=%s"
                     "&prop=imageinfo&iiprop=url%%7Csize%%7Cextmetadata&iiextmetadatafilter=LicenseShortName%%7CArtist&iiurlwidth=500", offset, e);
}
/* the picture to download for the wallpaper: a 1920 or 3840 px wide copy (Commons standard sizes), or the original when it is not bigger */
static void us_fullurl(char *out, int n, const struct WpItem *it, int want)
{
    const char *px = strstr(it->thumb, "/500px-");
    if (it->w <= want || !px) { snprintf(out, n, "%s", it->url); return; }
    snprintf(out, n, "%.*s/%dpx-%s", (int)(px - it->thumb), it->thumb, want, px + 7);
}
#endif
