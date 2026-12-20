/* Meridien Web Browser for SanpOS (AROS x86_64).
   Original engine (core/): HTML + CSS + flexbox/grid + images + JavaScript (QuickJS-ng, MIT) + HTTPS (mbedTLS).
   The window is a Zune (MUI) application: it follows your Zune colours (dark/light), shows the busy pointer while loading,
   and is a single executable that carries its own icon. */
#include <exec/types.h>
#include <exec/memory.h>
#include <exec/io.h>
#include <dos/dos.h>
#include <dos/dosextens.h>
#include <dos/dostags.h>
#include <devices/timer.h>
#include <devices/rawkeycodes.h>
#include <libraries/mui.h>
#include <clib/alib_protos.h>
#include <proto/exec.h>
#include <proto/dos.h>
#include <proto/intuition.h>
#include <proto/utility.h>
#include <proto/muimaster.h>
#include <devices/inputevent.h>
#include <proto/keymap.h>
#include <libraries/iffparse.h>
#include <proto/iffparse.h>
#include <devices/clipboard.h>
#include <ctype.h>
#include <stdio.h>
#include <proto/graphics.h>
#include <proto/cybergraphics.h>
#include <cybergraphx/cybergraphics.h>
#include <intuition/classes.h>
#include <sys/socket.h>
#include <netdb.h>
#include <netinet/in.h>
#define SocketBase MerSocketBase                          /* keep clear of every other user of the global name */
#include <proto/socket.h>
#include <stdio.h>
#include <stdarg.h>
#include <string.h>
#include <strings.h>
#include <stdlib.h>
#include <math.h>
#include <sys/time.h>
#include "mer.h"
#include "https.h"
#include "selficon.h"
#include "meridien_logo.h"
#include "meridien_icon.h"
#include "meridien_err.h"

#ifndef RECTFMT_BGRA32
#define RECTFMT_BGRA32 111UL
#endif
#define XGET(o, a) ({ IPTR _v = 0; GetAttr((a), (o), &_v); _v; })

/* a generous stack, set hard: the engine recurses (layout, JS) and TLS needs a lot */
long __stacksize = 262144;                                 /* the shell's start-up stack; the real work runs in AppMain's own stack */
#define APP_STACK  (8 * 1024 * 1024)
#define JOB_STACK  (6 * 1024 * 1024)

#define VERSION_STR "58"
#define MUIM_PV_Paint 0x80428A01                       /* paint the page now, straight into the window (no frame/background pass, no waiting for MUI) */
#define MAXTABS 12
#define MAXJOBS 24
#define MAXHIST 48
struct Library *MerSocketBase;
struct Library *KeymapBase;                                   /* keymap.library has no auto-open: typed keys are translated with MapRawKey */

static const Plat PLAT = { mer_text_width, mer_draw_text, mer_font_height };
static const Plat PLATP = { mer_text_width_em, mer_draw_text_em, mer_font_height_em };   /* page content: CSS px are em sizes */

/* ================================================================= state */
typedef struct Tab
{
    int used, gen, loading, job, scroll, target, jsOn, jsnext, slowticks; long long lastrestyle;
    Doc *doc;
    int rem, rhov, rtok, rbusy, rstate, rdocH, rscrollY, rvw, rvh; char rid[16], rurl[2048], rtitle[100], rerr[160]; Img *rimg, *rnew;      /* remote page (see 'remote pages') */
    char url[2048], title[100], status[200];
    char *hist[MAXHIST]; int nh, hp;
} Tab;
static Tab tabs[MAXTABS]; static int ntabs, cur;
static char g_closed[8][2048]; static int g_nclosed;                      /* the last closed tabs, newest first (Ctrl-Y reopens one) */

typedef struct Job
{
    volatile int used, posted, imgdirty, icondirty, finished, orphan, released, blank, blankrep;
    int tab, gen, vw, jsOn;
    char url[2048];
    char *body; size_t blen;
    Doc *doc;
} Job;
static Job jobs[MAXJOBS];
static volatile int g_spawn = -1;

static struct Task *g_main; static ULONG g_workSig, g_workMask;
static struct SignalSemaphore netSem, jarSem;
static void jar_lock(int lock) { if (lock) ObtainSemaphore(&jarSem); else ReleaseSemaphore(&jarSem); }
static Object *app, *win, *addr, *page, *tabbar, *status, *bBack, *bFwd, *bReload, *bHome, *bGo, *bNew, *bSet;
static Object *miJS, *miReopen, *miDup, *miNextTab, *miPrevTab, *miHist;
extern int net_mobile;
static Object *miZin, *miZout, *miZ100, *miFull, *addrRow;
static int g_full; static long long g_fsbanner; static char g_fsmsg[200];
static Object *findBar, *findStr, *fPrev, *fNext, *fClose, *miFind, *miBookAdd, *miBooks, *miSrc;
/* find in page */
#define FMAX 2000
static char g_find[200]; static int g_fn, g_fcur; static int g_fx[FMAX], g_fy[FMAX], g_fw[FMAX], g_fh[FMAX]; static const Doc *g_fdoc; static int g_fnops, g_fheight;
extern void (*Https_Trace)(const char *);
extern int Https_Gentle;                           /* https.c: small TCP receive window = far fewer packets per second */
static int g_fpx = 13;                         /* the Zune screen font height: the painted chrome text follows it */
static int g_dark, g_pw = 1000, g_ph = 600, g_jsDefault = 1, g_anim;
#define LVW (g_pw * 100 / mer_zoom)               /* the width the page is laid out at (CSS pixels); the painter scales it up by the zoom */
static char g_title[200];
static struct timeval g_last;

static void schedule(void);
static void rem_open(int ti, const char *url); static void rem_go(Tab *t, const char *url); static void rem_apply(void); static void rem_free(Tab *t); static void rem_push(int rtok, const char *op, const char *q); static void rem_cfg(void);
static int g_rauto; static volatile int g_remDirty;
static int pump_nav(Tab *t);
static void fs_apply(void);
/* diagnostic switches: in a Shell run  SetEnv MERIDIEN_OPTS "NOIMG NOJS"  before starting Meridien. Tokens: NOIMG NOJS NOCSS NOICON NOSMOOTH */
static char g_opts[96];
static int g_noimgM, g_noiconM, g_nosmoothM, g_noblitM;     /* switches on the Settings page */
static int opt(const char *tok)
{
    if (!strcmp(tok, "NOIMG") && g_noimgM) return 1; if (!strcmp(tok, "NOICON") && g_noiconM) return 1; if (!strcmp(tok, "NOSMOOTH") && g_nosmoothM) return 1;
    return g_opts[0] && strstr(g_opts, tok) != NULL;
}
/* trace log: every step that could hang is appended (open-append-close) to SYS:Meridien_trace.txt, so after a freeze the last line says where it stopped */
static struct SignalSemaphore trSem; static int g_trinit, g_trace = 1;
static void tr(const char *fmt, ...)
{
    char b[300]; va_list ap; BPTR f; int n; struct timeval tv; struct Task *tk = (struct Task *)FindTask(NULL); const char *nm = tk ? (const char *)tk->tc_Node.ln_Name : NULL;
    if (!g_trace) return;
    if (!g_trinit) { InitSemaphore(&trSem); g_trinit = 1; }
    gettimeofday(&tv, NULL);
    n = snprintf(b, sizeof b, "%ld.%03ld [%s] ", (long)(tv.tv_sec % 100000), (long)(tv.tv_usec / 1000), (nm ? nm : "?"));
    va_start(ap, fmt); vsnprintf(b + n, sizeof b - (size_t)n - 2, fmt, ap); va_end(ap); n = (int)strlen(b); b[n++] = '\n';
    ObtainSemaphore(&trSem);
    f = Open("SYS:Meridien_trace.txt", MODE_READWRITE);
    if (f) { BPTR lk; Seek(f, 0, OFFSET_END); Write(f, b, n); Close(f);
        lk = Lock("SYS:", SHARED_LOCK);                       /* commit the filesystem cache now, so the line survives a freeze */
        if (lk) { struct FileLock *fl = (struct FileLock *)BADDR(lk); if (fl && fl->fl_Task) DoPkt(fl->fl_Task, ACTION_FLUSH, 0, 0, 0, 0, 0); UnLock(lk); } }
    ReleaseSemaphore(&trSem);
}
static long long g_lastjslog; static void https_tr(const char *m) { tr("net %s", m); }
extern volatile int mer_pt_active, mer_pt_op, mer_pt_kind, mer_pt_x, mer_pt_y, mer_pt_w, mer_pt_h, mer_pt_iw, mer_pt_ih; extern volatile unsigned mer_pt_seq;
static volatile int g_wdquit, g_wdgone;
/* watchdog: a separate high-priority task. If the page painter makes no progress for ~2 s it writes WHERE it is stuck (op, kind, box, image size) to the trace */
static void WatchMain(void)
{
    unsigned last = 0; int same = 0, said = 0;
    while (!g_wdquit)
    {
        Delay(50);
        if (mer_pt_active && mer_pt_seq == last) { if (++same >= 2 && !said) { said = 1; tr("WATCHDOG: painter stuck at op %d kind %d box %d,%d %dx%d img %dx%d", mer_pt_op, mer_pt_kind, mer_pt_x, mer_pt_y, mer_pt_w, mer_pt_h, mer_pt_iw, mer_pt_ih); } }
        else { same = 0; said = 0; }
        last = mer_pt_seq;
    }
    g_wdgone = 1;
}
static int g_relayout, g_dolog; static long long g_lastdrawlog;
static ULONG mem_total_mb(void) { return (ULONG)(AvailMem(MEMF_TOTAL) / (1024UL * 1024UL)); }
static ULONG mem_free_mb(void) { return (ULONG)(AvailMem(MEMF_ANY) / (1024UL * 1024UL)); }
static const char *ram_ready(void) { static char b[160]; snprintf(b, sizeof b, "Ready   (free RAM %lu of %lu MB)%s%s", (unsigned long)mem_free_mb(), (unsigned long)mem_total_mb(), g_opts[0] ? "   safe: " : "", g_opts); return b; }
static int mem_ok_for(size_t bytes) { return (size_t)AvailMem(MEMF_ANY) > bytes + 56u * 1024 * 1024; }   /* image decoding keeps 56 MB in reserve: running out of RAM freezes AROS */
static int g_imgwait; static long long g_lastimg, g_imgcost = 100, g_restylecost = 50;
static Tab *T(void) { return &tabs[cur]; }
static long long ms_now(void) { struct timeval t; gettimeofday(&t, NULL); return (long long)t.tv_sec * 1000 + t.tv_usec / 1000; }

/* ================================================================= network (serialised: bsdsocket base is shared) */
static int xfer(int https, const char *host, int port, const char *req, size_t reqlen, char *out, size_t outmax, char *err, size_t errmax)
{
    int rc = -1;
    ObtainSemaphore(&netSem);
    if (https) rc = Https_Request(host, port, req, reqlen, out, outmax, err, errmax, 1);
    else
    {
        struct hostent *he; struct sockaddr_in sa; long s; struct timeval tv; size_t tot = 0; long n;
        MerSocketBase = OpenLibrary((CONST_STRPTR)"bsdsocket.library", 3);
        if (!MerSocketBase) { snprintf(err, errmax, "the network stack is not running"); goto done; }
        he = gethostbyname((char *)host);
        if (!he) { snprintf(err, errmax, "cannot find %s (no DNS / no network)", host); goto closelib; }
        s = socket(AF_INET, SOCK_STREAM, 0);
        if (s < 0) { snprintf(err, errmax, "socket failed"); goto closelib; }
        tv.tv_sec = 20; tv.tv_usec = 0;
        setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, (char *)&tv, sizeof tv); setsockopt(s, SOL_SOCKET, SO_SNDTIMEO, (char *)&tv, sizeof tv);
        memset(&sa, 0, sizeof sa); sa.sin_family = AF_INET; sa.sin_port = htons(port); memcpy(&sa.sin_addr, he->h_addr, he->h_length);
        if (connect(s, (struct sockaddr *)&sa, sizeof sa) < 0) { snprintf(err, errmax, "cannot connect to %s", host); CloseSocket(s); goto closelib; }
        if (send(s, (APTR)req, (long)reqlen, 0) < 0) { snprintf(err, errmax, "send failed"); CloseSocket(s); goto closelib; }
        while (tot < outmax && (n = recv(s, (APTR)(out + tot), (long)(outmax - tot), 0)) > 0) tot += (size_t)n;
        CloseSocket(s); rc = (int)tot;
closelib:
        CloseLibrary(MerSocketBase); MerSocketBase = NULL;
    }
done:
    ReleaseSemaphore(&netSem);
    return rc;
}

/* ================================================================= small helpers */
static int starts(const char *s, const char *p) { return strncasecmp(s, p, strlen(p)) == 0; }
static void esc_html(const char *s, char *o, size_t max)
{
    size_t n = 0; for (; *s && n + 8 < max; s++) { if (*s == '<') { memcpy(o + n, "&lt;", 4); n += 4; } else if (*s == '>') { memcpy(o + n, "&gt;", 4); n += 4; } else if (*s == '&') { memcpy(o + n, "&amp;", 5); n += 5; } else o[n++] = *s; } o[n] = 0;
}
static void urlenc(const char *s, char *o, size_t max)
{
    static const char hex[] = "0123456789ABCDEF"; size_t n = 0;
    for (; *s && n + 4 < max; s++) { unsigned char c = (unsigned char)*s; if (isalnum(c) || c == '-' || c == '_' || c == '.' || c == '~') o[n++] = (char)c; else if (c == ' ') o[n++] = '+'; else { o[n++] = '%'; o[n++] = hex[c >> 4]; o[n++] = hex[c & 15]; } }
    o[n] = 0;
}
static void normalize_input(const char *in, char *out, size_t max)
{
    char t[2048], enc[1500]; size_t l; const char *p = in;
    while (*p == ' ') p++; snprintf(t, sizeof t, "%s", p); l = strlen(t); while (l && (t[l - 1] == ' ' || t[l - 1] == '\n')) t[--l] = 0;
    if (!t[0]) { snprintf(out, max, "about:home"); return; }
    if (starts(t, "https://www.google.com/search?") || starts(t, "https://google.com/search?"))
    {   /* Google answers browsers that cannot run its script check with a block page: send the same query to DuckDuckGo's plain page */
        const char *q = strchr(t, '?') + 1; while (*q) { if (q[0] == 'q' && q[1] == '=' && (q == strchr(t, '?') + 1 || q[-1] == '&')) { char qv[1500]; size_t n = 0; q += 2; while (*q && *q != '&' && n < sizeof qv - 1) qv[n++] = *q++; qv[n] = 0; snprintf(out, max, "https://html.duckduckgo.com/html/?q=%s", qv); return; } q++; }
    }
    if (strstr(t, "://") || starts(t, "about:")) { snprintf(out, max, "%s", t); return; }
    if (!strchr(t, ' ') && (strchr(t, '.') || starts(t, "localhost")) && t[0] != '?') { snprintf(out, max, "https://%s", t); return; }
    urlenc(t, enc, sizeof enc); snprintf(out, max, "https://html.duckduckgo.com/html/?q=%s", enc);
}
static void set_text(Object *o, const char *s) { set(o, MUIA_Text_Contents, (IPTR)s); }
static void set_busy(void)
{
    int i, busy = 0; struct Window *w;
    for (i = 0; i < MAXJOBS; i++) if (jobs[i].used && !jobs[i].finished && !jobs[i].orphan) busy = 1;
    { extern int g_fjbusy(void); if (g_fjbusy()) busy = 1; }
    w = win ? (struct Window *)XGET(win, MUIA_Window_Window) : NULL;
    if (w) SetWindowPointer(w, WA_BusyPointer, busy ? TRUE : FALSE, TAG_DONE);
}
int g_fjbusy(void);
static void bars_flush(void);
static void chrome_paint(void);
static void zune_probe(void);
static int g_chromeNeed;
static void redraw_page(void) { if (page) DoMethod(page, MUIM_PV_Paint); bars_flush(); }
static void redraw_tabs(void) { chrome_paint(); }
static void update_title(void)
{
    Tab *t = T(); snprintf(g_title, sizeof g_title, "%s - Meridien Web Browser", t->title[0] ? t->title : (t->url[0] ? t->url : "New tab"));
    if (win) set(win, MUIA_Window_Title, (IPTR)g_title);
}
static void update_chrome(void)
{
    Tab *t = T();
    if (addr) set(addr, MUIA_String_Contents, (IPTR)(strcmp(t->url, "about:home") ? t->url : ""));
    if (status) set_text(status, t->status[0] ? t->status : (t->loading ? "Loading..." : ram_ready()));
    update_title(); redraw_tabs(); redraw_page();
}

/* ---- bookmarks: SYS:Meridien_bookmarks.txt, one "address<TAB>title" per line ---- */

/* ================================================================= themes (page colours + tab strip), saved in SYS:Meridien_theme.txt */
typedef struct { const char *name; u32 bg, fg, card, line, dim, acc, chrome, chromefg; } Theme;
#define NPRESET 8
static const Theme presets[NPRESET] = {
    { "Zune (automatic)", 0, 0, 0, 0, 0, 0, 0, 0 },
    { "Light",    0xf4f6fb, 0x1d2330, 0xffffff, 0xdfe4ee, 0x667085, 0x1a5fd0, 0xe3e8f2, 0x1d2330 },
    { "Dark",     0x1b1d22, 0xe8eaf0, 0x262a33, 0x363b47, 0x9aa3b5, 0x7fb2ff, 0x14161a, 0xe8eaf0 },
    { "Midnight", 0x0b1020, 0xdfe6ff, 0x141b33, 0x26305a, 0x8a96c4, 0x6c8cff, 0x070b17, 0xdfe6ff },
    { "Forest",   0x14211a, 0xe3f1e6, 0x1c2f24, 0x2f4a3a, 0x93b39f, 0x5fd38a, 0x0e1812, 0xe3f1e6 },
    { "Sunset",   0x2a1620, 0xffe9dc, 0x3a1f2c, 0x5a3043, 0xd0a49a, 0xff8a5c, 0x1d0f16, 0xffe9dc },
    { "Rose",     0xfff3f6, 0x3a1d28, 0xffffff, 0xf3d3dc, 0x9a6676, 0xd6336c, 0xfbdde6, 0x3a1d28 },
    { "Ocean",    0xeaf6fb, 0x0e2a38, 0xffffff, 0xcfe6f0, 0x58798a, 0x0a7aa8, 0xcfe8f3, 0x0e2a38 } };
static int g_theme = 0, g_tdark;
static Theme g_cust;                      /* theme -1 = custom colours */
static int g_custom;
#define THFILE "SYS:Meridien_theme.txt"
static Theme th_now(void)
{
    Theme t;
    if (g_custom) t = g_cust; else t = presets[g_theme];
    if (!t.bg && !g_custom)                /* automatic: follow the Zune dark/light setting */
    { t = presets[g_dark ? 2 : 1]; t.chrome = 0; }
    return t;
}
static u32 th_u(int i) { Theme t = th_now(); u32 *a = &t.bg; return a[i]; }
static const char *th_s(int i) { static char ring[24][8]; static int n; char *o = ring[n++ % 24]; snprintf(o, 8, "#%06x", (unsigned)(th_u(i) & 0xFFFFFF)); return o; }
static void th_update(void) { u32 c = th_u(0); g_tdark = (((c >> 16 & 255) * 30 + (c >> 8 & 255) * 59 + (c & 255) * 11) / 100) < 110; }
static void th_save(void)
{
    BPTR f = Open((CONST_STRPTR)THFILE, MODE_NEWFILE); char l[200]; Theme c = g_cust;
    if (!f) return;
    snprintf(l, sizeof l, "%d %d %06x %06x %06x %06x %06x %06x %06x %06x\n", g_custom, g_theme, c.bg, c.fg, c.card, c.line, c.dim, c.acc, c.chrome, c.chromefg);
    Write(f, l, (LONG)strlen(l)); Close(f);
}
static void th_load(void)
{
    BPTR f = Open((CONST_STRPTR)THFILE, MODE_OLDFILE); char l[200]; LONG n; unsigned v[8]; int cu, th;
    if (f) { n = Read(f, l, sizeof l - 1); Close(f); if (n > 0) { l[n] = 0;
        if (sscanf(l, "%d %d %x %x %x %x %x %x %x %x", &cu, &th, &v[0], &v[1], &v[2], &v[3], &v[4], &v[5], &v[6], &v[7]) == 10)
        { g_custom = cu != 0; g_theme = (th >= 0 && th < NPRESET) ? th : 0; g_cust.bg = v[0]; g_cust.fg = v[1]; g_cust.card = v[2]; g_cust.line = v[3]; g_cust.dim = v[4]; g_cust.acc = v[5]; g_cust.chrome = v[6]; g_cust.chromefg = v[7]; } } }
    th_update();
}
static int hexv(const char *s, u32 *out)       /* "#rrggbb", "rrggbb", "#rgb" (also %23 from a form) */
{
    u32 v = 0; int n = 0;
    if (!strncmp(s, "%23", 3)) s += 3; else if (*s == '#') s++;
    while (isxdigit((unsigned char)*s) && n < 6) { v = v * 16 + (unsigned)(isdigit((unsigned char)*s) ? *s - '0' : (tolower(*s) - 'a' + 10)); s++; n++; }
    if (n == 3) v = ((v >> 8 & 15) * 0x11) << 16 | ((v >> 4 & 15) * 0x11) << 8 | (v & 15) * 0x11; else if (n != 6) return 0;
    *out = v; return 1;
}
static u32 th_mix(u32 a, u32 b, int pct) { int k; u32 o = 0; for (k = 0; k < 3; k++) { int x = (a >> (k * 8)) & 255, y = (b >> (k * 8)) & 255; o |= (u32)((x * (100 - pct) + y * pct) / 100) << (k * 8); } return o; }
/* SanpOS glass: translucent cards (rgba of a theme colour) over a soft two-colour wash of the page background */
static const char *th_a(int i, int pct)
{
    static char ring[12][40]; static int n; char *o = ring[n++ % 12]; u32 c = th_u(i);
    snprintf(o, 40, "rgba(%u,%u,%u,%d.%02d)", (unsigned)((c >> 16) & 255), (unsigned)((c >> 8) & 255), (unsigned)(c & 255), pct / 100, pct % 100);
    return o;
}
static const char *th_g(void)
{
    static char ring[4][120]; static int n; char *o = ring[n++ % 4];
    snprintf(o, 120, "linear-gradient(155deg,#%06x 0%%,#%06x 100%%)", (unsigned)(th_u(0) & 0xFFFFFF), (unsigned)(th_mix(th_u(0), th_u(5), 14) & 0xFFFFFF));
    return o;
}
static void redraw_tabs(void);
static void chrome_sync(void);
/* about:theme?p=N  or  about:theme?bg=..&fg=..&acc=..&chrome=..  */
static void th_apply_query(const char *u)
{
    const char *q = strchr(u, '?'); char k[16], v[40];
    if (!q) return;
    for (q++; *q; )
    {
        size_t i = 0, j = 0;
        while (*q && *q != '=' && *q != '&' && i < sizeof k - 1) k[i++] = *q++; k[i] = 0;
        if (*q == '=') q++;
        while (*q && *q != '&' && j < sizeof v - 1) v[j++] = *q++; v[j] = 0;
        if (*q == '&') q++;
        if (!strcmp(k, "p")) { int p = atoi(v); if (p >= 0 && p < NPRESET) { g_theme = p; g_custom = 0; } }
        else
        {
            u32 c;
            if (!g_custom) { g_cust = th_now(); if (!g_cust.chrome) g_cust.chrome = th_mix(g_cust.bg, g_tdark ? 0 : 0x808080, 25); g_cust.chromefg = g_cust.fg; g_custom = 1; }
            if (hexv(v, &c))
            {
                if (!strcmp(k, "bg")) { g_cust.bg = c; g_cust.card = th_mix(c, g_cust.fg, 7); g_cust.line = th_mix(c, g_cust.fg, 16); g_cust.chrome = th_mix(c, 0x000000, 15); }
                else if (!strcmp(k, "fg")) { g_cust.fg = c; g_cust.chromefg = c; g_cust.dim = th_mix(g_cust.bg, c, 62); }
                else if (!strcmp(k, "acc")) g_cust.acc = c;
                else if (!strcmp(k, "chrome")) g_cust.chrome = c;
                else if (!strcmp(k, "chromefg")) g_cust.chromefg = c;
            }
        }
    }
    th_update(); th_save(); redraw_tabs(); chrome_sync();
}
static int th_has_chrome(void) { return th_now().chrome != 0; }
static LONG g_tpen = -1; static struct ColorMap *g_tcm;
static void th_pen_free(void) { if (g_tpen >= 0 && g_tcm) ReleasePen(g_tcm, (ULONG)g_tpen); g_tpen = -1; }
static UWORD th_textpen(struct Screen *scr, UWORD dflt)
{
    Theme t = th_now(); static u32 have;
    if (!t.chrome || !scr) { th_pen_free(); return dflt; }
    if (g_tpen < 0 || have != t.chromefg)
    {
        th_pen_free(); g_tcm = scr->ViewPort.ColorMap; have = t.chromefg;
        g_tpen = ObtainBestPen(g_tcm, ((t.chromefg >> 16) & 255) * 0x01010101UL, ((t.chromefg >> 8) & 255) * 0x01010101UL, (t.chromefg & 255) * 0x01010101UL, OBP_Precision, PRECISION_GUI, TAG_DONE);
    }
    return g_tpen >= 0 ? (UWORD)g_tpen : dflt;
}
static void th_fill(struct RastPort *rp, int x0, int y0, int x1, int y1, u32 c) { if (x1 >= x0 && y1 >= y0) FillPixelArray(rp, x0, y0, x1 - x0 + 1, y1 - y0 + 1, 0xFF000000u | c); }
/* the swatch row + custom colour form on the start page */
static size_t th_html(char *o, size_t max)
{
    size_t l = 0; int i; Theme c = th_now();
    l += (size_t)snprintf(o + l, max - l, "<div class=theme><h2>Theme</h2><div class=sws>");
    for (i = 0; i < NPRESET; i++)
    {
        Theme p = presets[i]; u32 sb = p.bg, sf = p.fg; int on = !g_custom && g_theme == i;
        if (!sb) { sb = g_dark ? 0x1b1d22 : 0xf4f6fb; sf = g_dark ? 0xe8eaf0 : 0x1d2330; }
        l += (size_t)snprintf(o + l, max - l, "<a class=sw href=\"about:theme?p=%d\" style=\"background:#%06x;color:#%06x;border:%s #%06x\">%s%s</a>", i, (unsigned)sb, (unsigned)sf, on ? "3px solid" : "1px solid", (unsigned)(on ? (p.acc ? p.acc : c.acc) : th_u(3)), p.name, on ? " &#10003;" : "");
    }
    l += (size_t)snprintf(o + l, max - l, "</div><form action=\"about:theme\" method=get class=cf>"
        "<label>Page background <input name=bg size=8 value=\"#%06x\"></label> <label>Text <input name=fg size=8 value=\"#%06x\"></label> "
        "<label>Accent <input name=acc size=8 value=\"#%06x\"></label> <label>Tab strip <input name=chrome size=8 value=\"#%06x\"></label> "
        "<input type=submit value=\"Apply my colours\"></form></div>", (unsigned)c.bg, (unsigned)c.fg, (unsigned)c.acc, (unsigned)(c.chrome ? c.chrome : th_mix(c.bg, 0x000000, 15)));
    return l;
}

#define BOOKFILE "SYS:Meridien_bookmarks.txt"
#define HISTFILE "SYS:Meridien_history.txt"
#define SESFILE "SYS:Meridien_session.txt"
static int g_histOn = 1, g_restore = 0; static char g_startUrl[2048];
static int g_tint = 1, g_round = 1;                 /* glass chrome: tint 0 off, 1 soft, 2 strong; corners 0 square, 1 slight, 2 round */
static const int RT[3] = { 2, 5, 8 }, RB[3] = { 3, 6, 10 };
static char *book_read(size_t *n)
{
    BPTR f = Open((CONST_STRPTR)BOOKFILE, MODE_OLDFILE); LONG sz; char *b; *n = 0; if (!f) return NULL;
    Seek(f, 0, OFFSET_END); sz = Seek(f, 0, OFFSET_BEGINNING); if (sz <= 0 || sz > 400000) { Close(f); return NULL; }
    b = (char *)malloc((size_t)sz + 1); if (!b) { Close(f); return NULL; }
    sz = Read(f, b, sz); Close(f); if (sz < 0) sz = 0; b[sz] = 0; *n = (size_t)sz; return b;
}
static void bookmark_add(void);
static char *bookmarks_html(size_t *len)
{
    size_t bn; char *bk = book_read(&bn); size_t cap = 600000; char *o = (char *)malloc(cap); size_t l = 0; char *p;
    const char *bg = th_s(0), *fg = th_s(1), *dim = th_s(4), *acc = th_s(5);
    if (!o) { free(bk); return NULL; }
    l += (size_t)snprintf(o + l, 2048, "<html><head><title>Bookmarks</title></head><body style=\"margin:0;background:%s;color:%s;font-family:'Open Sans',sans-serif\"><div style=\"max-width:760px;margin:0 auto;padding:32px 24px\"><h1 style=\"font-weight:bold\">Bookmarks</h1>", th_g(), fg);
    if (!bk || !*bk) l += (size_t)snprintf(o + l, 400, "<p style=\"color:%s\">No bookmarks yet. Open a page and choose Page - Add bookmark.</p>", dim);
    for (p = bk; p && *p; )
    {
        char *e = strchr(p, '\n'), *tab; char u[2100], t[600];
        if (cap - l < 4200) break;                                                  /* the page is full: stop rather than overflow */
        if (e) *e = 0; tab = strchr(p, '\t');
        if (tab) { *tab = 0; snprintf(t, sizeof t, "%s", tab + 1); } else t[0] = 0;
        if (*p && strlen(p) < 2000)
        {
            esc_html(p, u, sizeof u); { char tt[1300]; esc_html(t[0] ? t : p, tt, sizeof tt);
              l += (size_t)snprintf(o + l, 4000, "<p style=\"margin:10px 0\"><a href=\"%s\" style=\"color:%s;font-size:17px\">%s</a><br><small style=\"color:%s\">%s</small></p>", u, acc, tt, dim, u); }
        }
        p = e ? e + 1 : NULL;
    }
    l += (size_t)snprintf(o + l, 64, "</div></body></html>"); free(bk); *len = l; return o;
}
static char *source_html(const Doc *d, size_t *len)
{
    size_t n = d->srclen > 1500000 ? 1500000 : d->srclen, i, k = 0; char *o = (char *)malloc(n * 5 + 1024);
    const char *bg = th_s(0), *fg = th_s(1);
    if (!o) return NULL;
    k += (size_t)snprintf(o + k, 600, "<html><head><title>Source</title></head><body style=\"margin:0;background:%s;color:%s;font-family:'Open Sans',sans-serif\"><div style=\"padding:16px 22px\"><pre style=\"white-space:pre-wrap;font-size:13px\">", bg, fg);
    for (i = 0; i < n; i++)
    {
        char c = d->src[i];
        if (c == '<') { memcpy(o + k, "&lt;", 4); k += 4; } else if (c == '>') { memcpy(o + k, "&gt;", 4); k += 4; } else if (c == '&') { memcpy(o + k, "&amp;", 5); k += 5; }
        else if (c == 0) continue; else o[k++] = c;
    }
    k += (size_t)snprintf(o + k, 64, "</pre></div></body></html>"); *len = k; return o;
}

/* a page that came up empty: show why (the script errors and the start of the source) instead of white nothing */
static char *blank_html(const Doc *d, size_t *len)
{
    size_t cn = d->console ? strlen(d->console) : 0, sn = d->src ? (d->srclen > 3000 ? 3000 : d->srclen) : 0, cap = (cn + sn) * 6 + 4096, k = 0, i; char *o = (char *)malloc(cap);
    const char *bg = th_s(0), *fg = th_s(1), *dim = th_s(4);
    if (!o) return NULL;
    k += (size_t)snprintf(o + k, 1500, "<html><head><title>Nothing to show</title></head><body style=\"margin:0;background:%s;color:%s;font-family:'Open Sans',sans-serif\"><div style=\"padding:24px 30px\"><h2>This page shows nothing</h2><p style=\"color:%s\">Meridien loaded %.300s but it draws no text or pictures. Its scripts probably need browser features Meridien does not have yet. What the page reported:</p><h3>Script messages</h3><pre style=\"white-space:pre-wrap;font-size:13px\">", bg, fg, dim, d->url);
    if (!cn) k += (size_t)snprintf(o + k, 80, "(none - the scripts did not print anything)"); else { size_t m = cn > 6000 ? 6000 : cn; for (i = 0; i < m; i++) { char c = d->console[i]; if (c == '<') { memcpy(o + k, "&lt;", 4); k += 4; } else if (c == '>') { memcpy(o + k, "&gt;", 4); k += 4; } else if (c == '&') { memcpy(o + k, "&amp;", 5); k += 5; } else o[k++] = c; } }
    k += (size_t)snprintf(o + k, 120, "</pre><h3>Start of the page source</h3><pre style=\"white-space:pre-wrap;font-size:12px\">");
    for (i = 0; i < sn; i++) { char c = d->src[i]; if (c == '<') { memcpy(o + k, "&lt;", 4); k += 4; } else if (c == '>') { memcpy(o + k, "&gt;", 4); k += 4; } else if (c == '&') { memcpy(o + k, "&amp;", 5); k += 5; } else if (c) o[k++] = c; }
    k += (size_t)snprintf(o + k, 64, "</pre></div></body></html>"); *len = k; return o;
}

/* ================================================================= settings: SYS:Meridien_settings.txt, shown as the page about:settings */
static void zoom_to(int z);
#define SETFILE "SYS:Meridien_settings.txt"

/* ---- browsing history: one line per visited page ("days minutes<TAB>address<TAB>title"), newest at the end of the file ---- */
static char *file_read(const char *name, size_t *n, long maxsz)
{
    BPTR f = Open((CONST_STRPTR)name, MODE_OLDFILE); LONG sz; char *b; *n = 0; if (!f) return NULL;
    Seek(f, 0, OFFSET_END); sz = Seek(f, 0, OFFSET_BEGINNING); if (sz <= 0 || sz > maxsz) { Close(f); return NULL; }
    b = (char *)malloc((size_t)sz + 1); if (!b) { Close(f); return NULL; }
    sz = Read(f, b, sz); Close(f); if (sz < 0) sz = 0; b[sz] = 0; *n = (size_t)sz; return b;
}
static void hist_record(const char *url, const char *title)
{
    BPTR f; char line[2400], tt[160]; char *q; struct DateStamp ds; size_t ul;
    if (!g_histOn || !url || strncmp(url, "http", 4)) return;
    ul = strlen(url); if (ul > 1900) return;
    snprintf(tt, sizeof tt, "%s", title ? title : ""); for (q = tt; *q; q++) if (*q == '\t' || *q == '\n' || *q == '\r') *q = ' ';
    DateStamp(&ds); snprintf(line, sizeof line, "%ld %ld\t%s\t%s\n", (long)ds.ds_Days, (long)ds.ds_Minute, url, tt);
    f = Open((CONST_STRPTR)HISTFILE, MODE_READWRITE); if (!f) return;
    Seek(f, 0, OFFSET_END); Write(f, line, (LONG)strlen(line)); Close(f);
}
static void hist_trim(void)               /* at start: a history file over 400 KB keeps only its newest half */
{
    size_t n; char *b = file_read(HISTFILE, &n, 3000000); char *p; BPTR f;
    if (!b) return;
    if (n > 400000) { p = strchr(b + n - 200000, '\n'); if (p && p[1] && (f = Open((CONST_STRPTR)HISTFILE, MODE_NEWFILE))) { Write(f, p + 1, (LONG)strlen(p + 1)); Close(f); } }
    free(b);
}
static void civil_from_days(long z, int *y, int *m, int *d)           /* z = days since 1970-01-01 */
{
    long era, doe, yoe, doy, mp; z += 719468; era = (z >= 0 ? z : z - 146096) / 146097; doe = z - era * 146097; yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
    *y = (int)(yoe + era * 400); doy = doe - (365 * yoe + yoe / 4 - yoe / 100); mp = (5 * doy + 2) / 153; *d = (int)(doy - (153 * mp + 2) / 5 + 1); *m = (int)(mp < 10 ? mp + 3 : mp - 9); if (*m <= 2) (*y)++;
}
static char *history_html(size_t *len)
{
    size_t n; char *hk = file_read(HISTFILE, &n, 3000000); size_t cap = 300000; char *o = (char *)malloc(cap); size_t l = 0; char **ln = NULL; int nl = 0, i; long lastday = -1; struct DateStamp ds; char *p;
    const char *bg = th_s(0), *fg = th_s(1), *dim = th_s(4), *acc = th_s(5), *line = th_s(3);
    static const char *MON[] = { "Jan", "Feb", "Mar", "Apr", "May", "Jun", "Jul", "Aug", "Sep", "Oct", "Nov", "Dec" };
    if (!o) { free(hk); return NULL; }
    DateStamp(&ds);
    l += (size_t)snprintf(o + l, 2400, "<html><head><title>History</title></head><body style=\"margin:0;background:%s;color:%s;font-family:'Open Sans',sans-serif\"><div style=\"max-width:780px;margin:0 auto;padding:32px 24px\"><h1 style=\"margin:0 0 6px;font-weight:bold\">History</h1>"
        "<p style=\"margin:0 0 18px;color:%s\"><a href=\"about:do?clearhist=1\" style=\"color:%s\">Clear all history</a> &nbsp; <a href=\"about:settings\" style=\"color:%s\">Settings</a></p>", th_g(), fg, dim, acc, acc);
    if (hk && *hk)
    {
        ln = (char **)malloc(sizeof(char *) * 400);
        if (ln) { for (p = hk + n; p > hk && nl < 400; ) { char *e = p; p--; while (p > hk && p[-1] != '\n') p--; if (p < e) { if (e[-1] == '\n') e[-1] = 0; if (*p) ln[nl++] = p; } } }   /* newest first, up to 400 */
    }
    if (!nl) l += (size_t)snprintf(o + l, 400, "<p style=\"color:%s\">Nothing yet. Pages you open appear here.</p>", dim);
    for (i = 0; i < nl; i++)
    {
        long days = 0, mins = 0; char *tab1, *tab2, *url, *title; char u[2000], t[400], hd[40]; int y, m, d;
        if (cap - l < 4600) break;
        days = strtol(ln[i], &tab1, 10); mins = strtol(tab1, &tab1, 10); if (*tab1 != '\t') continue;
        url = tab1 + 1; tab2 = strchr(url, '\t'); if (tab2) { *tab2 = 0; title = tab2 + 1; } else title = (char *)"";
        if (days != lastday)
        {
            lastday = days;
            if (days == (long)ds.ds_Days) snprintf(hd, sizeof hd, "Today"); else if (days == (long)ds.ds_Days - 1) snprintf(hd, sizeof hd, "Yesterday");
            else { civil_from_days(days + 2922, &y, &m, &d); snprintf(hd, sizeof hd, "%d %s %d", d, MON[m - 1], y); }
            l += (size_t)snprintf(o + l, 300, "<h3 style=\"margin:22px 0 8px;padding-bottom:6px;border-bottom:1px solid %s\">%s</h3>", line, hd);
        }
        esc_html(url, u, sizeof u); esc_html(title[0] ? title : url, t, sizeof t);
        l += (size_t)snprintf(o + l, 4400, "<p style=\"margin:7px 0\"><span style=\"color:%s;font-size:13px\">%02ld:%02ld</span> &nbsp; <a href=\"%s\" style=\"color:%s;font-size:16px\">%s</a></p>", dim, mins / 60, mins % 60, u, acc, t);
    }
    l += (size_t)snprintf(o + l, 64, "</div></body></html>"); free(ln); free(hk); *len = l; return o;
}
static void session_save(void)
{
    BPTR f; char line[2100]; int i;
    if (!g_restore) return;
    f = Open((CONST_STRPTR)SESFILE, MODE_NEWFILE); if (!f) return;
    snprintf(line, sizeof line, "cur %d\n", cur); Write(f, line, (LONG)strlen(line));
    for (i = 0; i < ntabs; i++) { const char *u = tabs[i].url; if (u[0] && strncmp(u, "about:", 6) && strncmp(u, "view-source:", 12) && strlen(u) < 2000) { snprintf(line, sizeof line, "%s\n", u); Write(f, line, (LONG)strlen(line)); } }
    Close(f);
}
static void set_save(void)
{
    BPTR f = Open((CONST_STRPTR)SETFILE, MODE_NEWFILE); char l[320];
    if (!f) return;
    snprintf(l, sizeof l, "js %d\nimg %d\nicon %d\nsmooth %d\ngentle %d\nblit %d\nmobile %d\nzoom %d\nhist %d\nrestore %d\ntint %d\nround %d\n", g_jsDefault, !g_noimgM, !g_noiconM, !g_nosmoothM, Https_Gentle ? 1 : 0, !g_noblitM, net_mobile, mer_zoom, g_histOn, g_restore, g_tint, g_round);
    Write(f, l, (LONG)strlen(l)); Close(f);
}
static void set_load(void)
{
    BPTR f = Open((CONST_STRPTR)SETFILE, MODE_OLDFILE); char l[400], *p; LONG n;
    if (!f) return;
    n = Read(f, l, sizeof l - 1); Close(f); if (n <= 0) return; l[n] = 0;
    for (p = l; p && *p; )
    {
        char k[16]; int v; char *e = strchr(p, '\n'); if (e) *e = 0;
        if (sscanf(p, "%15s %d", k, &v) == 2)
        {
            if (!strcmp(k, "js")) g_jsDefault = v != 0; else if (!strcmp(k, "img")) g_noimgM = !v; else if (!strcmp(k, "icon")) g_noiconM = !v;
            else if (!strcmp(k, "smooth")) g_nosmoothM = !v; else if (!strcmp(k, "gentle")) Https_Gentle = v != 0; else if (!strcmp(k, "blit")) g_noblitM = !v;
            else if (!strcmp(k, "mobile")) net_mobile = v != 0; else if (!strcmp(k, "zoom") && v >= 30 && v <= 400) mer_zoom = v;
            else if (!strcmp(k, "hist")) g_histOn = v != 0; else if (!strcmp(k, "restore")) g_restore = v != 0;
            else if (!strcmp(k, "tint") && v >= 0 && v <= 2) g_tint = v; else if (!strcmp(k, "round") && v >= 0 && v <= 2) g_round = v;
        }
        p = e ? e + 1 : NULL;
    }
}
/* about:do?key=value: one settings change, then the settings page is shown again */
static void settings_do(const char *u)
{
    const char *q = strchr(u, '?'); char k[16], v[16];
    if (!q) return;
    for (q++; *q; )
    {
        size_t i = 0, j = 0; int n;
        while (*q && *q != '=' && *q != '&' && i < sizeof k - 1) k[i++] = *q++; k[i] = 0;
        if (*q == '=') q++;
        while (*q && *q != '&' && j < sizeof v - 1) v[j++] = *q++; v[j] = 0;
        if (*q == '&') q++;
        n = atoi(v);
        if (!strcmp(k, "js")) { g_jsDefault = n != 0; if (miJS) set(miJS, MUIA_Menuitem_Checked, g_jsDefault ? TRUE : FALSE); }
        else if (!strcmp(k, "img")) g_noimgM = !n; else if (!strcmp(k, "icon")) g_noiconM = !n; else if (!strcmp(k, "smooth")) g_nosmoothM = !n;
        else if (!strcmp(k, "gentle")) Https_Gentle = n != 0; else if (!strcmp(k, "blit")) g_noblitM = !n;
        else if (!strcmp(k, "mobile")) net_mobile = n != 0;
        else if (!strcmp(k, "hist")) g_histOn = n != 0; else if (!strcmp(k, "restore")) { g_restore = n != 0; if (g_restore) session_save(); }
        else if (!strcmp(k, "clearhist")) DeleteFile((CONST_STRPTR)HISTFILE);
        else if (!strcmp(k, "tint") && n >= 0 && n <= 2) { g_tint = n; chrome_sync(); }
        else if (!strcmp(k, "round") && n >= 0 && n <= 2) { g_round = n; chrome_sync(); }
        else if (!strcmp(k, "zoom")) { if (!strcmp(v, "in")) zoom_to(mer_zoom + (mer_zoom >= 200 ? 50 : 10)); else if (!strcmp(v, "out")) zoom_to(mer_zoom - (mer_zoom > 200 ? 50 : 10)); else if (n >= 30 && n <= 400) zoom_to(n); }
    }
    set_save();
}
static size_t set_row3(char *o, size_t max, const char *label, const char *hint, const char *key, int val, const char *n0, const char *n1, const char *n2)
{
    const char *nm[3]; int i; size_t l; nm[0] = n0; nm[1] = n1; nm[2] = n2;
    l = (size_t)snprintf(o, max, "<div class=row><div class=lab>%s<small>%s</small></div><div class=pills>", label, hint);
    for (i = 0; i < 3; i++) l += (size_t)snprintf(o + l, max - l, "<a class=\"pill%s\" href=\"about:do?%s=%d\">%s</a>", val == i ? " sel" : "", key, i, nm[i]);
    l += (size_t)snprintf(o + l, max - l, "</div></div>"); return l;
}
static void rad_fix(char *s, size_t n)             /* @rc@ card, @rp@ pill, @rs@ search bar, @rb@ button, @rt@ tile: corner radius from the Corners setting, same length so it patches in place */
{
    static const char *const tok[5] = { "@rc@", "@rp@", "@rs@", "@rb@", "@rt@" };
    static const int px[3][5] = { { 2, 2, 3, 2, 2 }, { 6, 5, 8, 6, 6 }, { 12, 9, 16, 10, 12 } };
    size_t i; int k;
    for (i = 0; i + 4 <= n; i++) if (s[i] == '@' && s[i + 1] == 'r' && s[i + 3] == '@')
        for (k = 0; k < 5; k++) if (!memcmp(s + i, tok[k], 4)) { char u[8], t[12]; snprintf(u, sizeof u, "%dpx", px[g_round][k]); snprintf(t, sizeof t, "%-4s", u); memcpy(s + i, t, 4); }
}
static size_t set_row(char *o, size_t max, const char *label, const char *hint, const char *key, int on)
{
    return (size_t)snprintf(o, max, "<div class=row><div class=lab>%s<small>%s</small></div><div class=pills><a class=\"pill%s\" href=\"about:do?%s=1\">On</a><a class=\"pill%s\" href=\"about:do?%s=0\">Off</a></div></div>",
        label, hint, on ? " sel" : "", key, on ? "" : " sel", key);
}
static char *settings_html(size_t *len)
{
    size_t cap = 30000, l = 0; char *o = (char *)malloc(cap); int i; Theme c = th_now();
    static const int zs[] = { 50, 75, 100, 125, 150, 200 };
    if (!o) return NULL;
    l += (size_t)snprintf(o + l, cap - l, "<html><head><title>Settings</title><style>"
        "body{margin:0;background:%s;color:%s;font-family:'Open Sans',sans-serif}.wrap{max-width:780px;margin:0 auto;padding:40px 24px}"
        "h1{font-size:34px;font-weight:bold;margin:0 0 4px}.sub{color:%s;margin:0 0 26px}"
        ".card{background:%s;border:1px solid %s;border-radius:@rc@;box-shadow:0 12px 32px rgba(0,0,0,0.16);padding:20px 22px;margin-bottom:20px}.card h2{font-size:18px;margin:0 0 12px}"
        ".row{display:flex;justify-content:space-between;align-items:center;padding:9px 0;border-top:1px solid %s}.row:first-of-type{border-top:0}"
        ".lab{font-size:15px}.lab small{display:block;color:%s;font-size:12px;margin-top:2px}"
        ".pills{display:flex;gap:6px}.pill{display:block;padding:7px 16px;border-radius:@rp@;border:1px solid %s;color:%s;text-decoration:none;font-size:14px}.pill.sel{background:%s;color:%s;border-color:%s}"
        ".sws{display:flex;flex-wrap:wrap;gap:10px}.sw{display:block;padding:10px 16px;text-decoration:none;font-size:14px;border-radius:8px}.cf{margin-top:14px;font-size:13px;color:%s}.cf input{margin:0 6px 0 4px}"
        ".back{display:inline-block;margin-top:6px;color:%s;font-size:14px}.foot{text-align:center;color:%s;font-size:13px;margin-top:22px}"
        "</style></head><body><div class=wrap><h1>Settings</h1><p class=sub>Meridien Web Browser. Changes are saved at once.</p>",
        th_g(), th_s(1), th_s(4), th_a(2, 58), th_a(1, 22), th_s(3), th_s(4), th_s(3), th_s(1), th_s(5), th_s(0), th_s(5), th_s(4), th_s(5), th_s(4));
    l += (size_t)snprintf(o + l, cap - l, "<div class=card>"); l += th_html(o + l, cap - l); l += (size_t)snprintf(o + l, cap - l, "<p style=\"margin:12px 0 0;font-size:12px;color:%s\">The theme also colours the tab strip and the toolbar buttons.</p></div>", th_s(4));
    l += (size_t)snprintf(o + l, cap - l, "<div class=card><h2>Page zoom</h2><div class=row><div class=lab>Zoom now: %d%%<small>Ctrl + mouse wheel works too</small></div><div class=pills><a class=pill href=\"about:do?zoom=out\">-</a><a class=pill href=\"about:do?zoom=in\">+</a><a class=pill href=\"about:do?zoom=100\">Reset</a></div></div><div class=row><div class=lab>Quick sizes</div><div class=pills>", mer_zoom);
    for (i = 0; i < 6; i++) l += (size_t)snprintf(o + l, cap - l, "<a class=\"pill%s\" href=\"about:do?zoom=%d\">%d%%</a>", mer_zoom == zs[i] ? " sel" : "", zs[i], zs[i]);
    l += (size_t)snprintf(o + l, cap - l, "</div></div></div>");
    l += (size_t)snprintf(o + l, cap - l, "<div class=card><h2>Site version</h2><div class=row><div class=lab>Ask websites for<small>Mobile asks for the phone version of a page. Applies to the next page you open.</small></div><div class=pills><a class=\"pill%s\" href=\"about:do?mobile=0\">Desktop site</a><a class=\"pill%s\" href=\"about:do?mobile=1\">Mobile site</a></div></div></div>", net_mobile ? "" : " sel", net_mobile ? " sel" : "");
    l += (size_t)snprintf(o + l, cap - l, "<div class=card><h2>Browsing</h2>");
    l += set_row(o + l, cap - l, "JavaScript", "Ctrl-J also switches it. Applies to the next page you open.", "js", g_jsDefault);
    l += set_row(o + l, cap - l, "Load pictures", "Off makes pages lighter", "img", !g_noimgM);
    l += set_row(o + l, cap - l, "Tab icons", "The little site icon on each tab", "icon", !g_noiconM);
    l += set_row(o + l, cap - l, "Smooth scrolling", "", "smooth", !g_nosmoothM);
    l += set_row(o + l, cap - l, "Remember history", "Pages you open are listed in History (Ctrl-H)", "hist", g_histOn);
    l += set_row(o + l, cap - l, "Restore tabs on start", "Open the tabs you had when you last quit", "restore", g_restore);
    l += set_row3(o + l, cap - l, "Glass tint", "How much the bars take the colour of the page behind them", "tint", g_tint, "Off", "Soft", "Strong");
    l += set_row3(o + l, cap - l, "Corners", "Squarer or rounder tabs, buttons and cards", "round", g_round, "Square", "Slight", "Round");
    l += (size_t)snprintf(o + l, cap - l, "<div class=row><div class=lab>History<small>Look at it, or wipe it</small></div><div class=pills><a class=pill href=\"about:history\">Show</a><a class=pill href=\"about:do?clearhist=1\">Clear</a></div></div>");
    l += (size_t)snprintf(o + l, cap - l, "</div><div class=card><h2>Advanced</h2>");
    l += set_row(o + l, cap - l, "Gentle network", "Slower but kinder to the network card", "gentle", Https_Gentle ? 1 : 0);
    l += set_row(o + l, cap - l, "Draw the page", "Off is a screen test: nothing is painted", "blit", !g_noblitM);
    l += (size_t)snprintf(o + l, cap - l, "</div><a class=back href=\"about:home\">Back to the start page</a></div></body></html>");
    (void)c; rad_fix(o, l); *len = l; return o;
}
/* ================================================================= local (about:) pages */
static char *about_html(const char *url, size_t *len, const char *consoleText)
{
    char *b = (char *)malloc(32768); size_t l = 0;
    const char *bg = th_s(0), *fg = th_s(1), *card = th_s(2), *line = th_s(3), *dim = th_s(4), *acc = th_s(5);
    if (!b) return NULL;
    if (!strcmp(url, "about:bookmarks")) { free(b); return bookmarks_html(len); }
    if (!strcmp(url, "about:history")) { free(b); return history_html(len); }
    if (!strcmp(url, "about:settings")) { free(b); return settings_html(len); }
    if (!strcmp(url, "about:console"))
    {
        char *e = (char *)malloc(40000); free(b); b = (char *)malloc(48000); if (!b || !e) return NULL;
        esc_html(consoleText && *consoleText ? consoleText : "(the page printed nothing)", e, 40000);
        l = (size_t)snprintf(b, 48000, "<html><head><title>Page console</title></head><body style=\"margin:0;background:%s;color:%s;font-family:'Open Sans',sans-serif\"><div style=\"padding:20px 28px\"><h2>Page console</h2><pre style=\"white-space:pre-wrap;font-size:13px\">%s</pre></div></body></html>", bg, fg, e);
        free(e); *len = l; return b;
    }
    l += (size_t)snprintf(b + l, 32768 - l,
        "<html><head><title>Meridien</title><style>"
        "body{margin:0;background:%s;color:%s;font-family:'Open Sans',sans-serif}"
        ".wrap{max-width:820px;margin:0 auto;padding:44px 24px 40px}"
        ".hero{text-align:center;margin-bottom:34px}"
        ".hero h1{font-size:92px;font-weight:bold;margin:6px 0 4px;letter-spacing:4px}"
        ".hero p{font-size:18px;color:%s;margin:0 0 26px}"
        ".sb{width:640px;margin:0 auto;padding:9px 10px 9px 28px;border:1px solid %s;border-radius:@rs@;box-shadow:0 10px 30px rgba(0,0,0,0.18);background:%s;text-align:left}"
        ".sb input.q{width:571px;font-size:21px;padding:10px 0;border:0;background:transparent;color:%s}"
        ".sb input.go{font-size:18px;font-weight:bold;padding:11px 30px;border:0;border-radius:@rb@;background:%s;color:%s}"
        ".grid{display:grid;grid-template-columns:repeat(4,1fr);gap:14px;margin-top:44px}"
        ".tile{display:block;background:%s;border:1px solid %s;border-radius:@rt@;box-shadow:0 8px 24px rgba(0,0,0,0.14);padding:20px 12px;text-align:center;color:%s;text-decoration:none;font-size:16px}"
        ".tile small{display:block;color:%s;font-size:12px;margin-top:6px}"
        ".foot{margin-top:40px;text-align:center;color:%s;font-size:13px}"
        "</style></head><body><div class=wrap><div class=hero><img src=\"about:logo\" width=\"230\" height=\"230\"><h1>Meridien</h1><p>Fast, light, and built from scratch for SanpOS.</p>"
        "<form action=\"https://html.duckduckgo.com/html/\" method=get><div class=sb><input class=q type=text name=q placeholder=\"Search with DuckDuckGo\"><input class=go type=submit value=\"Search\"></div></form></div><div class=grid>",
        th_g(), fg, dim, th_a(1, 25), th_a(2, 62), fg, acc, bg, th_a(2, 52), th_a(1, 20), fg, dim, dim);
    {
        static const char *links[][3] = {
            { "DuckDuckGo", "Search", "https://html.duckduckgo.com/html/" }, { "Wikipedia", "Encyclopedia", "https://en.wikipedia.org/" },
            { "Hacker News", "Tech news", "https://news.ycombinator.com/" }, { "BBC News", "World news", "https://www.bbc.com/news" },
            { "Apple", "apple.com", "https://www.apple.com/" }, { "GitHub", "Code", "https://github.com/" },
            { "Bookmarks", "Your saved pages", "about:bookmarks" }, { "History", "Pages you visited", "about:history" }, { "Settings", "Theme, zoom, site version", "about:settings" } };
        int i; for (i = 0; i < 9; i++) l += (size_t)snprintf(b + l, 32768 - l, "<a class=tile href=\"%s\">%s<small>%s</small></a>", links[i][2], links[i][0], links[i][1]);
    }
    l += (size_t)snprintf(b + l, 32768 - l, "</div>");
    l += (size_t)snprintf(b + l, 32768 - l, "<div class=foot>Type an address or a search in the bar above. Ctrl-, opens Settings, Ctrl-K shows the page console.<br>Meridien Web Browser - original engine, QuickJS-ng, mbedTLS</div></div></body></html>");
    rad_fix(b, l); *len = l; return b;
}
static const struct ErrPic *err_find(const char *key);
static char *error_html(const char *title, const char *msg, const char *url, size_t *len, const char *key)
{   /* key: NULL = plain message, otherwise one of the crab pictures in meridien_err.h */
    char e1[600], e2[2200]; char *b = (char *)malloc(10240); const char *bg = th_s(0), *fg = th_s(1), *dim = th_s(4); const struct ErrPic *ep = key ? err_find(key) : NULL;
    if (!b) return NULL; esc_html(msg, e1, sizeof e1); esc_html(url, e2, sizeof e2);
    if (ep)
        *len = (size_t)snprintf(b, 10240, "<html><head><title>%s</title></head><body style=\"margin:0;background:%s;color:%s;font-family:'Open Sans',sans-serif\"><div style=\"max-width:900px;margin:0 auto;padding:44px 24px;text-align:center\"><img src=\"about:err-%s\" width=\"840\" height=\"273\"><h1 style=\"font-size:40px;margin:22px 0 8px\">%s</h1><p style=\"font-size:19px;color:%s;margin:0 0 22px\">%s</p><p style=\"color:%s;font-size:13px\">%s</p><p style=\"color:%s;font-size:13px\">%s</p></div></body></html>",
                               ep->title, bg, fg, ep->key, ep->title, dim, ep->sub, dim, e1, dim, e2);
    else
        *len = (size_t)snprintf(b, 10240, "<html><head><title>%s</title></head><body style=\"margin:0;background:%s;color:%s;font-family:'Open Sans',sans-serif\"><div style=\"max-width:640px;margin:0 auto;padding:80px 24px\"><h1 style=\"font-size:30px\">%s</h1><p style=\"font-size:16px\">%s</p><p style=\"color:%s;font-size:14px\">%s</p></div></body></html>", title, bg, fg, title, e1, dim, e2);
    return b;
}
static const char *http_key(int st)
{
    switch (st) { case 400: return "c400"; case 401: return "c401"; case 403: return "c403"; case 404: return "c404"; case 410: return "c410"; case 429: return "c429";
                  case 500: return "c500"; case 502: return "c502"; case 503: return "c503"; case 504: return "c504"; default: break; }
    return st >= 500 ? "c500" : (st >= 400 ? "c400" : NULL);
}
static const char *err_key_from_text(const char *e)
{   /* the network layer reports plain text; pick the matching picture */
    if (!e || !*e) return NULL;
    if (strcasestr(e, "certificate") || strcasestr(e, "cert ")) return "badcert";
    if (strcasestr(e, "tls") || strcasestr(e, "ssl") || strcasestr(e, "handshake")) return "tls";
    if (strcasestr(e, "redirect")) return "redirect";
    if (strcasestr(e, "timed out") || strcasestr(e, "timeout")) return "timeout";
    if (strcasestr(e, "bad address") || strcasestr(e, "unsupported scheme")) return "invalid";
    if (strcasestr(e, "out of memory")) return "memory";
    if (strcasestr(e, "cannot connect") || strcasestr(e, "refused") || strcasestr(e, "reset") || strcasestr(e, "send failed") || strcasestr(e, "socket failed")) return "unreachable";
    return NULL;
}
/* After a failed request: find out WHY, so the page can say the right thing. Looks the host up again; if even that fails, tries a plain
   connection to a public address (no DNS needed): if that works the site really does not exist, if not there is no internet connection. */
static int net_diagnose(const char *url)
{
    char host[256]; const char *p = strstr(url, "://"); size_t n = 0; int kind = 0; struct hostent *he;
    p = p ? p + 3 : url; { const char *at = strchr(p, '@'), *sl = strchr(p, '/'); if (at && (!sl || at < sl)) p = at + 1; }
    while (*p && *p != '/' && *p != ':' && *p != '?' && *p != '#' && n < sizeof host - 1) host[n++] = *p++; host[n] = 0;
    if (!host[0]) return 0;
    ObtainSemaphore(&netSem);
    MerSocketBase = OpenLibrary((CONST_STRPTR)"bsdsocket.library", 3);
    if (!MerSocketBase) kind = 2;
    else
    {
        he = gethostbyname(host);
        if (!he)
        {
            long s = socket(AF_INET, SOCK_STREAM, 0); kind = 2;
            if (s >= 0)
            {
                struct sockaddr_in sa; struct timeval tv; tv.tv_sec = 4; tv.tv_usec = 0;
                setsockopt(s, SOL_SOCKET, SO_SNDTIMEO, (char *)&tv, sizeof tv); setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, (char *)&tv, sizeof tv);
                memset(&sa, 0, sizeof sa); sa.sin_family = AF_INET; sa.sin_port = htons(443); sa.sin_addr.s_addr = htonl(0x01010101UL);   /* 1.1.1.1 */
                if (connect(s, (struct sockaddr *)&sa, sizeof sa) == 0) kind = 1;
                CloseSocket(s);
            }
        }
        CloseLibrary(MerSocketBase); MerSocketBase = NULL;
    }
    ReleaseSemaphore(&netSem);
    return kind;
}

/* ================================================================= documents */
static void free_doc(Doc *d) { if (!d) return; mjs_free(d); doc_free(d); }

static void release_tab_doc(Tab *t)
{
    Doc *d = t->doc; Job *j = (t->job >= 0 && t->job < MAXJOBS) ? &jobs[t->job] : NULL; int freeNow = 1;
    t->doc = NULL;
    if (j)
    {
        Forbid();
        if (j->used && !j->finished) { j->orphan = 1; freeNow = 0; }      /* the loader is still using it: it frees the page when it ends */
        else { j->used = 0; }
        Permit();
        t->job = -1;
    }
    if (d && freeNow) free_doc(d);
}

static const struct ErrPic *err_find(const char *key)
{
    const struct ErrPic *e; for (e = meridien_err_tab; e->key; e++) if (!strcmp(e->key, key)) return e;
    return NULL;
}
static Img *err_img(const char *src)
{   /* about:err-<key>: the crab pictures for the error pages */
    const struct ErrPic *e; if (strncmp(src, "about:err-", 10)) return NULL;
    e = err_find(src + 10); return e ? img_decode(e->d, e->n) : NULL;
}
static void local_img(const char *src, MNode *nd, void *u) { (void)u; if (!strcmp(src, "about:logo")) nd->img = img_decode(meridien_logo_png, meridien_logo_png_len); else if (!strncmp(src, "about:err-", 10)) nd->img = err_img(src); }
static void tab_set_local_page(int ti, const char *url, const char *html, size_t hl)
{
    Tab *t = &tabs[ti]; Doc *d;
    release_tab_doc(t); t->gen++; t->loading = 0;
    d = doc_load(html, hl, LVW, &PLATP); snprintf(d->url, sizeof d->url, "%s", url);
    t->doc = d; t->job = -1; t->jsnext = -1; t->scroll = t->target = 0; snprintf(t->url, sizeof t->url, "%s", url);
    snprintf(t->title, sizeof t->title, "%s", d->title && *d->title ? d->title : "New tab"); t->status[0] = 0;
    doc_each_image(d, local_img, NULL); doc_relayout(d, LVW);
    d->icon = img_decode(meridien_logo_png, meridien_logo_png_len);
}

/* ================================================================= tabs + history */
static void hist_push(Tab *t, const char *url)
{
    int i;
    for (i = t->hp + 1; i < t->nh; i++) { free(t->hist[i]); t->hist[i] = NULL; }
    t->nh = t->hp + 1 > t->nh ? t->nh : t->hp + 1; if (t->nh < 0) t->nh = 0;
    if (t->nh > 0 && !strcmp(t->hist[t->nh - 1], url)) { t->hp = t->nh - 1; return; }
    if (t->nh == MAXHIST) { free(t->hist[0]); memmove(&t->hist[0], &t->hist[1], sizeof(char *) * (MAXHIST - 1)); t->nh--; }
    t->hist[t->nh] = strdup(url); t->hp = t->nh; t->nh++;
}

static int job_alloc(void) { int i; for (i = 0; i < MAXJOBS; i++) if (!jobs[i].used) return i; return -1; }

/* ---- worker: download, build the page, run its scripts, post it, then fetch its images ---- */
static int b64val(int c) { if (c >= 'A' && c <= 'Z') return c - 'A'; if (c >= 'a' && c <= 'z') return c - 'a' + 26; if (c >= '0' && c <= '9') return c - '0' + 52; if (c == '+' || c == '-') return 62; if (c == '/' || c == '_') return 63; return -1; }
static void latin1_to_utf8(const char *in, size_t n, char **out, size_t *on)
{
    char *o = (char *)malloc(n * 2 + 1); size_t i, k = 0; if (!o) { *out = NULL; return; }
    for (i = 0; i < n; i++) { unsigned char c = (unsigned char)in[i]; if (c < 0x80) o[k++] = (char)c; else { o[k++] = (char)(0xC0 | (c >> 6)); o[k++] = (char)(0x80 | (c & 63)); } }
    o[k] = 0; *out = o; *on = k;
}
static int is_latin1(const char *ctype, const char *body, size_t n)
{
    char head[2200]; size_t m = n < 2048 ? n : 2048; size_t i;
    if (ctype && strcasestr(ctype, "charset=")) return strcasestr(ctype, "8859-1") || strcasestr(ctype, "1252") || strcasestr(ctype, "latin1");
    memcpy(head, body, m); head[m] = 0; for (i = 0; i < m; i++) head[i] = (char)tolower((unsigned char)head[i]);
    return strstr(head, "charset=iso-8859-1") || strstr(head, "charset=windows-1252") || strstr(head, "charset=\"iso-8859-1\"") || strstr(head, "charset=\"windows-1252\"");
}

typedef struct ImgItem { MNode *nd; char *src; int bg; } ImgItem;
typedef struct ImgList { ImgItem it[80]; int n; } ImgList;
static void collect_img(const char *src, MNode *nd, void *u)
{
    ImgList *L = (ImgList *)u;
    if (L->n >= 48 || !src || !*src) return;
    if (!strncmp(src, "data:", 5) ? (strlen(src) > 400000) : (src[0] != '<' && (strcasestr(src, ".avif") || strcasestr(src, ".ico") || strcasestr(src, "format=avif")))) return;     /* cannot decode these yet: do not spend memory or time on them */
    L->it[L->n].nd = nd; L->it[L->n].bg = 0; L->it[L->n].src = strdup(src); if (L->it[L->n].src) L->n++;
}
static void collect_bg(const char *src, MNode *nd, void *u)
{
    ImgList *L = (ImgList *)u; int i;
    if (L->n >= 70 || !src || !*src || !strncmp(src, "data:", 5) && strlen(src) > 400000) return;
    if (strcasestr(src, ".avif") || strcasestr(src, "gradient(")) return;
    for (i = 0; i < L->n; i++) if (L->it[i].bg && !strcmp(L->it[i].src, src)) { /* same picture on several elements: still needs its own copy per node */ break; }
    L->it[L->n].nd = nd; L->it[L->n].bg = 1; L->it[L->n].src = strdup(src); if (L->it[L->n].src) L->n++;
}
static void collect_mask(const char *src, MNode *nd, void *u)
{
    ImgList *L = (ImgList *)u;
    if (L->n >= 70 || !src || !*src || (!strncmp(src, "data:", 5) && strlen(src) > 400000)) return;
    if (strcasestr(src, ".avif") || strcasestr(src, "gradient(")) return;
    L->it[L->n].nd = nd; L->it[L->n].bg = 2; L->it[L->n].src = strdup(src); if (L->it[L->n].src) L->n++;
}
static long long fetch_one(Job *j, const char *src, MNode *nd, const char *base, int bg)
{
    Img *im = NULL; char url[2048];
    if (j->orphan) return 0;
    if (!strcmp(src, "about:logo")) im = img_decode(meridien_logo_png, meridien_logo_png_len);
    else if (!strncmp(src, "about:err-", 10)) im = err_img(src);
    else if (src[0] == '<') im = img_decode((const unsigned char *)src, strlen(src));                   /* an inline <svg> from the page */
    else if (!strncmp(src, "data:", 5))
    {
        const char *comma = strchr(src, ','); if (comma && !strstr(src, ";base64"))
        {   /* data:image/svg+xml,%3Csvg... : percent-encoded text */
            size_t n = strlen(comma + 1), i, k = 0; char *buf = (char *)malloc(n + 1);
            if (buf) { for (i = 0; i < n; i++) { char ch = comma[1 + i]; if (ch == '%' && i + 2 < n + 0 && isxdigit((unsigned char)comma[2 + i]) && isxdigit((unsigned char)comma[3 + i])) { char hx[3] = { comma[2 + i], comma[3 + i], 0 }; buf[k++] = (char)strtol(hx, NULL, 16); i += 2; } else buf[k++] = ch; } buf[k] = 0; im = img_decode((const unsigned char *)buf, k); free(buf); }
        }
        else if (comma && strstr(src, ";base64"))
        {
            size_t n = strlen(comma + 1), i, k = 0; unsigned char *buf = (unsigned char *)malloc(n * 3 / 4 + 4); int acc = 0, bits = 0;
            if (buf) { for (i = 0; i < n; i++) { int v = b64val(comma[1 + i]); if (v < 0) continue; acc = (acc << 6) | v; bits += 6; if (bits >= 8) { bits -= 8; buf[k++] = (unsigned char)(acc >> bits); acc &= (1 << bits) - 1; } } im = img_decode(buf, k); free(buf); }
        }
    }
    else
    {
        NetResp r; char err[160]; memset(&r, 0, sizeof r); url_resolve(base, src, url, sizeof url);
        int nr = -1; if (starts(url, "http")) { tr("img get %.110s free=%luMB", url, (unsigned long)mem_free_mb()); nr = net_get(xfer, url, &r, err, sizeof err); tr("img got rc=%d bytes=%lu", nr, (unsigned long)r.blen); }
        if (nr == 200 && r.body) { tr("img decode begin"); im = img_decode((const unsigned char *)r.body, r.blen); tr("img decode end %s", im ? "ok" : "fail"); }
        if (r.body) net_free(&r);
    }
    if (im) { if (bg == 2) nd->maskimg = im; else if (bg) nd->bgimg = im; else nd->img = im; j->imgdirty = 1; Signal(g_main, g_workMask); return (long long)im->w * im->h * 4; }
    return 0;
}

/* ---- external stylesheets (with one level of @import) ---- */
static char *fetch_css(const char *base, const char *href, int depth)
{
    NetResp r; char err[160], url[2048], *out = NULL; size_t i, n;
    url_resolve(base, href, url, sizeof url);
    if (!starts(url, "http")) return NULL;
    memset(&r, 0, sizeof r);
    if (net_get(xfer, url, &r, err, sizeof err) != 200 || !r.body) { if (r.body) net_free(&r); return NULL; }
    n = r.blen; out = (char *)malloc(n + 1); if (!out) { net_free(&r); return NULL; } memcpy(out, r.body, n); out[n] = 0;
    if (depth < 1)
    {
        char *pre = (char *)calloc(1, 1); size_t pl = 0;
        for (i = 0; i + 8 < n && pl < 600000; i++)
        {
            if (out[i] == '@' && !strncasecmp(out + i, "@import", 7))
            {
                size_t k = i + 7; char q = 0, ref[1024]; size_t rl = 0;
                while (k < n && out[k] == ' ') k++;
                if (!strncasecmp(out + k, "url(", 4)) k += 4;
                while (k < n && out[k] == ' ') k++;
                if (k < n && (out[k] == '"' || out[k] == '\'')) q = out[k++];
                while (k < n && rl < sizeof ref - 1 && out[k] != q && !(q == 0 && (out[k] == ')' || out[k] == ';' || out[k] == ' '))) ref[rl++] = out[k++];
                ref[rl] = 0;
                if (k < n && (out[k] == q || out[k] == ')')) k++;
                if (q && k < n && out[k] == ')') k++;
                if (rl)
                {
                    char med[256]; size_t ml = 0, e = k; char *sub;
                    while (e < n && out[e] != ';' && ml < sizeof med - 1) med[ml++] = out[e++];     /* the media condition after the URL */
                    med[ml] = 0;
                    { char *lp; while ((lp = strstr(med, "layer(")) || (lp = strstr(med, "supports("))) { char *rp = strchr(lp, ')'); if (!rp) { *lp = 0; break; } memmove(lp, rp + 1, strlen(rp + 1) + 1); } }
                    sub = fetch_css(r.final_url[0] ? r.final_url : url, ref, depth + 1);
                    if (sub)
                    {   int cond = 0; size_t q2; for (q2 = 0; med[q2]; q2++) if (!isspace((unsigned char)med[q2])) cond = 1;
                        { size_t sl = strlen(sub), add = sl + ml + 24; char *np = (char *)realloc(pre, pl + add); if (np) { pre = np;
                            if (cond) pl += (size_t)sprintf(pre + pl, "@media %s{", med);
                            memcpy(pre + pl, sub, sl); pl += sl; if (cond) pre[pl++] = '}'; pre[pl++] = '\n'; pre[pl] = 0; } }
                        free(sub); }
                }
            }
        }
        if (pl) { char *both = (char *)malloc(pl + n + 1); if (both) { memcpy(both, pre, pl); memcpy(both + pl, out, n + 1); free(out); out = both; } }
        free(pre);
    }
    { char *ab = out ? mer_css_abs_fonts(out, strlen(out), r.final_url[0] ? r.final_url : url) : NULL; if (ab) { free(out); out = ab; } }
    net_free(&r); return out;
}
/* ---- web fonts (@font-face): each face is fetched once; WOFF/TTF/OTF only (WOFF2 would need Brotli) ---- */
typedef struct FontCtx { Job *j; Doc *d; int count, changed; } FontCtx;
static void get_face(int idx, const char *href, void *u)
{
    FontCtx *c = (FontCtx *)u; NetResp r; char err[160], url[2048];
    if (c->j->orphan || c->count >= 12) return;
    c->count++; url_resolve(c->d->url, href, url, sizeof url);
    if (!starts(url, "http")) return;
    memset(&r, 0, sizeof r);
    if (net_get(xfer, url, &r, err, sizeof err) == 200 && r.body && r.blen < 3000000) { int fid = mer_webfont_add((const unsigned char *)r.body, r.blen); tr("font %.100s -> %d", url, fid); if (fid) { mer_face_loaded(idx, fid); c->changed = 1; } }
    if (r.body) net_free(&r);
}
typedef struct CssCtx { Job *j; Doc *d; int count, changed; } CssCtx;
static void get_css(const char *href, MNode *nd, void *u)
{
    CssCtx *c = (CssCtx *)u; char *css;
    if (c->j->orphan || c->count >= 14) return;
    c->count++;
    css = fetch_css(c->d->url, href, 0);
    if (css) { doc_inline_stylesheet(c->d, nd, css, strlen(css)); free(css); c->changed = 1; }
}

/* ---- the tab icon: <link rel=icon>, else /favicon.ico ---- */
static void fetch_icon(Job *j, Doc *d)
{
    NetResp r; char err[160], url[2048]; const char *h = doc_icon_href(d); Img *im = NULL; int pass;
    if (j->orphan || !starts(d->url, "http")) return;
    for (pass = 0; pass < 2 && !im && !j->orphan; pass++)
    {
        if (pass == 0) { if (!h) continue; if (!strncmp(h, "data:", 5)) continue; url_resolve(d->url, h, url, sizeof url); }
        else url_resolve(d->url, "/favicon.ico", url, sizeof url);
        if (!starts(url, "http")) continue;
        memset(&r, 0, sizeof r);
        { int nr; tr("icon get %.110s", url); nr = net_get(xfer, url, &r, err, sizeof err); tr("icon got rc=%d bytes=%lu", nr, (unsigned long)r.blen); if (nr == 200 && r.body && r.blen < 400000) { tr("icon decode begin"); im = img_decode((const unsigned char *)r.body, r.blen); tr("icon decode end"); } }
        if (r.body) net_free(&r);
    }
    if (im && !j->orphan) { Img *old = (Img *)d->icon; d->icon = im; if (old) img_free(old); Signal(g_main, g_workMask); j->icondirty = 1; }
    else if (im) img_free(im);
}

static int doc_blank(const Doc *d) { int i; for (i = 0; i < d->nops; i++) if (d->ops[i].kind == OP_TEXT || d->ops[i].kind == OP_IMG || d->ops[i].kind == OP_BGIMG) return 0; return 1; }

/* ================================================================= network requests made by page scripts
   A page script (fetch, XHR, a <script> it inserts) must never wait for the network on the window's own task. A worker task downloads;
   the answer is handed back on the main task, which then calls the page's script runtime. */
#define MAXFJ 16
typedef struct FJob
{
    volatile int state;                 /* 0 free, 1 queued, 2 running, 3 done */
    int id; Doc *doc; char method[8]; char *url, *body, *ct, *extra; size_t blen;
    volatile int status; char type[128], furl[2048]; char *text; size_t tlen;
} FJob;
static FJob fjobs[MAXFJ]; static volatile int g_fspawn = -1;
static void FetchMain(void)
{
    int fi = g_fspawn; FJob *f; NetResp r; char err[200] = ""; int rc;
    g_fspawn = -1; if (fi < 0 || fi >= MAXFJ) return; f = &fjobs[fi]; memset(&r, 0, sizeof r);
    tr("js fetch start %.100s", f->url);
    rc = net_request_ex(xfer, f->method, f->url, f->body, f->blen, f->ct, f->extra, &r, err, sizeof err);
    f->text = NULL; f->tlen = 0; f->type[0] = 0; f->furl[0] = 0;
    if (rc < 0) f->status = 0; else { f->status = r.status; snprintf(f->type, sizeof f->type, "%s", r.ctype); snprintf(f->furl, sizeof f->furl, "%s", r.final_url); f->text = r.body; f->tlen = r.blen; r.body = NULL; }
    tr("js fetch done status=%d bytes=%lu", (int)f->status, (unsigned long)f->tlen);
    f->state = 3; Signal(g_main, g_workMask);
}
static int fj_running(void) { int i, n = 0; for (i = 0; i < MAXFJ; i++) if (fjobs[i].state == 2) n++; return n; }
static void fj_pump(void)
{
    int i;
    for (i = 0; i < MAXFJ && fj_running() < 4; i++) if (fjobs[i].state == 1)
    {
        struct Process *p; while (g_fspawn >= 0) Delay(1);
        g_fspawn = i; fjobs[i].state = 2;
        p = CreateNewProcTags(NP_Entry, (IPTR)FetchMain, NP_Name, (IPTR)"Meridien fetch", NP_StackSize, JOB_STACK, NP_Priority, -5, NP_Cli, FALSE, NP_Output, 0, NP_CloseOutput, FALSE, NP_Input, 0, NP_CloseInput, FALSE, TAG_DONE);
        if (!p) { g_fspawn = -1; fjobs[i].status = 0; fjobs[i].text = NULL; fjobs[i].tlen = 0; fjobs[i].type[0] = 0; fjobs[i].furl[0] = 0; fjobs[i].state = 3; Signal(g_main, g_workMask); }
    }
}
static char *dupn(const char *s, size_t n) { char *p = (char *)malloc(n + 1); if (p) { memcpy(p, s, n); p[n] = 0; } return p; }
static int fj_start(Doc *d, int id, const char *m, const char *url, const char *body, size_t blen, const char *ct, const char *xh)
{
    int i; FJob *f;
    for (i = 0; i < MAXFJ; i++) if (fjobs[i].state == 0) break;
    if (i == MAXFJ) return 0;
    f = &fjobs[i]; memset((void *)f, 0, sizeof *f);
    f->id = id; f->doc = d; snprintf(f->method, sizeof f->method, "%s", m); f->url = dupn(url, strlen(url));
    f->body = body ? dupn(body, blen) : NULL; f->blen = body ? blen : 0; f->ct = ct ? dupn(ct, strlen(ct)) : NULL; f->extra = xh ? dupn(xh, strlen(xh)) : NULL;
    if (!f->url) { free(f->body); free(f->ct); free(f->extra); memset((void *)f, 0, sizeof *f); return 0; }
    f->state = 1;
    if (FindTask(NULL) == g_main) { fj_pump(); set_busy(); }      /* new processes are only ever created from the main task, like the page loaders */
    else Signal(g_main, g_workMask);
    return 1;
}
static int fj_pending(void) { int i; for (i = 0; i < MAXFJ; i++) if (fjobs[i].state == 1 || fjobs[i].state == 2) return 1; return 0; }
static void fj_collect(void)
{
    int i, any = 0;
    for (i = 0; i < MAXFJ; i++) if (fjobs[i].state == 3)
    {
        FJob *f = &fjobs[i]; int q, alive = -1;
        for (q = 0; q < ntabs; q++) if (tabs[q].used && f->doc && tabs[q].doc == f->doc) alive = q;
        if (alive >= 0 && f->doc->jsrt)
        {
            tr("js fetch deliver id=%d", f->id);
            js_net_done(f->doc, f->id, (int)f->status, f->type, f->furl, f->text ? f->text : "", f->text ? f->tlen : 0);
            tabs[alive].jsnext = 0; tabs[alive].slowticks = 0; if (alive == cur) schedule();
        }
        free(f->url); free(f->body); free(f->ct); free(f->extra); free(f->text);
        memset((void *)f, 0, sizeof *f); any = 1;
    }
    if (any) { fj_pump(); set_busy(); }
}
static void WorkerMain(void)
{
    int ji = g_spawn; Job *j; NetResp r; char err[300] = ""; char *html = NULL; size_t hl = 0; int rc; Doc *d; char finalurl[2048];
    g_spawn = -1; if (ji < 0) return; j = &jobs[ji];
    memset(&r, 0, sizeof r);
    tr("load start %.120s", j->url); { extern int net_navigation; net_navigation = 1; rc = net_request(xfer, j->body ? "POST" : "GET", j->url, j->body, j->blen, &r, err, sizeof err); net_navigation = 0; } tr("net done rc=%d status=%d bytes=%lu", rc, r.status, (unsigned long)r.blen);
    free(j->body); j->body = NULL;
    snprintf(finalurl, sizeof finalurl, "%s", rc < 0 ? j->url : r.final_url);
    if (rc < 0)
    {
        int kind = net_diagnose(j->url); const char *key = kind == 1 ? "nx" : (kind == 2 ? "off" : err_key_from_text(err));
        html = error_html("Can't open this page", err[0] ? err : "The connection failed.", j->url, &hl, key);
    }
    else if (r.status >= 400 && r.blen == 0) { char m[80]; snprintf(m, sizeof m, "The server answered with error %d.", r.status); html = error_html("The server reported an error", m, j->url, &hl, http_key(r.status)); }
    else
    {
        const char *ct = r.ctype; size_t bl = r.blen;
        if (starts(ct, "image/")) { char *h = (char *)malloc(2400); if (h) { hl = (size_t)snprintf(h, 2400, "<html><body style=\"margin:0;background:#222\"><img src=\"%s\"></body></html>", finalurl); html = h; } }
        else if (starts(ct, "text/plain") || starts(ct, "application/json") || starts(ct, "text/css") || starts(ct, "application/javascript") || starts(ct, "text/javascript"))
        { char *e = (char *)malloc(bl * 6 + 64); char *h = (char *)malloc(bl * 6 + 256); if (e && h) { size_t i, k = 0; for (i = 0; i < bl; i++) { char c = r.body[i]; if (c == '<') { memcpy(e + k, "&lt;", 4); k += 4; } else if (c == '>') { memcpy(e + k, "&gt;", 4); k += 4; } else if (c == '&') { memcpy(e + k, "&amp;", 5); k += 5; } else e[k++] = c; } e[k] = 0; hl = (size_t)snprintf(h, bl * 6 + 256, "<html><body style=\"margin:12px\"><pre>%s</pre></body></html>", e); html = h; } free(e); }
        else if (*ct && !starts(ct, "text/html") && !starts(ct, "application/xhtml") && !starts(ct, "text/xml") && !starts(ct, "application/xml") && !strstr(ct, "html"))
        { char m[220]; snprintf(m, sizeof m, "Meridien cannot show this kind of file yet (%.90s, %lu bytes).", ct, (unsigned long)bl); html = error_html("Unsupported file", m, finalurl, &hl, "unsupported"); }
        else
        {
            if (is_latin1(ct, r.body, bl)) { char *u8 = NULL; size_t n8 = 0; latin1_to_utf8(r.body, bl, &u8, &n8); if (u8) { html = u8; hl = n8; } }
            if (!html) { html = (char *)malloc(bl + 1); if (html) { memcpy(html, r.body, bl); html[bl] = 0; hl = bl; } }
        }
    }
    if (r.body) net_free(&r);
    if (!html) { html = error_html("Out of memory", "Meridien ran out of memory for this page.", j->url, &hl, "memory"); }
    css_noscript_visible = !(j->jsOn && !opt("NOJS")); tr("doc_load begin %lu bytes", (unsigned long)hl); d = doc_load(html, hl, j->vw, &PLATP); if (hl <= 4000000) { d->src = html; d->srclen = hl; } else free(html); tr("doc_load end ops=%d h=%d", d->nops, d->height);
    snprintf(d->url, sizeof d->url, "%s", finalurl);
    if (rc >= 0 && !j->orphan && !opt("NOCSS") && mem_free_mb() >= 64) { CssCtx cc; cc.j = j; cc.d = d; cc.count = 0; cc.changed = 0; tr("css begin"); doc_each_stylesheet(d, get_css, &cc); tr("css fetched %d", cc.count); if (cc.changed) doc_restyle(d, j->vw); { FontCtx fc; fc.j = j; fc.d = d; fc.count = 0; fc.changed = 0; mer_each_face(get_face, &fc); if (fc.changed) doc_restyle(d, j->vw); } tr("css restyle end ops=%d h=%d", d->nops, d->height); }
    if (j->jsOn && rc >= 0 && !j->orphan && !opt("NOJS"))
    {
        { ULONG fm = mem_free_mb(); { ULONG tm = mem_total_mb() / 8; ULONG cap = tm < 96 ? tm : 96; js_mem_limit = (size_t)((fm / 4 < cap ? fm / 4 : cap)) * 1024 * 1024; } if (js_mem_limit < 16u * 1024 * 1024) js_mem_limit = 16u * 1024 * 1024; }
        if (mem_free_mb() >= 96) { tr("js begin"); js_init(d, xfer); js_run_page_scripts(d); tr("js end"); }
        if (d->dirty) { tr("js restyle begin"); doc_restyle(d, j->vw); tr("js restyle end"); }
    }
    { ImgList *L = (ImgList *)calloc(1, sizeof(ImgList)); char base[2048]; int q;
      snprintf(base, sizeof base, "%s", d->url);
      if (L && !opt("NOIMG")) { doc_each_image(d, collect_img, L); doc_each_bgimage(d, collect_bg, L); doc_each_maskimage(d, collect_mask, L); }
      /* icon is fetched after the page is shown (below) */                       /* list taken BEFORE the page is handed to the UI thread */
      j->blank = (rc >= 0 && doc_blank(d)); tr("post page blank=%d", j->blank); j->doc = d; j->posted = 1; Signal(g_main, g_workMask);
      if (!opt("NOICON") && mem_free_mb() >= 40) fetch_icon(j, d);
      if (L) { long long used = 0, budget = (long long)mem_total_mb() * 1048576LL / 10; if (budget > 40000000LL) budget = 40000000LL; for (q = 0; q < L->n; q++) { if (used < budget && !j->orphan && mem_free_mb() >= 40) { used += fetch_one(j, L->it[q].src, L->it[q].nd, base, L->it[q].bg); Delay(8); } free(L->it[q].src); } free(L); } }
    {
        Doc *kill = NULL;
        tr("loader finished"); Forbid(); if (j->orphan) { kill = j->doc; j->doc = NULL; } j->finished = 1; Permit();
        if (kill) free_doc(kill);
    }
    Signal(g_main, g_workMask);
}

static void bookmark_add(void)
{
    Tab *t = T(); size_t bn; char *bk, line[2400], title[400]; char *q; BPTR f; size_t ul;
    if (!t->url[0] || !strncmp(t->url, "about:", 6) || !strncmp(t->url, "view-source:", 12)) { set_text(status, "This page cannot be bookmarked."); return; }
    ul = strlen(t->url); if (ul > 2000) { set_text(status, "This address is too long to bookmark."); return; }
    bk = book_read(&bn);
    if (bk) { char key[2100]; snprintf(key, sizeof key, "%s\t", t->url); if (!strncmp(bk, key, strlen(key)) || strstr(bk, (snprintf(key, sizeof key, "\n%s\t", t->url), key))) { free(bk); set_text(status, "Already in your bookmarks."); return; } free(bk); }
    snprintf(title, sizeof title, "%s", t->title[0] ? t->title : t->url); for (q = title; *q; q++) if (*q == '\t' || *q == '\n' || *q == '\r') *q = ' ';
    snprintf(line, sizeof line, "%s\t%s\n", t->url, title);
    f = Open((CONST_STRPTR)BOOKFILE, MODE_READWRITE);
    if (f) { Seek(f, 0, OFFSET_END); Write(f, line, (LONG)strlen(line)); Close(f); set_text(status, "Bookmark saved."); } else set_text(status, "Could not save the bookmark (SYS: is not writable).");
}
static void navigate_ex(int ti, const char *raw, int push, const char *body, size_t blen)
{
    Tab *t = &tabs[ti]; char u[2048]; int ji; struct Process *p;
    normalize_input(raw, u, sizeof u);
    if (!strncmp(u, "remote:", 7)) { if (push) hist_push(t, u); rem_open(ti, u + 7); return; }
    rem_cfg();
    if (t->rem && strncmp(u, "about:", 6) && !strncmp(u, "http", 4)) { rem_go(t, u); return; }
    if (g_rauto && !t->rem && !strncmp(u, "http", 4)) { if (push) hist_push(t, u); rem_open(ti, u); return; }
    if (t->rem && !strncmp(u, "about:", 6)) rem_free(t);
    if (!strncmp(u, "about:theme", 11)) { th_apply_query(u); snprintf(u, sizeof u, "about:settings"); push = 0; }
    else if (!strncmp(u, "about:do?", 9)) { int ch = strstr(u, "clearhist") != NULL; settings_do(u); snprintf(u, sizeof u, "%s", ch ? "about:history" : "about:settings"); push = 0; }
        if (push) hist_push(t, u);
    if (!strncmp(u, "about:", 6))
    {
        size_t hl; char *h = about_html(u, &hl, t->doc && t->doc->console ? t->doc->console : ""); /* console of the tab we came from */
        if (!strcmp(u, "about:console") && ti == cur) { Tab *o = t; (void)o; }
        if (h) { tab_set_local_page(ti, u, h, hl); free(h); }
        if (ti == cur) update_chrome();
        return;
    }
    if (mem_free_mb() < 48) { set_text(status, "Low memory - close a tab or another program, then try again."); return; }
    ji = job_alloc();
    if (ji < 0) { set_text(status, "Too many pages are still loading - try again in a moment."); return; }
    t->gen++; t->loading = 1; snprintf(t->url, sizeof t->url, "%s", u); snprintf(t->status, sizeof t->status, "Loading %s", u);
    {
        Job *j = &jobs[ji]; memset((void *)j, 0, sizeof *j); j->used = 1; j->tab = ti; j->gen = t->gen; j->vw = LVW; j->jsOn = g_jsDefault; snprintf(j->url, sizeof j->url, "%s", u);
        if (body && blen) { j->body = (char *)malloc(blen + 1); if (j->body) { memcpy(j->body, body, blen); j->body[blen] = 0; j->blen = blen; } }
    }
    while (g_spawn >= 0) Delay(1);
    g_spawn = ji;
    p = CreateNewProcTags(NP_Entry, (IPTR)WorkerMain, NP_Name, (IPTR)"Meridien loader", NP_StackSize, JOB_STACK, NP_Priority, -5, NP_Cli, FALSE, NP_Output, 0, NP_CloseOutput, FALSE, NP_Input, 0, NP_CloseInput, FALSE, TAG_DONE);
    if (!p) { g_spawn = -1; free(jobs[ji].body); jobs[ji].body = NULL; jobs[ji].used = 0; t->loading = 0; snprintf(t->status, sizeof t->status, "Could not start the loader."); }
    if (ti == cur) update_chrome();
    set_busy();
}

int g_fjbusy(void) { return fj_pending(); }
static void navigate_url(int ti, const char *raw, int push) { navigate_ex(ti, raw, push, NULL, 0); }

static void tab_new(const char *url)
{
    Tab *t; int i;
    if (ntabs >= MAXTABS) return;
    i = ntabs++; t = &tabs[i]; memset(t, 0, sizeof *t); t->used = 1; t->job = -1; t->hp = -1;
    cur = i; navigate_url(i, url && *url ? url : "about:home", 1);
    update_chrome();
}
static void tab_close(int i)
{
    int k; Tab *t;
    if (i < 0 || i >= ntabs) return;
    t = &tabs[i];
    if (t->url[0] && strncmp(t->url, "view-source:", 12)) { memmove(g_closed[1], g_closed[0], sizeof g_closed[0] * 7); snprintf(g_closed[0], sizeof g_closed[0], "%s", t->url); if (g_nclosed < 8) g_nclosed++; }
    release_tab_doc(t); rem_free(t); t->gen++;
    for (k = 0; k < t->nh; k++) free(t->hist[k]);
    for (k = i; k < ntabs - 1; k++) tabs[k] = tabs[k + 1];
    ntabs--; memset(&tabs[ntabs], 0, sizeof(Tab));
    /* jobs remember tab numbers: fix them up */
    for (k = 0; k < MAXJOBS; k++) if (jobs[k].used) { if (jobs[k].tab == i) jobs[k].orphan = jobs[k].orphan || 1; else if (jobs[k].tab > i) jobs[k].tab--; }
    if (ntabs == 0) { memset(&tabs[0], 0, sizeof(Tab)); ntabs = 0; tab_new("about:home"); return; }
    if (cur >= ntabs) cur = ntabs - 1; else if (cur > i) cur--;
    update_chrome(); session_save();
}
static void session_save(void);
static void tab_reopen(void)
{
    char u[2048];
    if (g_nclosed <= 0) { set_text(status, "There is no closed tab to reopen."); return; }
    snprintf(u, sizeof u, "%s", g_closed[0]); memmove(g_closed[0], g_closed[1], sizeof g_closed[0] * 7); g_nclosed--;
    tab_new(u);
}
static void tab_dup(void) { char u[2048]; snprintf(u, sizeof u, "%s", T()->url[0] ? T()->url : "about:home"); tab_new(u); }
static void tab_select(int i) { if (i >= 0 && i < ntabs && i != cur) { cur = i; T()->jsnext = T()->doc && T()->doc->jsrt ? 0 : -1; update_chrome(); schedule(); } }
static void tab_step(int dir) { if (ntabs > 1) tab_select((cur + dir + ntabs) % ntabs); }
static void go_back(void) { Tab *t = T(); if (t->rem) { rem_push(t->rtok, "back", ""); return; } if (t->hp > 0) { t->hp--; navigate_url(cur, t->hist[t->hp], 0); } }
static void go_fwd(void) { Tab *t = T(); if (t->rem) { rem_push(t->rtok, "fwd", ""); return; } if (t->hp + 1 < t->nh) { t->hp++; navigate_url(cur, t->hist[t->hp], 0); } }
static void reload(void) { Tab *t = T(); if (t->rem) { rem_push(t->rtok, "reload", ""); return; } if (t->url[0]) navigate_url(cur, t->url, 0); }

/* consume what the loaders have produced */
/* ================================================================= remote pages
   A tab can show pages that a real Chrome on your PC renders (meridien_server.py). The tab shows the finished picture; clicks, keys and the wheel go to the server.
   Server address: ENVARC:SanpOS/meridien_server.txt (or SYS:Meridien_server.txt) with one line:  host port token [auto]   ("auto" sends every http/https page there). */
struct PVData { struct MUI_EventHandlerNode ehn; u32 *buf; LONG cap; int dragging, dragoff, px, py, pressed, mscroll, mlast, shown; };
typedef struct RemCmd { int tab; char op[12]; char q[1100]; int started; } RemCmd;
#define REMQ 24
static RemCmd g_rq[REMQ]; static int g_rqh, g_rqn;
static struct Task *g_remtask; static volatile int g_remSigBit = -1; static volatile int g_remUp;
static char g_rhover[300]; static volatile int g_rhoverNew;
static char g_rhost[128] = "10.0.2.2", g_rtoken[64]; static int g_rport = 8765, g_rcfg, g_rtokseq;
static void rem_cfg(void)
{
    static const char *files[2] = { "ENVARC:SanpOS/meridien_server.txt", "SYS:Meridien_server.txt" }; int i;
    if (g_rcfg) return; g_rcfg = 1;
    for (i = 0; i < 2; i++)
    {
        BPTR f = Open((CONST_STRPTR)files[i], MODE_OLDFILE); char b[300], h[128], tk[64], au[16]; LONG n; int p = 0, k;
        if (!f) continue; n = Read(f, b, sizeof b - 1); Close(f); if (n <= 0) continue; b[n] = 0; { char *e = strchr(b, '\n'); if (e) *e = 0; e = strchr(b, '\r'); if (e) *e = 0; }
        h[0] = tk[0] = au[0] = 0; k = sscanf(b, "%127s %d %63s %15s", h, &p, tk, au);
        if (k >= 1 && h[0]) { snprintf(g_rhost, sizeof g_rhost, "%s", h); if (p > 0) g_rport = p; snprintf(g_rtoken, sizeof g_rtoken, "%s", tk); g_rauto = !strcmp(au, "auto"); return; }
    }
}
static const char *jfield(const char *j, const char *key)   /* pointer just after  "key": */
{ char k[40]; const char *p; snprintf(k, sizeof k, "\"%s\":", key); p = strstr(j, k); if (!p) return NULL; p += strlen(k); while (*p == ' ') p++; return p; }
static int jnum(const char *j, const char *key, int def) { const char *p = jfield(j, key); return p ? atoi(p) : def; }
static void jstr(const char *j, const char *key, char *out, size_t max)
{
    const char *p = jfield(j, key); size_t n = 0; out[0] = 0; if (!p || *p != '"') return; p++;
    while (*p && *p != '"' && n + 4 < max)
    {
        if (*p == '\\') { p++; if (*p == 'u' && p[1] && p[2] && p[3] && p[4]) { unsigned v = 0; int q; for (q = 1; q <= 4; q++) { char c = p[q]; v = v * 16 + (unsigned)(c <= '9' ? c - '0' : (c | 32) - 'a' + 10); }
                if (v < 0x80) out[n++] = (char)v; else if (v < 0x800) { out[n++] = (char)(0xC0 | v >> 6); out[n++] = (char)(0x80 | (v & 63)); } else { out[n++] = (char)(0xE0 | v >> 12); out[n++] = (char)(0x80 | ((v >> 6) & 63)); out[n++] = (char)(0x80 | (v & 63)); } p += 5; continue; }
            if (*p == 'n') out[n++] = ' '; else if (*p) out[n++] = *p; if (*p) p++; continue; }
        out[n++] = *p++;
    }
    out[n] = 0;
}
static void urlq(const char *in, char *out, size_t max)   /* percent-encode for a query value */
{ size_t n = 0; for (; *in && n + 4 < max; in++) { unsigned char c = (unsigned char)*in; if (isalnum(c) || c == '-' || c == '_' || c == '.' || c == '~') out[n++] = (char)c; else n += (size_t)snprintf(out + n, 4, "%%%02X", c); } out[n] = 0; }
static Tab *rem_find(int rtok) { int i; for (i = 0; i < ntabs; i++) if (tabs[i].rem && tabs[i].rtok == rtok) return &tabs[i]; return NULL; }
static void rem_wake(void) { if (g_remtask && g_remSigBit >= 0) Signal(g_remtask, 1UL << g_remSigBit); }
static void rem_push(int rtok, const char *op, const char *q)
{
    int i;
    Forbid();
    if (g_rqn > 0)   /* merge: scroll+scroll, type+type for the same tab not yet started */
    {
        RemCmd *l = &g_rq[(g_rqh + g_rqn - 1) % REMQ];
        if (!l->started && l->tab == rtok && !strcmp(l->op, op))
        {
            if (!strcmp(op, "scroll") && !strncmp(q, "dy=", 3) && !strncmp(l->q, "dy=", 3)) { snprintf(l->q, sizeof l->q, "dy=%d", atoi(l->q + 3) + atoi(q + 3)); Permit(); rem_wake(); return; }
            if (!strcmp(op, "type") && strlen(l->q) + strlen(q) < sizeof l->q - 8) { strcat(l->q, q + 5); Permit(); rem_wake(); return; }       /* "text=" prefix stays once */
            if (!strcmp(op, "hover")) { snprintf(l->q, sizeof l->q, "%s", q); Permit(); rem_wake(); return; }
        }
    }
    if (g_rqn >= REMQ) { if (!strcmp(op, "hover") || !strcmp(op, "scroll")) { Permit(); return; } g_rqh = (g_rqh + 1) % REMQ; g_rqn--; }
    i = (g_rqh + g_rqn) % REMQ; g_rq[i].tab = rtok; g_rq[i].started = 0; snprintf(g_rq[i].op, sizeof g_rq[i].op, "%s", op); snprintf(g_rq[i].q, sizeof g_rq[i].q, "%s", q); g_rqn++;
    Permit(); rem_wake();
}
static int rem_get(const char *path_q, NetResp *r, char *err, size_t em)
{
    char url[1800]; snprintf(url, sizeof url, "http://%s:%d/%s%st=%s", g_rhost, g_rport, path_q, strchr(path_q, '?') ? "&" : "?", g_rtoken);
    return net_get(xfer, url, r, err, em);
}
static void RemWorker(void)
{
    struct Task *me = FindTask(NULL); int sb = AllocSignal(-1);
    if (sb < 0) { g_remUp = -1; return; }
    g_remSigBit = sb; g_remtask = me; g_remUp = 1;
    for (;;)
    {
        RemCmd c; int have = 0;
        Forbid(); if (g_rqn > 0) { c = g_rq[g_rqh]; g_rq[g_rqh].started = 1; have = 1; } Permit();
        if (!have) { Wait(1UL << sb); continue; }
        {
            NetResp r; char err[200] = "", q[1300], sid[16] = ""; int rc, vw = 0, vh = 0, mobile = 0; Tab *t;
            if (!strcmp(c.op, "closeid")) { memset(&r, 0, sizeof r); snprintf(q, sizeof q, "close?id=%s", c.q); rem_get(q, &r, err, sizeof err); if (r.body) net_free(&r); goto done; }
            Forbid(); t = rem_find(c.tab); if (t) { snprintf(sid, sizeof sid, "%s", t->rid); vw = t->rvw; vh = t->rvh; } Permit();
            if (!t) goto done;
            memset(&r, 0, sizeof r);
            if (!strcmp(c.op, "open")) snprintf(q, sizeof q, "open?%s&w=%d&h=%d&mobile=%d", c.q, vw, vh, mobile);
            else snprintf(q, sizeof q, "%s?id=%s%s%s", c.op, sid, c.q[0] ? "&" : "", c.q);
            rc = rem_get(q, &r, err, sizeof err);
            if (rc != 200 || !r.body) { Forbid(); t = rem_find(c.tab); if (t) { snprintf(t->rerr, sizeof t->rerr, "Page server: %s", err[0] ? err : (rc == 403 ? "wrong token" : "no answer")); t->rbusy = 0; } Permit(); if (r.body) net_free(&r); g_remDirty = 1; goto done_signal; }
            if (!strcmp(c.op, "hover"))
            {   char h[300]; jstr(r.body, "href", h, sizeof h); Forbid(); snprintf(g_rhover, sizeof g_rhover, "%s", h); g_rhoverNew = 1; Permit(); net_free(&r); g_remDirty = 1; goto done_signal; }
            {   char url[2048] = "", title[100] = "", id[16] = ""; int dh, sy, svw, svh; jstr(r.body, "id", id, sizeof id); jstr(r.body, "url", url, sizeof url); jstr(r.body, "title", title, sizeof title);
                dh = jnum(r.body, "docH", 0); sy = jnum(r.body, "scrollY", 0); svw = jnum(r.body, "vw", 0); svh = jnum(r.body, "vh", 0); net_free(&r);
                if (!strcmp(c.op, "open") && id[0]) { Forbid(); t = rem_find(c.tab); if (t) snprintf(t->rid, sizeof t->rid, "%s", id); Permit(); snprintf(sid, sizeof sid, "%s", id); }
                snprintf(q, sizeof q, "shot?id=%s&q=62", sid); memset(&r, 0, sizeof r); rc = rem_get(q, &r, err, sizeof err);
                { Img *im = (rc == 200 && r.body) ? img_decode((const unsigned char *)r.body, r.blen) : NULL;
                  if (r.body) net_free(&r);
                  Forbid(); t = rem_find(c.tab);
                  if (t) { if (im) { if (t->rnew) { Img *o = t->rnew; t->rnew = NULL; Permit(); img_free(o); Forbid(); t = rem_find(c.tab); } }
                           if (t) { if (im) t->rnew = im; else t->rerr[0] = 0; if (url[0]) snprintf(t->rurl, sizeof t->rurl, "%s", url); snprintf(t->rtitle, sizeof t->rtitle, "%s", title); t->rdocH = dh; t->rscrollY = sy; t->rstate = 1; t->rbusy = 0; t->rerr[0] = im ? 0 : t->rerr[0]; (void)svw; (void)svh; } else if (im) { Permit(); img_free(im); Forbid(); } }
                  else if (im) { Permit(); img_free(im); Forbid(); }
                  Permit(); }
            }
        done_signal: g_remDirty = 1; Signal(g_main, g_workMask);
        }
    done:
        Forbid(); if (g_rqn > 0) { g_rqh = (g_rqh + 1) % REMQ; g_rqn--; } Permit();
    }
}
static int rem_start(void)
{
    struct Process *p;
    if (g_remUp > 0) return 1; if (g_remUp < 0) return 0;
    rem_cfg();
    p = CreateNewProcTags(NP_Entry, (IPTR)RemWorker, NP_Name, (IPTR)"Meridien page client", NP_StackSize, 65536, NP_Priority, -3, NP_Cli, FALSE, NP_Output, 0, NP_CloseOutput, FALSE, NP_Input, 0, NP_CloseInput, FALSE, TAG_DONE);
    if (!p) return 0; { int w; for (w = 0; w < 200 && !g_remUp; w++) Delay(1); } return g_remUp > 0;
}
static void rem_open(int ti, const char *url)
{
    Tab *t = &tabs[ti]; char q[1200], enc[1050];
    if (!rem_start()) { snprintf(t->status, sizeof t->status, "Could not start the page client."); if (ti == cur) update_chrome(); return; }
    release_tab_doc(t); t->rem = 1; t->rtok = ++g_rtokseq; t->rid[0] = 0; t->rvw = g_pw > 100 ? g_pw : 1000; t->rvh = g_ph > 100 ? g_ph : 600; t->rbusy = 1; t->loading = 1;
    snprintf(t->url, sizeof t->url, "%s", url); snprintf(t->status, sizeof t->status, "Asking the page server for %s", url); t->scroll = t->target = 0;
    urlq(url, enc, sizeof enc); snprintf(q, sizeof q, "url=%s", enc); rem_push(t->rtok, "open", q);
    if (ti == cur) update_chrome(); set_busy();
}
static void rem_go(Tab *t, const char *url) { char q[1200], enc[1050]; urlq(url, enc, sizeof enc); snprintf(q, sizeof q, "url=%s", enc); t->rbusy = 1; t->loading = 1; snprintf(t->status, sizeof t->status, "Loading %s", url); rem_push(t->rtok, "nav", q); set_busy(); }
static void rem_apply(void)   /* main loop: take what the page client delivered */
{
    int i; static char lasth[300];
    g_remDirty = 0;
    for (i = 0; i < ntabs; i++)
    {
        Tab *t = &tabs[i]; Img *nw = NULL, *old = NULL; int st = 0; char url[2048], title[100], err[160];
        if (!t->rem) continue;
        Forbid(); nw = t->rnew; t->rnew = NULL; st = t->rstate; t->rstate = 0; snprintf(url, sizeof url, "%s", t->rurl); snprintf(title, sizeof title, "%s", t->rtitle); snprintf(err, sizeof err, "%s", t->rerr); Permit();
        if (nw) { old = t->rimg; t->rimg = nw; if (old) img_free(old); }
        if (st) { if (url[0]) snprintf(t->url, sizeof t->url, "%s", url); snprintf(t->title, sizeof t->title, "%s", title); t->rdocH = t->rdocH; t->loading = 0; t->status[0] = 0; if (i == cur) update_chrome(); }
        if (err[0] && !st) { t->loading = 0; snprintf(t->status, sizeof t->status, "%s", err); if (i == cur) update_chrome(); }
        if (i == cur && (nw || st)) redraw_page();
        if (i == cur && (g_pw != t->rvw || g_ph != t->rvh) && t->rid[0] && g_pw > 100 && g_ph > 100) { char q[60]; t->rvw = g_pw; t->rvh = g_ph; snprintf(q, sizeof q, "w=%d&h=%d", g_pw, g_ph); rem_push(t->rtok, "resize", q); }
    }
    if (g_rhoverNew) { char h[300]; Forbid(); snprintf(h, sizeof h, "%s", g_rhover); g_rhoverNew = 0; Permit(); { Tab *tc = &tabs[cur]; if (tc->rem && (h[0] || tc->rhov)) { if (h[0]) snprintf(tc->status, sizeof tc->status, "%s", h); else tc->status[0] = 0; tc->rhov = h[0] != 0; update_chrome(); } snprintf(lasth, sizeof lasth, "%s", h); } }
    set_busy();
}
static void rem_free(Tab *t)
{
    if (!t->rem) return;
    if (t->rid[0]) rem_push(0, "closeid", t->rid);
    Forbid(); { Img *a = t->rnew, *b = t->rimg; t->rnew = NULL; t->rimg = NULL; t->rem = 0; Permit(); if (a) img_free(a); if (b) img_free(b); }
}
static void rem_scroll(Tab *t, int dy) { char q[24]; snprintf(q, sizeof q, "dy=%d", dy); rem_push(t->rtok, "scroll", q); }
static int rem_event(Tab *t, struct IntuiMessage *im, LONG mx, LONG my, int inside, Object *obj, struct PVData *d)
{   /* returns 0 = not handled, 1 = handled (eat) */
    if (im->Class == IDCMP_RAWKEY)
    {
        UWORD code = im->Code; int up = (code & IECODE_UP_PREFIX) != 0; const char *key = NULL; (void)obj; code &= ~IECODE_UP_PREFIX;
        if (up) return 0;
        if ((code == RAWKEY_NM_WHEEL_UP || code == RAWKEY_NM_WHEEL_DOWN) && inside && !(im->Qualifier & (IEQUALIFIER_CONTROL | IEQUALIFIER_LCOMMAND | IEQUALIFIER_RCOMMAND)))
        { rem_scroll(t, code == RAWKEY_NM_WHEEL_UP ? -120 : 120); return 1; }
        if ((LONG)XGET(win, MUIA_Window_ActiveObject) == (LONG)addr) return 0;
        if (im->Qualifier & (IEQUALIFIER_LCOMMAND | IEQUALIFIER_RCOMMAND | IEQUALIFIER_CONTROL)) return 0;      /* shortcuts stay with the browser */
        if (code == 0x54 || code == 0x52) return 0;                                                          /* F5, F3 */
        switch (code)
        {
        case 0x4C: key = "ArrowUp"; break; case 0x4D: key = "ArrowDown"; break; case 0x4E: key = "ArrowRight"; break; case 0x4F: key = "ArrowLeft"; break;
        case 0x41: key = "Backspace"; break; case 0x44: case 0x43: key = "Enter"; break; case 0x42: key = (im->Qualifier & (IEQUALIFIER_LSHIFT | IEQUALIFIER_RSHIFT)) ? "Shift+Tab" : "Tab"; break;
        case 0x46: key = "Delete"; break; case 0x45: key = "Escape"; break;
        case RAWKEY_PAGEUP: key = "PageUp"; break; case RAWKEY_PAGEDOWN: key = "PageDown"; break; case RAWKEY_HOME: key = "Home"; break; case RAWKEY_END: key = "End"; break;
        }
        if (code == RAWKEY_PAGEDOWN || code == RAWKEY_PAGEUP) { rem_scroll(t, (code == RAWKEY_PAGEDOWN ? 1 : -1) * (g_ph * 9 / 10)); return 1; }   /* page keys always scroll, even when a field has the focus */
        if (key) { char q[40]; snprintf(q, sizeof q, "k=%s", key); rem_push(t->rtok, "key", q); return 1; }
        if (code >= 0x50 && code <= 0x5F) return 0;
        {
            struct InputEvent ie; char kb[16], txt[64], enc[200]; LONG n, k; size_t l = 0;
            memset(&ie, 0, sizeof ie); ie.ie_Class = IECLASS_RAWKEY; ie.ie_Code = code; ie.ie_Qualifier = im->Qualifier; ie.ie_EventAddress = im->IAddress ? *((APTR *)im->IAddress) : NULL;
            n = KeymapBase ? MapRawKey(&ie, kb, sizeof kb, NULL) : 0; if (n <= 0 || (unsigned char)kb[0] == 0x9B) return 0;
            for (k = 0; k < n && l < 30; k++) { unsigned char c = (unsigned char)kb[k]; if (c >= 32 && c != 127) { if (c < 128) txt[l++] = (char)c; else { txt[l++] = (char)(0xC0 | (c >> 6)); txt[l++] = (char)(0x80 | (c & 63)); } } }
            txt[l] = 0; if (!l) return 0;
            urlq(txt, enc, sizeof enc); { char q[260]; snprintf(q, sizeof q, "text=%s", enc); rem_push(t->rtok, "type", q); } return 1;
        }
    }
    if (im->Class == IDCMP_MOUSEBUTTONS)
    {
        UWORD code = im->Code;
        if (code == SELECTDOWN && inside) { d->pressed = 1; d->px = mx; d->py = my; set(win, MUIA_Window_ActiveObject, MUIV_Window_ActiveObject_None); return 1; }
        if (code == SELECTUP) { int was = d->pressed; d->pressed = 0; d->dragging = 0; if (was && inside) { char q[40]; snprintf(q, sizeof q, "x=%d&y=%d", (int)mx, (int)my); rem_push(t->rtok, "click", q); t->rbusy = 1; } return was ? 1 : 0; }
        return 0;
    }
    if (im->Class == IDCMP_MOUSEMOVE)
    {
        if (inside && !d->pressed) { char q[40]; snprintf(q, sizeof q, "x=%d&y=%d", (int)mx, (int)my); rem_push(t->rtok, "hover", q); }
        return 0;
    }
    return 0;
}

static void collect_jobs(void)
{
    fs_apply(); fj_pump(); fj_collect(); if (g_remDirty) rem_apply(); set_busy();
    if (g_relayout)
    {
        int q; g_relayout = 0;
        for (q = 0; q < ntabs; q++) if (tabs[q].doc) { tr("relayout tab %d begin", q); doc_relayout(tabs[q].doc, LVW); js_resized(tabs[q].doc); tr("relayout tab %d end", q); }
        redraw_page();
    }
    if (g_chromeNeed) { g_chromeNeed = 0; chrome_paint(); }
    int i; g_imgwait = 0;
    for (i = 0; i < MAXJOBS; i++)
    {
        Job *j = &jobs[i]; if (!j->used) continue;
        if (j->posted)
        {
            j->posted = 0;
            if (!j->orphan && j->tab >= 0 && j->tab < ntabs && tabs[j->tab].used && tabs[j->tab].gen == j->gen)
            {
                Tab *t = &tabs[j->tab]; Doc *d = j->doc;
                release_tab_doc(t); t->doc = d; t->job = i; t->loading = 0; t->scroll = t->target = 0; t->jsnext = d->jsrt ? 0 : -1; t->slowticks = 0; t->lastrestyle = ms_now(); if (j->tab == cur) schedule();
                snprintf(t->url, sizeof t->url, "%s", d->url); snprintf(t->title, sizeof t->title, "%s", d->title && *d->title ? d->title : t->url); t->status[0] = 0; if (j->blank) snprintf(t->status, sizeof t->status, "Nothing to show: this page needs JavaScript features Meridien does not have yet (about:console lists the errors).");
                hist_record(t->url, t->title); session_save();
                if (j->tab == cur) update_chrome(); else redraw_tabs();
                if (j->blank) j->blankrep = 1;                   /* the report replaces the page only once the loader has let go of it */
            }
            else { Doc *kill = NULL; Forbid(); j->orphan = 1; if (j->finished) { kill = j->doc; j->doc = NULL; } Permit(); if (kill) free_doc(kill); }
        }
        if (j->blankrep && j->finished)
        {
            j->blankrep = 0;
            if (!j->orphan && j->tab >= 0 && j->tab < ntabs && tabs[j->tab].used && tabs[j->tab].gen == j->gen && tabs[j->tab].doc == j->doc && j->doc)
            {
                size_t bl; char *bh;
                bh = blank_html(j->doc, &bl);
                if (bh) { char keep[2048]; snprintf(keep, sizeof keep, "%s", j->doc->url); j->doc = NULL; tab_set_local_page(j->tab, keep, bh, bl); free(bh); if (j->tab == cur) update_chrome(); else redraw_tabs(); }
            }
        }
        if (j->icondirty) { j->icondirty = 0; redraw_tabs(); }
        if (j->imgdirty)
        {
            long long nw = ms_now();
            if (j->orphan || j->tab >= ntabs || tabs[j->tab].doc != j->doc) j->imgdirty = 0;
            else if (nw - g_lastimg >= 400 + 3 * g_imgcost)                              /* relayout at most as often as the machine can afford */
            {
                j->imgdirty = 0; tr("img relayout begin"); doc_relayout(j->doc, LVW); tr("img relayout end"); g_lastimg = ms_now(); g_imgcost = g_lastimg - nw; if (j->tab == cur) redraw_page();
            }
            else g_imgwait = 1;
        }
        if (j->finished && j->orphan) { j->used = 0; }
    }
    set_busy();
}

/* ================================================================= smooth scroll + JS timers */
static struct MsgPort *tport; static struct timerequest *treq; static int tpend;
/* An aborted request is replied to the port, which sets the port's signal even though WaitIO removes the message: that stale signal must be cleared,
   otherwise the main loop believes the NEW timer request has finished, forgets it is in flight and later SendIO()s it a second time.
   Queuing one request twice corrupts timer.device's list - which is serviced from the interrupt: the whole system freezes. */
static void timer_stop(void) { if (tpend) { AbortIO((struct IORequest *)treq); WaitIO((struct IORequest *)treq); tpend = 0; } if (tport) SetSignal(0, 1UL << tport->mp_SigBit); }
static void timer_start(ULONG msec)
{
    if (!treq) return; timer_stop();
    treq->tr_node.io_Command = TR_ADDREQUEST; treq->tr_time.tv_secs = msec / 1000; treq->tr_time.tv_micro = (msec % 1000) * 1000;
    SendIO((struct IORequest *)treq); tpend = 1;
}
static void clamp_scroll(Tab *t)
{
    int max = t->doc ? MZ(t->doc->height) - g_ph : 0; if (max < 0) max = 0;
    if (t->target > max) t->target = max; if (t->target < 0) t->target = 0;
    if (t->scroll > max) t->scroll = max; if (t->scroll < 0) t->scroll = 0;
}
static void find_scan(Tab *t)
{
    g_fn = 0; g_fdoc = NULL;
    if (t->doc && g_find[0]) { g_fn = doc_find_all(t->doc, g_find, g_fx, g_fy, g_fw, g_fh, FMAX); if (g_fn > FMAX) g_fn = FMAX; g_fdoc = t->doc; g_fnops = t->doc->nops; g_fheight = t->doc->height; }
}
static void blend_box(u32 *b, int w, int h, int x, int y, int bw, int bh, u32 c)
{
    int i, j, a = (int)(c >> 24), x1 = x + bw, y1 = y + bh; if (x < 0) x = 0; if (y < 0) y = 0; if (x1 > w) x1 = w; if (y1 > h) y1 = h;
    for (j = y; j < y1; j++) for (i = x; i < x1; i++)
    { u32 s = b[(size_t)j * w + i]; b[(size_t)j * w + i] = 0xFF000000u | ((((c >> 16) & 255) * a + ((s >> 16) & 255) * (255 - a)) / 255) << 16 | ((((c >> 8) & 255) * a + ((s >> 8) & 255) * (255 - a)) / 255) << 8 | (((c & 255) * a + (s & 255) * (255 - a)) / 255); }
}
static void find_refresh(int jump)
{
    Tab *t = T(); char m[80];
    find_scan(t);
    if (g_fcur >= g_fn) g_fcur = 0; if (g_fcur < 0) g_fcur = g_fn > 0 ? g_fn - 1 : 0;
    if (jump && g_fn > 0) { t->target = MZ(g_fy[g_fcur]) - g_ph / 3; clamp_scroll(t); schedule(); }
    if (g_find[0]) { if (g_fn > 0) snprintf(m, sizeof m, "Match %d of %d%s", g_fcur + 1, g_fn, g_fn >= FMAX ? "+" : ""); else snprintf(m, sizeof m, "No match for \"%.50s\"", g_find); set_text(status, m); }
    redraw_page();
}
static void zoom_to(int z)
{
    int q; char m[40]; Tab *t = T(); int oldz = mer_zoom; long long centre;
    if (z < 30) z = 30; if (z > 400) z = 400; if (z == oldz) return;
    centre = t->doc ? (long long)(t->scroll + g_ph / 2) * 100 / oldz : 0;            /* the document point in the middle of the view stays there */
    mer_zoom = z;
    for (q = 0; q < ntabs; q++) if (tabs[q].doc) doc_relayout(tabs[q].doc, LVW);
    if (t->doc) { t->scroll = t->target = (int)(centre * z / 100) - g_ph / 2; clamp_scroll(t); }
    if (g_find[0]) find_scan(t);
    snprintf(m, sizeof m, "Zoom %d%%", z); set_text(status, m); redraw_page();
}
/* full screen: the page fills the window, the window fills the screen; a notice explains how to leave (like Firefox) */
static int g_fsreq = -1; static char g_fsreqmsg[200];
static void set_fullscreen(int on, const char *who)      /* asked for from event handlers: done later from the main loop, never while MUI is inside the window */
{
    g_fsreq = on; snprintf(g_fsreqmsg, sizeof g_fsreqmsg, "%s", who ? who : ""); Signal(g_main, g_workMask);
}
static void fs_apply(void)
{
    Tab *t = T(); int on = g_fsreq; const char *who = g_fsreqmsg; g_fsreq = -1;
    if (on < 0 || on == g_full) return; g_full = on;
    if (t->doc && t->doc->jsrt) t->jsnext = 0;
    if (t->doc) t->doc->fs_on = on;
    set(tabbar, MUIA_ShowMe, !on); set(addrRow, MUIA_ShowMe, !on); set(status, MUIA_ShowMe, !on); if (on) set(findBar, MUIA_ShowMe, FALSE);
    set(win, MUIA_Window_Open, FALSE);
    if (on) { set(win, MUIA_Window_LeftEdge, 0); set(win, MUIA_Window_TopEdge, 0); set(win, MUIA_Window_Width, MUIV_Window_Width_Screen(100)); set(win, MUIA_Window_Height, MUIV_Window_Height_Screen(100)); }
    else { set(win, MUIA_Window_LeftEdge, MUIV_Window_LeftEdge_Centered); set(win, MUIA_Window_TopEdge, MUIV_Window_TopEdge_Centered); set(win, MUIA_Window_Width, MUIV_Window_Width_Screen(78)); set(win, MUIA_Window_Height, MUIV_Window_Height_Screen(80)); }
    set(miJS, MUIA_Menuitem_Checked, g_jsDefault ? TRUE : FALSE);
    set(win, MUIA_Window_Open, TRUE);
    set(win, MUIA_Window_ActiveObject, MUIV_Window_ActiveObject_None);
    if (on) { snprintf(g_fsmsg, sizeof g_fsmsg, "%s  -  press Esc to exit full screen", who && *who ? who : "Meridien is now full screen"); g_fsbanner = ms_now() + 4500; }
    else g_fsbanner = ms_now() + 1;
    g_relayout = 1; Signal(g_main, g_workMask); redraw_page(); schedule();
}
static void fs_host(Tab *t, char *out, size_t n)
{
    const char *u = t->url, *h = strstr(u, "://"); size_t i = 0; out[0] = 0; if (!h) return; h += 3; if (!strncmp(h, "www.", 4)) h += 4;
    while (h[i] && h[i] != '/' && h[i] != ':' && i + 60 < n) { out[i] = h[i]; i++; } out[i] = 0;
}
static void check_fs(Tab *t)
{
    int w; if (!t->doc || !t->doc->fs_want) return;
    w = t->doc->fs_want; t->doc->fs_want = 0;
    if (w == 1) { char h[100], m[200]; fs_host(t, h, sizeof h); snprintf(m, sizeof m, "%s has put Meridien in full screen", h[0] ? h : "This page"); set_fullscreen(1, m); }
    else set_fullscreen(0, NULL);
    t->jsnext = 0;
}
static void schedule(void)
{
    Tab *t = T(); int want = 0;
    if (t->scroll != t->target) want = 33;      /* 30 frames a second: every frame is a full-screen blit, 60 was more than the display path could take */
    else if (t->doc && t->doc->jsrt && t->jsnext >= 0) { want = t->jsnext < 16 ? 16 : (t->jsnext > 1000 ? 1000 : t->jsnext); }
    if (g_imgwait && (!want || want > 300)) want = 300;
    if (g_fsbanner && (!want || want > 150)) want = 150;
    if (want) timer_start((ULONG)want); else timer_stop();
}
static void scroll_by(int dy) { Tab *t = T(); t->target += dy; clamp_scroll(t); if (opt("NOSMOOTH")) { t->scroll = t->target; redraw_page(); } schedule(); }
static void scroll_to(int y) { Tab *t = T(); t->target = y; clamp_scroll(t); schedule(); }
static void on_tick(void)
{
    Tab *t = T(); struct timeval now; long long el; int redraw = 0;
    gettimeofday(&now, NULL); el = (long long)(now.tv_sec - g_last.tv_sec) * 1000 + (now.tv_usec - g_last.tv_usec) / 1000; g_last = now; if (el < 0) el = 0; if (el > 1000) el = 1000;
    if (t->scroll != t->target)
    {
        int diff = t->target - t->scroll, step = diff * 5 / 10; if (step == 0) step = diff > 0 ? 1 : -1;
        if (abs(diff) <= 2) t->scroll = t->target; else t->scroll += step;
        redraw = 1;
    }
    if (t->doc && t->doc->scroll_set) { t->doc->scroll_set = 0; t->target = t->doc->scroll_req * mer_zoom / 100; clamp_scroll(t); t->scroll = t->target; redraw = 1; }
    if (t->doc && !t->doc->jsrt) t->doc->scrolly = t->scroll * 100 / mer_zoom;          /* hit-testing of fixed and sticky boxes needs the scroll position on every page */
    if (t->doc && t->doc->jsrt) { int sy = t->scroll * 100 / mer_zoom; if (sy != t->doc->scrolly && !t->doc->scroll_set) { t->doc->scrolly = sy; if (t->jsnext >= 0) js_scrolled(t->doc); } }
    if (g_imgwait) collect_jobs();
    if (t->doc && t->doc->jsrt && t->jsnext >= 0 && mem_free_mb() < 24) { t->jsnext = -1; set_text(status, "Low memory - page scripts stopped."); }
    if (t->doc && t->doc->jsrt && t->jsnext >= 0)
    {
        long long nw = ms_now();
        { long long tn = ms_now(); int lg = tn - g_lastjslog > 500; if (lg) { g_lastjslog = tn; tr("js_tick begin"); } t->jsnext = js_tick(t->doc, (int)el); if (lg) tr("js_tick end next=%d", t->jsnext); }
        check_fs(t);
        if (pump_nav(t)) return;
        { long long spent = ms_now() - nw; if (spent > 200) { if (++t->slowticks >= 3) { t->jsnext = -1; set_text(status, "This page's scripts are too heavy for this machine - paused."); } else if (t->jsnext < 0 || t->jsnext < 400) t->jsnext = 400; } else if (spent < 120) t->slowticks = 0; }
        if (t->doc->repaint) { t->doc->repaint = 0; redraw = 1; }
        if (t->doc->dirty)
        {
            if (nw - t->lastrestyle >= 250 + 3 * g_restylecost) { doc_restyle(t->doc, LVW); if (doc_refresh_svgs(t->doc)) doc_relayout(t->doc, LVW); t->lastrestyle = ms_now(); g_restylecost = t->lastrestyle - nw; clamp_scroll(t); redraw = 1; }
            else if (t->jsnext < 0 || t->jsnext > 250) t->jsnext = 250;          /* restyle at most 4 times a second */
        }
    }
    if (g_fsbanner && ms_now() >= g_fsbanner) { g_fsbanner = 0; redraw = 1; }
    if (redraw) redraw_page();
    schedule();
}

/* ================================================================= PageView (the engine's canvas) */
#define MUIA_PV_Dummy (TAG_USER | 0x5b000000)
static struct MUI_CustomClass *PVCl, *TBCl, *BtCl, *GXCl, *TXCl;

static int sb_geom(Tab *t, int *ty, int *th)
{
    int H = g_ph, D = t->doc ? MZ(t->doc->height) : 0, max;
    if (!t->doc || D <= H) return 0;
    *th = H * H / D; if (*th < 36) *th = 36; max = D - H; *ty = (int)((long long)t->scroll * (H - *th) / max); return 1;
}
static void compute_dark(Object *obj)
{
    ULONG rgb[3]; struct Screen *scr = _screen(obj);
    if (!scr) return;
    GetRGB32(scr->ViewPort.ColorMap, _pens(obj)[MPEN_BACKGROUND], 1, rgb);
    if (_font(obj) && _font(obj)->tf_YSize >= 8) g_fpx = _font(obj)->tf_YSize;
    g_dark = (((rgb[0] >> 24) * 30 + (rgb[1] >> 24) * 59 + (rgb[2] >> 24) * 11) / 100) < 110;
    if (!g_dark)                                  /* a dark Zune set-up often keeps a mid-grey window pen but lights the text: light text means dark mode */
    {
        ULONG tr[3]; GetRGB32(scr->ViewPort.ColorMap, _pens(obj)[MPEN_TEXT], 1, tr);
        if ((((tr[0] >> 24) * 30 + (tr[1] >> 24) * 59 + (tr[2] >> 24) * 11) / 100) > 170) g_dark = 1;
    }
    th_load();
}

static void open_link(const char *href, int newtab)
{
    char abs[2048]; Tab *t = T();
    if (!href || !*href) return;
    if (!strncasecmp(href, "javascript:", 11) || !strncasecmp(href, "mailto:", 7) || !strncasecmp(href, "tel:", 4)) return;
    if (href[0] == '#') return;
    url_resolve(t->doc ? t->doc->url : t->url, href, abs, sizeof abs);
    if (newtab) { int keep = cur; tab_new(abs); cur = keep; update_chrome(); }
    else navigate_url(cur, abs, 1);
}

/* ---- form controls: clicking, typing, submitting ---- */
static int pump_nav(Tab *t)
{
    char url[2048], m[8], body[4096];
    if (!t->doc || !t->doc->jsrt || !js_take_nav(t->doc, url, sizeof url, m, body, sizeof body)) return 0;
    navigate_ex((int)(t - tabs), url, 1, strcmp(m, "POST") ? NULL : body, strcmp(m, "POST") ? 0 : strlen(body)); return 1;
}
static void submit_form(MNode *src)
{
    Tab *t = T(); char url[2048], m[8], body[4096];
    if (t->doc && t->doc->jsrt) { MNode *f = doc_form_of(src); if (f && js_fire(t->doc, f, "submit")) { pump_nav(t); return; } }      /* a page's submit handler can cancel the native submit */
    if (t->doc && doc_form_submit(t->doc, src, url, sizeof url, m, body, sizeof body)) { t->doc->focus = NULL; navigate_ex(cur, url, 1, strcmp(m, "POST") ? NULL : body, strlen(body)); }
}
static void control_click(Tab *t, MNode *ctl)
{
    int k = ctl_kind(ctl); Doc *d = t->doc;
    if (k == CTL_TEXT || k == CTL_TEXTAREA) { d->focus = ctl; d->focus_pos = -1; set(win, MUIA_Window_ActiveObject, MUIV_Window_ActiveObject_None); }
    else if (k == CTL_CHECK || k == CTL_RADIO) { doc_toggle_check(d, ctl); if (d->jsrt) js_fire(d, ctl, "change"); d->focus = NULL; }
    else if (k == CTL_SELECT) { d->popup = d->popup == ctl ? NULL : ctl; d->focus = NULL; }                           /* the drop-down list opens under the control */
    else if (k == CTL_SUBMIT) { submit_form(ctl); return; }
    else d->focus = NULL;
    doc_relayout(d, LVW); redraw_page();
}
/* ---- the real AROS clipboard (clipboard.device, FTXT/CHRS) ---- */
#ifndef ID_FTXT
#define ID_FTXT MAKE_ID('F','T','X','T')
#endif
#ifndef ID_CHRS
#define ID_CHRS MAKE_ID('C','H','R','S')
#endif
struct Library *IFFParseBase;
static void clip_put(const char *txt, int n)
{
    struct IFFHandle *iff; if (n <= 0) return;
    if (!IFFParseBase) IFFParseBase = OpenLibrary((CONST_STRPTR)"iffparse.library", 37); if (!IFFParseBase) return;
    iff = AllocIFF(); if (!iff) return;
    iff->iff_Stream = (IPTR)OpenClipboard(0);
    if (iff->iff_Stream)
    {
        InitIFFasClip(iff);
        if (!OpenIFF(iff, IFFF_WRITE))
        {
            if (!PushChunk(iff, ID_FTXT, ID_FORM, IFFSIZE_UNKNOWN)) { if (!PushChunk(iff, 0, ID_CHRS, IFFSIZE_UNKNOWN)) { WriteChunkBytes(iff, (APTR)txt, n); PopChunk(iff); } PopChunk(iff); }
            CloseIFF(iff);
        }
        CloseClipboard((struct ClipboardHandle *)iff->iff_Stream);
    }
    FreeIFF(iff);
}
static int clip_get(char *out, int max)
{
    struct IFFHandle *iff; int n = 0; if (max < 2) return 0;
    if (!IFFParseBase) IFFParseBase = OpenLibrary((CONST_STRPTR)"iffparse.library", 37); if (!IFFParseBase) return 0;
    iff = AllocIFF(); if (!iff) return 0;
    iff->iff_Stream = (IPTR)OpenClipboard(0);
    if (iff->iff_Stream)
    {
        InitIFFasClip(iff);
        if (!OpenIFF(iff, IFFF_READ))
        {
            if (!StopChunk(iff, ID_FTXT, ID_CHRS) && !ParseIFF(iff, IFFPARSE_SCAN))
            { struct ContextNode *cn = CurrentChunk(iff); if (cn && cn->cn_ID == ID_CHRS) { LONG r = ReadChunkBytes(iff, out, max - 1); if (r > 0) n = (int)r; } }
            CloseIFF(iff);
        }
        CloseClipboard((struct ClipboardHandle *)iff->iff_Stream);
    }
    FreeIFF(iff); out[n] = 0; return n;
}
static char g_clip[1800];
static void utf8_add(char *buf, size_t *l, unsigned c)
{
    if (c < 0x80) buf[(*l)++] = (char)c;
    else if (c < 0x800) { buf[(*l)++] = (char)(0xC0 | (c >> 6)); buf[(*l)++] = (char)(0x80 | (c & 63)); }
}
static int form_key(Tab *t, struct IntuiMessage *im, UWORD code)
{
    Doc *d = t->doc; MNode *f = d->focus; int kind = ctl_kind(f), changed = 0; char *v, *nv; size_t l, add = 0; char ins[16];
    if (code == 0x45) { d->focus = NULL; doc_relayout(d, LVW); redraw_page(); return 1; }                            /* Esc */
    if (code == 0x42)                                                                                                 /* Tab */
    {
        MNode *nx = doc_next_control(d, f, (im->Qualifier & (IEQUALIFIER_LSHIFT | IEQUALIFIER_RSHIFT)) ? -1 : 1);
        if (nx) { d->focus = nx; d->focus_pos = -1; } doc_relayout(d, LVW); redraw_page(); return 1;
    }
    if (code == 0x4C || code == 0x4D || (code >= 0x50 && code <= 0x5F)) return 0;   /* up/down/function keys: leave to the page; Delete: ignored */
    if (code == 0x4E || code == 0x4F || code == 0x46 || code == 0x70 || code == 0x71)                                  /* right / left / Delete / (Home, End on some keymaps) */
    {
        char *cv = ctl_value(f); int len, p;
        if (!cv) return 1; len = (int)strlen(cv); p = (d->focus_pos < 0 || d->focus_pos > len) ? len : d->focus_pos;
        if (code == 0x4F) { if (p > 0) { p--; while (p > 0 && (cv[p] & 0xC0) == 0x80) p--; } }
        else if (code == 0x4E) { if (p < len) { p++; while (p < len && (cv[p] & 0xC0) == 0x80) p++; } }
        else if (code == 0x46) { if (p < len) { int e = p + 1; while (e < len && (cv[e] & 0xC0) == 0x80) e++; memmove(cv + p, cv + e, len - e + 1); doc_set_value(d, f, cv); if (d->jsrt) js_fire(d, f, "input"); } }
        else if (code == 0x70) p = 0; else p = len;
        d->focus_pos = p; free(cv); doc_relayout(d, LVW); redraw_page(); return 1;
    }
    if (im->Qualifier & (IEQUALIFIER_CONTROL | IEQUALIFIER_LCOMMAND | IEQUALIFIER_RCOMMAND))
    {
        char *cv = ctl_value(f); int ok = 0;
        if (cv && (code == 0x33 || code == 0x21 || code == 0x34))                                                     /* Ctrl+C / X / V (raw keys C, X, V) */
        {
            int len = (int)strlen(cv), p = (d->focus_pos < 0 || d->focus_pos > len) ? len : d->focus_pos;
            if (code == 0x33 || code == 0x21) { snprintf(g_clip, sizeof g_clip, "%s", cv); clip_put(g_clip, (int)strlen(g_clip)); if (code == 0x21) { cv[0] = 0; p = 0; ok = 1; } }
            else { int cl2; { char tmpc[1800]; if (clip_get(tmpc, sizeof tmpc) > 0) snprintf(g_clip, sizeof g_clip, "%s", tmpc); } cl2 = (int)strlen(g_clip); if (cl2 && len + cl2 < 1800) { char *nv2 = (char *)malloc(len + cl2 + 1); if (nv2) { memcpy(nv2, cv, p); memcpy(nv2 + p, g_clip, cl2); memcpy(nv2 + p + cl2, cv + p, len - p + 1); free(cv); cv = nv2; p += cl2; ok = 1; } } }
            if (ok) { doc_set_value(d, f, cv); d->focus_pos = p; if (d->jsrt) js_fire(d, f, "input"); doc_relayout(d, LVW); redraw_page(); }
            free(cv); return 1;
        }
        free(cv); return 0;
    }
    if (code == 0x44 || code == 0x43)                                                                                 /* Enter */
    {
        if (kind == CTL_TEXTAREA)
        {   /* a one-row textarea inside a form is a search box (Google): Enter submits it, as the page's own script would do */
            const char *rw = node_attr(f, "rows"); if (rw && atoi(rw) <= 1 && doc_form_of(f)) { submit_form(f); return 1; }
            ins[0] = '\n'; add = 1;
        }
        else { submit_form(f); return 1; }
    }
    else if (code != 0x41)
    {
        struct InputEvent ie; char kb[16]; LONG n, q;
        memset(&ie, 0, sizeof ie); ie.ie_Class = IECLASS_RAWKEY; ie.ie_Code = code; ie.ie_Qualifier = im->Qualifier; ie.ie_EventAddress = im->IAddress ? *((APTR *)im->IAddress) : NULL;
        n = KeymapBase ? MapRawKey(&ie, kb, sizeof kb, NULL) : 0;
        if (n <= 0 || (unsigned char)kb[0] == 0x9B) return 1;
        for (q = 0; q < n && add < 12; q++) { unsigned char c = (unsigned char)kb[q]; if (c >= 32 && c != 127) utf8_add(ins, &add, c); }
        if (!add) return 1;
    }
    v = ctl_value(f); if (!v) return 1; l = strlen(v);
    { size_t p = (d->focus_pos < 0 || (size_t)d->focus_pos > l) ? l : (size_t)d->focus_pos;
      if (code == 0x41) { if (p > 0) { size_t s = p - 1; while (s > 0 && (((unsigned char)v[s]) & 0xC0) == 0x80) s--; memmove(v + s, v + p, l - p + 1); p = s; changed = 1; } }
      else if (l < 1800) { nv = (char *)malloc(l + add + 1); if (nv) { memcpy(nv, v, p); memcpy(nv + p, ins, add); memcpy(nv + p + add, v + p, l - p + 1); free(v); v = nv; p += add; changed = 1; } }
      d->focus_pos = (int)p; }
    if (changed) { doc_set_value(d, f, v); if (d->jsrt) js_fire(d, f, "input"); doc_relayout(d, LVW); redraw_page(); }
    free(v); return 1;
}

static IPTR PVHandle(struct IClass *cl, Object *obj, struct MUIP_HandleEvent *m)
{
    struct PVData *d = (struct PVData *)INST_DATA(cl, obj); struct IntuiMessage *im = m->imsg; Tab *t = T(); LONG mx, my; int inside;
    if (!im) return 0;
    mx = im->MouseX - _mleft(obj); my = im->MouseY - _mtop(obj);
    if (t->doc && !t->doc->jsrt) t->doc->scrolly = t->scroll * 100 / mer_zoom;
    inside = mx >= 0 && my >= 0 && mx < _mwidth(obj) && my < _mheight(obj);
    if (t->rem && rem_event(t, im, mx, my, inside, obj, d)) return MUI_EventHandlerRC_Eat;
    if (im->Class == IDCMP_RAWKEY)
    {
        UWORD code = im->Code; int up = (code & IECODE_UP_PREFIX) != 0; code &= ~IECODE_UP_PREFIX;
        if (up) return 0;
        if (t->doc && (im->Qualifier & (IEQUALIFIER_LCOMMAND | IEQUALIFIER_RCOMMAND | IEQUALIFIER_CONTROL)) && !t->doc->focus)
        {
            if (code == 0x20) { doc_sel_all(t->doc); redraw_page(); return MUI_EventHandlerRC_Eat; }                 /* Ctrl+A */
            if (code == 0x33 && t->doc->sel_on) { char *st = doc_sel_text(t->doc); if (st) { clip_put(st, (int)strlen(st)); free(st); } return MUI_EventHandlerRC_Eat; }   /* Ctrl+C */
        }
        if (code == 0x42 && (im->Qualifier & IEQUALIFIER_CONTROL)) { tab_step((im->Qualifier & (IEQUALIFIER_LSHIFT | IEQUALIFIER_RSHIFT)) ? -1 : 1); return MUI_EventHandlerRC_Eat; }     /* Ctrl+Tab, Ctrl+Shift+Tab */
        if (code == 0x54) { reload(); return MUI_EventHandlerRC_Eat; }                                                           /* F5 */
        if (code == 0x52 && g_find[0]) { g_fcur += (im->Qualifier & (IEQUALIFIER_LSHIFT | IEQUALIFIER_RSHIFT)) ? -1 : 1; find_refresh(1); return MUI_EventHandlerRC_Eat; }   /* F3 / Shift+F3: next / previous match */
        if ((code == RAWKEY_NM_WHEEL_UP || code == RAWKEY_NM_WHEEL_DOWN) && inside && (im->Qualifier & (IEQUALIFIER_CONTROL | IEQUALIFIER_LCOMMAND | IEQUALIFIER_RCOMMAND)))
        { zoom_to(mer_zoom + (code == RAWKEY_NM_WHEEL_UP ? 1 : -1) * (mer_zoom >= 200 ? 50 : 10)); return MUI_EventHandlerRC_Eat; }      /* Ctrl+wheel zooms (as Odyssey does) */
        if (code == RAWKEY_NM_WHEEL_UP && inside) { scroll_by(-110); return MUI_EventHandlerRC_Eat; }
        if (code == RAWKEY_NM_WHEEL_DOWN && inside) { scroll_by(110); return MUI_EventHandlerRC_Eat; }
        if (code == 0x45 && g_full) { set_fullscreen(0, NULL); return MUI_EventHandlerRC_Eat; }                 /* Esc leaves full screen */
        if (t->doc && t->doc->focus && (LONG)XGET(win, MUIA_Window_ActiveObject) != (LONG)addr) { if (form_key(t, im, code)) return MUI_EventHandlerRC_Eat; }
        if ((LONG)XGET(win, MUIA_Window_ActiveObject) == (LONG)addr) return 0;
        switch (code)
        {
        case RAWKEY_DOWN: scroll_by(60); return MUI_EventHandlerRC_Eat;
        case RAWKEY_UP: scroll_by(-60); return MUI_EventHandlerRC_Eat;
        case RAWKEY_PAGEDOWN: scroll_by(g_ph - 60); return MUI_EventHandlerRC_Eat;
        case RAWKEY_PAGEUP: scroll_by(-(g_ph - 60)); return MUI_EventHandlerRC_Eat;
        case RAWKEY_HOME: scroll_to(0); return MUI_EventHandlerRC_Eat;
        case RAWKEY_END: scroll_to(1 << 28); return MUI_EventHandlerRC_Eat;
        case 0x40: scroll_by((im->Qualifier & (IEQUALIFIER_LSHIFT | IEQUALIFIER_RSHIFT)) ? -(g_ph - 60) : g_ph - 60); return MUI_EventHandlerRC_Eat;   /* space */
        }
        return 0;
    }
    if (im->Class == IDCMP_MOUSEBUTTONS)
    {
        UWORD code = im->Code;
        if (code == SELECTDOWN && inside)
        {
            int ty, th; d->pressed = 1; d->px = mx; d->py = my; set(win, MUIA_Window_ActiveObject, MUIV_Window_ActiveObject_None);
            if (t->doc && !t->doc->popup && !(mx >= _mwidth(obj) - 16)) doc_sel_start(t->doc, mx * 100 / mer_zoom, (my + t->scroll) * 100 / mer_zoom);
            if (sb_geom(t, &ty, &th) && mx >= _mwidth(obj) - 16) { d->dragging = 1; d->dragoff = (my >= ty && my < ty + th) ? my - ty : th / 2; if (my < ty || my >= ty + th) { int max = t->doc->height - g_ph; t->scroll = t->target = (int)((long long)(my - th / 2) * max / (g_ph - th)); clamp_scroll(t); redraw_page(); } }
            return MUI_EventHandlerRC_Eat;
        }
        if (code == SELECTUP)
        {
            int was = d->pressed, drag = d->dragging; d->pressed = 0; d->dragging = 0;
            if (was && !drag && inside && t->doc && abs(mx - d->px) < 6 && abs(my - d->py) < 6)
            {
                doc_sel_clear(t->doc);
                int dx = mx * 100 / mer_zoom, dy = (my + t->scroll) * 100 / mer_zoom; const char *href = doc_link_at(t->doc, dx, dy); MNode *n = doc_node_at(t->doc, dx, dy); int prevented = 0;
                if (t->doc->popup)
                {   MNode *chg = NULL; int inside = doc_popup_click(t->doc, dx, dy, &chg);
                    if (inside || !doc_node_at(t->doc, dx, dy) || doc_control_at(t->doc, dx, dy) != t->doc->popup) { t->doc->popup = NULL; if (chg && t->doc->jsrt) js_fire(t->doc, chg, "change"); doc_relayout(t->doc, LVW); redraw_page(); }
                    if (inside) goto mer_click_done;
                }
                if (n && t->doc->jsrt) { prevented = js_fire(t->doc, n, "click"); check_fs(t); if (t->doc->dirty) { doc_restyle(t->doc, LVW); t->lastrestyle = ms_now(); clamp_scroll(t); redraw_page(); } t->jsnext = 0; schedule(); }
                if (prevented)
                {   /* a page's click handler cancelling the click does not stop a text box taking the caret (focus happens on press, not on click) */
                    MNode *tc = doc_control_at(t->doc, dx, dy); int tk = tc ? ctl_kind(tc) : 0;
                    if (tc && (tk == CTL_TEXT || tk == CTL_TEXTAREA)) control_click(t, tc);
                }
                if (!prevented)
                {
                    MNode *ctl = doc_control_at(t->doc, dx, dy);
                    if (ctl) control_click(t, ctl);
                    else { if (t->doc->focus) { t->doc->focus = NULL; doc_relayout(t->doc, LVW); redraw_page(); } if (href) open_link(href, 0); }
                }
                pump_nav(t);                                  /* the page's own click handler may have set location or submitted a form */
                mer_click_done: ;
            }
            return was ? MUI_EventHandlerRC_Eat : 0;
        }
        if (code == MIDDLEDOWN && inside && t->doc && !doc_link_at(t->doc, mx * 100 / mer_zoom, (my + t->scroll) * 100 / mer_zoom))
        { d->mscroll = 1; d->mlast = my; return MUI_EventHandlerRC_Eat; }                 /* middle button on a non-link: drag the page */
        if (code == MIDDLEUP && d->mscroll) { d->mscroll = 0; return MUI_EventHandlerRC_Eat; }
        if (code == MIDDLEUP && inside && t->doc)
        {
            const char *href = doc_link_at(t->doc, mx * 100 / mer_zoom, (my + t->scroll) * 100 / mer_zoom); if (href) { open_link(href, 1); return MUI_EventHandlerRC_Eat; }
        }
        return 0;
    }
    if (im->Class == IDCMP_MOUSEMOVE)
    {
        if (d->mscroll && t->doc) { scroll_by(d->mlast - my); d->mlast = my; return MUI_EventHandlerRC_Eat; }
        if (d->dragging && t->doc)
        {
            int ty, th; if (sb_geom(t, &ty, &th)) { int max = MZ(t->doc->height) - g_ph; t->scroll = t->target = (int)((long long)(my - d->dragoff) * max / (g_ph - th)); clamp_scroll(t); redraw_page(); }
            return MUI_EventHandlerRC_Eat;
        }
        if (d->pressed && !d->dragging && t->doc && (abs(mx - d->px) >= 6 || abs(my - d->py) >= 6 || t->doc->sel_on))
        {   doc_sel_extend(t->doc, mx * 100 / mer_zoom, (my + t->scroll) * 100 / mer_zoom); redraw_page(); }
        if (inside && t->doc)
        {
            const char *href = doc_link_at(t->doc, mx * 100 / mer_zoom, (my + t->scroll) * 100 / mer_zoom); static char last[300];
            if (href) { char abs[2048]; url_resolve(t->doc->url, href, abs, sizeof abs); if (strncmp(last, abs, sizeof last - 1)) { snprintf(last, sizeof last, "%s", abs); set_text(status, abs); } }
            else if (last[0]) { last[0] = 0; set_text(status, t->loading ? "Loading..." : ram_ready()); }
        }
    }
    return 0;
}

/* ================================================================= SanpOS glass chrome
   The tab strip, the toolbar and the status bar are drawn here as one soft glass surface: the Zune/theme colour, lightly tinted with the colours of
   the page edge next to it (sampled while the page is painted), with a pale sheen, rounded pills and Open Sans. Everything is composed in a small
   32-bit buffer and written to the window once, like the page itself; the tint is sampled sparsely and the bars only redraw when it really changes. */
#define GW 48
static u32 g_tcol[GW], g_bcol[GW]; static int g_tval, g_barsDirty, g_topY0, g_topY1, g_wx0, g_ww;
static u32 *g_gb; static LONG g_gbcap; static u32 g_colb[4096];
static u32 pen_rgb(struct Screen *scr, UWORD pen)
{
    ULONG t[3]; if (!scr) return 0x808080;
    GetRGB32(scr->ViewPort.ColorMap, pen, 1, t); return ((t[0] >> 24) << 16) | ((t[1] >> 24) << 8) | (t[2] >> 24);
}
static int c_lum(u32 c) { return (int)((((c >> 16) & 255) * 30 + ((c >> 8) & 255) * 59 + (c & 255) * 11) / 100); }
typedef struct { u32 base, fg, accent, pill, edge; int dark; } Chr;
static u32 tint_adj(u32 c, int dark) { return dark ? th_mix(c, 0x000000, 78) : th_mix(c, 0xFFFFFF, 30); }   /* frosted: a touch darker on dark themes, a touch paler on light ones */
static u32 bar_avg(int bottom)                  /* the average of the page-edge colours this bar sits against */
{
    const u32 *s = bottom ? g_bcol : g_tcol; unsigned r = 0, g = 0, b = 0; int i;
    for (i = 0; i < GW; i++) { r += (s[i] >> 16) & 255; g += (s[i] >> 8) & 255; b += s[i] & 255; }
    return ((r / GW) << 16) | ((g / GW) << 8) | (b / GW);
}
static Chr chr_get(Object *obj)                  /* the bar colour comes from the page pixels right next to it; the theme only gives the fallback and the accent */
{
    Theme th = th_now(); Chr c; UWORD *pn = _pens(obj); struct Screen *sc = _screen(obj); u32 neutral = th.chrome ? th.chrome : ((g_tdark || g_dark) ? 0x232832u : 0xF1F3F7u);
    c.base = neutral; c.accent = th.acc ? th.acc : pen_rgb(sc, pn[MPEN_FILL]);
    if (g_tval && g_tint) c.base = th_mix(neutral, tint_adj(bar_avg(obj == status), g_tdark || g_dark), g_tint == 2 ? 90 : 65);
    c.fg = c_lum(c.base) < 140 ? 0xF2F4F8 : 0x1D2330;                                  /* always readable on whatever the page puts behind the glass */
    if (abs(c_lum(c.accent) - c_lum(c.base)) < 40) c.accent = c_lum(c.base) < 128 ? 0x7AA7FF : 0x2F6FED;
    c.dark = c_lum(c.base) < 110;
    c.pill = c.dark ? th_mix(c.base, 0xFFFFFF, 11) : th_mix(c.base, 0xFFFFFF, 72);
    c.edge = c.dark ? th_mix(c.base, 0xFFFFFF, 20) : th_mix(c.base, 0x000000, 13);
    return c;
}
static u32 *gbuf(int n)
{
    if (n > g_gbcap) { if (g_gb) FreeVec(g_gb); g_gb = (u32 *)AllocVec((ULONG)n * 4, MEMF_ANY); g_gbcap = g_gb ? n : 0; }
    return g_gb;
}
static void bar_bounds(void)
{
    if (tabbar && addrRow && _mwidth(tabbar) > 0) { g_topY0 = _mtop(tabbar); g_topY1 = _mbottom(addrRow); }
    if (page && _mwidth(page) > 0) { g_wx0 = _mleft(page); g_ww = _mwidth(page); }
}
/* the glass itself, for the rectangle x,y,w,h of the window; y0..y1 is the whole bar it belongs to (so the sheen runs over the bar, not over each piece) */
static void glass_fill(u32 *b, const Chr *c, int x, int y, int w, int h, int y0, int y1, int bottom)
{
    int i, xx, yy, tw = g_tint == 2 ? 55 : 40;
    if (w > 4096) w = 4096;
    for (xx = 0; xx < w; xx++)
    {
        u32 p = c->base;
        if (g_tval && g_tint && g_ww > 0) { i = (x + xx - g_wx0) * GW / g_ww; if (i < 0) i = 0; if (i >= GW) i = GW - 1; p = th_mix(p, tint_adj(bottom ? g_bcol[i] : g_tcol[i], g_tdark || g_dark), tw); }
        g_colb[xx] = p;
    }
    for (yy = 0; yy < h; yy++)
    {
        int ay = y + yy, span = y1 > y0 ? y1 - y0 : 1, fy = (ay - y0) * 100 / span, sh = bottom ? 3 : 9 - fy / 12, e = bottom ? ay - y0 : y1 - ay, rim = 0, rimc = 0xFFFFFF; u32 *o = b + (size_t)yy * w;
        if (sh < 0) sh = 0;
        if (e == 0) { rim = c->dark ? 38 : 17; rimc = 0x000000; }                          /* the edge that faces the page: a fine dark line, a bright glass lip, then a soft frosted fade */
        else if (e == 1) rim = c->dark ? 22 : 62;
        else if (e <= 4) rim = c->dark ? 9 - e * 2 : 22 - e * 5;
        for (xx = 0; xx < w; xx++)
        {
            u32 p = g_colb[xx], q; unsigned r = (p >> 16) & 255, g = (p >> 8) & 255, bl = p & 255;
            r += ((255 - r) * (unsigned)sh) / 100; g += ((255 - g) * (unsigned)sh) / 100; bl += ((255 - bl) * (unsigned)sh) / 100;
            q = (r << 16) | (g << 8) | bl; if (rim > 0) q = th_mix(q, rimc, rim);
            o[xx] = 0xFF000000u | q;
        }
    }
}
static void put_a(u32 *b, int w, int h, int x, int y, u32 col, int a)           /* blend col at alpha a (0..255) */
{
    u32 d, o; unsigned k; if (x < 0 || y < 0 || x >= w || y >= h || a <= 0) return;
    if (a > 255) a = 255; d = b[(size_t)y * w + x]; o = 0xFF000000u;
    for (k = 0; k < 3; k++) { unsigned s = (col >> (k * 8)) & 255, dd = (d >> (k * 8)) & 255; o |= (((s * (unsigned)a + dd * (255u - (unsigned)a)) / 255) & 255) << (k * 8); }
    b[(size_t)y * w + x] = o;
}
static void aa_line(u32 *b, int w, int h, float x0, float y0, float x1, float y1, float th, u32 col)
{
    int xa = (int)(fminf(x0, x1) - th - 1), xb = (int)(fmaxf(x0, x1) + th + 2), ya = (int)(fminf(y0, y1) - th - 1), yb = (int)(fmaxf(y0, y1) + th + 2), x, y;
    float dx = x1 - x0, dy = y1 - y0, l2 = dx * dx + dy * dy;
    for (y = ya; y <= yb; y++) for (x = xa; x <= xb; x++)
    {
        float px = (float)x + .5f, py = (float)y + .5f, t = l2 > 0 ? ((px - x0) * dx + (py - y0) * dy) / l2 : 0, ex, ey, d, cv;
        if (t < 0) t = 0; if (t > 1) t = 1; ex = x0 + t * dx - px; ey = y0 + t * dy - py; d = sqrtf(ex * ex + ey * ey); cv = th * .5f + .5f - d;
        if (cv > 0) put_a(b, w, h, x, y, col, (int)(cv * 255.f));
    }
}
static void rr_fill(u32 *b, int w, int h, int x0, int y0, int x1, int y1, int r, u32 col, int alpha, u32 edge)   /* anti-aliased rounded rectangle, optional 1px edge */
{
    int x, y; float cx = (x0 + x1) * .5f, cy = (y0 + y1) * .5f, hx = (x1 - x0) * .5f - r, hy = (y1 - y0) * .5f - r;
    for (y = y0 - 1; y <= y1 + 1; y++) for (x = x0 - 1; x <= x1 + 1; x++)
    {
        float qx = fabsf((float)x + .5f - cx) - hx, qy = fabsf((float)y + .5f - cy) - hy, ox = qx > 0 ? qx : 0, oy = qy > 0 ? qy : 0, m = qx > qy ? qx : qy, sd = sqrtf(ox * ox + oy * oy) + (m < 0 ? m : 0) - (float)r, co, ci;
        co = .5f - sd; if (co <= 0) continue; if (co > 1) co = 1; ci = .5f - (sd + 1.f); if (ci < 0) ci = 0; if (ci > 1) ci = 1;
        if (edge) { put_a(b, w, h, x, y, edge, (int)(co * 255.f)); put_a(b, w, h, x, y, col, (int)(ci * (float)alpha)); }
        else put_a(b, w, h, x, y, col, (int)(co * (float)alpha));
    }
}
static int fit_text(const char *s, int maxw, int px, int st, char *out, size_t cap)
{
    size_t n = strlen(s); if (n >= cap - 4) n = cap - 5; memcpy(out, s, n); out[n] = 0;
    if (maxw <= 0) { out[0] = 0; return 0; }
    if (mer_text_width(out, (int)n, px, st) <= maxw) return (int)n;
    while (n > 1)
    {
        n--; while (n > 0 && ((unsigned char)out[n] & 0xC0) == 0x80) n--;
        memcpy(out + n, "...", 4);
        if (mer_text_width(out, (int)n + 3, px, st) <= maxw) return (int)n + 3;
        out[n] = 0;
    }
    out[0] = 0; return 0;
}
static void ui_text(u32 *b, int w, int h, int x, int cy, const char *s, int px, int bold, u32 col)   /* Open Sans, vertically centred on cy */
{
    int st = mer_ui_style(bold); PLAT.draw_text(b, w, h, x, cy - PLAT.font_height(px) / 2, s, (int)strlen(s), px, st, 0xFF000000u | col);
}
static int g_clogN = 121;                                   /* trace off; set to 0 to log the chrome drawing */
static void clog_in(const char *who, ULONG flags, Object *obj)          /* a short trace of the chrome drawing, RAM:meridien_chrome.log (first 120 lines) */
{
    FILE *f; if (g_clogN > 120) return; f = fopen("RAM:meridien_chrome.log", "a"); if (!f) return; g_clogN++;
    fprintf(f, "%s draw flags=%lx at %d,%d size %dx%d rp=%p\n", who, (unsigned long)flags, (int)_mleft(obj), (int)_mtop(obj), (int)_mwidth(obj), (int)_mheight(obj), (void *)_rp(obj)); fclose(f);
}
static void blit_rect(Object *obj, u32 *b, int w, int h)
{
    LONG r = WritePixelArray(b, 0, 0, w * 4, _rp(obj), _mleft(obj), _mtop(obj), w, h, RECTFMT_BGRA32);
    if (g_clogN <= 120) { FILE *f = fopen("RAM:meridien_chrome.log", "a"); if (f) { g_clogN++; fprintf(f, "  blit %dx%d at %d,%d wrote=%ld first=%08lx\n", w, h, (int)_mleft(obj), (int)_mtop(obj), (long)r, (unsigned long)b[0]); fclose(f); } }
}
/* sample the page edges (called after every page paint): sparse on purpose, a dozen rows and every 6th pixel */
static void bars_sample(const u32 *px, int w, int h)
{
    u32 nt[GW], nb[GW]; int k, i, band = h / 5 < 36 ? h / 5 : 36, ch = 0;
    if (w < GW * 2 || band < 4) return;
    for (k = 0; k < 2; k++)
    {
        int y0 = k ? h - band : 0;
        for (i = 0; i < GW; i++)
        {
            int xa = i * w / GW, xb = (i + 1) * w / GW, x, y, n = 0; unsigned r = 0, g = 0, bl = 0; int L, rr, gg, bb;
            for (y = y0; y < y0 + band; y += 6) for (x = xa; x < xb; x += 6) { u32 p = px[(size_t)y * w + x]; r += (p >> 16) & 255; g += (p >> 8) & 255; bl += p & 255; n++; }
            if (!n) n = 1; rr = (int)(r / (unsigned)n); gg = (int)(g / (unsigned)n); bb = (int)(bl / (unsigned)n);
            L = (rr * 30 + gg * 59 + bb * 11) / 100;                                   /* a little more colour, like the translucent bars of old */
            rr = L + (rr - L) * 13 / 10; gg = L + (gg - L) * 13 / 10; bb = L + (bb - L) * 13 / 10;
            rr = rr < 0 ? 0 : rr > 255 ? 255 : rr; gg = gg < 0 ? 0 : gg > 255 ? 255 : gg; bb = bb < 0 ? 0 : bb > 255 ? 255 : bb;
            (k ? nb : nt)[i] = (u32)((rr << 16) | (gg << 8) | bb);
        }
    }
    for (k = 0; k < 2; k++)                                                            /* two soft passes so the bar flows instead of banding */
    {
        u32 *a = k ? nb : nt; int pass;
        for (pass = 0; pass < 2; pass++) { u32 t[GW]; for (i = 0; i < GW; i++) { u32 l = a[i > 0 ? i - 1 : i], m = a[i], r2 = a[i < GW - 1 ? i + 1 : i]; t[i] = th_mix(th_mix(l, r2, 50), m, 50); } memcpy(a, t, sizeof t); }
    }
    for (i = 0; i < GW; i++)
    {
        int dd; u32 a = g_tcol[i], b2 = nt[i], c2 = g_bcol[i], d2 = nb[i];
        dd = abs((int)((a >> 16) & 255) - (int)((b2 >> 16) & 255)) + abs((int)((a >> 8) & 255) - (int)((b2 >> 8) & 255)) + abs((int)(a & 255) - (int)(b2 & 255));
        if (dd > 36) ch = 1;
        dd = abs((int)((c2 >> 16) & 255) - (int)((d2 >> 16) & 255)) + abs((int)((c2 >> 8) & 255) - (int)((d2 >> 8) & 255)) + abs((int)(c2 & 255) - (int)(d2 & 255));
        if (dd > 36) ch = 1;
    }
    if (!g_tval || ch) { memcpy(g_tcol, nt, sizeof nt); memcpy(g_bcol, nb, sizeof nb); g_tval = 1; g_barsDirty = 1; }
}
static void page_edge_shadow(u32 *px, int w, int h)         /* the glass bars cast a soft shadow onto the page edge they face */
{
    int r, x, n = 7; if (h < 40 || w < 8) return;
    for (r = 0; r < n; r++)
    {
        unsigned a = (unsigned)(n - r) * 4u;                                              /* about 11% at the edge, fading to nothing */
        u32 *t = px + (size_t)r * w, *bt = px + (size_t)(h - 1 - r) * w;
        for (x = 0; x < w; x++)
        {
            u32 p = t[x], q = bt[x];
            t[x] = 0xFF000000u | ((((p >> 16) & 255) * (255 - a) / 255) << 16) | ((((p >> 8) & 255) * (255 - a) / 255) << 8) | ((p & 255) * (255 - a) / 255);
            bt[x] = 0xFF000000u | ((((q >> 16) & 255) * (255 - a) / 255) << 16) | ((((q >> 8) & 255) * (255 - a) / 255) << 8) | ((q & 255) * (255 - a) / 255);
        }
    }
}
static void addr_bg(void)
{
    static char spec[48]; Chr c;
    if (!addr || !win || !XGET(win, MUIA_Window_Open)) return;
    c = chr_get(addr);
    snprintf(spec, sizeof spec, "2:%08lx,%08lx,%08lx", (unsigned long)(((c.pill >> 16) & 255) * 0x01010101UL), (unsigned long)(((c.pill >> 8) & 255) * 0x01010101UL), (unsigned long)((c.pill & 255) * 0x01010101UL));
    set(addr, MUIA_Background, (IPTR)spec);
}
static void bars_flush(void)                                                           /* from the main loop, never from inside a draw */
{
    if (!g_barsDirty || !win) return;
    g_barsDirty = 0; addr_bg();
    chrome_paint();
}
static void chrome_sync(void) { g_barsDirty = 1; bars_flush(); }          /* theme or settings changed: rebuild the glass and the address pill colour */

static void PVPaint(Object *obj, struct PVData *d)
{
    LONG w, h; Tab *t = T();
        if (g_noblitM) return;                                   /* screen test: nothing is painted or sent to the display */
        w = _mwidth(obj); h = _mheight(obj); if (w < 8 || h < 8) return;
        if ((LONG)w * h > d->cap) { if (d->buf) FreeVec(d->buf); d->cap = w * h; d->buf = (u32 *)AllocVec((ULONG)d->cap * 4, MEMF_ANY); if (!d->buf) { d->cap = 0; return; } }
        if (w != g_pw || h != g_ph)
        {
            g_pw = w; g_ph = h; g_relayout = 1; Signal(g_main, g_workMask);   /* never lay a page out while this window is locked for drawing: do it from the main loop */
        }
        if (t->rem)
        {
            LONG y, x; u32 bg = 0xFFFFFFFFu; Img *im = t->rimg;
            for (y = 0; y < h; y++) for (x = 0; x < w; x++) d->buf[(size_t)y * w + x] = bg;
            if (im) { LONG cw = im->w < w ? im->w : w, ch = im->h < h ? im->h : h; for (y = 0; y < ch; y++) memcpy(&d->buf[(size_t)y * w], &im->px[(size_t)y * im->w], (size_t)cw * 4); }
            else { const char *m = t->rerr[0] ? t->rerr : "Asking the page server..."; int tw = PLAT.text_width(m, (int)strlen(m), 18, 0); PLAT.draw_text(d->buf, (int)w, (int)h, ((int)w - tw) / 2, (int)h / 2 - 10, m, (int)strlen(m), 18, 0, 0xFF555B66u); }
            if (t->rdocH > h + 4)
            {   int th2 = (int)((long long)h * h / t->rdocH), ty2 = (int)((long long)t->rscrollY * h / t->rdocH); if (th2 < 24) th2 = 24; if (ty2 + th2 > h) ty2 = (int)h - th2;
                for (y = ty2; y < ty2 + th2 && y < h; y++) for (x = w - 8; x < w - 3; x++) d->buf[(size_t)y * w + x] = 0xFF7D8696u; }
        }
        else if (t->doc)
        {
            int ty, th, x, y;
            { int nvh = (int)h * 100 / mer_zoom; if (t->doc->vh != nvh) { t->doc->vh = nvh; if (t->doc->usesvh) doc_relayout(t->doc, LVW); } } clamp_scroll(t); { long long tn = ms_now(); int lg = tn - g_lastdrawlog > 400; if (lg) { g_lastdrawlog = tn; tr("paint begin %dx%d ops=%d h=%d", (int)w, (int)h, t->doc->nops, t->doc->height); } doc_paint(t->doc, d->buf, w, h, t->scroll); if (lg) tr("paint end"); g_dolog = lg; }
            if (g_find[0])
            {   /* find in page: every match yellow, the current one orange */
                int q; if (g_fdoc != t->doc || g_fnops != t->doc->nops || g_fheight != t->doc->height) find_scan(t);
                for (q = 0; q < g_fn; q++) { int yy = MZ(g_fy[q]) - t->scroll; if (yy + MZ(g_fh[q]) < 0 || yy > h) continue; blend_box(d->buf, (int)w, (int)h, MZ(g_fx[q]), yy, MZ(g_fw[q]), MZ(g_fh[q]), q == g_fcur ? 0xB0FF8C00u : 0x78FFE600u); }
            }
            if (g_full && g_fsbanner > ms_now())
            {   /* the full-screen notice, top centre */
                int tw = PLAT.text_width(g_fsmsg, (int)strlen(g_fsmsg), 17, 0), bw = tw + 44, bh = 44, bx = ((int)w - bw) / 2, by = 18;
                if (bx < 4) bx = 4; blend_box(d->buf, (int)w, (int)h, bx, by, bw, bh, (g_tdark ? 0xE61E222B : 0xF2FFFFFF)); blend_box(d->buf, (int)w, (int)h, bx, by, bw, 2, 0xFF5B8DEF);
                PLAT.draw_text(d->buf, (int)w, (int)h, bx + 22, by + 12, g_fsmsg, (int)strlen(g_fsmsg), 17, 0, (0xFF000000u | th_u(1)));
            }
            if (sb_geom(t, &ty, &th))
            {   /* a slim overlay scrollbar */
                u32 track = g_tdark ? 0x40FFFFFF : 0x30000000, thumb = g_tdark ? 0xB0D0D6E2 : 0xA0505866;
                for (y = 0; y < h; y++) for (x = w - 9; x < w - 3; x++) { u32 *p = &d->buf[(size_t)y * w + x]; u32 c = track, a = c >> 24, s = *p; *p = 0xFF000000u | ((((c >> 16) & 255) * a + ((s >> 16) & 255) * (255 - a)) / 255) << 16 | ((((c >> 8) & 255) * a + ((s >> 8) & 255) * (255 - a)) / 255) << 8 | (((c & 255) * a + (s & 255) * (255 - a)) / 255); }
                for (y = ty; y < ty + th && y < h; y++) for (x = w - 9; x < w - 3; x++) { u32 *p = &d->buf[(size_t)y * w + x]; u32 c = thumb, a = c >> 24, s = *p; *p = 0xFF000000u | ((((c >> 16) & 255) * a + ((s >> 16) & 255) * (255 - a)) / 255) << 16 | ((((c >> 8) & 255) * a + ((s >> 8) & 255) * (255 - a)) / 255) << 8 | (((c & 255) * a + (s & 255) * (255 - a)) / 255); }
            }
        }
        else { LONG i; u32 c = (0xFF000000u | th_u(0)); for (i = 0; i < w * h; i++) d->buf[i] = c; }
        page_edge_shadow(d->buf, (int)w, (int)h);
        if (g_dolog) tr("blit begin"); WritePixelArray(d->buf, 0, 0, w * 4, _rp(obj), _mleft(obj), _mtop(obj), w, h, RECTFMT_BGRA32); if (g_dolog) tr("blit end"); g_dolog = 0;
        bars_sample(d->buf, (int)w, (int)h);
}
BOOPSI_DISPATCHER(IPTR, PVDispatch, cl, obj, msg)
{
    struct PVData *d;
    switch (msg->MethodID)
    {
    case OM_NEW:
        obj = (Object *)DoSuperMethodA(cl, obj, msg);
        if (obj) { d = INST_DATA(cl, obj); memset(d, 0, sizeof *d); }
        return (IPTR)obj;
    case OM_DISPOSE:
        d = INST_DATA(cl, obj); if (d->buf) FreeVec(d->buf);
        return DoSuperMethodA(cl, obj, msg);
    case MUIM_Setup:
        if (!DoSuperMethodA(cl, obj, msg)) return FALSE;
        d = INST_DATA(cl, obj); compute_dark(obj);
        d->ehn.ehn_Priority = 0; d->ehn.ehn_Flags = 0; d->ehn.ehn_Object = obj; d->ehn.ehn_Class = cl; d->ehn.ehn_Events = IDCMP_MOUSEBUTTONS | IDCMP_RAWKEY | IDCMP_MOUSEMOVE;
        DoMethod(_win(obj), MUIM_Window_AddEventHandler, (IPTR)&d->ehn);
        return TRUE;
    case MUIM_Cleanup:
        d = INST_DATA(cl, obj); d->shown = 0; DoMethod(_win(obj), MUIM_Window_RemEventHandler, (IPTR)&d->ehn);
        return DoSuperMethodA(cl, obj, msg);
    case MUIM_AskMinMax:
    {
        struct MUIP_AskMinMax *m = (struct MUIP_AskMinMax *)msg;
        DoSuperMethodA(cl, obj, msg);
        m->MinMaxInfo->MinWidth += 200; m->MinMaxInfo->DefWidth += 1000; m->MinMaxInfo->MaxWidth += 8000;
        m->MinMaxInfo->MinHeight += 120; m->MinMaxInfo->DefHeight += 600; m->MinMaxInfo->MaxHeight += 8000;
        return 0;
    }
    case MUIM_HandleEvent:
        return PVHandle(cl, obj, (struct MUIP_HandleEvent *)msg);
    case MUIM_Draw:
    {
        struct MUIP_Draw *m = (struct MUIP_Draw *)msg;
        d = INST_DATA(cl, obj);
        if (m->flags & MADF_DRAWUPDATE) { PVPaint(obj, d); return 0; }          /* an update goes straight to the window: no frame pass first, so nothing flickers */
        DoSuperMethodA(cl, obj, msg);
        if (m->flags & MADF_DRAWOBJECT) { PVPaint(obj, d); g_chromeNeed = 1; Signal(g_main, g_workMask); }   /* the window was (re)drawn: put the glass back from the main loop */
        return 0;
    }
    case MUIM_Show:
        { IPTR r = DoSuperMethodA(cl, obj, msg); d = INST_DATA(cl, obj); d->shown = 1; return r; }
    case MUIM_Hide:
        d = INST_DATA(cl, obj); d->shown = 0; break;
    case MUIM_PV_Paint:
        d = INST_DATA(cl, obj); if (d->shown && _rp(obj)) PVPaint(obj, d);
        return 0;
    }
    return DoSuperMethodA(cl, obj, msg);
}
BOOPSI_DISPATCHER_END

/* ================================================================= Tab strip */
struct TBData { struct MUI_EventHandlerNode ehn; };
#define TAB_MAXW 230
static int tab_width(Object *obj) { int n = ntabs ? ntabs : 1, w = (_mwidth(obj) - 34) / n; return w > TAB_MAXW ? TAB_MAXW : (w < 60 ? 60 : w); }

static void tb_text(Object *obj, const char *s, int x, int y, int maxw, UWORD pen)
{
    struct RastPort *rp = _rp(obj); char buf[120]; ULONG n; struct TextExtent te;
    snprintf(buf, sizeof buf, "%s", s); n = (ULONG)strlen(buf);
    n = TextFit(rp, (STRPTR)buf, n, &te, NULL, 1, (UWORD)(maxw > 0 ? maxw : 1), 1000);
    SetAPen(rp, pen); Move(rp, x, y); Text(rp, (STRPTR)buf, n);
}

static void tb_paint(Object *obj)
{
    int w, h, tw, i; u32 *b; Chr c;
        w = _mwidth(obj); h = _mheight(obj); if (w < 20 || h < 8) return;
        bar_bounds(); b = gbuf(w * h); if (!b) return;
        c = chr_get(obj); glass_fill(b, &c, _mleft(obj), _mtop(obj), w, h, g_topY0, g_topY1, 0);
        tw = tab_width(obj);
        for (i = 0; i < ntabs; i++)
        {
            int x0 = 4 + i * tw, x1 = x0 + tw - 4, y0 = 5, y1 = h - 4, cy = (y0 + y1) / 2, tx = x0 + 14; Tab *t = &tabs[i]; char fit[140]; const char *lab; u32 fg;
            lab = t->title[0] ? t->title : (t->url[0] ? t->url : "New tab");
            if (i == cur) { rr_fill(b, w, h, x0, y0, x1, y1, RT[g_round], c.pill, 255, c.edge); fg = c.fg; rr_fill(b, w, h, (x0 + x1) / 2 - 9, y1 - 3, (x0 + x1) / 2 + 9, y1 - 1, 1, c.accent, 255, 0); }
            else fg = th_mix(c.fg, c.base, 32);
            if (t->loading) { rr_fill(b, w, h, x0 + 11, cy - 3, x0 + 17, cy + 3, 3, c.accent, 255, 0); tx = x0 + 26; }
            else if (t->doc && t->doc->icon)
            {   Img *ic = (Img *)t->doc->icon; int yy, xx;
                for (yy = 0; yy < 16; yy++) for (xx = 0; xx < 16; xx++) { int sx = xx * ic->w / 16, sy = yy * ic->h / 16; u32 sp = ic->px[(size_t)sy * ic->w + sx]; put_a(b, w, h, x0 + 10 + xx, cy - 8 + yy, sp, (int)(sp >> 24)); }
                tx = x0 + 32; }
            fit_text(lab, x1 - 26 - tx, g_fpx + 1, mer_ui_style(1), fit, sizeof fit);
            ui_text(b, w, h, tx, cy, fit, g_fpx + 1, 1, fg);
            { u32 xc = th_mix(c.fg, c.base, i == cur ? 45 : 62); aa_line(b, w, h, (float)x1 - 19.f, (float)cy - 3.5f, (float)x1 - 12.f, (float)cy + 3.5f, 1.15f, xc); aa_line(b, w, h, (float)x1 - 19.f, (float)cy + 3.5f, (float)x1 - 12.f, (float)cy - 3.5f, 1.15f, xc); }
        }
        { int x = 4 + ntabs * tw + 8, cy = h / 2; u32 pc = th_mix(c.fg, c.base, 35); aa_line(b, w, h, (float)x + 4.f, (float)cy, (float)x + 14.f, (float)cy, 1.3f, pc); aa_line(b, w, h, (float)x + 9.f, (float)cy - 5.f, (float)x + 9.f, (float)cy + 5.f, 1.3f, pc); }
        blit_rect(obj, b, w, h);
}
BOOPSI_DISPATCHER(IPTR, TBDispatch, cl, obj, msg)
{
    struct TBData *d;
    switch (msg->MethodID)
    {
    case OM_NEW:
        obj = (Object *)DoSuperMethodA(cl, obj, msg);
        if (obj) { d = INST_DATA(cl, obj); memset(d, 0, sizeof *d); }
        return (IPTR)obj;
    case MUIM_Setup:
        if (!DoSuperMethodA(cl, obj, msg)) return FALSE;
        d = INST_DATA(cl, obj); d->ehn.ehn_Priority = 0; d->ehn.ehn_Flags = 0; d->ehn.ehn_Object = obj; d->ehn.ehn_Class = cl; d->ehn.ehn_Events = IDCMP_MOUSEBUTTONS;
        DoMethod(_win(obj), MUIM_Window_AddEventHandler, (IPTR)&d->ehn);
        return TRUE;
    case MUIM_Cleanup:
        d = INST_DATA(cl, obj); DoMethod(_win(obj), MUIM_Window_RemEventHandler, (IPTR)&d->ehn);
        return DoSuperMethodA(cl, obj, msg);
    case MUIM_AskMinMax:
    {
        struct MUIP_AskMinMax *m = (struct MUIP_AskMinMax *)msg; int hh;
        DoSuperMethodA(cl, obj, msg); hh = _font(obj)->tf_YSize + 22; if (hh < 38) hh = 38;
        m->MinMaxInfo->MinWidth += 120; m->MinMaxInfo->DefWidth += 800; m->MinMaxInfo->MaxWidth += 8000;
        m->MinMaxInfo->MinHeight += hh; m->MinMaxInfo->DefHeight += hh; m->MinMaxInfo->MaxHeight += hh;
        return 0;
    }
    case MUIM_HandleEvent:
    {
        struct MUIP_HandleEvent *m = (struct MUIP_HandleEvent *)msg; struct IntuiMessage *im = m->imsg; LONG mx, my; int tw, i;
        if (!im || im->Class != IDCMP_MOUSEBUTTONS) return 0;
        mx = im->MouseX - _mleft(obj); my = im->MouseY - _mtop(obj);
        if (mx < 0 || my < 0 || mx >= _mwidth(obj) || my >= _mheight(obj)) return 0;
        tw = tab_width(obj);
        if (im->Code == SELECTDOWN || im->Code == MIDDLEDOWN) return MUI_EventHandlerRC_Eat;
        if (im->Code == SELECTUP || im->Code == MIDDLEUP)
        {
            i = (mx - 4) / tw;
            if (mx >= 4 + tw * ntabs) { if (mx < 4 + tw * ntabs + 30) tab_new("about:home"); return MUI_EventHandlerRC_Eat; }
            if (i >= 0 && i < ntabs)
            {
                int x0 = 4 + i * tw;
                if (im->Code == MIDDLEUP || (mx > x0 + tw - 22 && ntabs >= 1)) tab_close(i); else tab_select(i);
            }
            return MUI_EventHandlerRC_Eat;
        }
        return 0;
    }
    case MUIM_Draw:
    {
        struct MUIP_Draw *m = (struct MUIP_Draw *)msg; int w, h, tw, i; u32 *b; Chr c;
        clog_in(OCLASS(obj) == BtCl->mcc_Class ? "BT" : OCLASS(obj) == TXCl->mcc_Class ? "TX" : "TB", m->flags, obj);
        if (!(m->flags & (MADF_DRAWOBJECT | MADF_DRAWUPDATE))) return 0;
        if (m->flags & MADF_DRAWOBJECT) DoSuperMethodA(cl, obj, msg);                   /* Zune wants its own Draw first: it sets up the clip and the rastport, like the page view does */
        tb_paint(obj);
        return 0;
    }
    }
    return DoSuperMethodA(cl, obj, msg);
}
BOOPSI_DISPATCHER_END

/* ================================================================= toolbar glyph buttons (drawn with the Zune text pen: always readable) */
#define MUIA_Glyph (TAG_USER | 0x5b000010)
static void glyph_buf(u32 *b, int w, int h, int g, float cx, float cy, float s, u32 col);
struct BTData { int glyph; };
static void line2(struct RastPort *rp, int x0, int y0, int x1, int y1) { Move(rp, x0, y0); Draw(rp, x1, y1); Move(rp, x0 + 1, y0); Draw(rp, x1 + 1, y1); }
static void draw_glyph(struct RastPort *rp, int g, int cx, int cy, int s)
{
    int i;
    switch (g)
    {
    case 0: line2(rp, cx + s, cy, cx - s, cy); line2(rp, cx - s, cy, cx - 1, cy - s + 1); line2(rp, cx - s, cy, cx - 1, cy + s - 1); break;        /* back */
    case 1: line2(rp, cx - s, cy, cx + s, cy); line2(rp, cx + s, cy, cx + 1, cy - s + 1); line2(rp, cx + s, cy, cx + 1, cy + s - 1); break;        /* forward */
    case 2:                                                                                                                                         /* reload */
    {
        int px = 0, py = 0;
        for (i = 0; i <= 14; i++) { double a = 0.6 + i * (5.0 / 14.0); int x = cx + (int)(cos(a) * s), y = cy - (int)(sin(a) * s); if (i) line2(rp, px, py, x, y); px = x; py = y; }
        line2(rp, px, py, px + 4, py - 3); line2(rp, px, py, px + 5, py + 2);
        break;
    }
    case 3: line2(rp, cx - s, cy, cx, cy - s); line2(rp, cx, cy - s, cx + s, cy); line2(rp, cx - s + 2, cy, cx - s + 2, cy + s - 1); line2(rp, cx + s - 2, cy, cx + s - 2, cy + s - 1); line2(rp, cx - s + 2, cy + s - 1, cx + s - 2, cy + s - 1); break;   /* home */
    case 4: line2(rp, cx - s + 2, cy - s + 2, cx + s - 2, cy + s - 2); line2(rp, cx - s + 2, cy + s - 2, cx + s - 2, cy - s + 2); break;                                                       /* stop */
    case 5: line2(rp, cx - s, cy, cx + s, cy); line2(rp, cx, cy - s, cx, cy + s); break;                                                                                                        /* plus */
    case 6: line2(rp, cx - s, cy, cx + s, cy); line2(rp, cx + s, cy, cx + 1, cy - s + 2); line2(rp, cx + s, cy, cx + 1, cy + s - 2); break;                                                    /* go */
    }
}
static void bt_paint(Object *obj)
{
    struct BTData *d = (struct BTData *)INST_DATA(BtCl->mcc_Class, obj); int w, h, pr; u32 *b; Chr c; float s;
        w = _mwidth(obj); h = _mheight(obj); if (w < 6 || h < 6) return;
        bar_bounds(); b = gbuf(w * h); if (!b) return; c = chr_get(obj);
        glass_fill(b, &c, _mleft(obj), _mtop(obj), w, h, g_topY0, g_topY1, 0);                     /* the glass under the button, then the glyph on it */
        pr = XGET(obj, MUIA_Selected) ? 1 : 0;
        {   int dm = (h < w ? h : w) - 6, r, cx0 = w / 2, cy0 = h / 2; u32 face, edge; if (dm > 28) dm = 28; r = dm / 2;      /* a small glass button: a touch darker than the bar in dark mode, a touch lighter in light */
            face = c.dark ? th_mix(c.base, 0x000000, 24) : th_mix(c.base, 0xFFFFFF, 52); edge = c.dark ? th_mix(c.base, 0xFFFFFF, 13) : th_mix(c.base, 0x000000, 11);
            rr_fill(b, w, h, cx0 - r, cy0 - r, cx0 + r - 1, cy0 + r - 1, RB[g_round], face, 255, edge);
            aa_line(b, w, h, (float)(cx0 - r + 4), (float)(cy0 - r + 1), (float)(cx0 + r - 4), (float)(cy0 - r + 1), 1.f, c.dark ? th_mix(face, 0xFFFFFF, 14) : 0xFFFFFF);      /* the lip of the glass */
            if (pr) rr_fill(b, w, h, cx0 - r, cy0 - r, cx0 + r - 1, cy0 + r - 1, RB[g_round], c.accent, 90, 0);
            s = (float)dm * 0.19f; if (s < 4.f) s = 4.f; if (s > 6.f) s = 6.f; }
        glyph_buf(b, w, h, d->glyph, (float)w * .5f, (float)h * .5f, s, c.fg);
        blit_rect(obj, b, w, h);
}
BOOPSI_DISPATCHER(IPTR, BTDispatch, cl, obj, msg)
{
    struct BTData *d;
    switch (msg->MethodID)
    {
    case OM_NEW:
        obj = (Object *)DoSuperMethodA(cl, obj, msg);
        if (obj) { d = INST_DATA(cl, obj); d->glyph = (int)GetTagData(MUIA_Glyph, 0, ((struct opSet *)msg)->ops_AttrList); }
        return (IPTR)obj;
    case MUIM_AskMinMax:
    {
        struct MUIP_AskMinMax *m = (struct MUIP_AskMinMax *)msg; int hh;
        DoSuperMethodA(cl, obj, msg); hh = _font(obj)->tf_YSize + 10; if (hh < 34) hh = 34;
        m->MinMaxInfo->MinWidth += hh + 8; m->MinMaxInfo->DefWidth += hh + 8; m->MinMaxInfo->MaxWidth += hh + 8;
        m->MinMaxInfo->MinHeight += hh; m->MinMaxInfo->DefHeight += hh; m->MinMaxInfo->MaxHeight += hh;
        return 0;
    }
    case MUIM_Draw:
    {
        struct MUIP_Draw *m = (struct MUIP_Draw *)msg; int w, h, pr; u32 *b; Chr c; float s;
        clog_in(OCLASS(obj) == BtCl->mcc_Class ? "BT" : OCLASS(obj) == TXCl->mcc_Class ? "TX" : "TB", m->flags, obj);
        if (!(m->flags & (MADF_DRAWOBJECT | MADF_DRAWUPDATE))) return 0;
        if (m->flags & MADF_DRAWOBJECT) DoSuperMethodA(cl, obj, msg);                   /* Zune wants its own Draw first: it sets up the clip and the rastport, like the page view does */
        bt_paint(obj);
        return 0;
    }
    }
    return DoSuperMethodA(cl, obj, msg);
}
BOOPSI_DISPATCHER_END

/* glyphs for the toolbar buttons, anti-aliased into the button's own buffer (g: 0 back 1 forward 2 reload 3 home 4 stop 5 plus 6 go) */
static void glyph_buf(u32 *b, int w, int h, int g, float cx, float cy, float s, u32 col)
{
    float t = 1.3f; int i;
    switch (g)
    {
    case 0: aa_line(b, w, h, cx + s, cy, cx - s, cy, t, col); aa_line(b, w, h, cx - s, cy, cx - s * .1f, cy - s * .9f, t, col); aa_line(b, w, h, cx - s, cy, cx - s * .1f, cy + s * .9f, t, col); break;
    case 1: aa_line(b, w, h, cx - s, cy, cx + s, cy, t, col); aa_line(b, w, h, cx + s, cy, cx + s * .1f, cy - s * .9f, t, col); aa_line(b, w, h, cx + s, cy, cx + s * .1f, cy + s * .9f, t, col); break;
    case 2:                                                                            /* reload: a 290 degree arc and an arrowhead along its tangent */
    {
        float px = 0, py = 0, a0 = 0.9f, a1 = 0.9f + 5.05f, tx, ty, bx, by; float r = s * 1.05f;
        for (i = 0; i <= 18; i++) { float a = a0 + (a1 - a0) * (float)i / 18.f, x = cx + cosf(a) * r, y = cy - sinf(a) * r; if (i) aa_line(b, w, h, px, py, x, y, t, col); px = x; py = y; }
        tx = -sinf(a1); ty = -cosf(a1); bx = -tx; by = -ty;                              /* the direction the arc came from */
        aa_line(b, w, h, px, py, px + (bx * cosf(.62f) - by * sinf(.62f)) * s * .85f, py + (bx * sinf(.62f) + by * cosf(.62f)) * s * .85f, t, col);
        aa_line(b, w, h, px, py, px + (bx * cosf(-.62f) - by * sinf(-.62f)) * s * .85f, py + (bx * sinf(-.62f) + by * cosf(-.62f)) * s * .85f, t, col);
        break;
    }
    case 3:
        aa_line(b, w, h, cx - s, cy, cx, cy - s, t, col); aa_line(b, w, h, cx, cy - s, cx + s, cy, t, col);
        aa_line(b, w, h, cx - s * .72f, cy - s * .1f, cx - s * .72f, cy + s, t, col); aa_line(b, w, h, cx + s * .72f, cy - s * .1f, cx + s * .72f, cy + s, t, col); aa_line(b, w, h, cx - s * .72f, cy + s, cx + s * .72f, cy + s, t, col); break;
    case 4: aa_line(b, w, h, cx - s * .7f, cy - s * .7f, cx + s * .7f, cy + s * .7f, t, col); aa_line(b, w, h, cx - s * .7f, cy + s * .7f, cx + s * .7f, cy - s * .7f, t, col); break;
    case 5: aa_line(b, w, h, cx - s, cy, cx + s, cy, t, col); aa_line(b, w, h, cx, cy - s, cx, cy + s, t, col); break;
    case 7:                                                                            /* settings: a ring, eight teeth and a hub */
    {
        float px = 0, py = 0; int k;
        for (i = 0; i <= 16; i++) { float a = (float)i * 6.2832f / 16.f, x = cx + cosf(a) * s * .72f, y = cy - sinf(a) * s * .72f; if (i) aa_line(b, w, h, px, py, x, y, t, col); px = x; py = y; }
        for (k = 0; k < 8; k++) { float a = (float)k * .7854f; aa_line(b, w, h, cx + cosf(a) * s * .72f, cy - sinf(a) * s * .72f, cx + cosf(a) * s * 1.02f, cy - sinf(a) * s * 1.02f, t, col); }
        px = cx + s * .26f; py = cy; for (i = 1; i <= 10; i++) { float a = (float)i * 6.2832f / 10.f, x = cx + cosf(a) * s * .26f, y = cy - sinf(a) * s * .26f; aa_line(b, w, h, px, py, x, y, t, col); px = x; py = y; }
        break;
    }
    case 6: aa_line(b, w, h, cx - s, cy, cx + s, cy, t, col); aa_line(b, w, h, cx + s, cy, cx + s * .1f, cy - s * .9f, t, col); aa_line(b, w, h, cx + s, cy, cx + s * .1f, cy + s * .9f, t, col); break;
    }
}
struct GXData { int pad; };
static void top_pill(Object *grp, u32 *b, int w, int h, const Chr *c)               /* the address field's pill, behind the string gadget */
{
    int x0, x1, y0, y1; if (!addr || _mwidth(addr) < 8) return;
    x0 = _mleft(addr) - 14 - _mleft(grp); x1 = _mright(addr) + 14 - _mleft(grp); y0 = _mtop(addr) - 3 - _mtop(grp); y1 = _mbottom(addr) + 3 - _mtop(grp);
    rr_fill(b, w, h, x0, y0, x1, y1, RT[g_round], c->pill, 255, c->edge);
}
static void gx_paint(Object *obj)                                                        /* the glass behind the toolbar and the address pill */
{
    int w = _mwidth(obj), h = _mheight(obj); u32 *b; Chr c;
    if (w <= 8 || h <= 4) return;
    c = chr_get(obj); bar_bounds(); b = gbuf(w * h);
    if (b) { glass_fill(b, &c, _mleft(obj), _mtop(obj), w, h, g_topY0, g_topY1, 0); top_pill(obj, b, w, h, &c); blit_rect(obj, b, w, h); }
}
BOOPSI_DISPATCHER(IPTR, GXDispatch, cl, obj, msg)
{
    if (msg->MethodID == MUIM_Draw)
    {
        struct MUIP_Draw *m = (struct MUIP_Draw *)msg;
        clog_in("GX", m->flags, obj);
        if (m->flags & MADF_DRAWOBJECT) gx_paint(obj);
        return DoSuperMethodA(cl, obj, msg);                                          /* the buttons and the address field draw on top */
    }
    return DoSuperMethodA(cl, obj, msg);
}
BOOPSI_DISPATCHER_END
static void tx_paint(Object *obj)                                                        /* the status bar: glass along the bottom edge, small Open Sans */
{
    int w = _mwidth(obj), h = _mheight(obj); u32 *b; Chr c; const char *s; char t[260];
    if (w <= 8 || h <= 4) return;
    c = chr_get(obj); s = (const char *)XGET(obj, MUIA_Text_Contents); bar_bounds(); b = gbuf(w * h);
    if (!b) return;
    glass_fill(b, &c, _mleft(obj), _mtop(obj), w, h, _mtop(obj), _mbottom(obj), 1);
    if (s && *s) { fit_text(s, w - 28, g_fpx, mer_ui_style(1), t, sizeof t); ui_text(b, w, h, 14, h / 2 + 1, t, g_fpx, 1, th_mix(c.fg, c.base, 32)); }
    blit_rect(obj, b, w, h);
}
BOOPSI_DISPATCHER(IPTR, TXDispatch, cl, obj, msg)
{
    if (msg->MethodID == MUIM_Draw)
    {
        struct MUIP_Draw *m = (struct MUIP_Draw *)msg;
        clog_in("TX", m->flags, obj);
        if (!(m->flags & (MADF_DRAWOBJECT | MADF_DRAWUPDATE))) return 0;
        if (m->flags & MADF_DRAWOBJECT) DoSuperMethodA(cl, obj, msg);
        tx_paint(obj);
        return 0;
    }
    return DoSuperMethodA(cl, obj, msg);
}
BOOPSI_DISPATCHER_END
/* The chrome is painted straight to the window exactly like the page: from the main loop (never from inside a draw), so it does not depend on
   Zune routing a draw to each little object. Zune still repaints the address field on top of the pill. */
static void chrome_paint(void)
{
    Object *bt[7]; int i; if (!win || !XGET(win, MUIA_Window_Open)) return;
    zune_probe();
    bt[0] = bBack; bt[1] = bFwd; bt[2] = bReload; bt[3] = bHome; bt[4] = bGo; bt[5] = bNew; bt[6] = bSet;
    if (tabbar && _mwidth(tabbar) > 0) tb_paint(tabbar);
    if (addrRow && _mwidth(addrRow) > 0)
    {
        gx_paint(addrRow);
        for (i = 0; i < 7; i++) if (bt[i] && _mwidth(bt[i]) > 0) bt_paint(bt[i]);
        if (addr) MUI_Redraw(addr, MADF_DRAWOBJECT);
    }
    if (status && _mwidth(status) > 0) tx_paint(status);
}
/* Zune keeps its window colours as a pattern spec, not as a pen, so look at the real pixels of the window just under the status bar */
static void zune_probe(void)
{
    struct RastPort *rp; ULONG c; int d, x, y;
    if (!status || !win || _mwidth(status) <= 0 || !(rp = _rp(status))) return;
    x = _mleft(status) + _mwidth(status) / 2; y = _mbottom(status) + 2; if (y >= _window(status)->Height - 1) y = _mbottom(status) + 1;
    c = ReadRGBPixel(rp, x, y); if (c == (ULONG)-1) return;
    d = (((c >> 16 & 255) * 30 + (c >> 8 & 255) * 59 + (c & 255) * 11) / 100) < 110;
    if (d != g_dark) { g_dark = d; th_load(); g_barsDirty = 1; schedule(); }
}

static Object *GlyphBtn(int g, const char *help)
{
    return BtCl ? NewObject(BtCl->mcc_Class, NULL, MUIA_Frame, MUIV_Frame_None, MUIA_FillArea, FALSE, MUIA_InputMode, MUIV_InputMode_RelVerify, MUIA_Glyph, g, MUIA_ShortHelp, (IPTR)help, MUIA_Weight, 0, TAG_DONE)
                : TextObject, ButtonFrame, MUIA_Text_Contents, (IPTR)"?", End;
}

/* ================================================================= app */
enum { ID_ADDR = 100, ID_BACK, ID_FWD, ID_RELOAD, ID_HOME, ID_GO, ID_NEW, ID_CLOSE, ID_FOCUS, ID_JS, ID_DIAG, ID_CONSOLE, ID_ABOUT, ID_QUIT, ID_FIND, ID_FINDTXT, ID_FINDNEXT, ID_FINDPREV, ID_FINDCLOSE, ID_BOOKADD, ID_BOOKS, ID_SRC, ID_ZIN, ID_ZOUT, ID_Z100, ID_FULL, ID_SETTINGS, ID_REOPEN, ID_DUP, ID_NEXTTAB, ID_PREVTAB, ID_HIST };
static ULONG g_rc = 0; static volatile int g_done;

static void AppMain(void)
{
    ULONG sigs = 0, tsig = 0; BOOL run = TRUE;
    Object *mStrip, *mi[10]; int i;
    g_spawn = -1; js_async_fn = fj_start; g_main = FindTask(NULL); g_workSig = (ULONG)AllocSignal(-1); g_workMask = 1UL << g_workSig;
    SetTaskPri(FindTask(NULL), -2);                    /* the browser never outranks Workbench: a busy page cannot starve the rest of the system */
    img_mem_ok = mem_ok_for; g_opts[0] = 0; GetVar((CONST_STRPTR)"MERIDIEN_OPTS", (STRPTR)g_opts, sizeof g_opts - 1, GVF_GLOBAL_ONLY); { struct Process *wp = CreateNewProcTags(NP_Entry, (IPTR)WatchMain, NP_Name, (IPTR)"Meridien watchdog", NP_StackSize, 32768, NP_Priority, 10, NP_Cli, FALSE, NP_Output, 0, NP_CloseOutput, FALSE, NP_Input, 0, NP_CloseInput, FALSE, TAG_DONE); if (!wp) g_wdgone = 1; } Https_Trace = https_tr; if (strstr(g_opts, "NOTRACE")) { g_trace = 0; Https_Trace = NULL; } else { BPTR tf = Open("SYS:Meridien_trace.txt", MODE_NEWFILE); if (tf) Close(tf); tr("Meridien start: total %lu MB, free %lu MB", (unsigned long)mem_total_mb(), (unsigned long)mem_free_mb()); }
    set_load();
    KeymapBase = OpenLibrary((CONST_STRPTR)"keymap.library", 36);
    net_max_response = 4u * 1024 * 1024; InitSemaphore(&netSem); InitSemaphore(&jarSem); net_lock_fn = jar_lock; net_cookies_file("SYS:Meridien_cookies.txt"); gettimeofday(&g_last, NULL);
    tport = CreateMsgPort(); if (tport) { treq = (struct timerequest *)CreateIORequest(tport, sizeof(struct timerequest)); if (treq && OpenDevice((CONST_STRPTR)"timer.device", UNIT_VBLANK, (struct IORequest *)treq, 0)) { DeleteIORequest((struct IORequest *)treq); treq = NULL; } }
    PVCl = MUI_CreateCustomClass(NULL, MUIC_Area, NULL, sizeof(struct PVData), (APTR)PVDispatch);
    TBCl = MUI_CreateCustomClass(NULL, MUIC_Area, NULL, sizeof(struct TBData), (APTR)TBDispatch);
    BtCl = MUI_CreateCustomClass(NULL, MUIC_Area, NULL, sizeof(struct BTData), (APTR)BTDispatch);
    GXCl = MUI_CreateCustomClass(NULL, MUIC_Group, NULL, sizeof(struct GXData), (APTR)GXDispatch);
    TXCl = MUI_CreateCustomClass(NULL, MUIC_Text, NULL, sizeof(int), (APTR)TXDispatch);
    if (!PVCl || !TBCl || !BtCl || !GXCl || !TXCl) { g_rc = 20; goto out; }

    bBack = GlyphBtn(0, "Back (Alt-Left)"); bFwd = GlyphBtn(1, "Forward"); bReload = GlyphBtn(2, "Reload (Ctrl-R)"); bHome = GlyphBtn(3, "Home page"); bGo = GlyphBtn(6, "Go"); bNew = GlyphBtn(5, "New tab (Ctrl-T)"); bSet = GlyphBtn(7, "Settings (Ctrl-,)");
    addr = StringObject, MUIA_Frame, MUIV_Frame_None, MUIA_String_MaxLen, 2000, MUIA_CycleChain, 1, MUIA_ShortHelp, (IPTR)"Type an address or search here", End;
    status = NewObject(TXCl->mcc_Class, NULL, MUIA_Frame, MUIV_Frame_None, MUIA_FillArea, FALSE, MUIA_InnerTop, 6, MUIA_InnerBottom, 6, MUIA_Text_SetMin, FALSE, MUIA_Text_Contents, (IPTR)"Ready", TAG_DONE);
    page = NewObject(PVCl->mcc_Class, NULL, TextFrame, MUIA_FillArea, FALSE, TAG_DONE);
    tabbar = NewObject(TBCl->mcc_Class, NULL, MUIA_FillArea, FALSE, TAG_DONE);

    mi[0] = MenuitemObject, MUIA_Menuitem_Title, (IPTR)"New tab", MUIA_Menuitem_Shortcut, (IPTR)"T", End;
    mi[1] = MenuitemObject, MUIA_Menuitem_Title, (IPTR)"Close tab", MUIA_Menuitem_Shortcut, (IPTR)"W", End;
    mi[2] = MenuitemObject, MUIA_Menuitem_Title, (IPTR)"Quit", MUIA_Menuitem_Shortcut, (IPTR)"Q", End;
    mi[3] = MenuitemObject, MUIA_Menuitem_Title, (IPTR)"Reload", MUIA_Menuitem_Shortcut, (IPTR)"R", End;
    mi[4] = MenuitemObject, MUIA_Menuitem_Title, (IPTR)"Back", MUIA_Menuitem_Shortcut, (IPTR)"[", End;
    mi[5] = MenuitemObject, MUIA_Menuitem_Title, (IPTR)"Forward", MUIA_Menuitem_Shortcut, (IPTR)"]", End;
    mi[6] = MenuitemObject, MUIA_Menuitem_Title, (IPTR)"Address bar", MUIA_Menuitem_Shortcut, (IPTR)"L", End;
    miJS = MenuitemObject, MUIA_Menuitem_Title, (IPTR)"JavaScript", MUIA_Menuitem_Shortcut, (IPTR)"J", MUIA_Menuitem_Checkit, TRUE, MUIA_Menuitem_Checked, TRUE, End;
    miFind = MenuitemObject, MUIA_Menuitem_Title, (IPTR)"Find in page", MUIA_Menuitem_Shortcut, (IPTR)"F", End;
    miBookAdd = MenuitemObject, MUIA_Menuitem_Title, (IPTR)"Add bookmark", MUIA_Menuitem_Shortcut, (IPTR)"D", End;
    miBooks = MenuitemObject, MUIA_Menuitem_Title, (IPTR)"Bookmarks", MUIA_Menuitem_Shortcut, (IPTR)"B", End;
    miSrc = MenuitemObject, MUIA_Menuitem_Title, (IPTR)"View source", MUIA_Menuitem_Shortcut, (IPTR)"U", End;
    miFull = MenuitemObject, MUIA_Menuitem_Title, (IPTR)"Full screen", MUIA_Menuitem_Shortcut, (IPTR)"E", End;
    miZin = MenuitemObject, MUIA_Menuitem_Title, (IPTR)"Zoom in", MUIA_Menuitem_Shortcut, (IPTR)"+", End;
    miZout = MenuitemObject, MUIA_Menuitem_Title, (IPTR)"Zoom out", MUIA_Menuitem_Shortcut, (IPTR)"-", End;
    miZ100 = MenuitemObject, MUIA_Menuitem_Title, (IPTR)"Zoom 100%", MUIA_Menuitem_Shortcut, (IPTR)"0", End;
    miReopen = MenuitemObject, MUIA_Menuitem_Title, (IPTR)"Reopen closed tab", MUIA_Menuitem_Shortcut, (IPTR)"Y", End;
    miDup = MenuitemObject, MUIA_Menuitem_Title, (IPTR)"Duplicate tab", End;
    miNextTab = MenuitemObject, MUIA_Menuitem_Title, (IPTR)"Next tab", MUIA_Menuitem_Shortcut, (IPTR)"N", End;
    miPrevTab = MenuitemObject, MUIA_Menuitem_Title, (IPTR)"Previous tab", MUIA_Menuitem_Shortcut, (IPTR)"P", End;
    miHist = MenuitemObject, MUIA_Menuitem_Title, (IPTR)"History", MUIA_Menuitem_Shortcut, (IPTR)"H", End;
    mi[7] = MenuitemObject, MUIA_Menuitem_Title, (IPTR)"Page console", MUIA_Menuitem_Shortcut, (IPTR)"K", End;
    mi[8] = MenuitemObject, MUIA_Menuitem_Title, (IPTR)"About Meridien", End;
    mi[9] = MenuitemObject, MUIA_Menuitem_Title, (IPTR)"Settings...", MUIA_Menuitem_Shortcut, (IPTR)",", End;
    mStrip = MenustripObject,
        MUIA_Family_Child, MenuObject, MUIA_Menu_Title, (IPTR)"Browser", MUIA_Family_Child, mi[0], MUIA_Family_Child, mi[1], MUIA_Family_Child, miReopen, MUIA_Family_Child, miDup, MUIA_Family_Child, miNextTab, MUIA_Family_Child, miPrevTab, MUIA_Family_Child, mi[9], MUIA_Family_Child, mi[8], MUIA_Family_Child, mi[2], End,
        MUIA_Family_Child, MenuObject, MUIA_Menu_Title, (IPTR)"Page", MUIA_Family_Child, mi[3], MUIA_Family_Child, mi[4], MUIA_Family_Child, mi[5], MUIA_Family_Child, mi[6], MUIA_Family_Child, miJS, MUIA_Family_Child, mi[7], MUIA_Family_Child, miFind, MUIA_Family_Child, miBookAdd, MUIA_Family_Child, miBooks, MUIA_Family_Child, miHist, MUIA_Family_Child, miSrc, MUIA_Family_Child, miZin, MUIA_Family_Child, miZout, MUIA_Family_Child, miZ100, MUIA_Family_Child, miFull, End,
        End;

    app = ApplicationObject,
        MUIA_Application_Title, (IPTR)"Meridien", MUIA_Application_Version, (IPTR)"$VER: Meridien Web Browser", MUIA_Application_Copyright, (IPTR)"SanpOS",
        MUIA_Application_Author, (IPTR)"SanpOS", MUIA_Application_Description, (IPTR)"Meridien Web Browser", MUIA_Application_Base, (IPTR)"MERIDIEN",
        SubWindow, win = WindowObject,
            MUIA_Window_Title, (IPTR)"Meridien Web Browser", MUIA_Window_ID, MAKE_ID('M', 'R', 'D', 'N'), MUIA_Window_Menustrip, (IPTR)mStrip,
            MUIA_Window_Width, MUIV_Window_Width_Screen(78), MUIA_Window_Height, MUIV_Window_Height_Screen(80),
            WindowContents, VGroup, MUIA_Group_VertSpacing, 0,
                Child, tabbar,
                Child, addrRow = NewObject(GXCl->mcc_Class, NULL, MUIA_Group_Horiz, TRUE, MUIA_FillArea, FALSE, MUIA_Group_HorizSpacing, 18, MUIA_InnerLeft, 14, MUIA_InnerRight, 14, MUIA_InnerTop, 7, MUIA_InnerBottom, 7,
                    Child, bBack, Child, bFwd, Child, bReload, Child, bHome, Child, addr, Child, bGo, Child, bNew, Child, bSet, TAG_DONE),
                Child, page,
                Child, findBar = HGroup, MUIA_ShowMe, FALSE,
                    Child, findStr = StringObject, StringFrame, MUIA_String_MaxLen, 190, End,
                    Child, fPrev = SimpleButton("Previous"), Child, fNext = SimpleButton("Next"), Child, fClose = SimpleButton("Close"),
                End,
                Child, status,
            End,
        End,
    End;
    if (!app) { g_rc = 20; goto out; }

    DoMethod(win, MUIM_Notify, MUIA_Window_CloseRequest, TRUE, app, 2, MUIM_Application_ReturnID, MUIV_Application_ReturnID_Quit);
    DoMethod(addr, MUIM_Notify, MUIA_String_Acknowledge, MUIV_EveryTime, app, 2, MUIM_Application_ReturnID, ID_ADDR);
    DoMethod(bGo, MUIM_Notify, MUIA_Pressed, FALSE, app, 2, MUIM_Application_ReturnID, ID_GO);
    DoMethod(bBack, MUIM_Notify, MUIA_Pressed, FALSE, app, 2, MUIM_Application_ReturnID, ID_BACK);
    DoMethod(bFwd, MUIM_Notify, MUIA_Pressed, FALSE, app, 2, MUIM_Application_ReturnID, ID_FWD);
    DoMethod(bReload, MUIM_Notify, MUIA_Pressed, FALSE, app, 2, MUIM_Application_ReturnID, ID_RELOAD);
    DoMethod(bHome, MUIM_Notify, MUIA_Pressed, FALSE, app, 2, MUIM_Application_ReturnID, ID_HOME);
    DoMethod(bNew, MUIM_Notify, MUIA_Pressed, FALSE, app, 2, MUIM_Application_ReturnID, ID_NEW);
    DoMethod(bSet, MUIM_Notify, MUIA_Pressed, FALSE, app, 2, MUIM_Application_ReturnID, ID_SETTINGS);
    DoMethod(mi[0], MUIM_Notify, MUIA_Menuitem_Trigger, MUIV_EveryTime, app, 2, MUIM_Application_ReturnID, ID_NEW);
    DoMethod(mi[1], MUIM_Notify, MUIA_Menuitem_Trigger, MUIV_EveryTime, app, 2, MUIM_Application_ReturnID, ID_CLOSE);
    DoMethod(mi[2], MUIM_Notify, MUIA_Menuitem_Trigger, MUIV_EveryTime, app, 2, MUIM_Application_ReturnID, ID_QUIT);
    DoMethod(mi[3], MUIM_Notify, MUIA_Menuitem_Trigger, MUIV_EveryTime, app, 2, MUIM_Application_ReturnID, ID_RELOAD);
    DoMethod(mi[4], MUIM_Notify, MUIA_Menuitem_Trigger, MUIV_EveryTime, app, 2, MUIM_Application_ReturnID, ID_BACK);
    DoMethod(mi[5], MUIM_Notify, MUIA_Menuitem_Trigger, MUIV_EveryTime, app, 2, MUIM_Application_ReturnID, ID_FWD);
    DoMethod(mi[6], MUIM_Notify, MUIA_Menuitem_Trigger, MUIV_EveryTime, app, 2, MUIM_Application_ReturnID, ID_FOCUS);
    DoMethod(miJS, MUIM_Notify, MUIA_Menuitem_Trigger, MUIV_EveryTime, app, 2, MUIM_Application_ReturnID, ID_JS);
    DoMethod(mi[9], MUIM_Notify, MUIA_Menuitem_Trigger, MUIV_EveryTime, app, 2, MUIM_Application_ReturnID, ID_SETTINGS);
    DoMethod(mi[7], MUIM_Notify, MUIA_Menuitem_Trigger, MUIV_EveryTime, app, 2, MUIM_Application_ReturnID, ID_CONSOLE);
    DoMethod(mi[8], MUIM_Notify, MUIA_Menuitem_Trigger, MUIV_EveryTime, app, 2, MUIM_Application_ReturnID, ID_ABOUT);
    DoMethod(miFind, MUIM_Notify, MUIA_Menuitem_Trigger, MUIV_EveryTime, app, 2, MUIM_Application_ReturnID, ID_FIND);
    DoMethod(miBookAdd, MUIM_Notify, MUIA_Menuitem_Trigger, MUIV_EveryTime, app, 2, MUIM_Application_ReturnID, ID_BOOKADD);
    DoMethod(miBooks, MUIM_Notify, MUIA_Menuitem_Trigger, MUIV_EveryTime, app, 2, MUIM_Application_ReturnID, ID_BOOKS);
    DoMethod(miFull, MUIM_Notify, MUIA_Menuitem_Trigger, MUIV_EveryTime, app, 2, MUIM_Application_ReturnID, ID_FULL);
    DoMethod(miZin, MUIM_Notify, MUIA_Menuitem_Trigger, MUIV_EveryTime, app, 2, MUIM_Application_ReturnID, ID_ZIN);
    DoMethod(miZout, MUIM_Notify, MUIA_Menuitem_Trigger, MUIV_EveryTime, app, 2, MUIM_Application_ReturnID, ID_ZOUT);
    DoMethod(miZ100, MUIM_Notify, MUIA_Menuitem_Trigger, MUIV_EveryTime, app, 2, MUIM_Application_ReturnID, ID_Z100);
    DoMethod(miReopen, MUIM_Notify, MUIA_Menuitem_Trigger, MUIV_EveryTime, app, 2, MUIM_Application_ReturnID, ID_REOPEN);
    DoMethod(miDup, MUIM_Notify, MUIA_Menuitem_Trigger, MUIV_EveryTime, app, 2, MUIM_Application_ReturnID, ID_DUP);
    DoMethod(miNextTab, MUIM_Notify, MUIA_Menuitem_Trigger, MUIV_EveryTime, app, 2, MUIM_Application_ReturnID, ID_NEXTTAB);
    DoMethod(miPrevTab, MUIM_Notify, MUIA_Menuitem_Trigger, MUIV_EveryTime, app, 2, MUIM_Application_ReturnID, ID_PREVTAB);
    DoMethod(miHist, MUIM_Notify, MUIA_Menuitem_Trigger, MUIV_EveryTime, app, 2, MUIM_Application_ReturnID, ID_HIST);
    DoMethod(miSrc, MUIM_Notify, MUIA_Menuitem_Trigger, MUIV_EveryTime, app, 2, MUIM_Application_ReturnID, ID_SRC);
    DoMethod(findStr, MUIM_Notify, MUIA_String_Contents, MUIV_EveryTime, app, 2, MUIM_Application_ReturnID, ID_FINDTXT);
    DoMethod(findStr, MUIM_Notify, MUIA_String_Acknowledge, MUIV_EveryTime, app, 2, MUIM_Application_ReturnID, ID_FINDNEXT);
    DoMethod(fNext, MUIM_Notify, MUIA_Pressed, FALSE, app, 2, MUIM_Application_ReturnID, ID_FINDNEXT);
    DoMethod(fPrev, MUIM_Notify, MUIA_Pressed, FALSE, app, 2, MUIM_Application_ReturnID, ID_FINDPREV);
    DoMethod(fClose, MUIM_Notify, MUIA_Pressed, FALSE, app, 2, MUIM_Application_ReturnID, ID_FINDCLOSE);

    set(win, MUIA_Window_Open, TRUE);
    chrome_sync();
    set(win, MUIA_Window_ActiveObject, (IPTR)addr);
    hist_trim();
    {   /* restore the tabs of the last session (Settings: Restore tabs on start) */
        size_t sn = 0; char *sb = g_restore ? file_read(SESFILE, &sn, 200000) : NULL; int want = -1, got = 0;
        if (sb)
        {
            char *p; for (p = sb; p && *p && got < 8; )
            {
                char *e = strchr(p, '\n'); if (e) *e = 0;
                if (!strncmp(p, "cur ", 4)) want = atoi(p + 4); else if (!strncmp(p, "http", 4)) { tab_new(p); got++; }
                p = e ? e + 1 : NULL;
            }
            free(sb);
        }
        if (got > 0) { if (want >= 0 && want < ntabs) tab_select(want); if (g_startUrl[0]) tab_new(g_startUrl); } else tab_new(g_startUrl[0] ? g_startUrl : "about:home");
    }
    tsig = treq ? (1UL << tport->mp_SigBit) : 0;

    while (run)
    {
        LONG id = (LONG)DoMethod(app, MUIM_Application_NewInput, (IPTR)&sigs);
        switch (id)
        {
        case MUIV_Application_ReturnID_Quit: run = FALSE; break;
        case ID_ADDR: case ID_GO: { char *s = (char *)XGET(addr, MUIA_String_Contents); if (s) navigate_url(cur, s, 1); break; }
        case ID_BACK: go_back(); break;
        case ID_FWD: go_fwd(); break;
        case ID_RELOAD: reload(); break;
        case ID_HOME: navigate_url(cur, "about:home", 1); break;
        case ID_NEW: tab_new("about:home"); set(win, MUIA_Window_ActiveObject, (IPTR)addr); break;
        case ID_CLOSE: tab_close(cur); break;
        case ID_FOCUS: set(win, MUIA_Window_ActiveObject, (IPTR)addr); break;
        case ID_SETTINGS: tab_new("about:settings"); break;
        case ID_JS: g_jsDefault = XGET(miJS, MUIA_Menuitem_Checked) ? 1 : 0; set_save(); set_text(status, g_jsDefault ? "JavaScript on (applies to the next page you open)" : "JavaScript off (applies to the next page you open)"); break;
        case ID_CONSOLE:
        {
            Tab *t = T(); size_t hl; char *h, *ct = (char *)malloc(60000); const Doc *dd = t->doc;
            if (ct) { int k = snprintf(ct, 1200, "Diagnostics (Meridien Web Browser)\nURL: %.300s\nTitle: %.120s\nSource bytes: %lu\nDraw ops: %d  Links: %d  Page height: %d\nTab status: %.200s\n\nConsole:\n", t->url, dd && dd->title ? dd->title : "", dd ? (unsigned long)dd->srclen : 0UL, dd ? dd->nops : 0, dd ? dd->nlinks : 0, dd ? dd->height : 0, t->status);
                if (dd && dd->console) snprintf(ct + k, 58000, "%s", dd->console); }
            h = about_html("about:console", &hl, ct ? ct : ""); free(ct);
            if (h) { tab_new("about:home"); tab_set_local_page(cur, "about:console", h, hl); free(h); hist_push(T(), "about:console"); update_chrome(); }
            break;
        }
        case ID_FULL: set_fullscreen(!g_full, g_full ? NULL : "Meridien is now full screen"); break;
        case ID_ZIN: zoom_to(mer_zoom + (mer_zoom >= 200 ? 50 : 10)); break;
        case ID_ZOUT: zoom_to(mer_zoom - (mer_zoom > 200 ? 50 : 10)); break;
        case ID_Z100: zoom_to(100); break;
        case ID_FIND: set(findBar, MUIA_ShowMe, TRUE); set(win, MUIA_Window_ActiveObject, (IPTR)findStr); break;
        case ID_FINDTXT: { char *fs = (char *)XGET(findStr, MUIA_String_Contents); snprintf(g_find, sizeof g_find, "%s", fs ? fs : ""); g_fcur = 0; find_refresh(1); break; }
        case ID_FINDNEXT: g_fcur++; find_refresh(1); break;
        case ID_FINDPREV: g_fcur--; find_refresh(1); break;
        case ID_FINDCLOSE: g_find[0] = 0; g_fn = 0; nnset(findStr, MUIA_String_Contents, (IPTR)""); set(findBar, MUIA_ShowMe, FALSE); update_chrome(); redraw_page(); break;
        case ID_BOOKADD: bookmark_add(); break;
        case ID_BOOKS: tab_new("about:bookmarks"); break;
        case ID_HIST: tab_new("about:history"); break;
        case ID_REOPEN: tab_reopen(); break;
        case ID_DUP: tab_dup(); break;
        case ID_NEXTTAB: tab_step(1); break;
        case ID_PREVTAB: tab_step(-1); break;
        case ID_SRC:
        {
            Tab *t = T();
            if (t->doc && t->doc->src) { size_t hl; char *h = source_html(t->doc, &hl); if (h) { char su[2100]; snprintf(su, sizeof su, "view-source:%s", t->url); tab_new("about:home"); tab_set_local_page(cur, su, h, hl); free(h); update_chrome(); } }
            else set_text(status, "There is no source for this page.");
            break;
        }
        case ID_ABOUT: MUI_RequestA(app, win, 0, "About Meridien", "*OK", "\33cMeridien Web Browser\nAn original browser engine for SanpOS\nHTML, CSS, flexbox/grid, JavaScript, HTTPS", NULL); break;
        }
        if (run && sigs)
        {
            sigs = Wait(sigs | g_workMask | tsig | SIGBREAKF_CTRL_C);
            if (sigs & SIGBREAKF_CTRL_C) break;
            if (sigs & g_workMask) collect_jobs();
            if (tsig && (sigs & tsig)) { int got = 0; while (GetMsg(tport)) got = 1; if (got) { tpend = 0; on_tick(); } }   /* a tick only if our request really came back */
        }
    }
    session_save();
    set(win, MUIA_Window_Open, FALSE);
    g_wdquit = 1; { int w; for (w = 0; w < 100 && !g_wdgone; w++) Delay(5); }
    timer_stop();
    for (i = 0; i < ntabs; i++) release_tab_doc(&tabs[i]);
    { int w; for (i = 0; i < MAXJOBS; i++) if (jobs[i].used) jobs[i].orphan = 1; }
    { int w, busy; for (w = 0; w < 1500; w++) { busy = 0; for (i = 0; i < MAXJOBS; i++) if (jobs[i].used && !jobs[i].finished) busy = 1; if (!busy) break; Delay(10); } }   /* let loaders end before the program's memory goes away */
    MUI_DisposeObject(app);
out:
    if (PVCl) MUI_DeleteCustomClass(PVCl);
    if (TBCl) MUI_DeleteCustomClass(TBCl);
    if (BtCl) MUI_DeleteCustomClass(BtCl);
    if (GXCl) MUI_DeleteCustomClass(GXCl);
    if (TXCl) MUI_DeleteCustomClass(TXCl);
    if (treq) { CloseDevice((struct IORequest *)treq); DeleteIORequest((struct IORequest *)treq); }
    if (tport) DeleteMsgPort(tport);
    if (KeymapBase) { CloseLibrary(KeymapBase); KeymapBase = NULL; }
    FreeSignal((LONG)g_workSig);
    g_done = 1;
}

int main(int argc, char **argv)
{
    if (argc > 1 && argv && argv[1] && argv[1][0]) snprintf(g_startUrl, sizeof g_startUrl, "%s", argv[1]);   /* Meridien <address> from a Shell */
    struct Process *p;
    SelfIcon_Ensure(meridien_icon_png, meridien_icon_png_len, meridien_icon_sel_png, meridien_icon_sel_png_len);
    g_done = 0; g_rc = 0;
    /* the engine recurses deeply (layout, JavaScript) and TLS is hungry: the whole browser runs in a process with a big stack of its own */
    p = CreateNewProcTags(NP_Entry, (IPTR)AppMain, NP_Name, (IPTR)"Meridien", NP_StackSize, APP_STACK, NP_Cli, FALSE, NP_Output, (IPTR)Output(), NP_CloseOutput, FALSE, NP_Input, 0, NP_CloseInput, FALSE, TAG_DONE);
    if (!p) { AppMain(); return (int)g_rc; }
    while (!g_done) Delay(10);
    Delay(5);
    return (int)g_rc;
}
