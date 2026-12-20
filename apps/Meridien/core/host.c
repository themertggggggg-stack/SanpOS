/* host test harness: 5x7 built-in font scaled, renders a page to PPM */
#include "mer.h"
#include <stdio.h>
#include <stdlib.h>
#include <ctype.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <netdb.h>
#include <unistd.h>
static const unsigned char F[96][5] = {
{0,0,0,0,0},{0,0,0x5f,0,0},{0,7,0,7,0},{0x14,0x7f,0x14,0x7f,0x14},{0x24,0x2a,0x7f,0x2a,0x12},{0x23,0x13,8,0x64,0x62},{0x36,0x49,0x55,0x22,0x50},{0,5,3,0,0},{0,0x1c,0x22,0x41,0},{0,0x41,0x22,0x1c,0},{0x14,8,0x3e,8,0x14},{8,8,0x3e,8,8},{0,0x50,0x30,0,0},{8,8,8,8,8},{0,0x60,0x60,0,0},{0x20,0x10,8,4,2},
{0x3e,0x51,0x49,0x45,0x3e},{0,0x42,0x7f,0x40,0},{0x42,0x61,0x51,0x49,0x46},{0x21,0x41,0x45,0x4b,0x31},{0x18,0x14,0x12,0x7f,0x10},{0x27,0x45,0x45,0x45,0x39},{0x3c,0x4a,0x49,0x49,0x30},{1,0x71,9,5,3},{0x36,0x49,0x49,0x49,0x36},{6,0x49,0x49,0x29,0x1e},{0,0x36,0x36,0,0},{0,0x56,0x36,0,0},{8,0x14,0x22,0x41,0},{0x14,0x14,0x14,0x14,0x14},{0,0x41,0x22,0x14,8},{2,1,0x51,9,6},
{0x32,0x49,0x79,0x41,0x3e},{0x7e,0x11,0x11,0x11,0x7e},{0x7f,0x49,0x49,0x49,0x36},{0x3e,0x41,0x41,0x41,0x22},{0x7f,0x41,0x41,0x22,0x1c},{0x7f,0x49,0x49,0x49,0x41},{0x7f,9,9,9,1},{0x3e,0x41,0x49,0x49,0x7a},{0x7f,8,8,8,0x7f},{0,0x41,0x7f,0x41,0},{0x20,0x40,0x41,0x3f,1},{0x7f,8,0x14,0x22,0x41},{0x7f,0x40,0x40,0x40,0x40},{0x7f,2,0xc,2,0x7f},{0x7f,4,8,0x10,0x7f},{0x3e,0x41,0x41,0x41,0x3e},
{0x7f,9,9,9,6},{0x3e,0x41,0x51,0x21,0x5e},{0x7f,9,0x19,0x29,0x46},{0x46,0x49,0x49,0x49,0x31},{1,1,0x7f,1,1},{0x3f,0x40,0x40,0x40,0x3f},{0x1f,0x20,0x40,0x20,0x1f},{0x3f,0x40,0x38,0x40,0x3f},{0x63,0x14,8,0x14,0x63},{7,8,0x70,8,7},{0x61,0x51,0x49,0x45,0x43},{0,0x7f,0x41,0x41,0},{2,4,8,0x10,0x20},{0,0x41,0x41,0x7f,0},{4,2,1,2,4},{0x40,0x40,0x40,0x40,0x40},
{0,1,2,4,0},{0x20,0x54,0x54,0x54,0x78},{0x7f,0x48,0x44,0x44,0x38},{0x38,0x44,0x44,0x44,0x20},{0x38,0x44,0x44,0x48,0x7f},{0x38,0x54,0x54,0x54,0x18},{8,0x7e,9,1,2},{0x0c,0x52,0x52,0x52,0x3e},{0x7f,8,4,4,0x78},{0,0x44,0x7d,0x40,0},{0x20,0x40,0x44,0x3d,0},{0x7f,0x10,0x28,0x44,0},{0,0x41,0x7f,0x40,0},{0x7c,4,0x18,4,0x78},{0x7c,8,4,4,0x78},{0x38,0x44,0x44,0x44,0x38},
{0x7c,0x14,0x14,0x14,8},{8,0x14,0x14,0x18,0x7c},{0x7c,8,4,4,8},{0x48,0x54,0x54,0x54,0x20},{4,0x3f,0x44,0x40,0x20},{0x3c,0x40,0x40,0x20,0x7c},{0x1c,0x20,0x40,0x20,0x1c},{0x3c,0x40,0x30,0x40,0x3c},{0x44,0x28,0x10,0x28,0x44},{0xc,0x50,0x50,0x50,0x3c},{0x44,0x64,0x54,0x4c,0x44},{0,8,0x36,0x41,0},{0,0,0x7f,0,0},{0,0x41,0x36,8,0},{8,8,0x2a,0x1c,8},{0,0,0,0,0}};
static int cw(int px) { return px * 6 / 9 + (px >= 20 ? 1 : 0); if (0) return 0; }
static int tw(const char *s, int n, int px, int bold) { (void)s; (void)bold; return n * (px * 6 / 10 + 1); }
static int fh(int px) { return px; }
static void dt(u32 *p, int pw, int ph, int x, int y, const char *s, int n, int fsz, int bold, u32 col)
{
    int i, adv = fsz * 6 / 10 + 1; float sc = fsz / 9.0f; (void)cw;
    for (i = 0; i < n; i++)
    {
        unsigned char ch = (unsigned char)s[i]; int c, r; if (ch < 32 || ch > 127) ch = '?';
        for (c = 0; c < 5; c++) { unsigned b = F[ch - 32][c]; for (r = 0; r < 7; r++) if (b >> r & 1)
            { int x0 = x + i * adv + (int)(c * sc * 1.0f * 1.0f), y0 = y + (int)(r * sc * 1.0f) + (int)(sc), w = (int)(sc + 0.99f), h = (int)(sc + 0.99f), a, bb; if (bold) w++;
              for (bb = 0; bb < h; bb++) for (a = 0; a < w; a++) { int xx = x0 + a, yy = y0 + bb; if (xx >= 0 && yy >= 0 && xx < pw && yy < ph) p[(size_t)yy * pw + xx] = 0xFF000000u | col; } } }
    }
}

static int xfer(int https, const char *host, int port, const char *req, size_t rl, char *out, size_t max, char *err, size_t em)
{
    struct hostent *he; struct sockaddr_in sa; int s, n; size_t tot = 0; (void)https;
    if (getenv("MER_SITE"))
    {   /* offline mode: answer every request from the saved site drawer */
        char path[1024], nm[600]; const char *a = strchr(req, ' '), *b; FILE *g; size_t k = 0, hl; long m; char hdr[200];
        if (!a) return -1; a++; b = a; while (*b && *b != ' ' && *b != '?' && *b != '#') b++;
        { const char *q = b; while (q > a && q[-1] != '/') q--; while (q < b && k < sizeof nm - 1) { if (*q == '%' && q[1] == '2' && q[2] == '5') { nm[k++] = '%'; q += 3; } else nm[k++] = *q++; } nm[k] = 0; }
        snprintf(path, sizeof path, "%s/%s", getenv("MER_SITE"), nm); g = fopen(path, "rb");
        if (!g) { snprintf(path, sizeof path, "%s/%s.js", getenv("MER_SITE"), nm); g = fopen(path, "rb"); }
        if (!g) { fprintf(stderr, "SITE miss %s\n", nm); snprintf(err, em, "miss"); return -1; }
        fseek(g, 0, SEEK_END); m = ftell(g); fseek(g, 0, SEEK_SET);
        hl = (size_t)snprintf(hdr, sizeof hdr, "HTTP/1.1 200 OK\r\nContent-Type: %s\r\nContent-Length: %ld\r\nConnection: close\r\n\r\n", strstr(nm, ".css") ? "text/css" : (strstr(nm, ".json") ? "application/json" : "text/javascript"), m);
        if (hl + (size_t)m > max) { fclose(g); return -1; }
        memcpy(out, hdr, hl); if (fread(out + hl, 1, (size_t)m, g) != (size_t)m) { fclose(g); return -1; } fclose(g); return (int)(hl + (size_t)m);
    }
    he = gethostbyname(host); if (!he) { snprintf(err, em, "dns"); return -1; }
    s = socket(AF_INET, SOCK_STREAM, 0); memset(&sa, 0, sizeof sa); sa.sin_family = AF_INET; sa.sin_port = htons((unsigned short)port); memcpy(&sa.sin_addr, he->h_addr_list[0], (size_t)he->h_length);
    if (connect(s, (struct sockaddr *)&sa, sizeof sa) < 0) { snprintf(err, em, "connect"); return -1; }
    if (write(s, req, rl) < 0) return -1;
    while ((n = (int)read(s, out + tot, max - tot)) > 0) tot += (size_t)n; close(s); return (int)tot;
}
static struct { int id; char m[8], url[2048]; char *body; Doc *d; } q[64]; static int nq;
static int afn(Doc *d, int id, const char *m, const char *url, const char *body, size_t bl, const char *ct, const char *xh)
{ (void)ct; (void)xh; if (nq >= 64) return 0; q[nq].id = id; snprintf(q[nq].m, 8, "%s", m); snprintf(q[nq].url, 2048, "%s", url); q[nq].body = body ? strdup(body) : NULL; (void)bl; q[nq].d = d; nq++; return 1; }
static void pump(void)
{ while (nq) { int i = --nq; NetResp r; char err[200] = ""; memset(&r, 0, sizeof r);
    if (getenv("MER_PAGE"))   /* a saved site: answer a request from the drawer's map.txt ("url<TAB>file") */
    {   char mp[600], *mt, *ln, *e; FILE *mf; long mn; snprintf(mp, sizeof mp, "%s/map.txt", getenv("MER_PAGE")); mf = fopen(mp, "rb");
        if (mf) { fseek(mf, 0, SEEK_END); mn = ftell(mf); fseek(mf, 0, SEEK_SET); mt = (char *)malloc((size_t)mn + 1); if (fread(mt, 1, (size_t)mn, mf) == (size_t)mn) { int hit = 0; mt[mn] = 0;
            for (ln = mt; ln && *ln && !hit; ln = e ? e + 1 : NULL) { char *tab; e = strchr(ln, '\n'); if (e) *e = 0; tab = strchr(ln, '\t');
                if (tab) { *tab = 0; if (!strcmp(ln, q[i].url)) { char fp[700]; FILE *g; snprintf(fp, sizeof fp, "%s/%s", getenv("MER_PAGE"), tab + 1); g = fopen(fp, "rb");
                    if (g) { long n; char *b; fseek(g, 0, SEEK_END); n = ftell(g); fseek(g, 0, SEEK_SET); b = (char *)malloc((size_t)n + 1); if (fread(b, 1, (size_t)n, g) == (size_t)n) { b[n] = 0; js_net_done(q[i].d, q[i].id, 200, strstr(fp, ".json") ? "application/json" : "text/javascript", q[i].url, b, (size_t)n); hit = 1; } free(b); fclose(g); } } } }
            free(mt); fclose(mf); if (hit) continue; } else { free(mt); fclose(mf); } } }
    if (getenv("MER_MAP")) { fprintf(stderr, "REQ %.150s\n", q[i].url); const char *v = strstr(q[i].url, "version="); char path[512]; FILE *mf = NULL; if (v) { char ver[40]; size_t k = 0; v += 8; while (*v && *v != '&' && k < 39) ver[k++] = *v++; ver[k] = 0; snprintf(path, sizeof path, "%s/%s.js", getenv("MER_MAP"), ver); mf = fopen(path, "rb"); }
      if (mf) { long n; char *b; fseek(mf, 0, SEEK_END); n = ftell(mf); fseek(mf, 0, SEEK_SET); b = (char *)malloc((size_t)n + 1); fread(b, 1, (size_t)n, mf); fclose(mf); b[n] = 0; js_net_done(q[i].d, q[i].id, 200, "text/javascript", q[i].url, b, (size_t)n); free(b); continue; }
      js_net_done(q[i].d, q[i].id, 404, "", q[i].url, "", 0); continue; } if (net_request_ex(xfer, q[i].m, q[i].url, q[i].body, q[i].body ? strlen(q[i].body) : 0, NULL, NULL, &r, err, sizeof err) < 0) js_net_done(q[i].d, q[i].id, 0, "", "", "", 0); else { js_net_done(q[i].d, q[i].id, r.status, r.ctype, r.final_url, r.body, r.blen); net_free(&r); } free(q[i].body); } }
static MNode *host_find(MNode *n, const char *tag) { MNode *k, *r; if (n->type == 1 && !strcmp(n->tag, tag) && (!getenv("MER_DBGCLS") || (node_attr(n, "class") && strstr(node_attr(n, "class"), getenv("MER_DBGCLS"))))) return n; for (k = n->first; k; k = k->next) if ((r = host_find(k, tag))) return r; return NULL; }
int main(int argc, char **argv)
{
    static Plat P = { mer_text_width_em, mer_draw_text_em, mer_font_height_em }; FILE *f; char *buf; long n; Doc *d; int W = getenv("MER_W") ? atoi(getenv("MER_W")) : 1000, H = getenv("MER_H") ? atoi(getenv("MER_H")) : 600; u32 *px;
    if (argc < 3) return 2;
    f = fopen(argv[1], "rb"); if (!f) return 3; fseek(f, 0, SEEK_END); n = ftell(f); fseek(f, 0, SEEK_SET); buf = (char *)malloc((size_t)n + 1); fread(buf, 1, (size_t)n, f); fclose(f);
    d = doc_load(buf, (size_t)n, W, &P); if (getenv("MER_H")) { d->vh = atoi(getenv("MER_H")); doc_restyle(d, W); }
    if (getenv("MER_PAGE"))
    {   /* a saved site: MER_PAGE=dir (index.html + map.txt of "url<TAB>file"), MER_URL=its address; linked stylesheets are read from the map */
        static char mapt[200000]; FILE *mf; char mp[600]; size_t ml = 0;
        snprintf(d->url, sizeof d->url, "%s", getenv("MER_URL") ? getenv("MER_URL") : "https://example.com/");
        snprintf(mp, sizeof mp, "%s/map.txt", getenv("MER_PAGE")); mf = fopen(mp, "rb"); if (mf) { ml = fread(mapt, 1, sizeof mapt - 1, mf); fclose(mf); } mapt[ml] = 0; { char *q = mapt, *w = mapt; while (*q) { if (!strncmp(q, "&amp;", 5)) { *w++ = '&'; q += 5; } else *w++ = *q++; } *w = 0; }       /* the saved map names the addresses as the page spells them; the parser has decoded the entities */
        { void getc_(const char *href, MNode *nd, void *u) { char abs[2048], *ln, *tab; (void)u; url_resolve(d->url, href, abs, sizeof abs); { char *q = abs, *w = abs; while (*q) { if (!strncmp(q, "&amp;", 5)) { *w++ = '&'; q += 5; } else *w++ = *q++; } *w = 0; }
            for (ln = mapt; ln && *ln; ) { char *e = strchr(ln, '\n'); if (e) *e = 0; tab = strchr(ln, '\t');
                if (tab) { *tab = 0; if (!strcmp(ln, abs)) { char fp[700]; FILE *g; long m; char *b2; snprintf(fp, sizeof fp, "%s/%s", getenv("MER_PAGE"), tab + 1); g = fopen(fp, "rb");
                    if (g) { fseek(g, 0, SEEK_END); m = ftell(g); fseek(g, 0, SEEK_SET); b2 = (char *)malloc((size_t)m + 1); if (fread(b2, 1, (size_t)m, g) == (size_t)m) { b2[m] = 0; { char *ab2 = mer_css_abs_fonts(b2, (size_t)m, abs); if (ab2) { doc_inline_stylesheet(d, nd, ab2, strlen(ab2)); free(ab2); } else doc_inline_stylesheet(d, nd, b2, (size_t)m); } } free(b2); fclose(g); } *tab = '\t'; if (e) *e = '\n'; return; } *tab = '\t'; }
                if (e) { *e = '\n'; ln = e + 1; } else break; }
            fprintf(stderr, "CSS miss %.120s\n", abs); }
          doc_each_stylesheet(d, getc_, NULL); doc_restyle(d, W);
          { void getf_(int idx, const char *url0, void *u) { char *ln, *tab, urlb[2048]; const char *url; (void)u; url_resolve(d->url, url0, urlb, sizeof urlb); url = urlb;
                for (ln = mapt; ln && *ln; ) { char *e = strchr(ln, '\n'); if (e) *e = 0; tab = strchr(ln, '\t');
                    if (tab) { *tab = 0; if (!strcmp(ln, url)) { char fp[700]; FILE *g; long m; unsigned char *b2; snprintf(fp, sizeof fp, "%s/%s", getenv("MER_PAGE"), tab + 1); g = fopen(fp, "rb");
                        if (g) { fseek(g, 0, SEEK_END); m = ftell(g); fseek(g, 0, SEEK_SET); b2 = (unsigned char *)malloc((size_t)m + 1); if (fread(b2, 1, (size_t)m, g) == (size_t)m) { int fid = mer_webfont_add(b2, (size_t)m); mer_face_loaded(idx, fid); fprintf(stderr, "FONT %.100s -> %d\n", url, fid); } free(b2); fclose(g); } *tab = '\t'; if (e) *e = '\n'; return; } *tab = '\t'; }
                    if (e) { *e = '\n'; ln = e + 1; } else break; }
                fprintf(stderr, "FONT miss %.120s\n", url); }
            mer_each_face(getf_, NULL); doc_restyle(d, W); } }
    }
    { void load(const char *src, MNode *nd, void *u) { char path[512]; FILE *g; long m; unsigned char *b; (void)u; if (src[0] == '<') { nd->img = img_decode((const unsigned char *)src, strlen(src)); return; } snprintf(path, sizeof path, "../test/%s", src); g = fopen(path, "rb"); if (!g) return; fseek(g, 0, SEEK_END); m = ftell(g); fseek(g, 0, SEEK_SET); b = malloc((size_t)m); if (fread(b, 1, (size_t)m, g) == (size_t)m) nd->img = img_decode(b, (size_t)m); fclose(g); free(b); }
      doc_each_image(d, load, NULL);
      {   void loadmask(const char *src, MNode *nd, void *u) { (void)u;   /* mask-image: a data: URL holding an SVG or a picture */
              if (!strncmp(src, "data:", 5)) { const char *cm = strchr(src, ','); if (cm && !strstr(src, ";base64")) { size_t n = strlen(cm + 1), i, k = 0; char *b = (char *)malloc(n + 1); for (i = 0; i < n; i++) { char ch = cm[1 + i]; if (ch == '%' && i + 2 < n) { char hx[3] = { cm[2 + i], cm[3 + i], 0 }; b[k++] = (char)strtol(hx, NULL, 16); i += 2; } else b[k++] = ch; } b[k] = 0; nd->maskimg = img_decode((const unsigned char *)b, k); free(b); } } }
          doc_each_maskimage(d, loadmask, NULL); }
      doc_relayout(d, W); }
    if (getenv("MER_JS"))
    {
        int i; snprintf(d->url, sizeof d->url, "%s", getenv("MER_JS")); js_async_fn = afn; js_init(d, xfer); js_run_page_scripts(d);
        js_async_fn = afn; for (i = 0; i < (getenv("MER_TICKS") ? atoi(getenv("MER_TICKS")) : 20); i++) { js_tick(d, 100); pump(); }
        if (d->dirty) doc_restyle(d, W);
        if (doc_refresh_svgs(d)) doc_relayout(d, W);
        if (d->console) fprintf(stderr, "--- console ---\n%s", d->console);
    }
    if (getenv("MER_POPUP")) { MNode *s = host_find(d->root, "select"); if (s) { d->popup = s; doc_relayout(d, 1000); if (getenv("MER_POPCLICK")) { int yy = d->popy + 2 * POP_ROWH + 3; MNode *chg = NULL; int in = doc_popup_click(d, d->popx + 10, yy, &chg); char *v = ctl_value(s); fprintf(stderr, "POPCLICK inside=%d changed=%d value=%s\n", in, chg != NULL, v); free(v); } } }
    if (getenv("MER_SEL")) { int x0, y0, x1, y1; char *tx; sscanf(getenv("MER_SEL"), "%d,%d,%d,%d", &x0, &y0, &x1, &y1); doc_sel_start(d, x0, y0); doc_sel_extend(d, x1, y1); tx = doc_sel_text(d); fprintf(stderr, "SEL [%s]\n", tx ? tx : "(none)"); free(tx); }
    if (getenv("MER_DBG")) { MNode *s = host_find(d->root, getenv("MER_DBG")); int dep = 0; for (; s; s = s->parent, dep++) { const char *cl = node_attr(s, "class"); fprintf(stderr, "ANC %d <%s class=%.30s> disp=%d pos=%d h=%.0f minh=%.0f fdir=%d alit=%d alself=%d grow=%.0f zi=%d op=%.2f\n", dep, s->tag ? s->tag : "?", cl ? cl : "", s->style ? s->style->display : -1, s->style ? s->style->pos : -1, s->style ? s->style->height : 0.f, s->style ? s->style->minh : 0.f, s->style ? s->style->fdir : 0, s->style ? s->style->alignit : 0, s->style ? s->style->alignself : 0, s->style ? s->style->grow : 0.f, s->style ? s->style->zi : 0, s->style ? s->style->opac : 1.0f); } }
    if (getenv("MER_OPS")) { int i; for (i = 0; i < d->nops; i++) { const Op *o = &d->ops[i]; fprintf(stderr, "OP %d z=%d q=%d k=%d x=%d y=%d w=%d h=%d col=%08x rad=%d node=%s cls=%.14s %.20s\n", i, o->z, o->opq, o->kind, o->x, o->y, o->w, o->h, o->color, o->rad, o->node ? o->node->tag : "-", o->node && o->node->type == 1 && node_attr(o->node, "class") ? node_attr(o->node, "class") : "", o->kind == OP_TEXT && o->s ? o->s : ""); } }
    if (getenv("MER_JS")) { char u[2048], m[8], b[4096]; if (js_take_nav(d, u, sizeof u, m, b, sizeof b)) fprintf(stderr, "NAV %s %s body=%s\n", m, u, b); else fprintf(stderr, "NAV none\n"); }
    if (getenv("MER_CLICK")) { int cx = 0, cy = 0; MNode *n, *c; sscanf(getenv("MER_CLICK"), "%d,%d", &cx, &cy); n = doc_node_at(d, cx, cy); c = doc_control_at(d, cx, cy); fprintf(stderr, "CLICK node=%s ctl=%s kind=%d\n", n && n->tag ? n->tag : (n ? "#text" : "none"), c ? c->tag : "none", c ? ctl_kind(c) : 0); }
    fprintf(stderr, "title='%s' ops=%d links=%d height=%d\n", d->title, d->nops, d->nlinks, d->height);
    px = (u32 *)malloc((size_t)W * H * 4); { const char *ms = getenv("MER_SCROLL"); int sy = ms ? atoi(ms) : 0; d->scrolly = sy; doc_paint(d, px, W, H, sy); }
    f = fopen(argv[2], "wb"); fprintf(f, "P6\n%d %d\n255\n", W, H);
    { long i; for (i = 0; i < (long)W * H; i++) { unsigned char c[3] = { (unsigned char)(px[i] >> 16), (unsigned char)(px[i] >> 8), (unsigned char)px[i] }; fwrite(c, 1, 3, f); } }
    fclose(f); return 0;
}
