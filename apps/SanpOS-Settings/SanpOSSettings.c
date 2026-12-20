/* SanpOS Settings 1.2 - the new window.
   The whole interface is drawn by a portable software renderer (sui_*.c: anti-aliased shapes, blur, shadows, Inter font, vector icons);
   this file is the thin Zune (MUI) shell around it: one canvas object, the mouse/keyboard, a timer for animation,
   and every real change to the system (themes, wallpapers, pointers, menus, preference tools). */
#include <exec/types.h>
#include <exec/memory.h>
#include <dos/dos.h>
#include <dos/dosextens.h>
#include <dos/var.h>
#include <libraries/mui.h>
#include <clib/alib_protos.h>
#include <proto/exec.h>
#include <proto/dos.h>
#include <proto/intuition.h>
#include <proto/utility.h>
#include <proto/muimaster.h>
#include <proto/graphics.h>
#include <proto/asl.h>
#include <libraries/asl.h>
#include <proto/datatypes.h>
#include <proto/cybergraphics.h>
#include <proto/keymap.h>
#include <devices/timer.h>
#include <devices/trackdisk.h>
#include <graphics/displayinfo.h>
#include <graphics/modeid.h>
#include <devices/inputevent.h>
#include <devices/rawkeycodes.h>
#include <intuition/classes.h>
#include <datatypes/datatypes.h>
#include <datatypes/pictureclass.h>
#include <cybergraphx/cybergraphics.h>
#include <stdio.h>
#include <string.h>
#include <strings.h>
#include <stdlib.h>
#include <time.h>
#include <sys/time.h>
#include "selficon.h"
#include "settings_icon.h"
#include "us_parse.h"
#include "sui_app.h"
#ifndef RAWKEY_NM_WHEEL_UP
#define RAWKEY_NM_WHEEL_UP 0x7A
#define RAWKEY_NM_WHEEL_DOWN 0x7B
#endif
struct Library *KeymapBase;

static App *app;
static Object *g_app, *g_win, *g_canvas;
static struct WpItem wp[NWP]; static int nWp;
static char curWall[400];
static char srcArg[NSRC][200];
static int curKind = -1, curFeatured = 1, locPage; static long curOffset; static char curArg[200];
static char wpFolders[MAXN][NLEN]; static int nWpFolders;
static char wpFiles[MAXN][NLEN];   static int nWpFiles;
static char tools[MAXN][NLEN];     static int nTools;
static char startup[MAXN][NLEN];   static int nStartup;
static char ptrRoot[100] = "SYS:Prefs/Presets/Pointers";
#define ON_DIR "SYS:Prefs/Presets/Wallpapers/Online"
#define ONPAGE 30

/* ---------------- helpers carried over from Settings 1.1 (unchanged, they are what really changes the system) ---------------- */
static int ci_eq(const char *a, const char *b, size_t n)
{ size_t i; for (i = 0; i < n; i++) { char x = a[i], y = b[i]; if (x >= 'A' && x <= 'Z') x += 32; if (y >= 'A' && y <= 'Z') y += 32; if (x != y) return 0; } return 1; }
static int ci_has(const char *hay, const char *needle)
{ size_t n = strlen(needle), h = strlen(hay), i; for (i = 0; i + n <= h; i++) if (ci_eq(hay + i, needle, n)) return 1; return 0; }
static int cmpname(const void *a, const void *b) { { const char *x = (const char *)a, *y = (const char *)b; size_t lx = strlen(x), ly = strlen(y), i, m = lx < ly ? lx : ly;
  for (i = 0; i < m; i++) { char p = x[i], q = y[i]; if (p >= 'A' && p <= 'Z') p += 32; if (q >= 'A' && q <= 'Z') q += 32; if (p != q) return p - q; } return (int)lx - (int)ly; } }

/* want = 0 files, 1 dirs */
static int scan(const char *dir, char names[][NLEN], int wantdirs)
{
    int n = 0;
    BPTR l = Lock((STRPTR)dir, SHARED_LOCK);
    struct FileInfoBlock *fib;
    if (!l) return 0;
    fib = AllocDosObject(DOS_FIB, NULL);
    if (!fib) { UnLock(l); return 0; }
    if (Examine(l, fib))
    {
        while (n < MAXN && ExNext(l, fib))
        {
            int isdir = fib->fib_DirEntryType > 0;
            size_t ln = strlen((char *)fib->fib_FileName);
            if (isdir != wantdirs) continue;
            if (ln > 5 && ci_eq((char *)fib->fib_FileName + ln - 5, ".info", 5)) continue;
            strncpy(names[n], (char *)fib->fib_FileName, NLEN - 1); names[n][NLEN - 1] = 0; n++;
        }
    }
    FreeDosObject(DOS_FIB, fib); UnLock(l);
    qsort(names, n, NLEN, cmpname);
    return n;
}

static void mkdirs(const char *p)
{
    BPTR l = Lock((STRPTR)p, SHARED_LOCK);
    if (l) { UnLock(l); return; }
    l = CreateDir((STRPTR)p);
    if (l) UnLock(l);
}
/* ---- Intuition menu behaviour (IControl prefs): sticky menus + menus under the pointer ---- */
#define ICF_STICKY_  0x80000000UL
#define ICF_POPUP_   0x00010000UL
#define ICF_DEFAULT_ (0x00008000UL | 0x10UL | 0x8UL | 0x4UL | 0x2UL | 0x10000000UL)   /* 3DMENUS|MODEPROMOTE|MENUSNAP|STRGAD_FILTER|COERCE_LACE|OFFSCREENLAYERS */
static unsigned long rd32(const unsigned char *p) { return ((unsigned long)p[0] << 24) | (p[1] << 16) | (p[2] << 8) | p[3]; }
static void wr32(unsigned char *p, unsigned long v) { p[0] = v >> 24; p[1] = v >> 16; p[2] = v >> 8; p[3] = v; }
static unsigned char *slurpf(const char *p, long *n)
{
    BPTR fh = Open((STRPTR)p, MODE_OLDFILE); unsigned char *b; LONG got;
    if (!fh) return NULL;
    b = (unsigned char *)malloc(4096);
    if (!b) { Close(fh); return NULL; }
    got = Read(fh, b, 4096); Close(fh);
    if (got < 12) { free(b); return NULL; }
    *n = got; return b;
}
static long ictl_flags_off(const unsigned char *b, long n)      /* offset of ic_Flags in an IControl.prefs IFF file, or -1 */
{
    long p = 12;
    if (n < 12 || memcmp(b, "FORM", 4) || memcmp(b + 8, "PREF", 4)) return -1;
    while (p + 8 <= n) {
        unsigned long sz = rd32(b + p + 4);
        if (!memcmp(b + p, "ICTL", 4)) return (p + 8 + 20 + 4 <= n && sz >= 24) ? p + 8 + 20 : -1;
        p += 8 + sz + (sz & 1);
    }
    return -1;
}
static unsigned long menuFlags(void)
{
    long n, o; unsigned char *b = slurpf("ENV:SYS/IControl.prefs", &n); unsigned long f = ICF_DEFAULT_;
    if (!b) b = slurpf("ENVARC:SYS/IControl.prefs", &n);
    if (b) { o = ictl_flags_off(b, n); if (o >= 0) f = rd32(b + o); free(b); }
    return f;
}
static const char *setIctl(unsigned long clr, unsigned long set)
{
    static const char *files[2] = { "ENVARC:SYS/IControl.prefs", "ENV:SYS/IControl.prefs" };
    unsigned long f = menuFlags(); int i; const char *err = NULL;
    f &= ~clr; f |= set;
    mkdirs("ENVARC:SYS"); mkdirs("ENV:SYS");
    for (i = 0; i < 2; i++) {
        long n = 0, o; unsigned char *b = slurpf(files[i], &n); BPTR fh;
        unsigned char nb[70];
        if (b && (o = ictl_flags_off(b, n)) >= 0) {
            wr32(b + o, f);
            fh = Open((STRPTR)files[i], MODE_NEWFILE);
            if (fh) { Write(fh, b, n); Close(fh); } else err = "Could not write IControl.prefs";
            free(b); continue;
        }
        if (b) free(b);
        /* no usable file: write a complete default one (FORM PREF { PRHD 6, ICTL 34 }) */
        memset(nb, 0, sizeof nb);
        memcpy(nb, "FORM", 4); wr32(nb + 4, 4 + 8 + 6 + 2 + 8 + 34); memcpy(nb + 8, "PREF", 4);
        memcpy(nb + 12, "PRHD", 4); wr32(nb + 16, 6);                       /* 6 data bytes + 1 pad word */
        memcpy(nb + 28, "ICTL", 4); wr32(nb + 32, 34);
        nb[36 + 16] = 0; nb[36 + 17] = 50;                                 /* ic_TimeOut = 50 */
        nb[36 + 18] = 0; nb[36 + 19] = 0x40; /* ic_MetaDrag (LCOMMAND) */
        wr32(nb + 36 + 20, f);
        nb[36 + 24] = 'N'; nb[36 + 25] = 'M'; nb[36 + 26] = 'V'; nb[36 + 27] = 'B';
        fh = Open((STRPTR)files[i], MODE_NEWFILE);
        if (fh) { Write(fh, nb, 70); Close(fh); } else err = "Could not write IControl.prefs";
    }
    return err;
}
static const char *setMenuFlags(int sticky, int popup) { return setIctl(ICF_STICKY_ | ICF_POPUP_, (sticky ? ICF_STICKY_ : 0) | (popup ? ICF_POPUP_ : 0)); }

static void wbcmd(ULONG cmd)
{
    struct MsgPort *p, *rp = CreateMsgPort();
    struct { struct Message m; ULONG cmd; } msg;
    if (!rp) return;
    memset(&msg, 0, sizeof(msg));
    msg.m.mn_Node.ln_Type = NT_MESSAGE; msg.m.mn_Length = sizeof(msg); msg.m.mn_ReplyPort = rp; msg.cmd = cmd;
    Forbid(); p = FindPort((STRPTR)"SANPOSWB"); if (p) PutMsg(p, &msg.m); Permit();
    if (p) { WaitPort(rp); GetMsg(rp); }
    else MUI_Request(NULL, NULL, 0, "SanpOS Settings", "*OK", "SanpOSWBmodifier is not running.\nStart it from SYS:WBStartup.");
    DeleteMsgPort(rp);
}
static void runcmd(const char *cmd, int async)
{
    BPTR in = Open("NIL:", MODE_OLDFILE), out = Open("NIL:", MODE_NEWFILE);
    if (async)
        SystemTags((STRPTR)cmd, SYS_Input, (IPTR)in, SYS_Output, (IPTR)out, SYS_Asynch, TRUE, TAG_DONE);
    else
    {
        SystemTags((STRPTR)cmd, SYS_Input, (IPTR)in, SYS_Output, (IPTR)out, TAG_DONE);
        if (in) Close(in);
        if (out) Close(out);
    }
}


static unsigned long rbe32(const UBYTE *p) { return ((unsigned long)p[0] << 24) | ((unsigned long)p[1] << 16) | ((unsigned long)p[2] << 8) | p[3]; }
static void wbe32(UBYTE *p, unsigned long v) { p[0] = v >> 24; p[1] = v >> 16; p[2] = v >> 8; p[3] = v; }
static UBYTE *readall(const char *n, long *len)
{
    FILE *f = fopen(n, "rb"); UBYTE *b;
    if (!f) return NULL;
    fseek(f, 0, SEEK_END); *len = ftell(f); fseek(f, 0, SEEK_SET);
    b = malloc(*len + 1);
    if (!b || fread(b, 1, *len, f) != (size_t)*len) { fclose(f); free(b); return NULL; }
    fclose(f); return b;
}
static int writeall(const char *n, const UBYTE *b, long len)
{
    FILE *f = fopen(n, "wb"); if (!f) return 0;
    fwrite(b, 1, len, f); fclose(f); return 1;
}
static long padoff(long slen) { long l = slen + 1; return (l % 4 == 0) ? l : ((l / 4) + 1) * 4; }

static const char *setWallpaperSpec(const char *specIn)
{
    const char *ARC = "ENVARC:SYS/Wanderer/global.prefs", *LIVE = "ENV:SYS/Wanderer/global.prefs";
    long len, p, outlen; UBYTE *b, *out; int pending = 0, done = 0; long hdrpos = 0;
    char spec[420], bak[120];
    b = readall(LIVE, &len);
    if (!b) b = readall(ARC, &len);
    if (!b || len < 20 || memcmp(b, "FORM", 4)) { free(b); return "Could not read Wanderer settings."; }
    snprintf(bak, sizeof(bak), "%s.bak", ARC);
    { FILE *f = fopen(bak, "rb"); if (f) fclose(f); else writeall(bak, b, len); }
    snprintf(spec, sizeof(spec), "%s", specIn);
    out = malloc(len + 1024); memcpy(out, b, 12); outlen = 12; p = 12;
    while (p + 8 <= len)
    {
        unsigned long sz = rbe32(b + p + 4); long adv = 8 + sz + (sz & 1);
        UBYTE *d = b + p + 8;
        if (p + adv > len) { free(b); free(out); return "Wanderer settings look damaged; nothing changed."; }
        if (pending && !done)
        {
            long ol = 0, oldoff, taglen, off, nsz;
            while (ol < (long)sz && d[ol]) ol++;
            oldoff = padoff(ol); taglen = (long)sz - oldoff; off = padoff((long)strlen(spec));
            if (taglen < 0) taglen = 0;
            nsz = off + taglen;
            memcpy(out + outlen, "WANR", 4); wbe32(out + outlen + 4, nsz);
            memset(out + outlen + 8, 0, off); memcpy(out + outlen + 8, spec, strlen(spec));
            memcpy(out + outlen + 8 + off, d + oldoff, taglen);
            outlen += 8 + nsz; if (nsz & 1) out[outlen++] = 0;
            /* header: size field (little endian) */
            { UBYTE *hs = out + hdrpos + 100; hs[0] = nsz; hs[1] = nsz >> 8; hs[2] = nsz >> 16; hs[3] = nsz >> 24; }
            done = 1; pending = 0;
        }
        else
        {
            if (!done && sz == 104 && !strncmp((char *)d, "wanderer:viewsettings.Workbench", 31) && d[31] == 0)
            { pending = 1; hdrpos = outlen + 8; }
            memcpy(out + outlen, b + p, adv); outlen += adv;
        }
        p += adv;
    }
    if (!done) { free(b); free(out); return "Wanderer has no saved background yet. Open Wanderer prefs once and press Save."; }
    wbe32(out + 4, outlen - 8);
    writeall(ARC, out, outlen);
    writeall(LIVE, out, outlen);
    free(b); free(out);
    return NULL;
}

static const char *setWallpaper(const char *img)
{
    char spec[420];
    snprintf(spec, sizeof(spec), "5:%s", img);
    return setWallpaperSpec(spec);
}
/* a solid colour: a Zune pen spec, 32 bits per channel (the byte repeated) */
static const char *setSolid(int r, int g, int b)
{
    char spec[80];
    snprintf(spec, sizeof(spec), "2:r%02x%02x%02x%02x,%02x%02x%02x%02x,%02x%02x%02x%02x", r, r, r, r, g, g, g, g, b, b, b, b);
    return setWallpaperSpec(spec);
}

static int browseFile(char *out, int n)
{
    int ok = 0;
    struct FileRequester *fr = AllocAslRequestTags(ASL_FileRequest,
        ASLFR_TitleText, (IPTR)"Choose a wallpaper image",
        ASLFR_InitialDrawer, (IPTR)"SYS:",
        ASLFR_DoPatterns, TRUE,
        ASLFR_InitialPattern, (IPTR)"#?.(jpg|jpeg|png|bmp|gif|iff|ilbm)",
        TAG_DONE);
    if (fr)
    {
        if (AslRequest(fr, NULL))
        {
            strncpy(out, (char *)fr->fr_Drawer, n - 1); out[n - 1] = 0;
            AddPart((STRPTR)out, fr->fr_File, n);
            ok = 1;
        }
        FreeAslRequest(fr);
    }
    return ok;
}



static const char *themeName(int night, int classic)
{
    if (night) return classic ? "SanpOS-Night-Classicbuttons" : "SanpOS-Night";
    return classic ? "SanpOS-Modern-classicbuttons" : "SanpOS-Modern";
}

static long slurp(const char *path, char *buf, long max);
static void currentTheme(int *night, int *classic)
{
    char buf[256];
    *night = 0; *classic = 0; buf[0] = 0;
    if (slurp("ENVARC:SYS/theme.var", buf, sizeof buf) > 0 || GetVar((STRPTR)"SYS/theme.var", buf, sizeof(buf), GVF_GLOBAL_ONLY) > 0)
    {
        if (strstr(buf, "Night")) *night = 1;
        if (ci_has(buf, "classicbuttons")) *classic = 1;
    }
}


static int fexists(const char *p) { BPTR l = Lock((STRPTR)p, SHARED_LOCK); if (l) { UnLock(l); return 1; } return 0; }
static long slurp(const char *path, char *buf, long max)
{
    BPTR f = Open((STRPTR)path, MODE_OLDFILE); long n = 0;
    if (f) { n = Read(f, buf, max - 1); Close(f); if (n < 0) n = 0; }
    buf[n] = 0; return n;
}
static int isImage(const char *n)
{
    size_t l = strlen(n); static const char *E[] = { ".jpg", ".jpeg", ".png", ".gif", ".bmp", ".webp", ".ilbm", ".iff", NULL }; int i;
    for (i = 0; E[i]; i++) { size_t k = strlen(E[i]); if (l > k && ci_eq(n + l - k, E[i], (int)k)) return 1; }
    return 0;
}
/* run C:SanpGet -b on a list of "url<TAB>file" lines; returns 0 if all downloaded */
static int runBatch(const char *lines)
{
    BPTR f = Open("T:sanp_b.lst", MODE_NEWFILE), in, out; LONG rc;
    if (!f) return 99;
    Write(f, (APTR)lines, (LONG)strlen(lines)); Close(f);
    in = Open("NIL:", MODE_OLDFILE); out = Open("NIL:", MODE_NEWFILE);
    rc = SystemTags((STRPTR)"C:SanpGet -b T:sanp_b.lst", SYS_Input, (IPTR)in, SYS_Output, (IPTR)out, TAG_DONE);
    if (rc == -1) { if (in) Close(in); if (out) Close(out); return 98; }
    return (int)rc;
}
static void fileErr(const char *file, char *err, int en)
{
    char ef[320]; snprintf(ef, sizeof ef, "%s.err", file);
    if (slurp(ef, err, en) <= 0) snprintf(err, en, "download failed");
}
static const char *applyItem(int k)
{
    static char msg[300]; char url[1000], lines[1400], err[260], path[320], nm[48]; int i, o = 0, want = 1920; const char *ext;
    struct Screen *sc; BPTR lk;
    if (!wp[k].url[0])                                     /* a picture from my drawers */
    {
        const char *e = setWallpaper(wp[k].file);
        if (e) return e;
        snprintf(curWall, sizeof curWall, "%s", wp[k].file);
        snprintf(msg, sizeof msg, "Wallpaper set: %s", wp[k].title); return msg;
    }
    sc = LockPubScreen(NULL); if (sc) { if (sc->Width > 2000) want = 3840; UnlockPubScreen(NULL, sc); }
    for (i = 0; wp[k].title[i] && o < 40; i++) if ((wp[k].title[i] >= '0' && wp[k].title[i] <= '9') || (wp[k].title[i] >= 'A' && wp[k].title[i] <= 'Z') || (wp[k].title[i] >= 'a' && wp[k].title[i] <= 'z')) nm[o++] = wp[k].title[i];
    nm[o] = 0; if (!o) strcpy(nm, "picture");
    us_fullurl(url, sizeof url, &wp[k], want);
    ext = strrchr(url, '.'); if (!ext || strlen(ext) > 5 || strpbrk(ext + 1, "/:\\ \"*?") ) ext = ".jpg";
    lk = CreateDir("SYS:Prefs/Presets/Wallpapers"); if (lk) UnLock(lk);
    lk = CreateDir(ON_DIR); if (lk) UnLock(lk);
    snprintf(path, sizeof path, ON_DIR "/%s%s", nm, ext);
    snprintf(lines, sizeof lines, "%s\t%s\n", url, path);
    if (runBatch(lines)) { fileErr(path, err, sizeof err); snprintf(msg, sizeof msg, "%s", err); return msg; }
    { const char *e = setWallpaper(path); if (e) return e; }
    snprintf(curWall, sizeof curWall, "%s", path);
    snprintf(msg, sizeof msg, "Wallpaper set: %s - %s (%s). Saved in " ON_DIR, wp[k].title, wp[k].who, wp[k].lic);
    return msg;
}

/* ======================================================================== the new part */
/* decode any picture the system has a datatype for into an ARGB array, scaled down to fit mw x mh */
static int load_pic(const char *path, int mw, int mh, u32 **out, int *ow, int *oh)
{
    Object *dto; struct BitMapHeader *bm = NULL; int ok = 0;
    *out = NULL; *ow = *oh = 0;
    dto = NewDTObject((STRPTR)path, DTA_GroupID, GID_PICTURE, PDTA_Remap, FALSE, TAG_DONE);
    if (!dto) return 0;
    DoMethod(dto, DTM_PROCLAYOUT, NULL, TRUE);
    GetDTAttrs(dto, PDTA_BitMapHeader, (IPTR)&bm, TAG_DONE);
    if (bm && bm->bmh_Width && bm->bmh_Height)
    {
        ULONG w = bm->bmh_Width, h = bm->bmh_Height, tw, th, x, y; UBYTE *row; u32 *pix;
        if ((unsigned long long)w * mh > (unsigned long long)h * mw) { tw = mw; th = (ULONG)((unsigned long long)h * mw / w); }
        else { th = mh; tw = (ULONG)((unsigned long long)w * mh / h); }
        if (tw > w) tw = w; if (th > h) th = h;
        if (tw < 1) tw = 1; if (th < 1) th = 1;
        row = (UBYTE *)AllocVec(w * 4, MEMF_ANY); pix = (u32 *)malloc((size_t)tw * th * 4);
        if (row && pix)
        {
            for (y = 0; y < th; y++)
            {
                ULONG sy = (ULONG)((unsigned long long)y * h / th);
                DoMethod(dto, PDTM_READPIXELARRAY, (IPTR)row, PBPAFMT_ARGB, w * 4, 0, sy, w, 1);
                for (x = 0; x < tw; x++)
                {
                    UBYTE *sp = row + (ULONG)((unsigned long long)x * w / tw) * 4;
                    pix[y * tw + x] = 0xFF000000u | ((u32)sp[1] << 16) | ((u32)sp[2] << 8) | sp[3];
                }
            }
            *out = pix; *ow = (int)tw; *oh = (int)th; ok = 1; pix = NULL;
        }
        if (row) FreeVec(row);
        free(pix);
    }
    DisposeDTObject(dto);
    return ok;
}

/* ---- timer: one request, never queued twice (see Meridian: queuing one request twice freezes timer.device) ---- */
static struct MsgPort *tport; static struct timerequest *treq; static int tpend;
static void timer_stop(void) { if (tpend) { AbortIO((struct IORequest *)treq); WaitIO((struct IORequest *)treq); tpend = 0; } if (tport) SetSignal(0, 1UL << tport->mp_SigBit); }
static void timer_start(ULONG msec)
{
    if (!treq || tpend) return;
    treq->tr_node.io_Command = TR_ADDREQUEST; treq->tr_time.tv_secs = msec / 1000; treq->tr_time.tv_micro = (msec % 1000) * 1000;
    SendIO((struct IORequest *)treq); tpend = 1;
}
static void redraw_now(void) { if (g_canvas) MUI_Redraw(g_canvas, MADF_DRAWOBJECT); }
static void want_frame(ULONG ms) { if (treq) timer_start(ms); else redraw_now(); }
static void busy(int on) { struct Window *w = g_win ? (struct Window *)XGET(g_win, MUIA_Window_Window) : NULL; if (w) SetWindowPointer(w, WA_BusyPointer, on ? TRUE : FALSE, TAG_DONE); }
static void toast(const char *m, int kind) { app_toast(app, m, kind); want_frame(8); }
static void say(const char *t) { snprintf(app->wpStatus, sizeof app->wpStatus, "%s", t); }
static void info(const char *t) { snprintf(app->wpInfo, sizeof app->wpInfo, "%s", t); }

/* ---- the canvas: an MUI area that blits the software-rendered window ---- */
struct CanvasData { struct MUI_EventHandlerNode ehn; u32 *buf; LONG cap; int down; struct timeval last; int haslast; long penSec; };
static struct MUI_CustomClass *CanvasCl;
static int g_penDark;
static void compute_dark(Object *obj)
{
    ULONG rgb[3]; struct Screen *scr = _screen(obj);
    if (!scr) return;
    GetRGB32(scr->ViewPort.ColorMap, _pens(obj)[MPEN_BACKGROUND], 1, rgb);
    g_penDark = (((rgb[0] >> 24) * 30 + (rgb[1] >> 24) * 59 + (rgb[2] >> 24) * 11) / 100) < 110;
}
static void read_pens(Object *obj)
{   /* the live Zune pens: the app follows whatever theme the system is using */
    ULONG c[3]; struct Screen *scr = _screen(obj); LONG *pens = (LONG *)_pens(obj);
    if (!scr || !app) return;
    GetRGB32(scr->ViewPort.ColorMap, pens[MPEN_BACKGROUND], 1, c); app->zbg = ((c[0] >> 24) << 16) | ((c[1] >> 24) << 8) | (c[2] >> 24);
    GetRGB32(scr->ViewPort.ColorMap, pens[MPEN_TEXT], 1, c);       app->ztext = ((c[0] >> 24) << 16) | ((c[1] >> 24) << 8) | (c[2] >> 24);
    GetRGB32(scr->ViewPort.ColorMap, pens[MPEN_FILL], 1, c);       app->zfill = ((c[0] >> 24) << 16) | ((c[1] >> 24) << 8) | (c[2] >> 24);
    app->zdark = g_penDark; app->zvalid = 1;
}
static void refresh_sys(void)
{
    struct Screen *scr = LockPubScreen(NULL);
    app->memFreeMB = (int)(AvailMem(MEMF_ANY) / 1048576UL); app->memTotMB = (int)(AvailMem(MEMF_ANY | MEMF_TOTAL) / 1048576UL);
    if (scr) { app->scrW = scr->Width; app->scrH = scr->Height; app->scrD = scr->RastPort.BitMap ? (int)GetBitMapAttr(scr->RastPort.BitMap, BMA_DEPTH) : 0; UnlockPubScreen(NULL, scr); }
    snprintf(app->execver, sizeof app->execver, "%ld.%ld", (long)SysBase->LibNode.lib_Version, (long)SysBase->LibNode.lib_Revision);
}
static int mapkey(struct IntuiMessage *im, UWORD code)
{
    switch (code) { case 0x41: return 1; case 0x44: case 0x43: return 2; case 0x45: return 3; case 0x4F: return 4; case 0x4E: return 5; case 0x46: return 8; case 0x42: return 9; case 0x70: return 6; case 0x71: return 7; }
    return 0;
}
static IPTR CanvasHandle(struct IClass *cl, Object *obj, struct MUIP_HandleEvent *m)
{
    struct CanvasData *d = (struct CanvasData *)INST_DATA(cl, obj); struct IntuiMessage *im = m->imsg; LONG mx, my; int eat = 0;
    if (!im) return 0;
    mx = im->MouseX - _mleft(obj); my = im->MouseY - _mtop(obj);
    if (im->Class == IDCMP_MOUSEMOVE) { if (app_input_mouse(app, mx, my, d->down)) want_frame(24); return 0; }
    if (im->Class == IDCMP_MOUSEBUTTONS)
    {
        UWORD code = im->Code;
        if (code == SELECTDOWN) { d->down = 1; app_input_mouse(app, mx, my, 1); want_frame(4); eat = 1; }
        else if (code == SELECTUP) { d->down = 0; app_input_mouse(app, mx, my, 0); want_frame(4); eat = 1; }
        return eat ? MUI_EventHandlerRC_Eat : 0;
    }
    if (im->Class == IDCMP_RAWKEY)
    {
        UWORD code = im->Code; int up = (code & IECODE_UP_PREFIX) != 0; code &= ~IECODE_UP_PREFIX;
        if (up) return 0;
        if (code == RAWKEY_NM_WHEEL_UP) { app_input_wheel(app, 1); want_frame(4); return MUI_EventHandlerRC_Eat; }
        if (code == RAWKEY_NM_WHEEL_DOWN) { app_input_wheel(app, -1); want_frame(4); return MUI_EventHandlerRC_Eat; }
        { int k = mapkey(im, code); if (k) { app_input_key(app, k); want_frame(4); return MUI_EventHandlerRC_Eat; } }
        if (code < 0x60)
        {
            struct InputEvent ie; char kb[16]; LONG n, q; char u8[24]; int o = 0;
            memset(&ie, 0, sizeof ie); ie.ie_Class = IECLASS_RAWKEY; ie.ie_Code = code; ie.ie_Qualifier = im->Qualifier; ie.ie_EventAddress = im->IAddress ? *((APTR *)im->IAddress) : NULL;
            n = KeymapBase ? MapRawKey(&ie, kb, sizeof kb, NULL) : 0;
            if (n <= 0 || (unsigned char)kb[0] == 0x9B) return 0;
            for (q = 0; q < n && o < 20; q++)
            {   unsigned char c = (unsigned char)kb[q]; if (c < 32 || c == 127) continue;
                if (c < 128) u8[o++] = (char)c; else { u8[o++] = (char)(0xC0 | (c >> 6)); u8[o++] = (char)(0x80 | (c & 63)); } }
            u8[o] = 0; if (o) { app_input_text(app, u8); want_frame(4); return MUI_EventHandlerRC_Eat; }
        }
    }
    return 0;
}
BOOPSI_DISPATCHER(IPTR, CanvasDispatch, cl, obj, msg)
{
    struct CanvasData *d;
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
        d = INST_DATA(cl, obj); compute_dark(obj); read_pens(obj);
        d->ehn.ehn_Priority = 0; d->ehn.ehn_Flags = 0; d->ehn.ehn_Object = obj; d->ehn.ehn_Class = cl; d->ehn.ehn_Events = IDCMP_MOUSEBUTTONS | IDCMP_RAWKEY | IDCMP_MOUSEMOVE;
        DoMethod(_win(obj), MUIM_Window_AddEventHandler, (IPTR)&d->ehn);
        return TRUE;
    case MUIM_Cleanup:
        d = INST_DATA(cl, obj); DoMethod(_win(obj), MUIM_Window_RemEventHandler, (IPTR)&d->ehn);
        return DoSuperMethodA(cl, obj, msg);
    case MUIM_AskMinMax:
    {
        struct MUIP_AskMinMax *m = (struct MUIP_AskMinMax *)msg;
        DoSuperMethodA(cl, obj, msg);
        m->MinMaxInfo->MinWidth += 640; m->MinMaxInfo->DefWidth += 1180; m->MinMaxInfo->MaxWidth += 8000;
        m->MinMaxInfo->MinHeight += 440; m->MinMaxInfo->DefHeight += 780; m->MinMaxInfo->MaxHeight += 8000;
        return 0;
    }
    case MUIM_HandleEvent:
        return CanvasHandle(cl, obj, (struct MUIP_HandleEvent *)msg);
    case MUIM_Draw:
    {
        struct MUIP_Draw *m = (struct MUIP_Draw *)msg; LONG w, h; struct timeval now; int dt, anim;
        DoSuperMethodA(cl, obj, msg); d = INST_DATA(cl, obj);
        if (!(m->flags & (MADF_DRAWOBJECT | MADF_DRAWUPDATE))) return 0;
        w = _mwidth(obj); h = _mheight(obj); if (w < 64 || h < 64) return 0;
        if ((LONG)w * h > d->cap) { if (d->buf) FreeVec(d->buf); d->cap = w * h; d->buf = (u32 *)AllocVec((ULONG)d->cap * 4, MEMF_ANY); if (!d->buf) { d->cap = 0; return 0; } }
        gettimeofday(&now, NULL);
        if (now.tv_sec != d->penSec) { d->penSec = now.tv_sec; compute_dark(obj); read_pens(obj); }          /* follow the Zune pens live */
        dt = d->haslast ? (int)((now.tv_sec - d->last.tv_sec) * 1000 + (now.tv_usec - d->last.tv_usec) / 1000) : 16;
        if (dt < 1) dt = 1; if (dt > 100) dt = 100; d->last = now; d->haslast = 1;
        if (app->page == P_ABOUT) refresh_sys();
        anim = app_frame(app, d->buf, (int)w, (int)h, dt);
        WritePixelArray(d->buf, 0, 0, w * 4, _rp(obj), _mleft(obj), _mtop(obj), w, h, RECTFMT_BGRA32);
        if (anim) timer_start(18);
        if (app->act != A_NONE) DoMethod(g_app, MUIM_Application_ReturnID, 500);       /* a click asked for something: the main loop does the work */
        return 0;
    }
    }
    return DoSuperMethodA(cl, obj, msg);
}
BOOPSI_DISPATCHER_END

/* ---- the window backdrop: the current wallpaper, blurred and tinted by the renderer ---- */
static const char *currentWallpaperPath(void)
{
    static char path[400]; long len, p; UBYTE *b; int seen = 0; path[0] = 0;
    b = readall("ENV:SYS/Wanderer/global.prefs", &len); if (!b) b = readall("ENVARC:SYS/Wanderer/global.prefs", &len);
    if (!b || len < 20) { free(b); return path; }
    p = 12;
    while (p + 8 <= len)
    {
        unsigned long sz = rbe32(b + p + 4); long adv = 8 + sz + (sz & 1); UBYTE *d = b + p + 8;
        if (p + adv > len) break;
        if (seen) { if (sz > 2 && d[0] == '5' && d[1] == ':') { snprintf(path, sizeof path, "%.*s", (int)(sz - 2 < 390 ? sz - 2 : 390), (char *)d + 2); } break; }
        if (sz == 104 && !strncmp((char *)d, "wanderer:viewsettings.Workbench", 31) && d[31] == 0) seen = 1;
        p += adv;
    }
    free(b); return path;
}
static void set_backdrop(const char *file)
{
    u32 *pix; int w, h;
    if (!file || !file[0]) return;
    if (load_pic(file, 480, 300, &pix, &w, &h)) { free(app->wallImg); app->wallImg = pix; app->wallW = w; app->wallH = h; app_backdrop_changed(app); }
}

/* ---- lists ---- */
static void load_tools(void)
{
    int i, n = 0; nTools = scan("SYS:Prefs", tools, 0);
    for (i = 0; i < nTools && n < MAXN; i++) { if (ci_has(tools[i], "SanpOS_Settings") || ci_has(tools[i], ".prefs") || ci_has(tools[i], "wanderer") || ci_has(tools[i], "palette") || ci_has(tools[i], "pointer") || ci_has(tools[i], "appearance") || ci_has(tools[i], "icontrol") || ci_has(tools[i], "wbpattern") || ci_has(tools[i], "backdrop") || ci_has(tools[i], "theme") || ci_has(tools[i], "boingicon")) continue; snprintf(app->tools[n++], NLEN, "%s", tools[i]); }
    app->ntools = n;
    nStartup = 0; app->nstart = 0;                      /* the Workbench start list is not shown to the user */
    for (i = 0; i < nStartup; i++) snprintf(app->startup[i], NLEN, "%s", startup[i]);
}
static void add_src(int kind, const char *label, const char *arg)
{
    if (app->nsrc >= NSRC) return;
    app->src[app->nsrc].kind = kind; snprintf(app->src[app->nsrc].label, NLEN, "%s", label); snprintf(srcArg[app->nsrc], sizeof srcArg[0], "%s", arg); app->nsrc++;
}
static void build_sources(void)
{
    static const char *CAT[][2] = { {"Night","night"}, {"Cyberpunk","cyberpunk neon city night"}, {"Neon city","neon lights city"}, {"Modern","modern architecture"}, {"Minimal","minimalist"},
        {"Abstract","abstract"}, {"Dark and moody","dark moody"}, {"Space","nebula galaxy"}, {"Milky Way","milky way"}, {"Aurora","aurora borealis"}, {"Mountains","mountains"},
        {"Forest","forest"}, {"Ocean","ocean waves"}, {"Beach","tropical beach"}, {"Sunset","sunset"}, {"Sunrise","sunrise"}, {"Winter","winter snow"}, {"Autumn","autumn leaves"},
        {"Desert","desert dunes"}, {"City skyline","city skyline"}, {"Waterfall","waterfall"}, {"Lake","lake reflection"}, {"Flowers","flowers macro"}, {"Clouds","clouds sky"},
        {"Futuristic","futuristic"}, {"Retro and synthwave","retro synthwave"}, {"Japan","Japan"}, {"Underwater","underwater coral"}, {"Fog","fog mist"}, {"Storm","thunderstorm lightning"},
        {"Volcano","volcano"}, {"Islands","island"}, {"Bridges","bridge"}, {"Gardens","garden"}, {"Old towns","old town street"}, {"Cathedrals","cathedral interior"}, {"Pattern","pattern texture"}, {NULL, NULL} };
    char p[300]; int i;
    app->nsrc = 0; nWpFolders = scan("SYS:Prefs/Presets/Wallpapers", wpFolders, 1);
    for (i = 0; i < nWpFolders; i++) { snprintf(p, sizeof p, "SYS:Prefs/Presets/Wallpapers/%s", wpFolders[i]); add_src(0, wpFolders[i], p); }
    add_src(2, "Pick a colour", "");
    for (i = 0; CAT[i][0]; i++) add_src(1, CAT[i][0], CAT[i][1]);
}

/* ---- wallpaper thumbnails ---- */
static void show_cells(void)
{
    int i;
    app->wpSel = -1; app->nwp = nWp;
    for (i = 0; i < NWP; i++) { free(app->wpPix[i]); app->wpPix[i] = NULL; app->wpW[i] = app->wpH[i] = 0; if (i < nWp) snprintf(app->wpTitle[i], NLEN, "%s", wp[i].title); }
    for (i = 0; i < nWp; i++)
    {
        if (wp[i].file[0]) load_pic(wp[i].file, 360, 225, &app->wpPix[i], &app->wpW[i], &app->wpH[i]);
        redraw_now();                                  /* the thumbnails appear one by one */
    }
}
static void local_page(int page)
{
    char path[300]; int total = 0, i, k; static char names[MAXN][NLEN];
    busy(1); app->wpLoading = 1;
    nWpFiles = scan(curArg, wpFiles, 0);
    for (i = 0; i < nWpFiles; i++) if (isImage(wpFiles[i])) { strcpy(names[total], wpFiles[i]); total++; }
    if (page * NWP >= total) page = total ? (total - 1) / NWP : 0;
    if (page < 0) page = 0;
    locPage = page; nWp = 0;
    for (k = page * NWP; k < total && nWp < NWP; k++, nWp++)
    {
        memset(&wp[nWp], 0, sizeof wp[nWp]);
        snprintf(wp[nWp].title, sizeof wp[nWp].title, "%s", names[k]);
        snprintf(wp[nWp].file, sizeof wp[nWp].file, "%s/%s", curArg, names[k]);
    }
    snprintf(path, sizeof path, "%d pictures here%s", total, total > NWP ? " - use the arrows for more" : "");
    say(total ? path : "No pictures in this drawer yet"); info(curArg);
    show_cells();
    app->wpLoading = 0; busy(0); want_frame(8);
}
static void online_load(long offset)
{
    char url[1000], lines[2200], err[260]; static char json[600 * 1024]; long n; int i, tries, rc;
    busy(1); app->wpLoading = 1; say("Searching Wikimedia Commons..."); nWp = 0; show_cells(); redraw_now();
    for (tries = 0; tries < 2; tries++)
    {
        us_searchurl(url, sizeof url, curArg, curFeatured, offset);
        snprintf(lines, sizeof lines, "%s\tT:sanp_q.json\n", url);
        rc = runBatch(lines);
        if (rc) { fileErr("T:sanp_q.json", err, sizeof err); say(rc >= 98 ? "SanpGet is missing - run the installer again" : err); goto done; }
        n = slurp("T:sanp_q.json", json, sizeof json);
        if (us_apierr(json, n, err, sizeof err)) { say(err); goto done; }
        nWp = us_parse(json, n, wp, NWP);
        if (nWp >= 3 || !curFeatured || offset > 0) break;
        curFeatured = 0;
    }
    if (nWp == 0) { say(offset ? "No more pictures for this word" : "Nothing found - try another word"); show_cells(); goto done; }
    curOffset = offset; say("Loading previews..."); redraw_now();
    lines[0] = 0;
    for (i = 0; i < nWp; i++)
    {
        char l[420]; snprintf(wp[i].file, sizeof wp[i].file, "T:sanp_th%d.jpg", i);
        snprintf(l, sizeof l, "%s\t%s\n", wp[i].thumb, wp[i].file); strncat(lines, l, sizeof lines - strlen(lines) - 1);
    }
    runBatch(lines);
    for (i = 0; i < nWp; i++) if (!fexists(wp[i].file)) wp[i].file[0] = 0;
    show_cells();
    snprintf(err, sizeof err, "%d pictures from Wikimedia Commons", nWp); say(err);
    info("Free pictures - the author and licence are shown when you pick one");
done:
    app->wpLoading = 0; busy(0); want_frame(8);
}
static int first_source_of_kind(int k) { int i; for (i = 0; i < app->nsrc; i++) if (app->src[i].kind == k) return i; return -1; }
static void start_source(int idx)
{
    if (idx < 0 || idx >= app->nsrc) return;
    curKind = app->src[idx].kind; snprintf(curArg, sizeof curArg, "%s", srcArg[idx]);
    app->cursrc = idx; app->curkind = curKind;
    if (curKind == 2) { want_frame(4); return; }
    if (curKind == 0) local_page(0); else { curFeatured = 1; online_load(0); }
}

/* ---- pointers ---- */
static void __attribute__((unused)) load_pointers_old(void)
{
    static const char *R[] = { "SYS:Prefs/Presets/Pointers", "SYS:Prefs/Presets/Pointer", "SYS:Prefs/Presets/Cursors", "SYS:Prefs/Presets/Mouse", "SYS:Prefs/Presets/Pointer Sets", NULL };
    int r, n = 0; static char tmp[MAXN][NLEN];
    app->ptrFlat = 0;
    for (r = 0; R[r] && !n; r++)
    {
        strcpy(ptrRoot, R[r]); app->ptrFlat = 0; n = scan(ptrRoot, tmp, 1);
        if (!n) { n = scan(ptrRoot, tmp, 0); app->ptrFlat = n > 0; }
    }
    if (!n) { strcpy(ptrRoot, R[0]); snprintf(app->ptrInfo, sizeof app->ptrInfo, "No pointer sets found in SYS:Prefs/Presets/Pointers"); }
    app->nptrF = n; { int i; for (i = 0; i < n; i++) snprintf(app->ptrF[i], NLEN, "%s", tmp[i]); }
    app->ptrFSel = -1; app->ptrFileSel = -1;
}
static void ptr_preview(const char *path)
{
    free(app->ptrPix); app->ptrPix = NULL; app->ptrW = app->ptrH = 0;
    load_pic(path, 128, 128, &app->ptrPix, &app->ptrW, &app->ptrH);
}

/* ---- theme: the same steps as 1.1 (THEMES: variable, C:Decoration, C:ZuneTheme). Only Light/Night and Modern/Classic buttons exist. ---- */
/* ---- Keyboard and mouse: the same file and the same scales as the AROS Input preferences ---- */
#define INP_ENV    "ENV:SYS/input.prefs"
#define INP_ENVARC "ENVARC:SYS/input.prefs"
#define INP_LEN 116
#define KMS_LEN 70
static unsigned char g_inraw[INP_LEN], g_kms[KMS_LEN]; static int g_haveKms;
static unsigned long be32(const unsigned char *p) { return ((unsigned long)p[0] << 24) | ((unsigned long)p[1] << 16) | ((unsigned long)p[2] << 8) | p[3]; }
static unsigned be16(const unsigned char *p) { return (unsigned)((p[0] << 8) | p[1]); }
static void put32(unsigned char *p, unsigned long v) { p[0] = (unsigned char)(v >> 24); p[1] = (unsigned char)(v >> 16); p[2] = (unsigned char)(v >> 8); p[3] = (unsigned char)v; }
static void put16(unsigned char *p, unsigned v) { p[0] = (unsigned char)(v >> 8); p[1] = (unsigned char)v; }
static void input_defaults(void)
{
    memset(g_inraw, 0, sizeof g_inraw); strcpy((char *)g_inraw, "usa"); put16(g_inraw + 16, 1);
    put32(g_inraw + 18, 0); put32(g_inraw + 22, 500000); put32(g_inraw + 26, 0); put32(g_inraw + 30, 500000); put32(g_inraw + 34, 0); put32(g_inraw + 38, 40000);
    put16(g_inraw + 42, 0xFFFF); strcpy((char *)g_inraw + 48, "usa"); g_haveKms = 0;
}
static int input_read(const char *path)
{
    unsigned char buf[2048]; BPTR fh = Open((STRPTR)path, MODE_OLDFILE); LONG n, pos; int got = 0;
    if (!fh) return 0;
    n = Read(fh, buf, sizeof buf); Close(fh);
    if (n < 24 || memcmp(buf, "FORM", 4) || memcmp(buf + 8, "PREF", 4)) return 0;
    for (pos = 12; pos + 8 <= n; )
    {   unsigned long sz = be32(buf + pos + 4); const unsigned char *d = buf + pos + 8;
        if (pos + 8 + (LONG)sz > n) break;
        if (!memcmp(buf + pos, "INPT", 4)) { memset(g_inraw, 0, sizeof g_inraw); memcpy(g_inraw, d, sz < INP_LEN ? sz : INP_LEN); got = 1; }
        else if (!memcmp(buf + pos, "KMSW", 4)) { memset(g_kms, 0, sizeof g_kms); memcpy(g_kms, d, sz < KMS_LEN ? sz : KMS_LEN); g_haveKms = 1; }
        pos += 8 + (LONG)sz + (LONG)(sz & 1);
    }
    return got;
}
static int clampi(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }
static void load_input(App *a)
{
    unsigned long micro; unsigned ticks;
    input_defaults();
    if (!input_read(INP_ENV)) input_read(INP_ENVARC);
    a->inRate = clampi(12 - (int)(be32(g_inraw + 38) / 20000), 0, 12);
    micro = be32(g_inraw + 30) + be32(g_inraw + 26) * 1000000UL; a->inDelay = clampi((int)(micro / 20000) - 1, 0, 74);
    micro = be32(g_inraw + 22) + be32(g_inraw + 18) * 1000000UL; a->inDbl = clampi((int)(micro / 20000) - 1, 0, 199);
    ticks = be16(g_inraw + 16); a->inSpeed = (ticks == 3 || ticks == 4) ? 0 : ticks == 2 ? 1 : 2;
    a->inAccel = be16(g_inraw + 42) != 0; a->inSwap = g_inraw[115] != 0;
}
static int input_write(const char *path)
{
    unsigned char out[12 + 14 + 8 + INP_LEN + 8 + KMS_LEN], *p = out; unsigned long total; BPTR fh;
    memcpy(p, "FORM", 4); p += 8; memcpy(p, "PREF", 4); p += 4;
    memcpy(p, "PRHD", 4); put32(p + 4, 6); memset(p + 8, 0, 6); p += 14;
    memcpy(p, "INPT", 4); put32(p + 4, INP_LEN); memcpy(p + 8, g_inraw, INP_LEN); p += 8 + INP_LEN;
    if (g_haveKms) { memcpy(p, "KMSW", 4); put32(p + 4, KMS_LEN); memcpy(p + 8, g_kms, KMS_LEN); p += 8 + KMS_LEN; }
    total = (unsigned long)(p - out); put32(out + 4, total - 8);
    fh = Open((STRPTR)path, MODE_NEWFILE); if (!fh) return 0;
    if (Write(fh, out, (LONG)total) != (LONG)total) { Close(fh); return 0; }
    Close(fh); return 1;
}
static const char *save_input(App *a)
{
    unsigned long m;
    put16(g_inraw + 16, (unsigned)(1 << (2 - clampi(a->inSpeed, 0, 2))));
    m = 20000UL + (unsigned long)clampi(a->inDbl, 0, 199) * 20000UL; put32(g_inraw + 18, m / 1000000UL); put32(g_inraw + 22, m % 1000000UL);
    m = 20000UL + (unsigned long)clampi(a->inDelay, 0, 74) * 20000UL; put32(g_inraw + 26, m / 1000000UL); put32(g_inraw + 30, m % 1000000UL);
    put32(g_inraw + 34, 0); put32(g_inraw + 38, (unsigned long)(12 - clampi(a->inRate, 0, 12)) * 20000UL);
    put16(g_inraw + 42, a->inAccel ? 0xFFFF : 0);
    g_inraw[112] = g_inraw[113] = g_inraw[114] = 0; g_inraw[115] = a->inSwap ? 1 : 0;
    mkdirs("ENV:SYS"); mkdirs("ENVARC:SYS");
    if (!input_write(INP_ENV)) return "Could not write " INP_ENV;
    if (!input_write(INP_ENVARC)) return "Could not write " INP_ENVARC;
    return NULL;
}

/* ---- Fonts: the same file as the AROS Font preferences (three FONT chunks of 156 bytes: Workbench, System, Screen) ---- */
#define FNT_ENV    "ENV:SYS/font.prefs"
#define FNT_ENVARC "ENVARC:SYS/font.prefs"
#define FNT_LEN 156
static unsigned char g_fp[3][FNT_LEN];
static void fonts_default(void)
{   int k; memset(g_fp, 0, sizeof g_fp);
    for (k = 0; k < 3; k++) { put16(g_fp[k] + 14, (unsigned)k); put16(g_fp[k] + 24, 8); strcpy((char *)g_fp[k] + 28, "topaz.font"); }
}
static int fonts_read(const char *path)
{
    unsigned char buf[2048]; BPTR fh = Open((STRPTR)path, MODE_OLDFILE); LONG n, pos; int got = 0;
    if (!fh) return 0;
    n = Read(fh, buf, sizeof buf); Close(fh);
    if (n < 24 || memcmp(buf, "FORM", 4) || memcmp(buf + 8, "PREF", 4)) return 0;
    for (pos = 12; pos + 8 <= n; )
    {   unsigned long sz = be32(buf + pos + 4); const unsigned char *d = buf + pos + 8;
        if (pos + 8 + (LONG)sz > n) break;
        if (!memcmp(buf + pos, "FONT", 4) && sz >= FNT_LEN) { unsigned t = be16(d + 14); if (t < 3) { memcpy(g_fp[t], d, FNT_LEN); got++; } }
        pos += 8 + (LONG)sz + (LONG)(sz & 1);
    }
    return got;
}
static void load_fonts(App *a)
{
    static char tmp[MAXN][NLEN]; int n, i, k;
    a->nfont = 0; n = scan("FONTS:", tmp, 0);
    for (i = 0; i < n && a->nfont < 64; i++) { size_t ln = strlen(tmp[i]); if (ln > 5 && ci_eq(tmp[i] + ln - 5, ".font", 5)) snprintf(a->fontList[a->nfont++], NLEN, "%s", tmp[i]); }
    fonts_default(); if (!fonts_read(FNT_ENVARC)) fonts_read(FNT_ENV);          /* the saved choice, even while it waits for a restart */
    for (k = 0; k < 3; k++)
    {   const char *nm = (const char *)g_fp[k] + 28; int idx = -1, sz = (int)be16(g_fp[k] + 24);
        for (i = 0; i < a->nfont; i++) if (!strcasecmp(a->fontList[i], nm)) { idx = i; break; }
        if (idx < 0 && nm[0] && a->nfont < 64) { snprintf(a->fontList[a->nfont], NLEN, "%s", nm); idx = a->nfont++; }
        a->fontSel[k] = idx < 0 ? 0 : idx; a->fontSize[k] = clampi(sz ? sz : 8, 6, 72);
    }
}
static int fonts_write(const char *path)
{
    unsigned char out[12 + 14 + 3 * (8 + FNT_LEN)], *p = out; unsigned long total; BPTR fh; int k;
    memcpy(p, "FORM", 4); p += 8; memcpy(p, "PREF", 4); p += 4;
    memcpy(p, "PRHD", 4); put32(p + 4, 6); memset(p + 8, 0, 6); p += 14;
    for (k = 0; k < 3; k++) { memcpy(p, "FONT", 4); put32(p + 4, FNT_LEN); memcpy(p + 8, g_fp[k], FNT_LEN); p += 8 + FNT_LEN; }
    total = (unsigned long)(p - out); put32(out + 4, total - 8);
    fh = Open((STRPTR)path, MODE_NEWFILE); if (!fh) return 0;
    if (Write(fh, out, (LONG)total) != (LONG)total) { Close(fh); return 0; }
    Close(fh); return 1;
}
static const char *save_fonts(App *a)
{
    int k;
    if (a->nfont <= 0) return "No fonts found in FONTS:";
    for (k = 0; k < 3; k++)
    {   put16(g_fp[k] + 14, (unsigned)k); memset(g_fp[k] + 20, 0, 4); put16(g_fp[k] + 24, (unsigned)clampi(a->fontSize[k], 6, 72));
        memset(g_fp[k] + 28, 0, 128); strncpy((char *)g_fp[k] + 28, a->fontList[a->fontSel[k]], 127); }
    mkdirs("ENVARC:SYS");
    if (!fonts_write(FNT_ENVARC)) return "Could not write " FNT_ENVARC;
    return NULL;
}

/* ---- Date and time: set through the timer device, like the AROS Time preferences ---- */
static long days_from_civil(int y, int m, int d)
{   long era, yoe, doy, doe; y -= m <= 2; era = (y >= 0 ? y : y - 399) / 400; yoe = y - era * 400;
    doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1; doe = yoe * 365 + yoe / 4 - yoe / 100 + doy; return era * 146097 + doe - 719468; }
static void civil_from_days(long z, int *y, int *m, int *d)
{   long era, doe, yoe, doy, mp, yy; z += 719468; era = (z >= 0 ? z : z - 146096) / 146097; doe = z - era * 146097;
    yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365; yy = yoe + era * 400; doy = doe - (365 * yoe + yoe / 4 - yoe / 100); mp = (5 * doy + 2) / 153;
    *d = (int)(doy - (153 * mp + 2) / 5 + 1); *m = (int)(mp < 10 ? mp + 3 : mp - 9); *y = (int)(yy + (*m <= 2)); }
#define AMIGA_DAYS 2922L           /* days from 1970-01-01 to 1978-01-01 */
static void load_clock(App *a)
{   struct DateStamp ds; int y, m, d; DateStamp(&ds); civil_from_days((long)ds.ds_Days + AMIGA_DAYS, &y, &m, &d);
    a->dtY = y; a->dtMo = m; a->dtD = d; a->dtH = (int)ds.ds_Minute / 60; a->dtMi = (int)ds.ds_Minute % 60; }
static const char *set_clock(App *a)
{
    static const int ML[12] = { 31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31 };
    int y = clampi(a->dtY, 1978, 2099), m = clampi(a->dtMo, 1, 12), d = a->dtD, lim; long days; unsigned long secs;
    struct MsgPort *mp; struct timerequest *tr; const char *err = NULL;
    lim = ML[m - 1] + (m == 2 && ((y % 4 == 0 && y % 100 != 0) || y % 400 == 0)); d = clampi(d, 1, lim); a->dtD = d;
    days = days_from_civil(y, m, d) - AMIGA_DAYS; secs = (unsigned long)days * 86400UL + (unsigned long)clampi(a->dtH, 0, 23) * 3600UL + (unsigned long)clampi(a->dtMi, 0, 59) * 60UL;
    mp = CreateMsgPort(); if (!mp) return "Could not set the clock";
    tr = (struct timerequest *)CreateIORequest(mp, sizeof(struct timerequest));
    if (!tr) { DeleteMsgPort(mp); return "Could not set the clock"; }
    if (OpenDevice((CONST_STRPTR)"timer.device", UNIT_VBLANK, (struct IORequest *)tr, 0)) err = "Could not open the timer";
    else { tr->tr_node.io_Command = TR_SETSYSTIME; tr->tr_time.tv_secs = secs; tr->tr_time.tv_micro = 0; DoIO((struct IORequest *)tr); CloseDevice((struct IORequest *)tr); }
    DeleteIORequest((struct IORequest *)tr); DeleteMsgPort(mp);
    if (!err) runcmd("C:SetClock SAVE", 0);                    /* keeps the time over a restart when the machine has a battery clock */
    return err;
}

/* ---- Pointer: the same file as the AROS Pointer preferences (ENV:SYS/pointer.prefs, one NPTR chunk for Normal and one for Busy) ---- */
#define PTR_ENV    "ENV:SYS/pointer.prefs"
#define PTR_ENVARC "ENVARC:SYS/pointer.prefs"
#define PTR_ROOT   "Images:Pointers/"
static struct { unsigned alpha; char file[300]; } g_pp[2];
static void ptr_defaults(void)
{   g_pp[0].alpha = g_pp[1].alpha = 0xFFFF; strcpy(g_pp[0].file, PTR_ROOT "Normal/white.png"); strcpy(g_pp[1].file, PTR_ROOT "Busy/zzz.png"); }
static int ptr_read(const char *path, int hs[2][2])
{
    unsigned char buf[2400]; BPTR fh = Open((STRPTR)path, MODE_OLDFILE); LONG n, pos; int got = 0;
    if (!fh) return 0;
    n = Read(fh, buf, sizeof buf); Close(fh);
    if (n < 24 || memcmp(buf, "FORM", 4) || memcmp(buf + 8, "PREF", 4)) return 0;
    for (pos = 12; pos + 8 <= n; )
    {   unsigned long sz = be32(buf + pos + 4); const unsigned char *d = buf + pos + 8;
        if (pos + 8 + (LONG)sz > n) break;
        if (!memcmp(buf + pos, "NPTR", 4) && sz >= 13)
        {   unsigned wh = be16(d);
            if (wh < 2) { size_t l = sz - 12; if (l > sizeof g_pp[0].file - 1) l = sizeof g_pp[0].file - 1; memcpy(g_pp[wh].file, d + 12, l); g_pp[wh].file[l] = 0;
                g_pp[wh].alpha = be16(d + 2); hs[wh][0] = -(short)be16(d + 8); hs[wh][1] = -(short)be16(d + 10); got++; } }
        pos += 8 + (LONG)sz + (LONG)(sz & 1);
    }
    return got;
}
static void ptr_set_preview(int k)
{
    char path[400];
    free(app->ptrPix2[k]); app->ptrPix2[k] = NULL; app->ptrW2[k] = app->ptrH2[k] = 0;
    if (app->ptrSel2[k] < 0) return;
    snprintf(path, sizeof path, PTR_ROOT "%s", app->ptrL[k][app->ptrSel2[k]]);
    load_pic(path, 128, 128, &app->ptrPix2[k], &app->ptrW2[k], &app->ptrH2[k]);
}
static void ptr_default_hotspot(int k)
{
    const char *e = app->ptrL[k][app->ptrSel2[k]]; int sz = 0; size_t ln = strlen(e);
    if (ln > 7 && e[ln - 7] == '_') sz = atoi(e + ln - 6);            /* ..._48.png */
    if (sz <= 0) sz = app->ptrW2[k];
    if (k == 0) { app->ptrHx[0] = app->ptrHy[0] = sz >= 32 ? sz * 3 / 48 : 0; }
    else { app->ptrHx[1] = sz / 2; app->ptrHy[1] = sz / 2; }
}
static int cmp_ptr(const void *a, const void *b) { return strcasecmp((const char *)a, (const char *)b); }
static void load_pointers(void)
{
    static char dirs[MAXN][NLEN], files[MAXN][NLEN]; int nd, d, f, k, hs[2][2] = { { 0, 0 }, { 0, 0 } };
    app->nptr2[0] = app->nptr2[1] = 0; app->nptrF = 0;
    nd = scan("Images:Pointers", dirs, 1);
    for (d = 0; d < nd; d++)
    {   char dp[300]; int nf; snprintf(dp, sizeof dp, "Images:Pointers/%s", dirs[d]); nf = scan(dp, files, 0);
        for (f = 0; f < nf; f++)
        {   size_t ln = strlen(files[f]); int kind;
            if (ln < 5 || strcasecmp(files[f] + ln - 4, ".png")) continue;
            kind = (!strcasecmp(dirs[d], "Busy") || !strncasecmp(files[f], "busy", 4)) ? 1 : 0;
            if (app->nptr2[kind] < 96) snprintf(app->ptrL[kind][app->nptr2[kind]++], NLEN, "%s/%s", dirs[d], files[f]); }
    }
    for (k = 0; k < 2; k++) qsort(app->ptrL[k], app->nptr2[k], NLEN, cmp_ptr);
    ptr_defaults(); if (!ptr_read(PTR_ENV, hs)) ptr_read(PTR_ENVARC, hs);
    for (k = 0; k < 2; k++)
    {   int i; const char *fn = g_pp[k].file; app->ptrSel2[k] = -1; app->ptrHx[k] = hs[k][0]; app->ptrHy[k] = hs[k][1];
        if (!strncasecmp(fn, PTR_ROOT, 16)) fn += 16;
        for (i = 0; i < app->nptr2[k]; i++) if (!strcasecmp(app->ptrL[k][i], fn)) { app->ptrSel2[k] = i; break; }
        ptr_set_preview(k); }
}
static int ptr_write(const char *path)
{
    unsigned char out[2 * (8 + 12 + 301 + 1) + 40], *p = out; unsigned long total; BPTR fh; int k;
    memcpy(p, "FORM", 4); p += 8; memcpy(p, "PREF", 4); p += 4;
    memcpy(p, "PRHD", 4); put32(p + 4, 6); memset(p + 8, 0, 6); p += 14;
    for (k = 0; k < 2; k++)
    {   size_t l = strlen(g_pp[k].file) + 1, sz = 12 + l;
        memcpy(p, "NPTR", 4); put32(p + 4, (unsigned long)sz); put16(p + 8, (unsigned)k); put16(p + 10, g_pp[k].alpha); put32(p + 12, 0);
        put16(p + 16, (unsigned)(-app->ptrHx[k]) & 0xFFFF); put16(p + 18, (unsigned)(-app->ptrHy[k]) & 0xFFFF);
        memcpy(p + 20, g_pp[k].file, l); p += 8 + sz; if (sz & 1) *p++ = 0; }
    total = (unsigned long)(p - out); put32(out + 4, total - 8);
    fh = Open((STRPTR)path, MODE_NEWFILE); if (!fh) return 0;
    if (Write(fh, out, (LONG)total) != (LONG)total) { Close(fh); return 0; }
    Close(fh); return 1;
}
static const char *save_pointers(App *a)
{
    int k;
    for (k = 0; k < 2; k++) if (a->ptrSel2[k] >= 0) snprintf(g_pp[k].file, sizeof g_pp[k].file, PTR_ROOT "%s", a->ptrL[k][a->ptrSel2[k]]);
    mkdirs("ENV:SYS"); mkdirs("ENVARC:SYS");
    if (!ptr_write(PTR_ENV)) return "Could not write " PTR_ENV;
    if (!ptr_write(PTR_ENVARC)) return "Could not write " PTR_ENVARC;
    return NULL;
}

/* ---- Screen size at start: the "vesa=WxHxD" option of the AROS bootstrap line in SYS:boot/grub/grub.cfg (what the AROS Boot preferences edit) ---- */
#define GRUB_CFG "SYS:boot/grub/grub.cfg"
static int grub_rewrite(const char *in, int n, char *out, int cap, int w, int h)
{
    int i = 0, o = 0; char tok[48]; snprintf(tok, sizeof tok, "vesa=%dx%dx32", w, h);
    while (i < n)
    {   int e = i, ln, isboot; const char *line;
        while (e < n && in[e] != '\n') e++;
        ln = e - i; line = in + i; isboot = 0;
        { int a, hb = 0, hm = 0; for (a = 0; a + 9 <= ln; a++) { if (!strncmp(line + a, "bootstrap", 9)) hb = 1; if (!strncmp(line + a, "multiboot", 9)) hm = 1; } isboot = hb && hm; for (a = 0; a + 6 <= ln; a++) if (!strncmp(line + a, "novesa", 6)) isboot = 0; }   /* the safe-mode entry stays as it is */
        if (isboot)
        {   int v = -1, a; for (a = 0; a + 5 <= ln; a++) if (!strncmp(line + a, "vesa=", 5)) { v = a; break; }
            if (v >= 0)
            {   int ve = v; while (ve < ln && line[ve] != ' ' && line[ve] != '\t' && line[ve] != '\r') ve++;
                if (o + ln + (int)strlen(tok) + 2 > cap) return -1;
                memcpy(out + o, line, v); o += v; memcpy(out + o, tok, strlen(tok)); o += (int)strlen(tok); memcpy(out + o, line + ve, ln - ve); o += ln - ve; }
            else
            {   int b = -1; for (a = 0; a + 9 <= ln; a++) if (!strncmp(line + a, "bootstrap", 9)) { b = a; break; }
                while (b < ln && line[b] != ' ' && line[b] != '\t' && line[b] != '\r') b++;
                if (o + ln + (int)strlen(tok) + 3 > cap) return -1;
                memcpy(out + o, line, b); o += b; out[o++] = ' '; memcpy(out + o, tok, strlen(tok)); o += (int)strlen(tok); memcpy(out + o, line + b, ln - b); o += ln - b; }
        }
        else { if (o + ln + 2 > cap) return -1; memcpy(out + o, line, ln); o += ln; }
                if (e < n) out[o++] = '\n';
        i = e + 1;
    }
    return o;
}
static int grub_find_size(const char *in, int n, int *w, int *h)
{
    int i = 0; while (i < n)
    {   int e = i, a; while (e < n && in[e] != '\n') e++;
        for (a = i; a + 5 <= e; a++) if (!strncmp(in + a, "vesa=", 5)) { int ww = 0, hh = 0, p = a + 5; while (p < e && in[p] >= '0' && in[p] <= '9') ww = ww * 10 + in[p++] - '0'; if (p < e && in[p] == 'x') { p++; while (p < e && in[p] >= '0' && in[p] <= '9') hh = hh * 10 + in[p++] - '0'; } if (ww > 0 && hh > 0) { *w = ww; *h = hh; return 1; } }
        i = e + 1; }
    return 0;
}
static void load_bootsize(App *a)
{   static char buf[65536]; BPTR fh = Open((STRPTR)GRUB_CFG, MODE_OLDFILE); LONG n; int w = 0, h = 0; a->bootW = a->bootH = 0;
    if (!fh) return; n = Read(fh, buf, sizeof buf); Close(fh); if (n > 0 && grub_find_size(buf, (int)n, &w, &h)) { a->bootW = w; a->bootH = h; } }
static const char *save_bootsize(int w, int h)
{
    static char in[65536], out[70000]; BPTR fh; LONG n; int m; const char *tmp = GRUB_CFG ".sanptmp";
    fh = Open((STRPTR)GRUB_CFG, MODE_OLDFILE); if (!fh) return "Could not read the boot menu (" GRUB_CFG ")";
    n = Read(fh, in, sizeof in - 1); Close(fh); if (n <= 0 || n >= (LONG)sizeof in - 1) return "The boot menu could not be read completely";
    m = grub_rewrite(in, (int)n, out, sizeof out, w, h); if (m <= 0) return "Could not prepare the new boot menu";
    if (!fexists(GRUB_CFG ".sanpbak")) runcmd("Copy " GRUB_CFG " TO " GRUB_CFG ".sanpbak", 0);       /* keep the original once */
    fh = Open((STRPTR)tmp, MODE_NEWFILE); if (!fh) return "Could not write the new boot menu";
    if (Write(fh, out, m) != m) { Close(fh); DeleteFile((STRPTR)tmp); return "Could not write the new boot menu"; }
    Close(fh);
    DeleteFile((STRPTR)GRUB_CFG);
    if (!Rename((STRPTR)tmp, (STRPTR)GRUB_CFG)) { runcmd("Copy " GRUB_CFG ".sanpbak TO " GRUB_CFG, 0); return "Could not replace the boot menu - the original was put back"; }
    return NULL;
}

/* ---- Colours: the same file as the AROS Palette preferences (one PALT chunk of 400 bytes; the first eight screen colours are shown) ---- */
#define PAL_ENV    "ENV:SYS/palette.prefs"
#define PAL_ENVARC "ENVARC:SYS/palette.prefs"
#define PAL_LEN 400
#define PAL_COL 144                                  /* offset of the colour table: 16 reserved + 64 + 64 pen bytes */
static unsigned char g_pal[PAL_LEN];
static void pal_defaults(void)
{
    static const unsigned short pen8[12] = { 1, 0, 1, 2, 1, 3, 1, 0, 2, 1, 2, 1 };
    static const unsigned short col[8][3] = { { 0xAAAA, 0xAAAA, 0xAAAA }, { 0, 0, 0 }, { 0xFFFF, 0xFFFF, 0xFFFF }, { 0x6666, 0x8888, 0xBBBB }, { 0xEEEE, 0x4444, 0x4444 }, { 0x5555, 0xDDDD, 0x5555 }, { 0, 0x4444, 0xDDDD }, { 0xEEEE, 0x9999, 0 } };
    int i; memset(g_pal, 0, sizeof g_pal);
    for (i = 0; i < 32; i++) { unsigned pen = i < 12 ? pen8[i] : 0xFFFF; put16(g_pal + 16 + i * 2, pen); put16(g_pal + 80 + i * 2, pen); }
    for (i = 0; i < 8; i++) { unsigned char *c = g_pal + PAL_COL + i * 8; put16(c, (unsigned)i); put16(c + 2, col[i][0]); put16(c + 4, col[i][1]); put16(c + 6, col[i][2]); }
    put16(g_pal + PAL_COL + 8 * 8, 0xFFFF);
}
static int pal_read(const char *path)
{
    unsigned char buf[1024]; BPTR fh = Open((STRPTR)path, MODE_OLDFILE); LONG n, pos; int got = 0;
    if (!fh) return 0;
    n = Read(fh, buf, sizeof buf); Close(fh);
    if (n < 24 || memcmp(buf, "FORM", 4) || memcmp(buf + 8, "PREF", 4)) return 0;
    for (pos = 12; pos + 8 <= n; )
    {   unsigned long sz = be32(buf + pos + 4);
        if (pos + 8 + (LONG)sz > n) break;
        if (!memcmp(buf + pos, "PALT", 4) && sz == PAL_LEN) { memcpy(g_pal, buf + pos + 8, PAL_LEN); got = 1; }
        pos += 8 + (LONG)sz + (LONG)(sz & 1);
    }
    return got;
}
static void pal_to_app(App *a) { int i, c; for (i = 0; i < 8; i++) for (c = 0; c < 3; c++) a->palRGB[i][c] = (int)(be16(g_pal + PAL_COL + i * 8 + 2 + c * 2) >> 8); }
static void load_palette(App *a) { pal_defaults(); if (!pal_read(PAL_ENV)) pal_read(PAL_ENVARC); pal_to_app(a); a->palSel = 0; }
static int pal_write(const char *path)
{
    unsigned char out[12 + 14 + 8 + PAL_LEN], *p = out; unsigned long total; BPTR fh;
    memcpy(p, "FORM", 4); p += 8; memcpy(p, "PREF", 4); p += 4;
    memcpy(p, "PRHD", 4); put32(p + 4, 6); memset(p + 8, 0, 6); p += 14;
    memcpy(p, "PALT", 4); put32(p + 4, PAL_LEN); memcpy(p + 8, g_pal, PAL_LEN); p += 8 + PAL_LEN;
    total = (unsigned long)(p - out); put32(out + 4, total - 8);
    fh = Open((STRPTR)path, MODE_NEWFILE); if (!fh) return 0;
    if (Write(fh, out, (LONG)total) != (LONG)total) { Close(fh); return 0; }
    Close(fh); return 1;
}
static const char *save_palette(App *a)
{
    int i, c;
    for (i = 0; i < 8; i++) { unsigned char *e = g_pal + PAL_COL + i * 8; put16(e, (unsigned)i); for (c = 0; c < 3; c++) put16(e + 2 + c * 2, (unsigned)clampi(a->palRGB[i][c], 0, 255) * 257u); }
    mkdirs("ENV:SYS"); mkdirs("ENVARC:SYS");
    if (!pal_write(PAL_ENV)) return "Could not write " PAL_ENV;
    if (!pal_write(PAL_ENVARC)) return "Could not write " PAL_ENVARC;
    return NULL;
}

/* ---- Serial: the same file as the AROS Serial preferences (one SERL chunk of 36 bytes) ---- */
#define SER_ENV    "ENV:SYS/serial.prefs"
#define SER_ENVARC "ENVARC:SYS/serial.prefs"
#define SER_LEN 36
static unsigned char g_ser[SER_LEN];
static const unsigned long SER_BAUD[] = { 1200, 2400, 4800, 9600, 19200, 38400, 57600, 115200 };
static void ser_defaults(void) { memset(g_ser, 0, sizeof g_ser); put32(g_ser + 16, 19200); put32(g_ser + 20, 512); put32(g_ser + 24, 512); g_ser[28] = 2; g_ser[29] = 2; g_ser[30] = 0; g_ser[31] = 8; g_ser[32] = 1; }
static int ser_read(const char *path)
{
    unsigned char buf[512]; BPTR fh = Open((STRPTR)path, MODE_OLDFILE); LONG n, pos; int got = 0;
    if (!fh) return 0;
    n = Read(fh, buf, sizeof buf); Close(fh);
    if (n < 24 || memcmp(buf, "FORM", 4) || memcmp(buf + 8, "PREF", 4)) return 0;
    for (pos = 12; pos + 8 <= n; )
    {   unsigned long sz = be32(buf + pos + 4);
        if (pos + 8 + (LONG)sz > n) break;
        if (!memcmp(buf + pos, "SERL", 4) && sz >= 33) { memset(g_ser, 0, sizeof g_ser); memcpy(g_ser, buf + pos + 8, sz < SER_LEN ? sz : SER_LEN); got = 1; }
        pos += 8 + (LONG)sz + (LONG)(sz & 1);
    }
    return got;
}
static void load_serial(App *a)
{   unsigned long b; int i; ser_defaults(); if (!ser_read(SER_ENV)) ser_read(SER_ENVARC);
    b = be32(g_ser + 16); a->serBaud = 4; for (i = 0; i < 8; i++) if (SER_BAUD[i] == b) a->serBaud = i;
    a->serBits = g_ser[31] == 7 ? 0 : 1; a->serParity = clampi(g_ser[30], 0, 4); a->serStop = g_ser[32] >= 2 ? 1 : 0; a->serShake = clampi(g_ser[28], 0, 2); }
static int ser_write(const char *path)
{
    unsigned char out[12 + 14 + 8 + SER_LEN], *p = out; unsigned long total; BPTR fh;
    memcpy(p, "FORM", 4); p += 8; memcpy(p, "PREF", 4); p += 4;
    memcpy(p, "PRHD", 4); put32(p + 4, 6); memset(p + 8, 0, 6); p += 14;
    memcpy(p, "SERL", 4); put32(p + 4, SER_LEN); memcpy(p + 8, g_ser, SER_LEN); p += 8 + SER_LEN;
    total = (unsigned long)(p - out); put32(out + 4, total - 8);
    fh = Open((STRPTR)path, MODE_NEWFILE); if (!fh) return 0;
    if (Write(fh, out, (LONG)total) != (LONG)total) { Close(fh); return 0; }
    Close(fh); return 1;
}
static const char *save_serial(App *a)
{
    put32(g_ser + 16, SER_BAUD[clampi(a->serBaud, 0, 7)]); g_ser[28] = g_ser[29] = (unsigned char)clampi(a->serShake, 0, 2);
    g_ser[30] = (unsigned char)clampi(a->serParity, 0, 4); g_ser[31] = a->serBits ? 8 : 7; g_ser[32] = a->serStop ? 2 : 1;
    mkdirs("ENV:SYS"); mkdirs("ENVARC:SYS");
    if (!ser_write(SER_ENV)) return "Could not write " SER_ENV;
    if (!ser_write(SER_ENVARC)) return "Could not write " SER_ENVARC;
    return NULL;
}

/* ---- Window effects: the "SYS/compositor.prefs" variable of the AROS Appearance preferences ("ABOVE [BELOW] [LEFT] [RIGHT] [ALPHA]"; no variable = off) ---- */
static void load_comp(App *a)
{
    char b[200]; LONG n = GetVar((STRPTR)"SYS/compositor.prefs", (STRPTR)b, sizeof b - 1, GVF_GLOBAL_ONLY);
    a->compOn = a->compBelow = a->compLeft = a->compRight = a->compAlpha = 0;
    if (n < 0) return; b[n] = 0;
    a->compOn = strstr(b, "ABOVE") != NULL; a->compBelow = strstr(b, "BELOW") != NULL; a->compLeft = strstr(b, "LEFT") != NULL; a->compRight = strstr(b, "RIGHT") != NULL; a->compAlpha = strstr(b, "ALPHA") != NULL;
}
static const char *save_comp(App *a)
{
    char b[80] = "";
    if (a->compOn)
    {   strcpy(b, "ABOVE"); if (a->compBelow) strcat(b, " BELOW"); if (a->compLeft) strcat(b, " LEFT"); if (a->compRight) strcat(b, " RIGHT"); if (a->compAlpha) strcat(b, " ALPHA");
        if (!SetVar((STRPTR)"SYS/compositor.prefs", (STRPTR)b, (LONG)strlen(b), GVF_GLOBAL_ONLY | GVF_SAVE_VAR)) return "Could not save the window effects"; }
    else DeleteVar((STRPTR)"SYS/compositor.prefs", GVF_GLOBAL_ONLY | GVF_SAVE_VAR);
    return NULL;
}

/* ---- File requesters: the same file as the AROS Asl preferences (one "ASL " chunk of 26 bytes) ---- */
#define ASL_ENV    "ENV:SYS/Asl.prefs"
#define ASL_ENVARC "ENVARC:SYS/Asl.prefs"
#define ASL_LEN 26
static unsigned char g_asl[ASL_LEN];
static void asl_defaults(void) { memset(g_asl, 0, sizeof g_asl); g_asl[16] = 0; g_asl[17] = 0; g_asl[18] = 0; g_asl[19] = 0x40 | 0x10 | 0x02; put16(g_asl + 20, 0); put16(g_asl + 22, 0); g_asl[24] = 30; g_asl[25] = 75; }
static int asl_read(const char *path)
{
    unsigned char buf[512]; BPTR fh = Open((STRPTR)path, MODE_OLDFILE); LONG n, pos; int got = 0;
    if (!fh) return 0;
    n = Read(fh, buf, sizeof buf); Close(fh);
    if (n < 24 || memcmp(buf, "FORM", 4) || memcmp(buf + 8, "PREF", 4)) return 0;
    for (pos = 12; pos + 8 <= n; )
    {   unsigned long sz = be32(buf + pos + 4);
        if (pos + 8 + (LONG)sz > n) break;
        if (!memcmp(buf + pos, "ASL ", 4) && sz >= ASL_LEN) { memcpy(g_asl, buf + pos + 8, ASL_LEN); got = 1; }
        pos += 8 + (LONG)sz + (LONG)(sz & 1);
    }
    return got;
}
static void load_asl(App *a)
{   asl_defaults(); if (!asl_read(ASL_ENV)) asl_read(ASL_ENVARC);
    a->aslFirst = g_asl[17] == 0; a->aslPos = clampi(g_asl[19] & 7, 0, 5); a->aslW = clampi(g_asl[24], 10, 100); a->aslH = clampi(g_asl[25], 10, 100); }
static int asl_write(const char *path)
{
    unsigned char out[12 + 14 + 8 + ASL_LEN], *p = out; unsigned long total; BPTR fh;
    memcpy(p, "FORM", 4); p += 8; memcpy(p, "PREF", 4); p += 4;
    memcpy(p, "PRHD", 4); put32(p + 4, 6); memset(p + 8, 0, 6); p += 14;
    memcpy(p, "ASL ", 4); put32(p + 4, ASL_LEN); memcpy(p + 8, g_asl, ASL_LEN); p += 8 + ASL_LEN;
    total = (unsigned long)(p - out); put32(out + 4, total - 8);
    fh = Open((STRPTR)path, MODE_NEWFILE); if (!fh) return 0;
    if (Write(fh, out, (LONG)total) != (LONG)total) { Close(fh); return 0; }
    Close(fh); return 1;
}
static const char *save_asl(App *a)
{
    g_asl[17] = a->aslFirst ? 0 : 1; g_asl[19] = (unsigned char)((g_asl[19] & ~7) | (clampi(a->aslPos, 0, 5) & 7) | 0x40);
    g_asl[24] = (unsigned char)clampi(a->aslW, 10, 100); g_asl[25] = (unsigned char)clampi(a->aslH, 10, 100);
    mkdirs("ENV:SYS"); mkdirs("ENVARC:SYS");
    if (!asl_write(ASL_ENV)) return "Could not write " ASL_ENV;
    if (!asl_write(ASL_ENVARC)) return "Could not write " ASL_ENVARC;
    return NULL;
}

/* ---- Language and region: the same file as the AROS Locale preferences (one LCLE chunk of 860 bytes) ---- */
#define LOC_ENV    "ENV:SYS/locale.prefs"
#define LOC_ENVARC "ENVARC:SYS/locale.prefs"
#define LOC_LEN 860
#define LOC_REGION_OFF 356
#define LOC_REGION_LEN 504
static unsigned char g_loc[LOC_LEN]; static int g_locLoaded, g_regionAtLoad;
static int loc_read(const char *path)
{
    static unsigned char buf[2048]; BPTR fh = Open((STRPTR)path, MODE_OLDFILE); LONG n, pos; int got = 0;
    if (!fh) return 0;
    n = Read(fh, buf, sizeof buf); Close(fh);
    if (n < 24 || memcmp(buf, "FORM", 4) || memcmp(buf + 8, "PREF", 4)) return 0;
    for (pos = 12; pos + 8 <= n; )
    {   unsigned long sz = be32(buf + pos + 4);
        if (pos + 8 + (LONG)sz > n) break;
        if (!memcmp(buf + pos, "LCLE", 4) && sz == LOC_LEN) { memcpy(g_loc, buf + pos + 8, LOC_LEN); got = 1; }
        pos += 8 + (LONG)sz + (LONG)(sz & 1);
    }
    return got;
}
static int loc_country(const char *name, unsigned char *dst)        /* copies the CTRY chunk of LOCALE:Countries/<name> */
{
    static unsigned char buf[4096]; char path[200]; BPTR fh; LONG n, pos; int got = 0;
    snprintf(path, sizeof path, "LOCALE:Countries/%s", name); fh = Open((STRPTR)path, MODE_OLDFILE); if (!fh) return 0;
    n = Read(fh, buf, sizeof buf); Close(fh);
    if (n < 24 || memcmp(buf, "FORM", 4)) return 0;
    for (pos = 12; pos + 8 <= n; )
    {   unsigned long sz = be32(buf + pos + 4);
        if (pos + 8 + (LONG)sz > n) break;
        if (!memcmp(buf + pos, "CTRY", 4) && sz == LOC_REGION_LEN) { memcpy(dst, buf + pos + 8, LOC_REGION_LEN); got = 1; }
        pos += 8 + (LONG)sz + (LONG)(sz & 1);
    }
    return got;
}
static void load_locale(App *a)
{
    static char tmp[MAXN][NLEN]; int n, i; const char *rn, *ln;
    a->nreg = scan("LOCALE:Countries", a->regList, 0);
    a->nlang = 0; n = scan("LOCALE:Languages", tmp, 0);
    for (i = 0; i < n && a->nlang < 64; i++) { size_t l = strlen(tmp[i]); if (l > 9 && ci_eq(tmp[i] + l - 9, ".language", 9)) { snprintf(a->langList[a->nlang], NLEN, "%s", tmp[i]); a->langList[a->nlang][l - 9] = 0; a->nlang++; } }
    memset(g_loc, 0, sizeof g_loc); strcpy((char *)g_loc + 16, "united_states"); put32(g_loc + 348, 5 * 60); g_locLoaded = 0;
    if (loc_read(LOC_ENV) || loc_read(LOC_ENVARC)) g_locLoaded = 1; else loc_country("united_states", g_loc + LOC_REGION_OFF);
    rn = (const char *)g_loc + 16; ln = (const char *)g_loc + 48; a->regSel = 0; a->langSel = 0;
    for (i = 0; i < a->nreg; i++) if (!strcasecmp(a->regList[i], rn)) { a->regSel = i; break; }
    for (i = 0; i < a->nlang; i++) if (!strcasecmp(a->langList[i], ln)) { a->langSel = i; break; }
    g_regionAtLoad = a->regSel; a->tzWest = (int)(long)be32(g_loc + 348);
}
static int loc_write(const char *path)
{
    static unsigned char out[12 + 14 + 8 + LOC_LEN + 2]; unsigned char *p = out; unsigned long total; BPTR fh;
    memcpy(p, "FORM", 4); p += 8; memcpy(p, "PREF", 4); p += 4;
    memcpy(p, "PRHD", 4); put32(p + 4, 6); memset(p + 8, 0, 6); p += 14;
    memcpy(p, "LCLE", 4); put32(p + 4, LOC_LEN); memcpy(p + 8, g_loc, LOC_LEN); p += 8 + LOC_LEN;
    total = (unsigned long)(p - out); put32(out + 4, total - 8);
    fh = Open((STRPTR)path, MODE_NEWFILE); if (!fh) return 0;
    if (Write(fh, out, (LONG)total) != (LONG)total) { Close(fh); return 0; }
    Close(fh); return 1;
}
static const char *save_locale(App *a)
{
    if (a->nreg <= 0 || a->nlang <= 0) return "No country or language files found in LOCALE:";
    if (a->regSel != g_regionAtLoad || !g_locLoaded)
    {   unsigned char tmp[LOC_REGION_LEN]; if (!loc_country(a->regList[a->regSel], tmp)) return "Could not read that country file";
        memcpy(g_loc + LOC_REGION_OFF, tmp, LOC_REGION_LEN); }
    memset(g_loc + 16, 0, 32); strncpy((char *)g_loc + 16, a->regList[a->regSel], 31);
    memset(g_loc + 48, 0, 30); strncpy((char *)g_loc + 48, a->langList[a->langSel], 29);
    put32(g_loc + 348, (unsigned long)(long)a->tzWest);
    mkdirs("ENV:SYS"); mkdirs("ENVARC:SYS");
    if (!loc_write(LOC_ENV)) return "Could not write " LOC_ENV;
    if (!loc_write(LOC_ENVARC)) return "Could not write " LOC_ENVARC;
    g_locLoaded = 1; g_regionAtLoad = a->regSel;
    return NULL;
}

/* ---- Requesters: the same file as the AROS ReqTools preferences (ENV:ReqTools.prefs, 100 raw bytes: flags + six requester defaults) ---- */
#define RT_ENV    "ENV:ReqTools.prefs"
#define RT_ENVARC "ENVARC:ReqTools.prefs"
#define RT_LEN 100
static unsigned char g_rt[RT_LEN];
static void rt_defaults(void)
{
    int i; memset(g_rt, 0, sizeof g_rt);
    for (i = 0; i < 6; i++) { unsigned char *r = g_rt + 4 + i * 16; put32(r + 4, i == 5 ? 0 : 4); put16(r + 8, 25); put16(r + 10, 18); }
    put32(g_rt + 4, 75); put16(g_rt + 4 + 12, 10); put16(g_rt + 4 + 14, 50);                          /* file requester */
    for (i = 1; i <= 4; i++) if (i != 2) { unsigned char *r = g_rt + 4 + i * 16; put32(r, 65); put16(r + 12, 6); put16(r + 14, 10); }
}
static int rt_read(const char *path) { BPTR fh = Open((STRPTR)path, MODE_OLDFILE); LONG n; if (!fh) return 0; n = Read(fh, g_rt, RT_LEN); Close(fh); return n == RT_LEN; }
static void load_reqtools(App *a)
{   int i; rt_defaults(); if (!rt_read(RT_ENV)) { unsigned char keep[RT_LEN]; memcpy(keep, g_rt, RT_LEN); if (!rt_read(RT_ENVARC)) memcpy(g_rt, keep, RT_LEN); }
    a->rtFlags = (unsigned int)be32(g_rt);
    for (i = 0; i < 6; i++) { a->rtSize[i] = (int)be32(g_rt + 4 + i * 16); a->rtPos[i] = clampi((int)be32(g_rt + 4 + i * 16 + 4), 0, 4); } }
static int rt_write(const char *path) { BPTR fh = Open((STRPTR)path, MODE_NEWFILE); if (!fh) return 0; if (Write(fh, g_rt, RT_LEN) != RT_LEN) { Close(fh); return 0; } Close(fh); return 1; }
static const char *save_reqtools(App *a)
{
    int i; put32(g_rt, a->rtFlags);
    for (i = 0; i < 6; i++) { put32(g_rt + 4 + i * 16, (unsigned long)clampi(a->rtSize[i], 0, 100)); put32(g_rt + 4 + i * 16 + 4, (unsigned long)clampi(a->rtPos[i], 0, 4)); }
    mkdirs("ENV:"); mkdirs("ENVARC:");
    if (!rt_write(RT_ENV)) return "Could not write " RT_ENV;
    if (!rt_write(RT_ENVARC)) return "Could not write " RT_ENVARC;
    return NULL;
}

/* ---- Network: the same files the AROS Network preferences write in ENV:AROSTCP and ENVARC:AROSTCP (db/interfaces, general.config, netdb-myhost, static-routes, AutoRun) ---- */
#define NET_DIR1 "ENV:AROSTCP"
#define NET_DIR2 "ENVARC:AROSTCP"
static int net_slurp(const char *path, char *buf, int cap) { BPTR fh = Open((STRPTR)path, MODE_OLDFILE); LONG n; if (!fh) return -1; n = Read(fh, buf, cap - 1); Close(fh); if (n < 0) return -1; buf[n] = 0; return (int)n; }
static int net_put(const char *path, const char *txt) { BPTR fh = Open((STRPTR)path, MODE_NEWFILE); LONG n = (LONG)strlen(txt); if (!fh) return 0; if (n && Write(fh, (APTR)txt, n) != n) { Close(fh); return 0; } Close(fh); return 1; }
static int net_tok(const char *line, const char *key, char *out, int cap)        /* value of KEY=value inside one line */
{
    size_t kl = strlen(key); const char *p = line; out[0] = 0;
    while ((p = strstr(p, key)) != NULL) { if ((p == line || p[-1] == ' ') && p[kl] == '=') { int i = 0; p += kl + 1; while (*p && *p != ' ' && *p != '\n' && *p != '\r' && i < cap - 1) out[i++] = *p++; out[i] = 0; return 1; } p += kl; }
    return 0;
}
static int net_ip_ok(const char *s) { int dots = 0, i; if (!s[0]) return 0; for (i = 0; s[i]; i++) { if (s[i] == '.') dots++; else if (s[i] < '0' || s[i] > '9') return 0; } return dots == 3; }
static void load_net(App *a)
{
    static char b[4096], v[64]; char dir[160]; int n, i, k;
    a->netHave = 0; a->netDhcp = 1; a->netAuto = 1; for (i = 0; i < 7; i++) { a->netBuf[i][0] = 0; a->netLen[i] = 0; }
    for (k = 0; k < 2 && !a->netHave; k++)
    {   char p[200]; snprintf(dir, sizeof dir, "%s", k ? NET_DIR2 : NET_DIR1);
        snprintf(p, sizeof p, "%s/db/interfaces", dir); n = net_slurp(p, b, sizeof b);
        if (n > 0) { a->netHave = 1; if (net_tok(b, "IP", v, sizeof v)) a->netDhcp = !strcmp(v, "DHCP"); if (!a->netDhcp) snprintf(a->netBuf[2], 64, "%s", v);
                     if (net_tok(b, "NETMASK", v, sizeof v)) snprintf(a->netBuf[3], 64, "%s", v);
                     snprintf(p, sizeof p, "%s/db/general.config", dir); n = net_slurp(p, b, sizeof b);
                     if (n > 0) { char *h = strstr(b, "HOSTNAME="); if (h) { char *d; h += 9; for (i = 0; h[i] && h[i] != '\n' && h[i] != '\r' && i < 63; i++) v[i] = h[i]; v[i] = 0; d = strchr(v, '.'); if (d) { *d = 0; snprintf(a->netBuf[1], 64, "%s", d + 1); } snprintf(a->netBuf[0], 64, "%s", v); } }
                     snprintf(p, sizeof p, "%s/db/static-routes", dir); n = net_slurp(p, b, sizeof b);
                     if (n > 0) { char *g = strstr(b, "DEFAULT GATEWAY "); if (g) { g += 16; for (i = 0; g[i] && g[i] != '\n' && g[i] != '\r' && i < 63; i++) a->netBuf[4][i] = g[i]; a->netBuf[4][i] = 0; } }
                     snprintf(p, sizeof p, "%s/db/netdb-myhost", dir); n = net_slurp(p, b, sizeof b);
                     if (n > 0) { char *q = b; int c = 0; while ((q = strstr(q, "NAMESERVER ")) != NULL && c < 2) { q += 11; for (i = 0; q[i] && q[i] != '\n' && q[i] != '\r' && i < 63; i++) a->netBuf[5 + c][i] = q[i]; a->netBuf[5 + c][i] = 0; c++; } }
                     snprintf(p, sizeof p, "%s/AutoRun", dir); n = net_slurp(p, b, sizeof b); if (n > 0) a->netAuto = !strncmp(b, "True", 4); }
    }
    for (i = 0; i < 7; i++) a->netLen[i] = (int)strlen(a->netBuf[i]);
}
static const char *net_save_dir(App *a, const char *dir)
{
    static char b[4096], out[4400], mh[2048], gen[2048]; char p[200], ip[64], line[512]; int n, nl = 0, o = 0, first = 1, i; char *ln, *sv = NULL;
    snprintf(p, sizeof p, "%s/db/interfaces", dir); n = net_slurp(p, b, sizeof b);
    if (n <= 0) return NULL;                                                      /* this copy does not exist - nothing to change */
    out[0] = 0; mh[0] = 0; (void)nl;
    for (ln = strtok_r(b, "\n", &sv); ln; ln = strtok_r(NULL, "\n", &sv))
    {   char *ipt = strstr(ln, " IP="), *nmt = strstr(ln, " NETMASK="); int ll = (int)strlen(ln);
        if (first && ipt && nmt)
        {   char rest[256]; const char *e; first = 0;
            snprintf(ip, sizeof ip, "%s", a->netDhcp ? "DHCP" : a->netBuf[2]);
            e = nmt + 9; while (*e && *e != ' ') e++; snprintf(rest, sizeof rest, "%s", e);
            if (ipt < nmt) snprintf(line, sizeof line, "%.*s IP=%s NETMASK=%s%s", (int)(ipt - ln), ln, ip, a->netBuf[3], rest);
            else snprintf(line, sizeof line, "%s", ln);                          /* an order we do not know: leave it */
            ln = line; ll = (int)strlen(ln); }
        { char cur[64]; if (net_tok(ln, "IP", cur, sizeof cur) && strcmp(cur, "DHCP") && strcmp(cur, "0.0.0.0")) { char h[200]; snprintf(h, sizeof h, "HOST %s %s.%s %s\n", cur, a->netBuf[0], a->netBuf[1], a->netBuf[0]); if (strlen(mh) + strlen(h) < sizeof mh) strcat(mh, h); } }
        if (o + ll + 2 < (int)sizeof out) { memcpy(out + o, ln, ll); o += ll; out[o++] = '\n'; out[o] = 0; }
    }
    if (!net_put(p, out)) return "Could not write the network interfaces";
    if (!a->netDhcp)
    {   char h[300]; snprintf(h, sizeof h, "HOST %s gateway\n; Domain names\n; Name servers\nNAMESERVER %s\nNAMESERVER %s\n", a->netBuf[4], a->netBuf[5], a->netBuf[6][0] ? a->netBuf[6] : a->netBuf[5]); strcat(mh, h); }
    snprintf(p, sizeof p, "%s/db/netdb-myhost", dir); if (!net_put(p, mh)) return "Could not write the network host list";
    { char r[80] = ""; if (!a->netDhcp) snprintf(r, sizeof r, "DEFAULT GATEWAY %s\n", a->netBuf[4]); snprintf(p, sizeof p, "%s/db/static-routes", dir); if (!net_put(p, r)) return "Could not write the network routes"; }
    snprintf(p, sizeof p, "%s/db/general.config", dir); n = net_slurp(p, gen, sizeof gen);
    if (n >= 0)
    {   char *h = strstr(gen, "HOSTNAME="); char fin[2200];
        if (h) { char *e = h; while (*e && *e != '\n') e++; snprintf(fin, sizeof fin, "%.*sHOSTNAME=%s.%s%s", (int)(h - gen), gen, a->netBuf[0], a->netBuf[1], e); }
        else snprintf(fin, sizeof fin, "%sHOSTNAME=%s.%s\n", gen, a->netBuf[0], a->netBuf[1]);
        if (!net_put(p, fin)) return "Could not write the network name"; }
    snprintf(p, sizeof p, "%s/AutoRun", dir); if (!net_put(p, a->netAuto ? "True" : "False")) return "Could not write the network start setting";
    (void)i; return NULL;
}
static const char *save_net(App *a)
{
    const char *e; int i;
    for (i = 0; i < 7; i++) { a->netBuf[i][a->netLen[i] < 63 ? a->netLen[i] : 63] = 0; }
    if (!a->netHave) return "The network is not set up on this system yet";
    if (!a->netBuf[0][0] || !a->netBuf[1][0]) return "Please give the computer a name and a domain";
    if (!net_ip_ok(a->netBuf[3]) && !a->netDhcp) return "The mask must look like 255.255.255.0";
    if (!a->netDhcp && (!net_ip_ok(a->netBuf[2]) || !net_ip_ok(a->netBuf[4]) || !net_ip_ok(a->netBuf[5]))) return "Please give the address, the gateway and a name server as four numbers, like 192.168.0.1";
    if (!a->netDhcp && a->netBuf[6][0] && !net_ip_ok(a->netBuf[6])) return "The second name server must look like 192.168.0.1";
    mkdirs("ENVARC:AROSTCP"); if ((e = net_save_dir(a, NET_DIR1)) != NULL) return e;
    return net_save_dir(a, NET_DIR2);
}

/* ---- Shared helpers for the remaining preference files ---- */
static unsigned char *pf_find(unsigned char *b, LONG n, const char *id, unsigned long *szp)   /* a chunk of a "FORM PREF" file */
{
    LONG pos; if (n < 12 || memcmp(b, "FORM", 4) || memcmp(b + 8, "PREF", 4)) return NULL;
    for (pos = 12; pos + 8 <= n; )
    {   unsigned long sz = be32(b + pos + 4);
        if (pos + 8 + (LONG)sz > n) return NULL;
        if (!memcmp(b + pos, id, 4)) { if (szp) *szp = sz; return b + pos + 8; }
        pos += 8 + (LONG)sz + (LONG)(sz & 1);
    }
    return NULL;
}
static LONG rd_file(const char *path, unsigned char *buf, LONG cap)
{   BPTR fh = Open((STRPTR)path, MODE_OLDFILE); LONG n; if (!fh) return -1; n = Read(fh, buf, cap); Close(fh); return n; }
static int wr_file(const char *path, const void *d, LONG n)
{   BPTR fh = Open((STRPTR)path, MODE_NEWFILE); if (!fh) return 0; if (n && Write(fh, (APTR)d, n) != n) { Close(fh); return 0; } Close(fh); return 1; }
/* A choice that only takes effect after a restart is written to ENVARC: alone. ENV: is what the running system (decorations, bars, Zune, file browser) watches, so nothing may touch it until the next start copies ENVARC: over. */
static int save_for_restart(const char *name, const char *val)
{
    char path[160], dir[160], *sl; snprintf(dir, sizeof dir, "ENVARC:%s", name); sl = strrchr(dir, '/'); if (sl) { *sl = 0; mkdirs(dir); }
    snprintf(path, sizeof path, "ENVARC:%s", name); return wr_file(path, val, (LONG)strlen(val));
}

/* ---- Screen mode: "SYS/screenmode.prefs" (FORM PREF { PRHD, SCRM 28 bytes: 16 reserved, DisplayID, width, height, depth, control }) ---- */
#define SCRM_ENV    "ENV:SYS/screenmode.prefs"
#define SCRM_ENVARC "ENVARC:SYS/screenmode.prefs"
static void load_screenmodes(App *a)
{
    ULONG id = INVALID_ID; unsigned char b[128]; unsigned long sz = 0, cur; unsigned char *c; LONG n; int i;
    a->nmode = 0; a->modeSel = -1; a->modeAuto = 0;
    while (a->nmode < 64 && (id = NextDisplayInfo(id)) != INVALID_ID)
    {   struct DimensionInfo di; int w, h;
        if (GetDisplayInfoData(NULL, (UBYTE *)&di, sizeof di, DTAG_DIMS, id) <= 0) continue;
        w = di.Nominal.MaxX - di.Nominal.MinX + 1; h = di.Nominal.MaxY - di.Nominal.MinY + 1;
        if (w < 640 || h < 400) continue;
        a->modeId[a->nmode] = id; a->modeW[a->nmode] = w; a->modeH[a->nmode] = h; a->modeD[a->nmode] = di.MaxDepth; a->nmode++;
    }
    n = rd_file(SCRM_ENV, b, sizeof b); if (n < 0) n = rd_file(SCRM_ENVARC, b, sizeof b);
    if (n < 0) return;
    c = pf_find(b, n, "SCRM", &sz); if (!c || sz < 28) return;
    cur = be32(c + 16); a->modeAuto = (be16(c + 26) & 1) ? 1 : 0;
    for (i = 0; i < a->nmode; i++) if (a->modeId[i] == cur) a->modeSel = i;
}
static int scrm_write(const char *path, App *a)
{
    unsigned char o[12 + 14 + 8 + 28], *p = o; unsigned long total; int s = a->modeSel;
    memcpy(p, "FORM", 4); p += 8; memcpy(p, "PREF", 4); p += 4;
    memcpy(p, "PRHD", 4); put32(p + 4, 6); memset(p + 8, 0, 6); p += 14;
    memcpy(p, "SCRM", 4); put32(p + 4, 28); memset(p + 8, 0, 28);
    put32(p + 8 + 16, a->modeId[s]); put16(p + 8 + 20, (unsigned)a->modeW[s]); put16(p + 8 + 22, (unsigned)a->modeH[s]); put16(p + 8 + 24, (unsigned)a->modeD[s]); put16(p + 8 + 26, a->modeAuto ? 1 : 0);
    p += 36; total = (unsigned long)(p - o); put32(o + 4, total - 8);
    return wr_file(path, o, (LONG)total);
}
static const char *save_screenmode(App *a)
{
    if (a->modeSel < 0 || a->modeSel >= a->nmode) return "Choose a screen mode first";
    mkdirs("ENV:SYS"); mkdirs("ENVARC:SYS");
    if (!scrm_write(SCRM_ENV, a)) return "Could not write " SCRM_ENV;
    if (!scrm_write(SCRM_ENVARC, a)) return "Could not write " SCRM_ENVARC;
    return NULL;
}

/* ---- Icon bar (BoingIconBar): the text file "Iconbar.prefs": BOING_PREFS, then ";Dock name" lines each followed by the programs of that dock ---- */
#define BIB_ENV    "ENV:Iconbar.prefs"
#define BIB_ENVARC "ENVARC:Iconbar.prefs"
static void load_bib(App *a)
{
    static char b[32768]; int n, dock = -1; char *p, *e;
    a->bibN = 0; a->bibSel = 0; a->bibAddLen = 0; a->bibAdd[0] = 0; a->bibNewLen = 0; a->bibNew[0] = 0;
    n = net_slurp(BIB_ENV, b, sizeof b); if (n < 0) n = net_slurp(BIB_ENVARC, b, sizeof b);
    if (n < 11 || strncmp(b, "BOING_PREFS", 11)) return;
    p = strchr(b, '\n'); if (!p) return; p++;
    while (*p)
    {   size_t l; e = strchr(p, '\n'); if (e) *e = 0;
        l = strlen(p); if (l && p[l - 1] == '\r') p[l - 1] = 0;
        if (*p == ';') { if (a->bibN < 10) { dock = a->bibN++; snprintf(a->bibName[dock], sizeof a->bibName[dock], "%s", p + 1); a->bibCnt[dock] = 0; } else dock = -1; }
        else if (*p && dock >= 0 && a->bibCnt[dock] < 20) { snprintf(a->bibProg[dock][a->bibCnt[dock]], sizeof a->bibProg[dock][0], "%s", p); a->bibCnt[dock]++; }
        if (!e) break; p = e + 1;
    }
}
static const char *save_bib(App *a)
{
    static char out[10 * 21 * 310 + 64]; int i, j; size_t o = 0;
    strcpy(out, "BOING_PREFS\n"); o = strlen(out);
    for (i = 0; i < a->bibN; i++)
    {   if (!a->bibName[i][0]) continue;
        o += (size_t)snprintf(out + o, sizeof out - o, ";%s\n", a->bibName[i]);
        for (j = 0; j < a->bibCnt[i]; j++) if (a->bibProg[i][j][0]) o += (size_t)snprintf(out + o, sizeof out - o, "%s\n", a->bibProg[i][j]);
    }
    if (!net_put(BIB_ENV, out)) return "Could not write " BIB_ENV;
    if (!net_put(BIB_ENVARC, out)) return "Could not write " BIB_ENVARC;
    return NULL;
}

/* ---- Printer: "SYS/printer.prefs" = FORM PREF { PRHD, PTXT 64, PUNT 56, PDEV 52, PGFX 40 }, big-endian words ---- */
#define PRT_ENV    "ENV:SYS/printer.prefs"
#define PRT_ENVARC "ENVARC:SYS/printer.prefs"
#define PRT_MAX 1024
static unsigned char g_prt[PRT_MAX]; static LONG g_prtn;
static void prt_default(void)
{
    unsigned char *p = g_prt, *c; 
    memset(g_prt, 0, sizeof g_prt);
    memcpy(p, "FORM", 4); p += 8; memcpy(p, "PREF", 4); p += 4;
    memcpy(p, "PRHD", 4); put32(p + 4, 6); p += 14;
    memcpy(p, "PTXT", 4); put32(p + 4, 64); c = p + 8; strcpy((char *)c + 16, "PostScript"); c[46] = 0; put16(c + 48, 1); put16(c + 50, 0); put16(c + 52, 65); put16(c + 54, 0); put16(c + 56, 0); put16(c + 58, 5); put16(c + 60, 75); put16(c + 62, 1); p += 72;
    memcpy(p, "PUNT", 4); put32(p + 4, 56); c = p + 8; put32(c + 16, 0); put32(c + 20, 0); strcpy((char *)c + 24, "printtofile"); p += 64;
    memcpy(p, "PDEV", 4); put32(p + 4, 52); c = p + 8; put32(c + 16, 0); strcpy((char *)c + 20, "Unit 0"); p += 60;
    memcpy(p, "PGFX", 4); put32(p + 4, 40); c = p + 8; put16(c + 16, 1); put16(c + 18, 2); put16(c + 20, 0); put16(c + 22, 256); c[24] = 0; c[25] = 0; c[26] = 0; put16(c + 28, 1); c[30] = 2; put16(c + 32, 0); put16(c + 34, 0); p += 48;
    g_prtn = (LONG)(p - g_prt); put32(g_prt + 4, (unsigned long)(g_prtn - 8));
}
static int prt_chunks(unsigned char **t, unsigned char **u, unsigned char **g)
{
    unsigned long s1 = 0, s2 = 0, s3 = 0;
    *t = pf_find(g_prt, g_prtn, "PTXT", &s1); *u = pf_find(g_prt, g_prtn, "PUNT", &s2); *g = pf_find(g_prt, g_prtn, "PGFX", &s3);
    return *t && *u && *g && s1 >= 64 && s2 >= 56 && s3 >= 38;
}
static const unsigned short PRT_SIZES[14][2] = { {85,110}, {85,140}, {95,110}, {149,110}, {0,0}, {331,468}, {233,331}, {165,233}, {116,165}, {82,116}, {58,82}, {41,58}, {29,41}, {20,29} };
static void load_printer(App *a)
{
    unsigned char *t, *u, *g; int i, n; static char tmp[MAXN][NLEN]; const char *dn;
    g_prtn = rd_file(PRT_ENV, g_prt, PRT_MAX); if (g_prtn < 0) g_prtn = rd_file(PRT_ENVARC, g_prt, PRT_MAX);
    a->prHave = 1; if (g_prtn < 0 || !prt_chunks(&t, &u, &g)) { prt_default(); a->prHave = 0; prt_chunks(&t, &u, &g); }
    a->prType = clampi((int)be16(t + 48), 0, 1); a->prSize = clampi((int)(be16(t + 50) >> 4), 0, 13); a->prLen = clampi((int)be16(t + 52), 1, 255);
    a->prPitch = clampi((int)be16(t + 54), 0, 2); a->prSpace = clampi((int)be16(t + 56), 0, 1); a->prLM = clampi((int)be16(t + 58), 0, 255); a->prRM = clampi((int)be16(t + 60), 0, 255); a->prQual = clampi((int)be16(t + 62), 0, 1);
    dn = (const char *)u + 24; a->prPort = !strcmp(dn, "parallel") ? 0 : !strcmp(dn, "serial") ? 1 : !strcmp(dn, "printtofile") ? 2 : !strcmp(dn, "usbparallel") ? 3 : -1;
    a->prAspect = clampi((int)be16(g + 16), 0, 1); a->prShade = clampi((int)be16(g + 18), 0, 3); a->prImage = clampi((int)be16(g + 20), 0, 1); a->prThr = clampi((int)(short)be16(g + 22), 1, 15);
    a->prDither = clampi(g[26], 0, 2); a->prDens = clampi(g[30], 1, 7);
    { unsigned fl = be16(g + 28); a->prCenter = (fl & 1) ? 1 : 0; a->prInt = (fl & 2) ? 1 : 0; a->prAnti = (fl & 4) ? 1 : 0; }
    a->nprd = 0; a->prdSel = -1; n = scan("DEVS:Printers", tmp, 0);
    for (i = 0; i < n && a->nprd < 40; i++) { size_t ln = strlen(tmp[i]); if (ln > 5 && ci_eq(tmp[i] + ln - 5, ".info", 5)) continue; snprintf(a->prdList[a->nprd++], NLEN, "%s", tmp[i]); }
    for (i = 0; i < a->nprd; i++) if (!strcasecmp(a->prdList[i], (const char *)t + 16)) a->prdSel = i;
}
static const char *save_printer(App *a)
{
    unsigned char *t, *u, *g; unsigned fl;
    if (!prt_chunks(&t, &u, &g)) { prt_default(); prt_chunks(&t, &u, &g); }
    put16(t + 48, (unsigned)a->prType); put16(t + 50, (unsigned)(a->prSize << 4)); put16(t + 52, (unsigned)a->prLen); put16(t + 54, (unsigned)a->prPitch); put16(t + 56, (unsigned)a->prSpace);
    put16(t + 58, (unsigned)a->prLM); put16(t + 60, (unsigned)a->prRM); put16(t + 62, (unsigned)a->prQual);
    if (a->prdSel >= 0 && a->prdSel < a->nprd) { memset(t + 16, 0, 30); snprintf((char *)t + 16, 30, "%s", a->prdList[a->prdSel]); }
    if (a->prPort >= 0) { static const char *PN[4] = { "parallel", "serial", "printtofile", "usbparallel" }; t[46] = (a->prPort == 1) ? 1 : 0; memset(u + 24, 0, 32); snprintf((char *)u + 24, 32, "%s", PN[a->prPort]); }
    put16(g + 16, (unsigned)a->prAspect); put16(g + 18, (unsigned)a->prShade); put16(g + 20, (unsigned)a->prImage); put16(g + 22, (unsigned)a->prThr); g[26] = (unsigned char)a->prDither; g[30] = (unsigned char)a->prDens;
    fl = (a->prCenter ? 1u : 0) | (a->prInt ? 2u : 0) | (a->prAnti ? 4u : 0); put16(g + 28, fl);
    if (a->prSize != 4) { put16(g + 32, PRT_SIZES[a->prSize][0]); put16(g + 34, PRT_SIZES[a->prSize][1]); }
    mkdirs("ENV:SYS"); mkdirs("ENVARC:SYS");
    if (!wr_file(PRT_ENV, g_prt, g_prtn)) return "Could not write " PRT_ENV;
    if (!wr_file(PRT_ENVARC, g_prt, g_prtn)) return "Could not write " PRT_ENVARC;
    return NULL;
}

/* ---- Floppy drives (Trackdisk): "SYS:Prefs/Presets/trackdisk.prefs" is a tag list for 2 units (TAG_USER+0 unit, +1 flags, +2 retries) ending in TAG_DONE ---- */
#define TD_FILE "SYS:Prefs/Presets/trackdisk.prefs"
static int td_open(int unit, struct IOStdReq *io, struct TDU_PublicUnit **tdu)
{
    memset(io, 0, sizeof *io);
    if (OpenDevice((STRPTR)"trackdisk.device", (ULONG)unit, (struct IORequest *)io, 0)) return 0;
    *tdu = (struct TDU_PublicUnit *)io->io_Unit; return 1;
}
static void load_track(App *a)
{
    unsigned int t[13]; int i; LONG n = rd_file(TD_FILE, (unsigned char *)t, sizeof t);
    for (i = 0; i < 2; i++) { a->tdNoClick[i] = 0; a->tdRetry[i] = 3; a->tdHave[i] = 0; }
    if (n == (LONG)sizeof t) for (i = 0; i < 2; i++) { a->tdNoClick[i] = (t[i * 6 + 3] & TDPF_NOCLICK) ? 1 : 0; a->tdRetry[i] = clampi((int)t[i * 6 + 5], 1, 10); }
    for (i = 0; i < 2; i++)
    {   struct IOStdReq io; struct TDU_PublicUnit *tdu;
        if (td_open(i, &io, &tdu)) { a->tdHave[i] = 1; a->tdNoClick[i] = (tdu->tdu_PubFlags & TDPF_NOCLICK) ? 1 : 0; a->tdRetry[i] = clampi((int)tdu->tdu_RetryCnt, 1, 10); CloseDevice((struct IORequest *)&io); }
    }
}
static const char *save_track(App *a)
{
    unsigned int t[13]; int i;
    for (i = 0; i < 2; i++) { t[i * 6] = 0x80000000u; t[i * 6 + 1] = (unsigned)i; t[i * 6 + 2] = 0x80000001u; t[i * 6 + 3] = a->tdNoClick[i] ? TDPF_NOCLICK : 0; t[i * 6 + 4] = 0x80000002u; t[i * 6 + 5] = (unsigned)clampi(a->tdRetry[i], 1, 10); }
    t[12] = 0;
    if (!wr_file(TD_FILE, t, sizeof t)) return "Could not write " TD_FILE;
    for (i = 0; i < 2; i++)
    {   struct IOStdReq io; struct TDU_PublicUnit *tdu;
        if (a->tdHave[i] && td_open(i, &io, &tdu)) { tdu->tdu_PubFlags = a->tdNoClick[i] ? TDPF_NOCLICK : 0; tdu->tdu_RetryCnt = (UBYTE)clampi(a->tdRetry[i], 1, 10); CloseDevice((struct IORequest *)&io); }
    }
    return NULL;
}

/* ---- Sound (AHI): "Sys/ahi.prefs" = FORM PREF { PRHD, AHIG 24, AHIU 32 per unit }, big-endian. Edited here: volume, monitor volume, frequency and channels of units 0-3 ---- */
#define AHI_ENV    "ENV:Sys/ahi.prefs"
#define AHI_ENVARC "ENVARC:Sys/ahi.prefs"
static unsigned char g_ahi[2048]; static LONG g_ahin;
static void load_sound(App *a)
{
    int i; LONG pos; a->sndUnit = 0;
    for (i = 0; i < 4; i++) { a->sndHave[i] = 0; a->sndVol[i] = 100; a->sndMon[i] = 0; a->sndFreq[i] = 0; a->sndCh[i] = 1; }
    g_ahin = rd_file(AHI_ENV, g_ahi, sizeof g_ahi); if (g_ahin < 0) g_ahin = rd_file(AHI_ENVARC, g_ahi, sizeof g_ahi);
    if (g_ahin < 12 || memcmp(g_ahi, "FORM", 4) || memcmp(g_ahi + 8, "PREF", 4)) { g_ahin = 0; return; }
    for (pos = 12; pos + 8 <= g_ahin; )
    {   unsigned long sz = be32(g_ahi + pos + 4); unsigned char *c = g_ahi + pos + 8;
        if (pos + 8 + (LONG)sz > g_ahin) break;
        if (!memcmp(g_ahi + pos, "AHIU", 4) && sz >= 32 && c[0] < 4)
        {   int u = c[0]; a->sndHave[u] = 1; a->sndCh[u] = clampi((int)be16(c + 2), 1, 32); a->sndFreq[u] = (int)be32(c + 8);
            a->sndMon[u] = clampi((int)((be32(c + 12) * 100 + 0x8000) / 0x10000), 0, 100); a->sndVol[u] = clampi((int)((be32(c + 20) * 100 + 0x8000) / 0x10000), 0, 100); }
        pos += 8 + (LONG)sz + (LONG)(sz & 1);
    }
}
static int ahi_write(const char *path, const unsigned char *d, LONG n) { return wr_file(path, d, n); }
static const char *save_sound(App *a)
{
    static unsigned char out[4096]; unsigned char *p = out; LONG pos; int u, seen[4] = { 0, 0, 0, 0 }; unsigned long total, sz = 0; unsigned char *g;
    memcpy(p, "FORM", 4); p += 8; memcpy(p, "PREF", 4); p += 4; memcpy(p, "PRHD", 4); put32(p + 4, 6); memset(p + 8, 0, 6); p += 14;
    g = g_ahin > 0 ? pf_find(g_ahi, g_ahin, "AHIG", &sz) : NULL;
    memcpy(p, "AHIG", 4); put32(p + 4, 24); memset(p + 8, 0, 24);
    if (g && sz > 0) memcpy(p + 8, g, sz < 24 ? sz : 24); else { put32(p + 8 + 8, 58982); put16(p + 8 + 20, 2); }
    p += 32;
    if (g_ahin > 0) for (pos = 12; pos + 8 <= g_ahin; )
    {   unsigned long s2 = be32(g_ahi + pos + 4);
        if (pos + 8 + (LONG)s2 > g_ahin) break;
        if (!memcmp(g_ahi + pos, "AHIU", 4) && s2 >= 32 && p + 40 < out + sizeof out - 200)
        {   unsigned char *c = p + 8; memcpy(p, "AHIU", 4); put32(p + 4, 32); memcpy(c, g_ahi + pos + 8, 32);
            if (c[0] < 4) { u = c[0]; seen[u] = 1; put16(c + 2, (unsigned)a->sndCh[u]); put32(c + 8, (unsigned long)a->sndFreq[u]); put32(c + 12, ((unsigned long)a->sndMon[u] * 0x10000UL + 50) / 100); put32(c + 20, ((unsigned long)a->sndVol[u] * 0x10000UL + 50) / 100); }
            p += 40; }
        pos += 8 + (LONG)s2 + (LONG)(s2 & 1);
    }
    for (u = 0; u < 4; u++) if (!seen[u])
    {   unsigned char *c = p + 8; memcpy(p, "AHIU", 4); put32(p + 4, 32); memset(c, 0, 32); c[0] = (unsigned char)u;
        put16(c + 2, (unsigned)a->sndCh[u]); put32(c + 8, (unsigned long)a->sndFreq[u]); put32(c + 12, ((unsigned long)a->sndMon[u] * 0x10000UL + 50) / 100); put32(c + 20, ((unsigned long)a->sndVol[u] * 0x10000UL + 50) / 100); p += 40; }
    total = (unsigned long)(p - out); put32(out + 4, total - 8);
    mkdirs("ENV:Sys"); mkdirs("ENVARC:Sys");
    if (!ahi_write(AHI_ENV, out, (LONG)total)) return "Could not write " AHI_ENV;
    if (!ahi_write(AHI_ENVARC, out, (LONG)total)) return "Could not write " AHI_ENVARC;
    memcpy(g_ahi, out, total < sizeof g_ahi ? total : sizeof g_ahi); g_ahin = (LONG)(total < sizeof g_ahi ? total : sizeof g_ahi);
    return NULL;
}

/* ---- Wanderer (desktop and drawers): "SYS/Wanderer/global.prefs" = FORM PREF { PRHD, then pairs of WANR chunks: a 104-byte header (100-byte name + little-endian size) and the data, which is a list of little-endian tag/value pairs; view settings start with the background text } ---- */
#define WN_ENV    "ENV:SYS/Wanderer/global.prefs"
#define WN_ENVARC "ENVARC:SYS/Wanderer/global.prefs"
#define WN_MAXE 24
#define WN_DATA 1024
typedef struct { char name[100]; unsigned char hdr[104]; unsigned char d[WN_DATA]; unsigned long n; } WnEnt;
static WnEnt g_wn[WN_MAXE]; static int g_wnn;
#define WNT_NAV   0x90000005UL
#define WNT_DROP  0x90000006UL
#define WNT_NET   0x9f300001UL
#define WNT_FILES 0x9f400001UL
#define WNT_DESK  0x9f400002UL
#define WNT_IL(x) (0x90462000UL + (x))
static unsigned long le32(const unsigned char *p) { return (unsigned long)p[0] | ((unsigned long)p[1] << 8) | ((unsigned long)p[2] << 16) | ((unsigned long)p[3] << 24); }
static void put_le32(unsigned char *p, unsigned long v) { p[0] = (unsigned char)v; p[1] = (unsigned char)(v >> 8); p[2] = (unsigned char)(v >> 16); p[3] = (unsigned char)(v >> 24); }
static int wn_parse(const unsigned char *b, LONG n)
{
    LONG pos = 12; g_wnn = 0;
    if (n < 12 || memcmp(b, "FORM", 4) || memcmp(b + 8, "PREF", 4)) return 0;
    while (pos + 8 <= n)
    {   unsigned long sz = be32(b + pos + 4); const unsigned char *c = b + pos + 8;
        if (pos + 8 + (LONG)sz > n) break;
        if (!memcmp(b + pos, "WANR", 4) && sz >= 104 && pos + 8 + (LONG)sz + 8 <= n && !memcmp(b + pos + 8 + sz + (sz & 1), "WANR", 4) && g_wnn < WN_MAXE)
        {   LONG p2 = pos + 8 + (LONG)sz + (LONG)(sz & 1); unsigned long s2 = be32(b + p2 + 4); WnEnt *e = &g_wn[g_wnn];
            if (p2 + 8 + (LONG)s2 > n || s2 > WN_DATA) return 0;
            memset(e, 0, sizeof *e); memcpy(e->name, c, 99); memcpy(e->hdr, c, 104); memcpy(e->d, b + p2 + 8, s2); e->n = s2; g_wnn++;
            pos = p2 + 8 + (LONG)s2 + (LONG)(s2 & 1); continue; }
        pos += 8 + (LONG)sz + (LONG)(sz & 1);
    }
    return g_wnn > 0;
}
static WnEnt *wn_find(const char *name) { int i; for (i = 0; i < g_wnn; i++) if (!strcmp(g_wn[i].name, name)) return &g_wn[i]; return NULL; }
static unsigned long wn_off(WnEnt *e) { return strncmp(e->name, "wanderer:viewsettings", 21) ? 0 : (unsigned long)((strlen((char *)e->d) + 1 + 3) & ~3UL); }
static int wn_get(WnEnt *e, unsigned long tag, int def)
{
    unsigned long o = wn_off(e); if (!e) return def;
    for (; o + 8 <= e->n; o += 8) if (le32(e->d + o) == tag) return (int)le32(e->d + o + 4);
    return def;
}
static void wn_set(WnEnt *e, unsigned long tag, int val)
{
    unsigned long o = wn_off(e); if (!e) return;
    for (; o + 8 <= e->n; o += 8) if (le32(e->d + o) == tag) { put_le32(e->d + o + 4, (unsigned long)val); return; }
    o = wn_off(e); if (e->n < o) { memset(e->d + e->n, 0, o - e->n); e->n = o; }
    if (e->n + 8 > WN_DATA) return;
    put_le32(e->d + e->n, tag); put_le32(e->d + e->n + 4, (unsigned long)val); e->n += 8;
}
static LONG wn_build(unsigned char *out, LONG cap)
{
    unsigned char *p = out; int i; LONG total;
    memcpy(p, "FORM", 4); p += 8; memcpy(p, "PREF", 4); p += 4; memcpy(p, "PRHD", 4); put32(p + 4, 6); memset(p + 8, 0, 6); p += 14;
    for (i = 0; i < g_wnn; i++)
    {   WnEnt *e = &g_wn[i]; if (p + 8 + 104 + 8 + e->n + 2 > out + cap) return 0;
        memcpy(p, "WANR", 4); put32(p + 4, 104); if (e->hdr[0]) memcpy(p + 8, e->hdr, 104); else { memset(p + 8, 0, 104); memcpy(p + 8, e->name, strlen(e->name)); } put_le32(p + 8 + 100, e->n); p += 112;
        memcpy(p, "WANR", 4); put32(p + 4, e->n); memcpy(p + 8, e->d, e->n); p += 8 + e->n; if (e->n & 1) *p++ = 0; }
    total = (LONG)(p - out); put32(out + 4, (unsigned long)(total - 8)); return total;
}
static unsigned char g_wnraw[16384];
static void load_wanderer(App *a)
{
    LONG n; int v; WnEnt *g; static const char *VN[2] = { "wanderer:viewsettings.Workbench", "wanderer:viewsettings.Drawer" };
    a->wnHave = 0; a->wnView = 0; g_wnn = 0;
    n = rd_file(WN_ENV, g_wnraw, sizeof g_wnraw); if (n < 0) n = rd_file(WN_ENVARC, g_wnraw, sizeof g_wnraw);
    if (n > 0 && n < (LONG)sizeof g_wnraw) a->wnHave = wn_parse(g_wnraw, n);
    g = wn_find("wanderer:global");
    a->wnNav = wn_get(g, WNT_NAV, 1) ? 1 : 0; a->wnDrop = wn_get(g, WNT_DROP, 0) ? 1 : 0; a->wnNet = wn_get(g, WNT_NET, 0) ? 1 : 0; a->wnFiles = wn_get(g, WNT_FILES, 0) ? 1 : 0; a->wnDesk = wn_get(g, WNT_DESK, 0) ? 1 : 0;
    for (v = 0; v < 2; v++)
    {   WnEnt *e = wn_find(VN[v]); int df, sf; a->wnVHave[v] = e != NULL;
        df = wn_get(e, WNT_IL(0x20), 2); sf = wn_get(e, WNT_IL(0x21), 0x10);
        a->wnMode[v] = (df & 8) ? 2 : (df & 4) ? 1 : 0; a->wnShowHid[v] = (df & 64) ? 1 : 0; a->wnShowInfo[v] = (df & 128) ? 1 : 0;
        a->wnSort[v] = (sf & 0x20) ? 1 : (sf & 0x40) ? 2 : (sf & 0x80) ? 3 : 0; a->wnRev[v] = (sf & 4) ? 1 : 0; a->wnAuto[v] = (sf & 0x10000) ? 1 : 0; a->wnDirs[v] = (sf & 1) ? 1 : (sf & 2) ? 2 : 0;
        a->wnTxt[v] = clampi(wn_get(e, WNT_IL(0x101), 0), 0, 2); a->wnLen[v] = clampi(wn_get(e, WNT_IL(0x107), 10), 4, 40); a->wnLines[v] = clampi(wn_get(e, WNT_IL(0x108), 1), 1, 6); a->wnMulti[v] = wn_get(e, WNT_IL(0x109), 0) ? 1 : 0;
        a->wnHS[v] = clampi(wn_get(e, WNT_IL(0x110), 5), 0, 40); a->wnVS[v] = clampi(wn_get(e, WNT_IL(0x111), 5), 0, 40); a->wnIS[v] = clampi(wn_get(e, WNT_IL(0x112), 1), 0, 20); a->wnList[v] = clampi(wn_get(e, WNT_IL(0x100), 0), 0, 1); }
}
static const char *save_wanderer(App *a)
{
    static unsigned char out[16384]; static const char *VN[2] = { "wanderer:viewsettings.Workbench", "wanderer:viewsettings.Drawer" };
    WnEnt *g; int v; LONG n;
    if (!a->wnHave) return "Wanderer has not saved its settings yet. Open the Workbench once and try again";
    g = wn_find("wanderer:global");
    if (!g && g_wnn < WN_MAXE) { g = &g_wn[g_wnn++]; memset(g, 0, sizeof *g); strcpy(g->name, "wanderer:global"); }
    wn_set(g, WNT_NAV, a->wnNav); wn_set(g, WNT_DROP, a->wnDrop); wn_set(g, WNT_NET, a->wnNet); wn_set(g, WNT_FILES, a->wnFiles); wn_set(g, WNT_DESK, a->wnDesk);
    for (v = 0; v < 2; v++)
    {   WnEnt *e = wn_find(VN[v]); int df, sf; if (!e) continue;
        df = wn_get(e, WNT_IL(0x20), 2); df &= ~(2 | 4 | 8 | 64 | 128); df |= a->wnMode[v] == 2 ? 8 : a->wnMode[v] == 1 ? 4 : 2; if (a->wnShowHid[v]) df |= 64; if (a->wnShowInfo[v]) df |= 128;
        sf = wn_get(e, WNT_IL(0x21), 0x10); sf &= ~(1 | 2 | 4 | 0xF0 | 0x10000); sf |= a->wnSort[v] == 1 ? 0x20 : a->wnSort[v] == 2 ? 0x40 : a->wnSort[v] == 3 ? 0x80 : 0x10; if (a->wnRev[v]) sf |= 4; if (a->wnAuto[v]) sf |= 0x10000; if (a->wnDirs[v] == 1) sf |= 1; else if (a->wnDirs[v] == 2) sf |= 2;
        wn_set(e, WNT_IL(0x20), df); wn_set(e, WNT_IL(0x21), sf); wn_set(e, WNT_IL(0x100), a->wnList[v]); wn_set(e, WNT_IL(0x101), a->wnTxt[v]); wn_set(e, WNT_IL(0x107), a->wnLen[v]); wn_set(e, WNT_IL(0x108), a->wnLines[v]); wn_set(e, WNT_IL(0x109), a->wnMulti[v]);
        wn_set(e, WNT_IL(0x110), a->wnHS[v]); wn_set(e, WNT_IL(0x111), a->wnVS[v]); wn_set(e, WNT_IL(0x112), a->wnIS[v]); }
    n = wn_build(out, sizeof out); if (n <= 0) return "The Wanderer settings are too big to write";
    mkdirs("ENV:SYS/Wanderer"); mkdirs("ENVARC:SYS/Wanderer");
    if (!wr_file(WN_ENV, out, n)) return "Could not write " WN_ENV;
    if (!wr_file(WN_ENVARC, out, n)) return "Could not write " WN_ENVARC;
    return NULL;
}

/* ---- Web links (OpenURL): "OpenURL.prefs" = FORM PREF { PRHD, BRWS/MLRS/FTPS 580 bytes each, FLGS 4, DEFS 16 }; the numbers inside are little-endian ---- */
#define OU_ENV    "ENV:OpenURL.prefs"
#define OU_ENVARC "ENVARC:OpenURL.prefs"
#define OU_SZ 580
#define OU_MAX 12
static unsigned char g_ouraw[3][OU_MAX][OU_SZ]; static int g_oun[3];
static const char *const OU_ID[3] = { "BRWS", "MLRS", "FTPS" };
static void ou_def(int k, const char *name, const char *path, const char *port, const char *show, const char *front, const char *a, const char *b)
{
    unsigned char *d; if (g_oun[k] >= OU_MAX) return; d = g_ouraw[k][g_oun[k]++]; memset(d, 0, OU_SZ); put_le32(d, 2);
    snprintf((char *)d + 4, 32, "%s", name); snprintf((char *)d + 36, 256, "%s", path); snprintf((char *)d + 292, 32, "%s", port); snprintf((char *)d + 324, 64, "%s", show); snprintf((char *)d + 388, 64, "%s", front);
    if (k == 1) snprintf((char *)d + 452, 128, "%s", a); else { snprintf((char *)d + 452, 64, "%s", a); snprintf((char *)d + 516, 64, "%s", b); }
}
static void ou_defaults(App *a)
{
    g_oun[0] = g_oun[1] = g_oun[2] = 0;
    ou_def(0, "OWB", "OWB \"%u\"", "OWB", "", "SCREENTOFRONT", "OPENURL \"%u\"", "OPENURL \"%u\"");
    ou_def(0, "MUIOWB", "MUIOWB \"%u\"", "MUIOWB", "SHOW", "SCREENTOFRONT", "OPEN NAME=\"%u\"", "OPEN NAME=\"%u\" NEWPAGE");
    ou_def(0, "NetSurf", "NetSurf \"%u\"", "NETSURF", "", "TOFRONT", "OPEN \"%u\"", "OPEN \"%u\" NEW");
    ou_def(0, "IBrowse", "IBrowse \"%u\"", "IBROWSE", "SHOW", "SCREENTOFRONT", "GOTOURL \"%u\"", "NEWWINDOW \"%u\"");
    ou_def(0, "AWeb", "AWeb \"%u\"", "AWEB", "ICONIFY SHOW", "SCREENTOFRONT", "OPEN \"%u\"", "NEW \"%u\"");
    ou_def(0, "Voyager", "V \"%u\"", "VOYAGER", "SHOW", "SCREENTOFRONT", "OPENURL \"%u\"", "OPENURL \"%u\" NEWWIN");
    ou_def(1, "YAM", "YAM MAILTO=\"%a\" SUBJECT=\"%s\" LETTER=\"%f\"", "YAM", "SHOW", "SCREENTOFRONT", "MAILWRITE;WRITETO \"%a\";WRITESUBJECT \"%s\";WRITEEDITOR \"CLEAR\";WRITEEDITOR \"TEXT %b\"", "");
    ou_def(1, "SimpleMail", "SimpleMail MAILTO=\"%a\" SUBJECT=\"%s\"", "SIMPLEMAIL", "SHOW", "SCREENTOFRONT", "MAILWRITE MAILTO=\"%a\" SUBJECT=\"%s\"", "");
    ou_def(1, "MicroDot II", "MicroDot TO=\"%a\" SUBJECT=\"%s\" CONTENTS=\"%f\"", "MD", "SHOW", "SCREENTOFRONT", "NEWMSGWINDOW TO=\"%a\" SUBJECT=\"%s\" CONTENTS=\"%f\"", "");
    ou_def(1, "lola", "lola TO=\"%a\" SUBJECT=\"%s\" TEXT=\"%b\" CX_POPUP CX_POPKEY=\"control alt l\"", "LOLA", "SHOW", "", "FILL TO=\"%a\" SUBJECT=\"%s\" TEXT=\"%b\"", "");
    ou_def(2, "AmiFTP", "AmiFTP \"%a\"", "AMIFTP", "", "", "", ""); ou_def(2, "Pete's FTP", "pftp \"%a\"", "", "", "", "", ""); ou_def(2, "AmiTradeCenter", "AmiTradeCenter \"%a\"", "ATC_MAIN", "", "", "", "");
    a->ouFlags = 1 | 2 | 4; a->ouDef[0] = 1; a->ouDef[1] = 1; a->ouDef[2] = 0; a->ouDef[3] = 1;
}
static void ou_to_app(App *a)
{
    int k, i; for (k = 0; k < 3; k++) { a->ouCnt[k] = g_oun[k]; for (i = 0; i < g_oun[k]; i++) { snprintf(a->ouName[k][i], 32, "%s", (char *)g_ouraw[k][i] + 4); snprintf(a->ouPath[k][i], 256, "%s", (char *)g_ouraw[k][i] + 36); a->ouOff[k][i] = (le32(g_ouraw[k][i]) & 2) ? 1 : 0; a->ouSrc[k][i] = i; } }
}
static void load_openurl(App *a)
{
    static unsigned char b[32768]; LONG n, pos; int k; a->ouKind = 0; a->ouSel = 0; a->ouNewNameLen = 0; a->ouNewName[0] = 0; a->ouNewCmdLen = 0; a->ouNewCmd[0] = 0; a->ouExists = 0;
    ou_defaults(a);
    n = rd_file(OU_ENV, b, sizeof b); if (n < 0) n = rd_file(OU_ENVARC, b, sizeof b);
    if (n > 12 && n < (LONG)sizeof b && !memcmp(b, "FORM", 4) && !memcmp(b + 8, "PREF", 4))
    {   int got = 0; int cnt[3] = { 0, 0, 0 };
        for (pos = 12; pos + 8 <= n; )
        {   unsigned long sz = be32(b + pos + 4); unsigned char *c = b + pos + 8; if (pos + 8 + (LONG)sz > n) break;
            for (k = 0; k < 3; k++) if (!memcmp(b + pos, OU_ID[k], 4) && sz == OU_SZ && cnt[k] < OU_MAX) { if (!got) { g_oun[0] = g_oun[1] = g_oun[2] = 0; got = 1; } memcpy(g_ouraw[k][cnt[k]++], c, OU_SZ); g_oun[k] = cnt[k]; }
            if (!memcmp(b + pos, "FLGS", 4) && sz == 4) a->ouFlags = (int)le32(c);
            if (!memcmp(b + pos, "DEFS", 4) && sz == 16) { a->ouDef[0] = le32(c) ? 1 : 0; a->ouDef[1] = le32(c + 4) ? 1 : 0; a->ouDef[2] = le32(c + 8) ? 1 : 0; a->ouDef[3] = le32(c + 12) ? 1 : 0; }
            pos += 8 + (LONG)sz + (LONG)(sz & 1); }
        a->ouExists = got;
    }
    ou_to_app(a);
}
static const char *save_openurl(App *a)
{
    static unsigned char out[24576]; unsigned char *p = out; int k, i; LONG total;
    memcpy(p, "FORM", 4); p += 8; memcpy(p, "PREF", 4); p += 4; memcpy(p, "PRHD", 4); put32(p + 4, 6); memset(p + 8, 0, 6); p[8] = 4; p += 14;
    for (k = 0; k < 3; k++) for (i = 0; i < a->ouCnt[k]; i++)
    {   unsigned char *d = p + 8; int s = a->ouSrc[k][i]; memcpy(p, OU_ID[k], 4); put32(p + 4, OU_SZ);
        if (s >= 0 && s < g_oun[k]) memcpy(d, g_ouraw[k][s], OU_SZ); else { memset(d, 0, OU_SZ); }
        memset(d + 4, 0, 32); snprintf((char *)d + 4, 32, "%s", a->ouName[k][i]); memset(d + 36, 0, 256); snprintf((char *)d + 36, 256, "%s", a->ouPath[k][i]);
        put_le32(d, (le32(d) & ~2UL & 3UL) | (a->ouOff[k][i] ? 2UL : 0)); p += 8 + OU_SZ; }
    memcpy(p, "FLGS", 4); put32(p + 4, 4); put_le32(p + 8, (unsigned long)(a->ouFlags & 0xE)); p += 12;
    memcpy(p, "DEFS", 4); put32(p + 4, 16); for (i = 0; i < 4; i++) put_le32(p + 8 + i * 4, a->ouDef[i] ? 1UL : 0); p += 24;
    total = (LONG)(p - out); put32(out + 4, (unsigned long)(total - 8));
    if (!wr_file(OU_ENV, out, total)) return "Could not write " OU_ENV;
    if (!wr_file(OU_ENVARC, out, total)) return "Could not write " OU_ENVARC;
    load_openurl(a);
    return NULL;
}

/* ---- Zune (MUI) options: "Zune/global.prefs" = FORM PREF { PRHD, MUIC }, MUIC = a run of  id(4, big-endian) len(4, big-endian) data.
        The options below are 4-byte big-endian numbers (a value equal to the default is simply left out). Every other entry (colours, frames, fonts) is kept exactly as it is. ---- */
#define ZN_ARC "ENVARC:Zune/global.prefs"
#define ZN_ENV "ENV:Zune/global.prefs"
#define ZN_N 17
static const struct { unsigned long id; int def; } ZN_OPT[ZN_N] = {
    { 0x01, 4 }, { 0x02, 4 }, { 0x03, 3 }, { 0x04, 3 }, { 0x07, 6 }, { 0x08, 3 }, { 0x05, 4 }, { 0x06, 1 },
    { 0x83, 0 }, { 0x09, 0 }, { 0x0d, 0 }, { 0x1b, 0 }, { 0x19, 0 }, { 0x8d, 1 }, { 0x8e, 3 }, { 0x7a, 0 }, { 0x1d, 0 } };
typedef struct { unsigned long id; unsigned long len; long off; } ZnEnt;
static unsigned char g_znbuf[65536]; static LONG g_znn; static ZnEnt g_zne[600]; static int g_znc; static unsigned char g_znhdr[6];
static int zn_parse(void)
{
    LONG pos, ce = 0, cs = 0; g_znc = 0;
    if (g_znn < 20 || memcmp(g_znbuf, "FORM", 4) || memcmp(g_znbuf + 8, "PREF", 4)) return 0;
    for (pos = 12; pos + 8 <= g_znn; )
    {   unsigned long sz = be32(g_znbuf + pos + 4);
        if (pos + 8 + (LONG)sz > g_znn) break;
        if (!memcmp(g_znbuf + pos, "PRHD", 4) && sz == 6) memcpy(g_znhdr, g_znbuf + pos + 8, 6);
        if (!memcmp(g_znbuf + pos, "MUIC", 4)) { cs = pos + 8; ce = cs + (LONG)sz; }
        pos += 8 + (LONG)sz + (LONG)(sz & 1); }
    if (!ce) return 0;
    for (pos = cs; pos + 8 <= ce && g_znc < 600; )
    {   unsigned long id = be32(g_znbuf + pos), len = be32(g_znbuf + pos + 4); if (pos + 8 + (LONG)len > ce) break;
        g_zne[g_znc].id = id; g_zne[g_znc].len = len; g_zne[g_znc].off = pos + 8; g_znc++; pos += 8 + (LONG)len; }
    return 1;
}
static void load_zune(App *a)
{
    int i, k; a->znHave = 0; g_znn = rd_file(ZN_ENV, g_znbuf, sizeof g_znbuf); if (g_znn < 0) g_znn = rd_file(ZN_ARC, g_znbuf, sizeof g_znbuf);
    memset(g_znhdr, 0, 6); g_znhdr[0] = 1;
    for (i = 0; i < ZN_N; i++) a->znVal[i] = ZN_OPT[i].def;
    if (g_znn > 0 && g_znn < (LONG)sizeof g_znbuf && zn_parse())
    {   a->znHave = 1;
        for (i = 0; i < ZN_N; i++) for (k = 0; k < g_znc; k++) if (g_zne[k].id == ZN_OPT[i].id && g_zne[k].len == 4) a->znVal[i] = (int)be32(g_znbuf + g_zne[k].off); }
}
static const char *save_zune(App *a)
{
    static unsigned char out[70000]; unsigned char *p = out, *cl; int i, k; LONG total;
    if (g_znn <= 0 || !a->znHave) { g_znc = 0; memset(g_znhdr, 0, 6); g_znhdr[0] = 1; }
    memcpy(p, "FORM", 4); p += 8; memcpy(p, "PREF", 4); p += 4; memcpy(p, "PRHD", 4); put32(p + 4, 6); memcpy(p + 8, g_znhdr, 6); p += 14;
    memcpy(p, "MUIC", 4); cl = p; p += 8;
    for (k = 0; k < g_znc; k++)
    {   int mine = 0; for (i = 0; i < ZN_N; i++) if (g_zne[k].id == ZN_OPT[i].id) mine = 1;
        if (mine) continue;                                    /* ours are written below */
        if ((p - out) + 8 + (LONG)g_zne[k].len > (LONG)sizeof out - 400) return "The Zune settings file is too big";
        put32(p, g_zne[k].id); put32(p + 4, g_zne[k].len); memcpy(p + 8, g_znbuf + g_zne[k].off, g_zne[k].len); p += 8 + g_zne[k].len; }
    for (i = 0; i < ZN_N; i++) { if (a->znVal[i] == ZN_OPT[i].def) continue; put32(p, ZN_OPT[i].id); put32(p + 4, 4); put32(p + 8, (unsigned long)a->znVal[i]); p += 12; }
    put32(cl + 4, (unsigned long)(p - cl - 8)); if ((p - cl - 8) & 1) *p++ = 0;
    total = (LONG)(p - out); put32(out + 4, (unsigned long)(total - 8));
    mkdirs("ENVARC:Zune"); mkdirs("ENV:Zune");
    if (!wr_file(ZN_ENV, out, total)) return "Could not write " ZN_ENV;
    if (!wr_file(ZN_ARC, out, total)) return "Could not write " ZN_ARC;
    memcpy(g_znbuf, out, (size_t)total); g_znn = total; a->znHave = zn_parse();
    return NULL;
}

/* ---- Text editor (Jano): "JanoEditor.prefs" = FORM PREF { JANO } with JANO = a run of  field(1) size(1) data. Field 0 is 12 plain bytes: pubscreen, textfont, screenfont, backdrop,
        left margin, auto indent, keypad, -, match case, whole words, tab size, depth. Every other field (fonts, window, pens) is kept as it is. ---- */
#define JN_ARC "ENVARC:JanoEditor.prefs"
#define JN_ENV "ENV:JanoEditor.prefs"
static unsigned char g_jnbuf[8192]; static LONG g_jnn, g_jnoff, g_jnlen;
static void load_jano(App *a)
{
    LONG pos; a->jnHave = 0; g_jnoff = g_jnlen = 0; g_jnn = rd_file(JN_ENV, g_jnbuf, sizeof g_jnbuf); if (g_jnn < 0) g_jnn = rd_file(JN_ARC, g_jnbuf, sizeof g_jnbuf);
    if (g_jnn < 20 || g_jnn >= (LONG)sizeof g_jnbuf || memcmp(g_jnbuf, "FORM", 4) || memcmp(g_jnbuf + 8, "PREF", 4)) return;
    for (pos = 12; pos + 8 <= g_jnn; )
    {   unsigned long sz = be32(g_jnbuf + pos + 4); if (pos + 8 + (LONG)sz > g_jnn) break;
        if (!memcmp(g_jnbuf + pos, "JANO", 4)) { g_jnoff = pos + 8; g_jnlen = (LONG)sz; break; }
        pos += 8 + (LONG)sz + (LONG)(sz & 1); }
    if (g_jnlen < 14 || g_jnbuf[g_jnoff] != 0 || g_jnbuf[g_jnoff + 1] != 12) return;
    { unsigned char *f = g_jnbuf + g_jnoff + 2; a->jnHave = 1; a->jnBack = f[3] != 0; a->jnMargin = f[4] != 0; a->jnIndent = f[5] != 0; a->jnKeypad = f[6] != 0; a->jnWhole = f[9] != 0; a->jnTab = f[10]; if (a->jnTab < 1) a->jnTab = 8; }
}
static const char *save_jano(App *a)
{
    unsigned char *f; static unsigned char out[8192];
    if (!a->jnHave) return "Start the editor once first, so it can create its settings";
    f = g_jnbuf + g_jnoff + 2; f[3] = (unsigned char)(a->jnBack ? 1 : 0); f[4] = (unsigned char)(a->jnMargin ? 1 : 0); f[5] = (unsigned char)(a->jnIndent ? 1 : 0); f[6] = (unsigned char)(a->jnKeypad ? 1 : 0); f[9] = (unsigned char)(a->jnWhole ? 1 : 0); f[10] = (unsigned char)clampi(a->jnTab, 1, 32);
    memcpy(out, g_jnbuf, (size_t)g_jnn);
    if (!wr_file(JN_ENV, out, g_jnn)) return "Could not write " JN_ENV;
    if (!wr_file(JN_ARC, out, g_jnn)) return "Could not write " JN_ARC;
    return NULL;
}

/* Saves the theme choice for the next start. Nothing changes on screen until the computer is restarted. */
static int save_theme(int n, int c, char *msg, int mn)
{
    char var[200], chk[200]; BPTR l;
    snprintf(chk, sizeof chk, "THEMES:%s", themeName(n, c));
    l = Lock((STRPTR)chk, SHARED_LOCK);
    if (!l) { snprintf(msg, mn, "Theme not installed: %s. Run InstallSanpOSThemes first.", chk); return 0; }
    UnLock(l);
    snprintf(var, sizeof var, "%s", chk);
    if (!save_for_restart("SYS/theme.var", var) || !save_for_restart("SanpOS/mode", n ? "dark" : "light")) { snprintf(msg, mn, "Could not save the theme choice"); return 0; }
    snprintf(msg, mn, "Saved: %s, %s window buttons. The changes will take place after a restart.", n ? "Night" : "Light", c ? "AROS style" : "modern");
    return 1;
}

__attribute__((unused)) static int apply_theme(int n, int c, char *msg, int mn)
{
    char var[200], cmd[260], chk[200]; BPTR l;
    snprintf(chk, sizeof chk, "THEMES:%s", themeName(n, c));
    l = Lock((STRPTR)chk, SHARED_LOCK);
    if (!l) { snprintf(msg, mn, "Theme not installed: %s. Run InstallSanpOSThemes first.", chk); return 0; }
    UnLock(l);
    snprintf(var, sizeof var, "%s", chk);
    mkdirs("ENV:SanpOS"); mkdirs("ENVARC:SanpOS");
    SetVar((STRPTR)"SYS/theme.var", var, -1, GVF_GLOBAL_ONLY | GVF_SAVE_VAR);
    SetVar((STRPTR)"SanpOS/mode", n ? "dark" : "light", -1, GVF_GLOBAL_ONLY | GVF_SAVE_VAR);
    snprintf(cmd, sizeof cmd, "C:Decoration \"%s\"", chk); runcmd(cmd, 0);
    {
        const char *zt = NULL; BPTR in, lo;
        l = Lock((STRPTR)"C:ZuneTheme", SHARED_LOCK); if (l) { UnLock(l); zt = "C:ZuneTheme"; }
        if (!zt) { l = Lock((STRPTR)"SYS:C/ZuneTheme", SHARED_LOCK); if (l) { UnLock(l); zt = "SYS:C/ZuneTheme"; } }
        if (!zt) { l = Lock((STRPTR)"SYS:Utilities/ZuneTheme", SHARED_LOCK); if (l) { UnLock(l); zt = "SYS:Utilities/ZuneTheme"; } }
        if (zt)
        {
            in = Open("NIL:", MODE_OLDFILE); lo = Open("RAM:ZuneTheme.log", MODE_NEWFILE);
            snprintf(cmd, sizeof cmd, "%s %s", zt, n ? "dark" : "light");
            SystemTags((STRPTR)cmd, SYS_Input, (IPTR)in, SYS_Output, (IPTR)lo, TAG_DONE);
            if (lo) Close(lo); if (in) Close(in);
            snprintf(msg, mn, "%s mode on. Reopen apps to refresh their colours", n ? "Night" : "Light");
        }
        else snprintf(msg, mn, "Window theme applied, but ZuneTheme was not found in C:");
    }
    return 1;
}


/* AROS DOS quoting for names that come from drawers: a " or * in a file name must not be able to end the quote and add arguments or a redirection */
static int shq(char *out, size_t n, const char *in)
{
    size_t o = 0; if (n < 4) return 0; out[o++] = '"';
    for (; *in; in++)
    {
        unsigned char c = (unsigned char)*in;
        if (c < 32 || c == 127) return 0;                               /* control characters (new line, escape): refuse the name */
        if (c == '"' || c == '*') { if (o + 3 >= n) return 0; out[o++] = '*'; }
        if (o + 2 >= n) return 0; out[o++] = (char)c;
    }
    out[o++] = '"'; out[o] = 0; return 1;
}
/* ---- ask SanpOSWBmodifier to open its settings: fire and forget, the reply is collected later so this window never waits ---- */
struct WbMsg { struct Message m; ULONG cmd; };
static struct MsgPort *wbReply; static int wbOut;
static void wb_collect(void) { struct Message *m; if (!wbReply) return; while ((m = GetMsg(wbReply))) { FreeVec(m); if (wbOut > 0) wbOut--; } }
static void wb_send(ULONG cmd)
{
    struct MsgPort *p; struct WbMsg *msg;
    wb_collect();
    if (!wbReply) wbReply = CreateMsgPort();
    if (!wbReply) return;
    msg = (struct WbMsg *)AllocVec(sizeof *msg, MEMF_ANY | MEMF_CLEAR); if (!msg) return;
    msg->m.mn_Node.ln_Type = NT_MESSAGE; msg->m.mn_Length = sizeof *msg; msg->m.mn_ReplyPort = wbReply; msg->cmd = cmd;
    Forbid(); p = FindPort((STRPTR)"SANPOSWB"); if (p) PutMsg(p, &msg->m); Permit();
    if (p) wbOut++; else { FreeVec(msg); toast("SanpOSWBmodifier is not running. Start it from SYS:WBStartup", 2); }
}

/* ---- everything the user can ask for ---- */
static void do_action(int a, int arg, const char *str)
{
    char m[400];
    switch (a)
    {
    case A_THEME: case A_CLASSIC:
    {
        int n = a == A_THEME ? arg : app->selNight, c = a == A_CLASSIC ? arg : app->classic;
        busy(1);
        if (save_theme(n, c, m, sizeof m))
        {   app->selNight = n; app->classic = c; redraw_now(); busy(0);
            MUI_Request(g_app, g_win, 0, "SanpOS Settings", "*OK", "Your choice has been saved.\n\nThe changes will take place after a restart.");
        }
        else { busy(0); toast(m, 2); }
        break;
    }
    case A_FONTS: { const char *e; busy(1); e = save_fonts(app); busy(0);
        if (e) toast(e, 2); else MUI_Request(g_app, g_win, 0, "SanpOS Settings", "*OK", "Your fonts have been saved.\n\nThe changes will take place after a restart.");
        break; }
    case A_CLOCK: { const char *e; busy(1); e = set_clock(app); busy(0); toast(e ? e : "The clock has been set", e ? 2 : 1); break; }
    case A_CLOCKNOW: load_clock(app); toast("Showing the current time", 0); break;
    case A_PTRPICK: { int k = arg / 1000, i = arg % 1000; if (k >= 0 && k < 2 && i >= 0 && i < app->nptr2[k]) { app->ptrSel2[k] = i; ptr_set_preview(k); ptr_default_hotspot(k); } break; }
    case A_PTRSAVE: { const char *e; busy(1); e = save_pointers(app); busy(0); toast(e ? e : "Pointers saved and applied", e ? 2 : 1); break; }
    case A_PALSAVE: { const char *e; busy(1); e = save_palette(app); busy(0);
        if (e) toast(e, 2); else MUI_Request(g_app, g_win, 0, "SanpOS Settings", "*OK", "Your colours have been saved.\n\nThe changes will take place after a restart.");
        break; }
    case A_PALRESET: { const char *e; pal_defaults(); pal_to_app(app); busy(1); e = save_palette(app); busy(0); toast(e ? e : "The usual colours are back", e ? 2 : 1); break; }
    case A_ZUNEOPT: { const char *e; busy(1); e = save_zune(app); busy(0); toast(e ? e : "Application look saved. Open applications again to see it", e ? 2 : 1); break; }
    case A_JANO: { const char *e; busy(1); e = save_jano(app); busy(0); toast(e ? e : "Editor settings saved. They apply the next time it starts", e ? 2 : 1); break; }
    case A_ZUNE: runcmd("SYS:Prefs/Zune", 1); break;
    case A_SERIAL: { const char *e; busy(1); e = save_serial(app); busy(0); toast(e ? e : "Serial settings saved and applied", e ? 2 : 1); break; }
    case A_ICTL: { unsigned long bit = (unsigned long)1 << (arg & 31); const char *e = setIctl(bit, (menuFlags() & bit) ? 0 : bit); app->ictl = menuFlags(); toast(e ? e : "Saved. It takes place for newly opened windows and menus", e ? 2 : 1); break; }
    case A_COMP: { const char *e; busy(1); e = save_comp(app); busy(0);
        if (e) toast(e, 2); else MUI_Request(g_app, g_win, 0, "SanpOS Settings", "*OK", "Your window effects have been saved.\n\nThe changes will take place after a restart.");
        break; }
    case A_ASL: { const char *e; busy(1); e = save_asl(app); busy(0); toast(e ? e : "File requester settings saved and applied", e ? 2 : 1); break; }
    case A_LOCALE: { const char *e; busy(1); e = save_locale(app); busy(0);
        if (e) toast(e, 2); else MUI_Request(g_app, g_win, 0, "SanpOS Settings", "*OK", "Your language and region have been saved.\n\nThe changes will take place after a restart.");
        break; }
    case A_REQT: { const char *e; busy(1); e = save_reqtools(app); busy(0); toast(e ? e : "Requester settings saved and applied", e ? 2 : 1); break; }
    case A_NET: { const char *e; busy(1); e = save_net(app); busy(0);
        if (e) toast(e, 2); else MUI_Request(g_app, g_win, 0, "SanpOS Settings", "*OK", "Your network settings have been saved.\n\nThe changes will take place after a restart.");
        break; }
    case A_SCRM: { const char *e; busy(1); e = save_screenmode(app); busy(0);
        if (e) toast(e, 2); else MUI_Request(g_app, g_win, 0, "SanpOS Settings", "*OK", "Your screen mode has been saved.\n\nThe changes will take place after a restart.");
        break; }
    case A_BIB: { const char *e; busy(1); e = save_bib(app); busy(0);
        if (e) toast(e, 2); else MUI_Request(g_app, g_win, 0, "SanpOS Settings", "*OK", "Your icon bar has been saved.\n\nThe changes will take place after a restart.");
        break; }
    case A_PRINTER: { const char *e; busy(1); e = save_printer(app); busy(0); toast(e ? e : "Printer settings saved", e ? 2 : 1); break; }
    case A_TRACK: { const char *e; busy(1); e = save_track(app); busy(0); toast(e ? e : "Floppy drive settings saved and applied", e ? 2 : 1); break; }
    case A_SOUND: { const char *e; busy(1); e = save_sound(app); busy(0); toast(e ? e : "Sound settings saved", e ? 2 : 1); break; }
    case A_WANDERER: { const char *e; busy(1); e = save_wanderer(app); busy(0);
        if (e) toast(e, 2); else MUI_Request(g_app, g_win, 0, "SanpOS Settings", "*OK", "Your desktop and drawer settings have been saved.\n\nThe changes will take place after a restart.");
        break; }
    case A_OPENURL: { const char *e; busy(1); e = save_openurl(app); busy(0); toast(e ? e : "Link settings saved and applied", e ? 2 : 1); break; }
    case A_INPUT: { const char *e; busy(1); e = save_input(app); busy(0); toast(e ? e : "Keyboard and mouse settings saved and applied", e ? 2 : 1); break; }
    case A_RES:
    {   char v[40]; const char *e;
        if (arg < 0 || arg >= NRES) break;
        snprintf(v, sizeof v, "%dx%d", SUI_RES[arg][0], SUI_RES[arg][1]);
        busy(1); e = save_bootsize(SUI_RES[arg][0], SUI_RES[arg][1]); busy(0);
        if (e) { toast(e, 2); break; }
        if (!save_for_restart("SanpOS/resolution", v)) { toast("Could not save the resolution", 2); break; }
        app->bootW = SUI_RES[arg][0]; app->bootH = SUI_RES[arg][1];
        MUI_Request(g_app, g_win, 0, "SanpOS Settings", "*OK", "Your choice has been saved.\n\nThe changes will take place after a restart.");
        break;
    }
    case A_MENUS: { const char *e = setMenuFlags(app->sticky, app->popup); toast(e ? e : "Menu settings saved and applied", e ? 2 : 1); break; }
    case A_SRC: start_source(arg); break;
    case A_PREV:
        if (curKind == 0) local_page(locPage - 1); else if (curKind == 1) { if (curOffset >= ONPAGE) online_load(curOffset - ONPAGE); else say("This is the first page"); }
        break;
    case A_NEXT:
        if (curKind == 0) local_page(locPage + 1); else if (curKind == 1) online_load(curOffset + ONPAGE);
        break;
    case A_SEARCHWP:
        if (str && str[0]) { curKind = 1; curFeatured = 1; snprintf(curArg, sizeof curArg, "%s", str); app->curkind = 1; app->cursrc = -1; online_load(0); }
        break;
    case A_CELL:
        if (arg >= 0 && arg < nWp)
        {   if (wp[arg].url[0]) snprintf(m, sizeof m, "%s - %s - %s", wp[arg].title, wp[arg].who, wp[arg].lic); else snprintf(m, sizeof m, "%s", wp[arg].file);
            info(m); }
        break;
    case A_SETWALL:
    {
        const char *r; int ok;
        if (app->wpSel < 0 || app->wpSel >= nWp) { toast("Click a picture first", 0); break; }
        busy(1); app->wpLoading = 1; say(wp[app->wpSel].url[0] ? "Downloading the full-size picture..." : "Setting the wallpaper..."); redraw_now();
        r = applyItem(app->wpSel); ok = !strncmp(r, "Wallpaper set", 13);
        if (ok) set_backdrop(curWall);
        say(r); app->wpLoading = 0; toast(ok ? "Wallpaper set" : r, ok ? 1 : 2); busy(0); break;
    }
    case A_BROWSE:
    {
        char p[400];
        if (browseFile(p, sizeof p))
        {
            strcpy(curWall, p); memset(&wp[0], 0, sizeof wp[0]); snprintf(wp[0].title, sizeof wp[0].title, "%s", p); snprintf(wp[0].file, sizeof wp[0].file, "%s", p);
            nWp = 1; curKind = 0; app->curkind = 0; busy(1); show_cells(); busy(0); say("Your picture - press Set as wallpaper"); info(p);
        }
        break;
    }
    case A_SOLID:
    {   const char *e; busy(1); e = setSolid(app->solid[0], app->solid[1], app->solid[2]); busy(0);
        toast(e ? e : "Solid colour set. Restart Wanderer or sign out to see it", e ? 2 : 1); break; }
    case A_WAND: runcmd("SYS:Prefs/Wanderer", 1); break;
    case A_TOOL: if (arg >= 0 && arg < app->ntools) { char full[200], q[420]; snprintf(full, sizeof full, "SYS:Prefs/%s", app->tools[arg]); if (shq(q, sizeof q, full)) runcmd(q, 1); else toast("That name cannot be opened safely", 2); } break;
    case A_PTRFOLDER:
        if (arg >= 0 && arg < app->nptrF)
        {
            char path[300]; app->ptrFSel = arg; app->ptrFileSel = -1; app->nptrFiles = 0;
            snprintf(path, sizeof path, "%s/%s", ptrRoot, app->ptrF[arg]);
            if (app->ptrFlat) { snprintf(app->ptrInfo, sizeof app->ptrInfo, "%s", path); ptr_preview(path); }
            else { static char tmp[MAXN][NLEN]; int i, n = scan(path, tmp, 0); app->nptrFiles = n; for (i = 0; i < n; i++) snprintf(app->ptrFiles[i], NLEN, "%s", tmp[i]); snprintf(app->ptrInfo, sizeof app->ptrInfo, "%s", path); free(app->ptrPix); app->ptrPix = NULL; }
        }
        break;
    case A_PTRFILE:
        if (arg >= 0 && arg < app->nptrFiles && app->ptrFSel >= 0) { char p[400]; app->ptrFileSel = arg; snprintf(p, sizeof p, "%s/%s/%s", ptrRoot, app->ptrF[app->ptrFSel], app->ptrFiles[arg]); snprintf(app->ptrInfo, sizeof app->ptrInfo, "%s", p); ptr_preview(p); }
        break;
    case A_PTRUSE:
    {
        char src[500]; const char *nm = NULL; src[0] = 0;
        if (app->ptrFlat && app->ptrFSel >= 0) { nm = app->ptrF[app->ptrFSel]; snprintf(src, sizeof src, "%s/%s", ptrRoot, nm); }
        else if (!app->ptrFlat && app->ptrFileSel >= 0 && app->ptrFSel >= 0) { nm = app->ptrFiles[app->ptrFileSel]; snprintf(src, sizeof src, "%s/%s/%s", ptrRoot, app->ptrF[app->ptrFSel], nm); }
        if (!nm) { toast("Choose a pointer set first", 0); break; }
        { size_t n = strlen(nm);
          if (n > 6 && strcasecmp(nm + n - 6, ".prefs") == 0)
          {   char cmd[1000], q[520]; if (!shq(q, sizeof q, src)) { toast("That name cannot be used safely", 2); break; } busy(1); mkdirs("ENVARC:SYS");
              snprintf(cmd, sizeof cmd, "Copy %s ENVARC:SYS/Pointer.prefs", q); runcmd(cmd, 0);
              snprintf(cmd, sizeof cmd, "Copy %s ENV:SYS/Pointer.prefs", q); runcmd(cmd, 0);
              busy(0); toast("Pointer set applied", 1); }
          else toast("Not a .prefs file - use Pointer prefs to load it", 2); }
        break;
    }
    case A_PTRPREFS: runcmd("SYS:Prefs/Pointer", 1); break;
    case A_STARTUP_RUN: if (arg >= 0 && arg < app->nstart) { char full[200], q[420]; snprintf(full, sizeof full, "SYS:WBStartup/%s", app->startup[arg]); if (shq(q, sizeof q, full)) runcmd(q, 1); else toast("That name cannot be opened safely", 2); } break;
    case A_BARCFG: wb_send(1); break;
    case A_LAUNCHCFG: wb_send(2); break;
    case A_REFRESH: load_tools(); toast("Lists refreshed", 1); break;
    case A_REBOOT: if (MUI_Request(g_app, g_win, 0, "SanpOS Settings", "*Restart|Cancel", "Restart the computer now?")) runcmd("C:Reboot", 0); break;
    case A_SHUTDOWN: if (MUI_Request(g_app, g_win, 0, "SanpOS Settings", "*Shut down|Cancel", "Shut down the computer now?")) runcmd("C:Shutdown", 0); break;
    }
}
static void run_actions(void)
{
    int a, arg; char str[160];
    while ((a = app_take_action(app, &arg, str, sizeof str)) != A_NONE) do_action(a, arg, str);
    want_frame(6);
}

int main(void)
{
    Object *win; ULONG sigs = 0, tsig = 0; BOOL run = TRUE; int night, classic, ww, wh; struct Screen *sc; float scale = 1.0f; int sh = 1080, sw = 1920;
    SelfIcon_Ensure(icon_png, icon_png_len, icon_sel_png, icon_sel_png_len);
    KeymapBase = OpenLibrary((CONST_STRPTR)"keymap.library", 36);
    tport = CreateMsgPort();
    if (tport) { treq = (struct timerequest *)CreateIORequest(tport, sizeof(struct timerequest)); if (treq && OpenDevice((CONST_STRPTR)"timer.device", UNIT_VBLANK, (struct IORequest *)treq, 0)) { DeleteIORequest((struct IORequest *)treq); treq = NULL; } }
    app = app_new(); if (!app) return 20;
    sc = LockPubScreen(NULL); if (sc) { sw = sc->Width; sh = sc->Height; UnlockPubScreen(NULL, sc); }
    scale = sh >= 2000 ? 2.0f : 1.0f; app->scale = scale;
    currentTheme(&night, &classic); app->night = night; app->selNight = night; app->classic = classic; load_input(app); load_fonts(app); load_clock(app); load_bootsize(app); load_palette(app); load_serial(app); load_comp(app); load_asl(app); load_locale(app); load_reqtools(app); load_net(app); load_screenmodes(app); load_bib(app); load_printer(app); load_track(app); load_sound(app); load_wanderer(app); load_openurl(app); load_zune(app); load_jano(app); app->ictl = menuFlags();
    { unsigned long mf = menuFlags(); app->sticky = (mf & ICF_STICKY_) != 0; app->popup = (mf & ICF_POPUP_) != 0; }
    refresh_sys(); snprintf(app->version, sizeof app->version, "SanpOS Settings 1.2");
    load_tools(); build_sources(); load_pointers();
    set_backdrop(currentWallpaperPath());
    CanvasCl = MUI_CreateCustomClass(NULL, MUIC_Area, NULL, sizeof(struct CanvasData), (APTR)CanvasDispatch);
    if (!CanvasCl) { app_free(app); return 20; }
    g_canvas = NewObject(CanvasCl->mcc_Class, NULL, MUIA_FillArea, FALSE, TAG_DONE);
    ww = sw * 70 / 100; if (ww > (int)(1180 * scale)) ww = (int)(1180 * scale); wh = sh * 80 / 100; if (wh > (int)(760 * scale)) wh = (int)(760 * scale);
    if (ww < (int)(640 * scale)) ww = (int)(640 * scale); if (wh < (int)(440 * scale)) wh = (int)(440 * scale);
    win = WindowObject, MUIA_Window_Title, (IPTR)"SanpOS Settings", MUIA_Window_Width, ww, MUIA_Window_Height, wh,
        MUIA_Window_LeftEdge, MUIV_Window_LeftEdge_Centered, MUIA_Window_TopEdge, MUIV_Window_TopEdge_Centered, WindowContents, g_canvas, End;
    g_win = win;
    g_app = ApplicationObject, MUIA_Application_Title, (IPTR)"SanpOS Settings", MUIA_Application_Version, (IPTR)"$VER: SanpOS Settings 1.2 (26.11.2026)",
        MUIA_Application_Description, (IPTR)"SanpOS Settings", MUIA_Application_Base, (IPTR)"SANPOSSETTINGS", SubWindow, win, End;
    if (!g_app) { printf("SanpOS Settings: cannot create application\n"); return 20; }
    DoMethod(win, MUIM_Notify, MUIA_Window_CloseRequest, TRUE, g_app, 2, MUIM_Application_ReturnID, MUIV_Application_ReturnID_Quit);
    app->now_ms = 0; set(win, MUIA_Window_Open, TRUE);
    if (tport) tsig = 1UL << tport->mp_SigBit;
    if (nWpFolders > 0) start_source(first_source_of_kind(0));
    while (run)
    {
        ULONG id = DoMethod(g_app, MUIM_Application_NewInput, &sigs);
        if (id == MUIV_Application_ReturnID_Quit) break;
        if (id == 500) run_actions();
        if (run && sigs)
        {
            sigs = Wait(sigs | tsig | SIGBREAKF_CTRL_C);
            if (sigs & SIGBREAKF_CTRL_C) break;
            if (tsig && (sigs & tsig)) { int got = 0; while (GetMsg(tport)) got = 1; if (got) { tpend = 0; wb_collect(); redraw_now(); if (app->act != A_NONE) run_actions(); } }
        }
    }
    set(win, MUIA_Window_Open, FALSE); timer_stop();
    MUI_DisposeObject(g_app); MUI_DeleteCustomClass(CanvasCl);
    if (treq) { CloseDevice((struct IORequest *)treq); DeleteIORequest((struct IORequest *)treq); } if (tport) DeleteMsgPort(tport);
    if (KeymapBase) CloseLibrary(KeymapBase);
    app_free(app); return 0;
}
