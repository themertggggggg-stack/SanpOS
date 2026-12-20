/* SanpOS Media Player - photo viewer, video/music player and folder gallery for SanpOS (AROS x86_64).
   SDL2 + SDL_image + SDL_ttf for UI and pictures, FFmpeg (engine.c) for video and audio.  Original code. */
#include <SDL.h>
#include <SDL_image.h>
#include <SDL_ttf.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <time.h>
#include <ctype.h>
#include <strings.h>
#include <dirent.h>
#include <sys/stat.h>
#include "engine.h"
#include <SDL_syswm.h>
#include "selficon.h"
#include "player_icon.h"
#ifdef __AROS__
#include <proto/exec.h>
#include <proto/dos.h>
#include <proto/intuition.h>
#include <intuition/intuition.h>
#include <intuition/intuitionbase.h>
#include <dos/dosextens.h>
#include <dos/var.h>
#endif

#ifndef DATADIR
#define DATADIR "PROGDIR:SanpOSMediaPlayer_Data/"
#endif
#define APPNAME "SanpOS Media Player"

/* ------------------------------------------------------------------------------------------------ palette */
static Uint32 th_bg, th_surf, th_surf2, th_line, th_text, th_text2, th_text3, th_head, th_tile, th_tiledir, th_icon, th_hov, th_dis, th_sel, th_pill;
static int use_dark = 0;                                   /* gallery theme: light by default */
#define C_BG      th_bg
#define C_SURF    th_surf
#define C_SURF2   th_surf2
#define C_LINE    th_line
#define C_TEXT    th_text
#define C_TEXT2   th_text2
#define C_TEXT3   th_text3
#define C_ACCENT  0x4DA6FF
#define CR(c) (Uint8)((c) >> 16), (Uint8)((c) >> 8), (Uint8)(c)

static void ApplyPal(int dark)
{
    if (dark) { th_bg = 0x1C1C1E; th_surf = 0x2B2B2E; th_surf2 = 0x38383C; th_line = 0x48484C; th_text = 0xFFFFFF; th_text2 = 0xCFCFD2; th_text3 = 0x8E8E93;
                th_head = 0x232326; th_tile = 0x26262A; th_tiledir = 0x303034; th_icon = 0xFFFFFF; th_hov = 0xFFFFFF; th_dis = 0x6A6A6E; th_sel = 0x8E8E93; th_pill = 0x2B2B2E; }
    else      { th_bg = 0xF5F5F7; th_surf = 0xFFFFFF; th_surf2 = 0xE4E4E9; th_line = 0xD8D8DD; th_text = 0x1C1C1E; th_text2 = 0x48484C; th_text3 = 0x7C7C82;
                th_head = 0xFFFFFF; th_tile = 0xE6E6EA; th_tiledir = 0xECECF0; th_icon = 0x3A3A3C; th_hov = 0x000000; th_dis = 0xB8B8BD; th_sel = 0xA0A0A6; th_pill = 0xEDEDF0; }
}
extern FILE *fopen(const char *, const char *);
static void LoadTheme(void) { FILE *f = fopen(DATADIR "theme.cfg", "r"); if (f) { int c = fgetc(f); fclose(f); use_dark = (c == '1'); } }
static SDL_Window *win;
/* busy (loading) pointer on the native Intuition window */
static int busyOn = 0;
#ifdef __AROS__
static struct Window *iwin = NULL;
static struct Window *FindIWin(void)
{
    struct Window *w = NULL;
    SDL_SysWMinfo wi; SDL_VERSION(&wi.version);
    if (win && SDL_GetWindowWMInfo(win, &wi) && wi.subsystem == SDL_SYSWM_AROS) w = *(struct Window **)&wi.info;   /* intui.window is the first member */
    if (!w && win) {                                           /* fallback: search the screens' window lists by title */
        const char *t = SDL_GetWindowTitle(win); ULONG il = LockIBase(0); struct Screen *sc;
        for (sc = IntuitionBase->FirstScreen; sc && !w; sc = sc->NextScreen) {
            struct Window *x; for (x = sc->FirstWindow; x; x = x->NextWindow) if (x->Title && t && !strcmp((const char *)x->Title, t)) { w = x; break; }
        }
        UnlockIBase(il);
    }
    return w;
}
#endif
static void SetBusy(int on)
{
#ifdef __AROS__
    if (!iwin) iwin = FindIWin();
    if (iwin) SetWindowPointer(iwin, WA_BusyPointer, on ? TRUE : FALSE, WA_PointerDelay, FALSE, TAG_DONE);
#endif
    busyOn = on;
}
/* follow the system dark/light mode: global variable SanpOS/mode ("dark"/"light"), written by SanpOS Settings */
static int lastSys = -1; static Uint32 sysPollT = 0;
static int SysMode(void)
{
#ifdef __AROS__
    char b[16];
    if (GetVar((STRPTR)"SanpOS/mode", (STRPTR)b, sizeof b, GVF_GLOBAL_ONLY) < 0) return -1;
    return strncmp(b, "dark", 4) == 0 ? 1 : 0;
#else
    return -1;
#endif
}
static void SaveTheme(void) { FILE *f = fopen(DATADIR "theme.cfg", "w"); if (f) { fputc(use_dark ? '1' : '0', f); fclose(f); } }
static int IsDirPath(const char *p) { DIR *d = opendir(p); if (d) { closedir(d); return 1; } return 0; }
static int WorkspacePath(char *out, int n)                  /* SanpOS/Workspace env var, else common folders */
{
    static const char *cand[] = { "SYS:Workspace", "Work:Workspace", "SYS:Work", "Work:", NULL }; int i, len = -1;
    out[0] = 0;
#ifdef __AROS__
    len = (int)GetVar((STRPTR)"SanpOS/Workspace", (STRPTR)out, n - 1, GVF_GLOBAL_ONLY);
#endif
    if (len <= 0) { FILE *f = fopen("ENV:SanpOS/Workspace", "r"); len = 0; if (f) { len = (int)fread(out, 1, (size_t)n - 1, f); fclose(f); } }
    if (len < 0) len = 0; out[len] = 0;
    while (len > 0 && (unsigned char)out[len - 1] <= ' ') out[--len] = 0;
    if (len > 0 && IsDirPath(out)) return 1;
    for (i = 0; cand[i]; i++) if (IsDirPath(cand[i])) { snprintf(out, (size_t)n, "%s", cand[i]); return 1; }
    return 0;
}

static SDL_Renderer *rend;
static int W = 1100, H = 680, fullscreen = 0, running = 1, dirty = 1;
static Uint32 now_t, last_move;
static int mx, my, mdown, mdown_x, mdown_y, dragged;

/* ------------------------------------------------------------------------------------------------ text */
enum { F_S, F_M, F_L, F_XL, F_B, NF };
static TTF_Font *fonts[NF];
typedef struct { char s[200]; int f; SDL_Texture *t; int w, h; } TC;
#define NTC 360
static TC tcache[NTC]; static int tcn;

static TC *GetText(int f, const char *s)
{
    int i; SDL_Surface *su; SDL_Color white = { 255, 255, 255, 255 }; TC *c;
    if (!fonts[f] || !s[0]) return NULL;
    for (i = 0; i < tcn; i++) if (tcache[i].f == f && !strcmp(tcache[i].s, s)) return &tcache[i];
    if (tcn >= NTC) { for (i = 0; i < NTC; i++) if (tcache[i].t) SDL_DestroyTexture(tcache[i].t); tcn = 0; memset(tcache, 0, sizeof tcache); }
    su = TTF_RenderUTF8_Blended(fonts[f], s, white);
    if (!su) return NULL;
    c = &tcache[tcn++]; strncpy(c->s, s, sizeof c->s - 1); c->f = f; c->w = su->w; c->h = su->h;
    c->t = SDL_CreateTextureFromSurface(rend, su); SDL_FreeSurface(su);
    if (c->t) SDL_SetTextureBlendMode(c->t, SDL_BLENDMODE_BLEND);
    return c;
}
static int TextW(int f, const char *s) { int w = 0, h; if (fonts[f] && s[0]) TTF_SizeUTF8(fonts[f], s, &w, &h); return w; }
static void Ellip(int f, const char *s, int maxw, char *out, int outsz)
{
    int n; strncpy(out, s, (size_t)outsz - 1); out[outsz - 1] = 0;
    if (maxw <= 0 || TextW(f, out) <= maxw) return;
    n = (int)strlen(out);
    while (n > 1) {
        n--; while (n > 1 && (out[n] & 0xC0) == 0x80) n--;      /* stay on a UTF-8 boundary */
        out[n] = 0; strcat(out, "...");
        if (TextW(f, out) <= maxw) return;
        out[n] = 0;
    }
}
/* align: 0 left, 1 centre, 2 right.  returns drawn width */
static int Text(int f, const char *s, int x, int y, Uint32 col, int alpha, int align, int maxw)
{
    char buf[200]; TC *c; SDL_Rect d;
    Ellip(f, s, maxw, buf, sizeof buf);
    c = GetText(f, buf); if (!c) return 0;
    d.w = c->w; d.h = c->h; d.y = y; d.x = align == 1 ? x - c->w / 2 : (align == 2 ? x - c->w : x);
    SDL_SetTextureColorMod(c->t, CR(col)); SDL_SetTextureAlphaMod(c->t, (Uint8)alpha);
    SDL_RenderCopy(rend, c->t, NULL, &d);
    return c->w;
}
static int TextH(int f) { return fonts[f] ? TTF_FontHeight(fonts[f]) : 16; }

/* ------------------------------------------------------------------------------------------------ shapes */
typedef struct { int w, h, r; SDL_Texture *t; } RRT;
#define NRR 160
static RRT rrc[NRR]; static int rrn;
static SDL_Texture *GetRR(int w, int h, int r)
{
    int i, x, y; SDL_Surface *su; SDL_Texture *t;
    if (w < 1) w = 1; if (h < 1) h = 1;
    if (r > w / 2) r = w / 2; if (r > h / 2) r = h / 2; if (r < 0) r = 0;
    for (i = 0; i < rrn; i++) if (rrc[i].w == w && rrc[i].h == h && rrc[i].r == r) return rrc[i].t;
    if (rrn >= NRR) { for (i = 0; i < NRR; i++) if (rrc[i].t) SDL_DestroyTexture(rrc[i].t); rrn = 0; }
    su = SDL_CreateRGBSurfaceWithFormat(0, w, h, 32, SDL_PIXELFORMAT_ARGB8888);
    if (!su) return NULL;
    for (y = 0; y < h; y++) {
        Uint32 *row = (Uint32 *)((Uint8 *)su->pixels + y * su->pitch);
        for (x = 0; x < w; x++) {
            float cx = x + 0.5f, cy = y + 0.5f, dx = 0, dy = 0, a = 1.0f;
            if (cx < r) dx = r - cx; else if (cx > w - r) dx = cx - (w - r);
            if (cy < r) dy = r - cy; else if (cy > h - r) dy = cy - (h - r);
            if (dx > 0 && dy > 0) { float d = sqrtf(dx * dx + dy * dy) - r; a = d <= -1 ? 1.0f : (d >= 0 ? 0.0f : -d); }
            row[x] = ((Uint32)(a * 255.0f) << 24) | 0xFFFFFF;
        }
    }
    t = SDL_CreateTextureFromSurface(rend, su); SDL_FreeSurface(su);
    if (t) SDL_SetTextureBlendMode(t, SDL_BLENDMODE_BLEND);
    rrc[rrn].w = w; rrc[rrn].h = h; rrc[rrn].r = r; rrc[rrn].t = t; rrn++;
    return t;
}
static void FillRR(int x, int y, int w, int h, int r, Uint32 col, int alpha)
{
    SDL_Texture *t = GetRR(w, h, r); SDL_Rect d = { x, y, w, h };
    if (!t) return;
    SDL_SetTextureColorMod(t, CR(col)); SDL_SetTextureAlphaMod(t, (Uint8)alpha); SDL_RenderCopy(rend, t, NULL, &d);
}
static void FillR(int x, int y, int w, int h, Uint32 col, int alpha)
{
    SDL_Rect d = { x, y, w, h };
    SDL_SetRenderDrawBlendMode(rend, SDL_BLENDMODE_BLEND); SDL_SetRenderDrawColor(rend, CR(col), (Uint8)alpha); SDL_RenderFillRect(rend, &d);
}
static SDL_Texture *gradT;
static void Gradient(int x, int y, int w, int h, int fromBottom, int maxalpha)     /* black fading to clear */
{
    SDL_Rect d = { x, y, w, h };
    if (!gradT) {
        SDL_Surface *su = SDL_CreateRGBSurfaceWithFormat(0, 1, 128, 32, SDL_PIXELFORMAT_ARGB8888); int i;
        for (i = 0; i < 128; i++) { float t = 1.0f - i / 127.0f; ((Uint32 *)((Uint8 *)su->pixels + i * su->pitch))[0] = ((Uint32)(t * t * 255) << 24); }
        gradT = SDL_CreateTextureFromSurface(rend, su); SDL_FreeSurface(su); SDL_SetTextureBlendMode(gradT, SDL_BLENDMODE_BLEND);
    }
    SDL_SetTextureAlphaMod(gradT, (Uint8)maxalpha);
    SDL_RenderCopyEx(rend, gradT, NULL, &d, 0, NULL, fromBottom ? SDL_FLIP_VERTICAL : SDL_FLIP_NONE);
}

/* ------------------------------------------------------------------------------------------------ icons */
enum { I_PLAY, I_PAUSE, I_PREV, I_NEXT, I_BACK10, I_FWD10, I_VOL, I_MUTE, I_FULL, I_FULLEXIT, I_ROTR, I_ROTL, I_ZOOMIN, I_ZOOMOUT, I_FIT,
       I_INFO, I_FOLDER, I_GRID, I_UP, I_LEFT, I_RIGHT, I_CLOSE, I_LOOP, I_SLIDE, I_FLIP, I_BADGE, I_MUSIC, I_IMAGE, NI };
static const char *iconNames[NI] = { "play", "pause", "prev", "next", "back10", "fwd10", "vol", "mute", "full", "fullexit", "rotr", "rotl", "zoomin", "zoomout",
    "fit", "info", "folder", "grid", "up", "left", "right", "close", "loop", "slide", "flip", "badge", "music", "image" };
static SDL_Texture *icons[NI];
static void Icon(int id, int cx, int cy, int size, Uint32 col, int alpha)
{
    SDL_Rect d; d.w = d.h = size; d.x = cx - size / 2; d.y = cy - size / 2;
    if (!icons[id]) return;
    SDL_SetTextureColorMod(icons[id], CR(col)); SDL_SetTextureAlphaMod(icons[id], (Uint8)alpha); SDL_RenderCopy(rend, icons[id], NULL, &d);
}

/* ------------------------------------------------------------------------------------------------ files */
enum { K_DIR, K_IMG, K_VID, K_AUD };
typedef struct { char name[160], path[512]; int kind; long size; time_t mtime; SDL_Texture *thumb; int tw, th, tstate; } Ent;
static Ent *ents; static int nents, capents;
static char curdir[512] = ""; static int inplaces;
static int *nav, nnav;                 /* indices of media entries, in order */

static int ExtIn(const char *ext, const char *list)
{
    char t[16], *p; size_t n = strlen(ext);
    if (!n || n > 6) return 0;
    snprintf(t, sizeof t, ",%s,", ext);
    for (p = t; *p; p++) *p = (char)tolower((unsigned char)*p);
    { char l[400]; snprintf(l, sizeof l, ",%s,", list); return strstr(l, t) != NULL; }
}
static int KindOf(const char *name)
{
    const char *e = strrchr(name, '.');
    if (!e) return -1; e++;
    if (ExtIn(e, "png,jpg,jpeg,jpe,gif,bmp,webp,tga,tif,tiff,pcx,ppm,pgm,pbm,pnm,ico,xpm,lbm,iff")) return K_IMG;
    if (ExtIn(e, "mp4,mkv,avi,mov,webm,wmv,flv,mpg,mpeg,m4v,ogv,ts,3gp,vob,m2ts,mts,asf,divx")) return K_VID;
    if (ExtIn(e, "mp3,flac,ogg,oga,opus,wav,m4a,aac,wma,mka,aif,aiff,mod,ape")) return K_AUD;
    return -1;
}
static void JoinPath(char *out, size_t n, const char *dir, const char *name)
{
    size_t l = strlen(dir);
    if (!l || dir[l - 1] == ':' || dir[l - 1] == '/') snprintf(out, n, "%s%s", dir, name);
    else snprintf(out, n, "%s/%s", dir, name);
}
static void ParentOf(char *path)         /* in place; sets "" for the places page */
{
    size_t l = strlen(path), i;
    if (l && (path[l - 1] == '/')) path[--l] = 0;
    if (l && path[l - 1] == ':') { path[0] = 0; return; }
    for (i = l; i > 0; i--) { if (path[i - 1] == '/') { path[i - 1] = 0; return; } if (path[i - 1] == ':') { path[i] = 0; return; } }
    path[0] = 0;
}
static void FreeEnts(void)
{
    int i; for (i = 0; i < nents; i++) if (ents[i].thumb) SDL_DestroyTexture(ents[i].thumb);
    nents = 0; free(nav); nav = NULL; nnav = 0;
}
static Ent *AddEnt(const char *name, const char *path, int kind, long size, time_t mt)
{
    Ent *e;
    if (nents >= capents) { capents = capents ? capents * 2 : 256; ents = (Ent *)realloc(ents, sizeof(Ent) * (size_t)capents); }
    e = &ents[nents++]; memset(e, 0, sizeof *e);
    strncpy(e->name, name, sizeof e->name - 1); strncpy(e->path, path, sizeof e->path - 1); e->kind = kind; e->size = size; e->mtime = mt;
    return e;
}
static int EntCmp(const void *a, const void *b)
{
    const Ent *x = (const Ent *)a, *y = (const Ent *)b;
    if ((x->kind == K_DIR) != (y->kind == K_DIR)) return x->kind == K_DIR ? -1 : 1;
    return strcasecmp(x->name, y->name);
}
static int thumb_gen;
static void BuildNav(void)
{
    int i; free(nav); nav = (int *)malloc(sizeof(int) * (size_t)(nents + 1)); nnav = 0;
    for (i = 0; i < nents; i++) if (ents[i].kind != K_DIR) nav[nnav++] = i;
}
static void LoadDirImpl(const char *dir)
{
    DIR *d; struct dirent *de; char p[512];
    FreeEnts(); thumb_gen++;
    strncpy(curdir, dir, sizeof curdir - 1); curdir[sizeof curdir - 1] = 0;
    inplaces = (curdir[0] == 0);
    if (inplaces) {
        static const char *pl[] = { "SYS:", "RAM:", "Work:", "DH0:", "DH1:", "DH2:", "CD0:", "CD1:", "USB0:", "USB1:", NULL }; int i;
        { char wp[512]; if (WorkspacePath(wp, sizeof wp)) AddEnt("My Workspace", wp, K_DIR, 0, 0); }
        for (i = 0; pl[i]; i++) { d = opendir(pl[i]); if (d) { closedir(d); AddEnt(pl[i], pl[i], K_DIR, 0, 0); } }
        return;
    }
    d = opendir(curdir);
    if (!d) return;
    while ((de = readdir(d))) {
        struct stat st; int k;
        if (de->d_name[0] == '.' || (strlen(de->d_name) > 5 && !strcasecmp(de->d_name + strlen(de->d_name) - 5, ".info"))) continue;
        JoinPath(p, sizeof p, curdir, de->d_name);
        if (stat(p, &st) != 0) continue;
        if (S_ISDIR(st.st_mode)) AddEnt(de->d_name, p, K_DIR, 0, st.st_mtime);
        else if ((k = KindOf(de->d_name)) >= 0) AddEnt(de->d_name, p, k, (long)st.st_size, st.st_mtime);
    }
    closedir(d);
    qsort(ents, (size_t)nents, sizeof(Ent), EntCmp);
    BuildNav();
}
static void LoadDir(const char *dir) { SetBusy(1); LoadDirImpl(dir); SetBusy(0); }

/* ------------------------------------------------------------------------------------------------ loader thread */
typedef struct { int kind; char path[512]; int gen; } Job;
typedef struct { int kind; char path[512]; int gen; SDL_Surface *surf; IMG_Animation *anim; int orient; } Res;
#define NJ 96
static Job jobs[NJ]; static int njobs;
static Res res[NJ]; static int nres;
static SDL_mutex *jmu; static SDL_cond *jcv; static SDL_Thread *jth; static volatile int jquit;

static int ReadExifOrient(const char *path)
{
    FILE *f = fopen(path, "rb"); static unsigned char b[65536]; /* static: loader thread stack is small; only that thread calls this */ size_t n, i; int le, o = 1;
    if (!f) return 1; n = fread(b, 1, sizeof b, f); fclose(f);
    if (n < 12 || b[0] != 0xFF || b[1] != 0xD8) return 1;
    i = 2;
    while (i + 4 < n) {
        size_t len;
        if (b[i] != 0xFF) break;
        len = ((size_t)b[i + 2] << 8) | b[i + 3];
        if (b[i + 1] == 0xE1 && i + 10 < n && !memcmp(b + i + 4, "Exif", 4)) {
            const unsigned char *t = b + i + 10; size_t tn = n - (i + 10), ifd, cnt, k;
            #define R16(p) (le ? (unsigned)(t[p] | (t[(p) + 1] << 8)) : (unsigned)((t[p] << 8) | t[(p) + 1]))
            #define R32(p) (le ? ((unsigned)t[p] | ((unsigned)t[(p)+1] << 8) | ((unsigned)t[(p)+2] << 16) | ((unsigned)t[(p)+3] << 24)) : (((unsigned)t[p] << 24) | ((unsigned)t[(p)+1] << 16) | ((unsigned)t[(p)+2] << 8) | (unsigned)t[(p)+3]))
            if (tn < 16) return 1;
            le = (t[0] == 'I'); ifd = R32(4);
            if (ifd + 2 > tn) return 1;
            cnt = R16(ifd);
            for (k = 0; k < cnt && ifd + 2 + k * 12 + 12 <= tn; k++) {
                size_t e = ifd + 2 + k * 12;
                if (R16(e) == 0x0112) { o = (int)R16(e + 8); break; }
            }
            return (o >= 1 && o <= 8) ? o : 1;
        }
        i += 2 + len;
    }
    return 1;
}
static SDL_Surface *LimitSize(SDL_Surface *s, int maxd)
{
    if (!s) return NULL;
    if (s->format->format != SDL_PIXELFORMAT_ARGB8888) { SDL_Surface *c = SDL_ConvertSurfaceFormat(s, SDL_PIXELFORMAT_ARGB8888, 0); SDL_FreeSurface(s); s = c; if (!s) return NULL; }
    if (s->w > maxd || s->h > maxd) {
        double k = fmin((double)maxd / s->w, (double)maxd / s->h); int nw = (int)(s->w * k), nh = (int)(s->h * k);
        SDL_Surface *d = SDL_CreateRGBSurfaceWithFormat(0, nw > 0 ? nw : 1, nh > 0 ? nh : 1, 32, SDL_PIXELFORMAT_ARGB8888);
        if (d) { SDL_SoftStretchLinear(s, NULL, d, NULL); SDL_FreeSurface(s); s = d; }
    }
    return s;
}
static int Worker(void *arg)
{
    (void)arg;
    while (!jquit) {
        Job j; Res r;
        SDL_LockMutex(jmu);
        while (!njobs && !jquit) SDL_CondWaitTimeout(jcv, jmu, 100);
        if (jquit) { SDL_UnlockMutex(jmu); break; }
        j = jobs[0]; memmove(jobs, jobs + 1, sizeof(Job) * (size_t)(--njobs));
        SDL_UnlockMutex(jmu);
        memset(&r, 0, sizeof r); r.kind = j.kind; r.gen = j.gen; strcpy(r.path, j.path); r.orient = 1;
        if (j.kind == 0) {                                          /* thumbnail */
            int k = KindOf(j.path);
            if (k == K_VID) r.surf = V_Thumb(j.path, 256);
            else if (k == K_IMG) r.surf = LimitSize(IMG_Load(j.path), 256);
        } else {                                                    /* full picture */
            const char *e = strrchr(j.path, '.');
            if (e && !strcasecmp(e, ".gif")) { r.anim = IMG_LoadAnimation(j.path); if (r.anim && r.anim->count < 2) { IMG_FreeAnimation(r.anim); r.anim = NULL; } }
            if (!r.anim) { r.surf = LimitSize(IMG_Load(j.path), 4096); if (e && (!strcasecmp(e, ".jpg") || !strcasecmp(e, ".jpeg"))) r.orient = ReadExifOrient(j.path); }
        }
        SDL_LockMutex(jmu);
        if (nres < NJ) res[nres++] = r; else { if (r.surf) SDL_FreeSurface(r.surf); if (r.anim) IMG_FreeAnimation(r.anim); }
        SDL_UnlockMutex(jmu);
    }
    return 0;
}
static void AddJob(int kind, const char *path, int gen, int front)
{
    int i;
    SDL_LockMutex(jmu);
    for (i = 0; i < njobs; i++) if (jobs[i].kind == kind && !strcmp(jobs[i].path, path)) { SDL_UnlockMutex(jmu); return; }
    if (njobs < NJ) {
        if (front) { memmove(jobs + 1, jobs, sizeof(Job) * (size_t)njobs); i = 0; } else i = njobs;
        jobs[i].kind = kind; jobs[i].gen = gen; strncpy(jobs[i].path, path, 511); jobs[i].path[511] = 0; njobs++;
        SDL_CondSignal(jcv);
    }
    SDL_UnlockMutex(jmu);
}
static void DropThumbJobs(void)
{
    int i, o = 0; SDL_LockMutex(jmu);
    for (i = 0; i < njobs; i++) if (jobs[i].kind != 0) jobs[o++] = jobs[i];
    njobs = o; SDL_UnlockMutex(jmu);
}

/* ------------------------------------------------------------------------------------------------ app state */
enum { M_GALLERY, M_PHOTO, M_VIDEO };
enum { A_NONE, A_BACK, A_UP, A_PLACES, A_PREV, A_NEXT, A_PLAY, A_B10, A_F10, A_MUTE, A_FULL, A_INFO, A_ROTL, A_ROTR, A_ZIN, A_ZOUT, A_FIT,
       A_FLIP, A_SLIDE, A_LOOP, A_STRIP, A_SEEK, A_VOLS, A_WORK, A_THEME, A_ENT = 2000, A_FILM = 200000 };
typedef struct { SDL_Rect r; int id; } Hit;
static Hit hits[160]; static int nhits;
static int mode = M_GALLERY, curnav = -1;

typedef struct { char path[512]; SDL_Texture *tex; int w, h, orient; Uint32 used; } ICache;
static ICache icache[5];
static SDL_Texture *ptex; static int pw, ph, p_rot, p_flip, p_fitmode = 1, p_fade = 255, p_loading;
static double sc_cur = 1, sc_tgt = 1, px_cur, py_cur, px_tgt, py_tgt;
static SDL_Texture **anim_t; static int *anim_d, anim_n, anim_i; static Uint32 anim_next;
static int slideshow; static Uint32 slide_next;
static char cur_path[512];

static Video *vid; static float vol = 0.8f; static int muted, vloop, seek_drag, vol_drag; static double seek_pos; static char verr[160];
static int show_info, show_strip = 1; static char toast[96]; static Uint32 toast_until;
static int gscroll, gsel = -1, gmax, gcols = 1, gtile = 180;

static void Toast(const char *s) { snprintf(toast, sizeof toast, "%s", s); toast_until = SDL_GetTicks() + 1600; dirty = 1; }
static void FmtTime(double t, char *b, int n)
{
    int s = (int)(t + 0.5), h = s / 3600, m = (s / 60) % 60; s %= 60;
    if (h) snprintf(b, (size_t)n, "%d:%02d:%02d", h, m, s); else snprintf(b, (size_t)n, "%d:%02d", m, s);
}
static void FmtSize(long sz, char *b, int n)
{
    if (sz >= 1024L * 1024 * 1024) snprintf(b, (size_t)n, "%.1f GB", sz / 1073741824.0);
    else if (sz >= 1024 * 1024) snprintf(b, (size_t)n, "%.1f MB", sz / 1048576.0);
    else snprintf(b, (size_t)n, "%ld KB", (sz + 1023) / 1024);
}
static int Over(int x, int y, int w, int h) { return mx >= x && mx < x + w && my >= y && my < y + h; }
static int UiVisible(void)
{
    if (mode == M_GALLERY) return 1;
    if (seek_drag || vol_drag) return 1;
    if (mode == M_VIDEO && vid && (V_Paused(vid) || !V_HasVideo(vid))) return 1;
    return (int)(now_t - last_move) < 3000;
}
static void AddHit(int id, int x, int y, int w, int h) { if (nhits < 160) { hits[nhits].r.x = x; hits[nhits].r.y = y; hits[nhits].r.w = w; hits[nhits].r.h = h; hits[nhits++].id = id; } }
static int IBtn(int id, int icon, int cx, int cy, int size, Uint32 col)          /* round hover button; returns hover */
{
    int hov = Over(cx - size / 2, cy - size / 2, size, size);
    if (hov) FillRR(cx - size / 2, cy - size / 2, size, size, size / 2, th_hov, mdown ? 70 : 40);
    Icon(icon, cx, cy, size * 5 / 9, col, 255);
    AddHit(id, cx - size / 2, cy - size / 2, size, size);
    return hov;
}

/* ------------------------------------------------------------------------------------------------ pictures */
static void ExifToView(int o, int *rot, int *flip)
{
    static const int R[9] = { 0, 0, 0, 2, 2, 3, 1, 1, 3 }, F[9] = { 0, 0, 1, 0, 1, 1, 0, 1, 0 };
    if (o < 1 || o > 8) o = 1; *rot = R[o]; *flip = F[o];
}
static void RotDims(int *rw, int *rh) { if (p_rot & 1) { *rw = ph; *rh = pw; } else { *rw = pw; *rh = ph; } }
static double FitScale(void)
{
    int rw, rh; double s;
    RotDims(&rw, &rh); if (rw < 1 || rh < 1) return 1;
    s = fmin((double)W / rw, (double)H / rh);
    return s > 1.0 ? 1.0 : s;
}
static void ClampPan(void)
{
    int rw, rh; double mxp, myp; RotDims(&rw, &rh);
    mxp = rw * sc_tgt > W ? (rw * sc_tgt - W) / 2 : 0; myp = rh * sc_tgt > H ? (rh * sc_tgt - H) / 2 : 0;
    if (px_tgt > mxp) px_tgt = mxp; if (px_tgt < -mxp) px_tgt = -mxp;
    if (py_tgt > myp) py_tgt = myp; if (py_tgt < -myp) py_tgt = -myp;
}
static void ZoomTo(double ns, int cx, int cy)
{
    double fs = FitScale(), ox, oy;
    if (ns < fs * 0.5) ns = fs * 0.5; if (ns > 32) ns = 32;
    ox = (cx - W / 2.0 - px_tgt) / sc_tgt; oy = (cy - H / 2.0 - py_tgt) / sc_tgt;
    sc_tgt = ns; px_tgt = cx - W / 2.0 - ox * ns; py_tgt = cy - H / 2.0 - oy * ns;
    p_fitmode = fabs(ns - fs) < 0.001;
    if (p_fitmode) { px_tgt = py_tgt = 0; sc_tgt = fs; }
    ClampPan(); dirty = 1;
}
static void FitView(int snap)
{
    sc_tgt = FitScale(); px_tgt = py_tgt = 0; p_fitmode = 1;
    if (snap) { sc_cur = sc_tgt; px_cur = py_cur = 0; }
    dirty = 1;
}
static void FreeAnim(void)
{
    int i; for (i = 0; i < anim_n; i++) if (anim_t[i]) SDL_DestroyTexture(anim_t[i]);
    free(anim_t); free(anim_d); anim_t = NULL; anim_d = NULL; anim_n = 0;
}
static void InstallImage(ICache *c)
{
    FreeAnim();
    ptex = c->tex; pw = c->w; ph = c->h; c->used = SDL_GetTicks(); ExifToView(c->orient, &p_rot, &p_flip);
    p_loading = 0; p_fade = 0; FitView(1);
}
static ICache *CacheFind(const char *path) { int i; for (i = 0; i < 5; i++) if (icache[i].tex && !strcmp(icache[i].path, path)) return &icache[i]; return NULL; }
static ICache *CacheSlot(void)
{
    int i, best = 0;
    for (i = 0; i < 5; i++) { if (!icache[i].tex) return &icache[i]; if (icache[i].used < icache[best].used) best = i; }
    if (icache[best].tex == ptex) best = (best + 1) % 5;
    SDL_DestroyTexture(icache[best].tex); icache[best].tex = NULL; return &icache[best];
}

static void Prefetch(int ni)
{
    int k; for (k = -1; k <= 1; k += 2) {
        int j = ni + k; if (j < 0 || j >= nnav) continue;
        if (ents[nav[j]].kind == K_IMG && !CacheFind(ents[nav[j]].path)) AddJob(1, ents[nav[j]].path, 0, 0);
    }
}
static void StopVideo(void) { if (vid) { V_Close(vid); vid = NULL; } verr[0] = 0; }
static void OpenNav(int ni)
{
    Ent *e; char t[200];
    if (ni < 0 || ni >= nnav) return;
    e = &ents[nav[ni]]; curnav = ni; gsel = nav[ni]; show_info = show_info && 1;
    snprintf(cur_path, sizeof cur_path, "%s", e->path);
    snprintf(t, sizeof t, "%s - " APPNAME, e->name); SDL_SetWindowTitle(win, t);
    StopVideo();
    if (e->kind == K_IMG) {
        ICache *c = CacheFind(e->path);
        mode = M_PHOTO; ptex = NULL; FreeAnim();
        if (c) InstallImage(c); else { p_loading = 1; AddJob(1, e->path, 0, 1); }
        Prefetch(ni);
    } else {
        mode = M_VIDEO; slideshow = 0;
        SetBusy(1); vid = V_Open(e->path, rend, verr, sizeof verr); SetBusy(0);
        if (vid) { V_SetVolume(vid, muted ? 0 : vol); V_SetPaused(vid, 0); }
    }
    dirty = 1;
}
static void OpenEntry(int ei)
{
    int i; Ent *e;
    if (ei < 0 || ei >= nents) return;
    e = &ents[ei];
    if (e->kind == K_DIR) { char p[512]; snprintf(p, sizeof p, "%s", e->path); LoadDir(p); gscroll = 0; gsel = -1; DropThumbJobs(); dirty = 1; return; }
    for (i = 0; i < nnav; i++) if (nav[i] == ei) { OpenNav(i); return; }
}
static void StepNav(int dir, int onlyKind)       /* onlyKind: -1 any media, K_IMG for slideshow */
{
    int i = curnav, n;
    for (n = 0; n < nnav; n++) {
        i += dir; if (i < 0) i = nnav - 1; if (i >= nnav) i = 0;
        if (onlyKind < 0 || ents[nav[i]].kind == onlyKind) { OpenNav(i); return; }
    }
}
static void BackToGallery(void)
{
    StopVideo(); mode = M_GALLERY; slideshow = 0; SDL_SetWindowTitle(win, APPNAME); SDL_ShowCursor(SDL_ENABLE); dirty = 1;
    if (gsel >= 0 && gcols > 0) { int row = gsel / gcols; gscroll = row * (gtile + 40); if (gscroll > gmax) gscroll = gmax; }
}
static void SetFullscreen(int on)
{
    fullscreen = on; SDL_SetWindowFullscreen(win, on ? SDL_WINDOW_FULLSCREEN_DESKTOP : 0); dirty = 1;
}
static void TogglePlay(void)
{
    if (!vid) return;
    if (V_Ended(vid)) { V_Seek(vid, 0); V_SetPaused(vid, 0); }
    else V_SetPaused(vid, !V_Paused(vid));
    dirty = 1;
}
static void SeekRel(double d) { if (vid) { double t = (seek_drag ? seek_pos : V_Position(vid)) + d; V_Seek(vid, t); { char b[32], m[48]; FmtTime(t < 0 ? 0 : t, b, sizeof b); snprintf(m, sizeof m, "%s", b); Toast(m); } } }
static void SetVol(float v)
{
    char m[40]; if (v < 0) v = 0; if (v > 1) v = 1; vol = v; muted = 0; if (vid) V_SetVolume(vid, vol);
    snprintf(m, sizeof m, "Volume %d%%", (int)(vol * 100 + .5f)); Toast(m);
}
static void ToggleMute(void) { muted = !muted; if (vid) V_SetVolume(vid, muted ? 0 : vol); Toast(muted ? "Muted" : "Sound on"); }

static void Act(int id)
{
    if (id >= A_FILM) { OpenNav(id - A_FILM); return; }
    if (id >= A_ENT) { OpenEntry(id - A_ENT); return; }
    switch (id) {
    case A_BACK: BackToGallery(); break;
    case A_UP: { char p[512]; snprintf(p, sizeof p, "%s", curdir); ParentOf(p); LoadDir(p); gscroll = 0; gsel = -1; DropThumbJobs(); dirty = 1; } break;
    case A_WORK: { char p[512]; if (WorkspacePath(p, sizeof p)) { LoadDir(p); gscroll = 0; gsel = -1; DropThumbJobs(); dirty = 1; } else Toast("Workspace folder not found"); } break;
    case A_THEME: use_dark = !use_dark; SaveTheme(); dirty = 1; break;
    case A_PLACES: LoadDir(""); gscroll = 0; gsel = -1; DropThumbJobs(); dirty = 1; break;
    case A_PREV: if (mode == M_PHOTO) StepNav(-1, K_IMG); else StepNav(-1, -1); break;
    case A_NEXT: if (mode == M_PHOTO) StepNav(1, K_IMG); else StepNav(1, -1); break;
    case A_PLAY: TogglePlay(); break;
    case A_B10: SeekRel(-10); break;
    case A_F10: SeekRel(10); break;
    case A_MUTE: ToggleMute(); break;
    case A_FULL: SetFullscreen(!fullscreen); break;
    case A_INFO: show_info = !show_info; dirty = 1; break;
    case A_ROTR: p_rot = (p_rot + 1) & 3; FitView(0); break;
    case A_ROTL: p_rot = (p_rot + 3) & 3; FitView(0); break;
    case A_ZIN: ZoomTo(sc_tgt * 1.3, W / 2, H / 2); break;
    case A_ZOUT: ZoomTo(sc_tgt / 1.3, W / 2, H / 2); break;
    case A_FIT: FitView(0); break;
    case A_FLIP: p_flip ^= (p_rot & 1) ? 2 : 1; dirty = 1; break;
    case A_SLIDE: slideshow = !slideshow; slide_next = SDL_GetTicks() + 4000; Toast(slideshow ? "Slideshow on" : "Slideshow off"); break;
    case A_LOOP: vloop = !vloop; Toast(vloop ? "Repeat on" : "Repeat off"); break;
    case A_STRIP: show_strip = !show_strip; dirty = 1; break;
    }
}

/* ------------------------------------------------------------------------------------------------ results from the loader thread */
static void EnsureThumb(Ent *e)
{
    if (e->kind == K_DIR || e->kind == K_AUD || e->tstate) return;
    if (njobs > 40) return;
    e->tstate = 1; AddJob(0, e->path, thumb_gen, 0);
}
static void ProcessResults(void)
{
    for (;;) {
        Res r; int i;
        SDL_LockMutex(jmu);
        if (!nres) { SDL_UnlockMutex(jmu); break; }
        r = res[0]; memmove(res, res + 1, sizeof(Res) * (size_t)(--nres));
        SDL_UnlockMutex(jmu);
        if (r.kind == 0) {
            if (r.gen == thumb_gen) {
                for (i = 0; i < nents; i++) if (!strcmp(ents[i].path, r.path)) {
                    if (r.surf) { ents[i].thumb = SDL_CreateTextureFromSurface(rend, r.surf); ents[i].tw = r.surf->w; ents[i].th = r.surf->h; ents[i].tstate = 2; }
                    else ents[i].tstate = 3;
                    dirty = 1; break;
                }
            }
            if (r.surf) SDL_FreeSurface(r.surf);
        } else {
            int cur = !strcmp(r.path, cur_path) && mode == M_PHOTO;
            if (r.anim && cur) {
                int n = r.anim->count > 240 ? 240 : r.anim->count;
                FreeAnim(); anim_t = (SDL_Texture **)calloc((size_t)n, sizeof(SDL_Texture *)); anim_d = (int *)calloc((size_t)n, sizeof(int));
                for (i = 0; i < n; i++) { anim_t[i] = SDL_CreateTextureFromSurface(rend, r.anim->frames[i]); anim_d[i] = r.anim->delays[i] > 20 ? r.anim->delays[i] : 100; }
                anim_n = n; anim_i = 0; anim_next = SDL_GetTicks() + (Uint32)anim_d[0];
                pw = r.anim->w; ph = r.anim->h; ptex = anim_t[0]; p_rot = 0; p_flip = 0; p_loading = 0; p_fade = 255; FitView(1);
            }
            if (r.anim) IMG_FreeAnimation(r.anim);
            if (r.surf) {
                ICache *c = CacheSlot();
                c->tex = SDL_CreateTextureFromSurface(rend, r.surf); c->w = r.surf->w; c->h = r.surf->h; c->orient = r.orient; c->used = SDL_GetTicks();
                snprintf(c->path, sizeof c->path, "%s", r.path);
                SDL_FreeSurface(r.surf);
                if (cur && c->tex) { InstallImage(c); }
                else if (cur) { p_loading = 0; Toast("Cannot show this picture"); }
            } else if (cur && !r.anim) { p_loading = 0; Toast("Cannot open this picture"); }
            dirty = 1;
        }
    }
}

/* ------------------------------------------------------------------------------------------------ drawing: shared pieces */
static void TopBar(const char *title, const char *sub, int backIcon)
{
    Gradient(0, 0, W, 96, 0, 200);
    IBtn(A_BACK, backIcon, 34, 34, 44, 0xFFFFFF);
    Text(F_B, title, 66, 14, C_TEXT, 255, 0, W - 66 - 150);
    if (sub && sub[0]) Text(F_S, sub, 66, 36, C_TEXT2, 255, 0, W - 66 - 150);
    IBtn(A_INFO, I_INFO, W - 78, 34, 44, show_info ? C_ACCENT : 0xFFFFFF);
    IBtn(A_FULL, fullscreen ? I_FULLEXIT : I_FULL, W - 30, 34, 44, 0xFFFFFF);
}
static void Pill(int x, int y, int w, int h)
{
    FillRR(x - 1, y - 1, w + 2, h + 2, h / 2 + 1, 0xFFFFFF, 40);
    FillRR(x, y, w, h, h / 2, 0x242427, 238);
}
static int info_dummy;
static void DrawInfoPanel(void)
{
    int pwid = 330, x = W - pwid, y = 0, i, ph0 = 70, ph1 = (mode == M_VIDEO ? H - 150 : H); char v[256], b[64]; Ent *e = (curnav >= 0 && curnav < nnav) ? &ents[nav[curnav]] : NULL;
    struct tm *tmv;
    if (!e) return;
    FillR(x, ph0, pwid, ph1 - ph0, 0x202022, 245); FillR(x, ph0, 1, ph1 - ph0, C_LINE, 255);
    y = ph0 + 20;
    #define ROW(lbl, val) do { Text(F_S, lbl, x + 24, y, C_TEXT3, 255, 0, pwid - 48); Text(F_M, val, x + 24, y + 18, C_TEXT, 255, 0, pwid - 48); y += 54; } while (0)
    ROW("File name", e->name);
    ROW("Type", e->kind == K_IMG ? "Picture" : (e->kind == K_VID ? "Video" : "Music"));
    FmtSize(e->size, b, sizeof b); ROW("Size", b);
    if (mode == M_PHOTO && ptex) { snprintf(v, sizeof v, "%d x %d pixels", pw, ph); ROW("Dimensions", v); }
    if (mode == M_VIDEO && vid) {
        char d[64]; if (V_Duration(vid) > 0) { FmtTime(V_Duration(vid), d, sizeof d); ROW("Length", d); }
        V_Describe(vid, v, sizeof v); if (v[0]) ROW("Codecs", v);
    }
    tmv = localtime(&e->mtime);
    if (tmv) { strftime(v, sizeof v, "%d %b %Y  %H:%M", tmv); ROW("Date modified", v); }
    ROW("Folder", curdir[0] ? curdir : "Places");
    (void)i;
}

/* ------------------------------------------------------------------------------------------------ gallery */
static void DrawGallery(void)
{
    ApplyPal(use_dark);
    int i, total, rows, tw, th, x0 = 20, gap = 12, rowh, y0 = 84, vh = H - y0;
    char cnt[48];
    FillR(0, 0, W, H, C_BG, 255);
    /* header */
    FillR(0, 0, W, 72, th_head, 255); FillR(0, 71, W, 1, C_LINE, 255);
    IBtn(A_UP, I_UP, 36, 36, 42, curdir[0] ? th_icon : th_dis);
    IBtn(A_PLACES, I_GRID, 84, 36, 42, th_icon);
    { int bx = 118, bw = 132, px = bx + bw + 10, pwid = W - px - 250, hw = Over(bx, 16, bw, 40);
      FillRR(bx, 16, bw, 40, 20, hw ? th_surf2 : th_pill, 255); Text(F_M, "My Workspace", bx + bw / 2, 26, C_TEXT, 255, 1, bw - 16); AddHit(A_WORK, bx, 16, bw, 40);
      if (pwid > 120) { FillRR(px, 16, pwid, 40, 20, th_pill, 255); Text(F_M, curdir[0] ? curdir : "Places", px + 18, 26, C_TEXT, 255, 0, pwid - 36); } }
    snprintf(cnt, sizeof cnt, "%d items", nents); Text(F_S, cnt, W - 150, 28, C_TEXT3, 255, 2, 120);
    { int sx = W - 70, sy = 24; FillRR(sx, sy, 46, 24, 12, use_dark ? C_ACCENT : 0xBDBDC2, 255); FillRR(sx + (use_dark ? 24 : 2), sy + 2, 20, 20, 10, 0xFFFFFF, 255);
      Text(F_S, "Dark", sx - 10, 28, C_TEXT2, 255, 2, 60); AddHit(A_THEME, sx - 50, 16, 100, 40); }
    gcols = (W - 2 * x0 + gap) / (gtile + gap); if (gcols < 1) gcols = 1;
    tw = (W - 2 * x0 - (gcols - 1) * gap) / gcols; th = tw; rowh = th + 38;
    total = nents; rows = (total + gcols - 1) / gcols;
    gmax = rows * rowh + 24 - vh; if (gmax < 0) gmax = 0; if (gscroll > gmax) gscroll = gmax; if (gscroll < 0) gscroll = 0;
    SDL_Rect clip = { 0, y0 - 6, W, H - y0 + 6 }; SDL_RenderSetClipRect(rend, &clip);
    for (i = 0; i < total; i++) {
        int r = i / gcols, c = i % gcols, x = x0 + c * (tw + gap), y = y0 + r * rowh - gscroll + 8;
        Ent *e = &ents[i]; int hov;
        if (y + rowh < y0 - 8 || y > H) continue;
        hov = Over(x, y, tw, th + 34) && my > y0 - 6;
        if (hov) gsel = i;
        FillRR(x - (i == gsel ? 2 : 0), y - (i == gsel ? 2 : 0), tw + (i == gsel ? 4 : 0), th + (i == gsel ? 4 : 0), 10, i == gsel ? th_sel : th_surf, 255);
        FillRR(x, y, tw, th, 9, e->kind == K_DIR ? th_tiledir : th_tile, 255);
        if (e->kind == K_DIR) {
            Icon(I_FOLDER, x + tw / 2, y + th / 2 - 4, tw * 2 / 3, 0xFFFFFF, 255);
        } else if (e->kind == K_AUD) {
            Icon(I_MUSIC, x + tw / 2, y + th / 2, tw / 3, 0x7FB6FF, 255);
        } else {
            EnsureThumb(e);
            if (e->thumb) {
                SDL_Rect src, dst; double k = fmax((double)(tw - 8) / e->tw, (double)(th - 8) / e->th);
                int sw = (int)((tw - 8) / k), sh = (int)((th - 8) / k);
                src.w = sw > e->tw ? e->tw : sw; src.h = sh > e->th ? e->th : sh; src.x = (e->tw - src.w) / 2; src.y = (e->th - src.h) / 2;
                dst.x = x + 4; dst.y = y + 4; dst.w = tw - 8; dst.h = th - 8;
                SDL_RenderCopy(rend, e->thumb, &src, &dst);
                if (e->kind == K_VID) Icon(I_BADGE, x + tw / 2, y + th / 2, 46, 0xFFFFFF, 235);
            } else Icon(e->kind == K_VID ? I_BADGE : I_IMAGE, x + tw / 2, y + th / 2, 40, th_icon, e->tstate == 3 ? 50 : 110);
        }
        Text(F_S, e->name, x + 2, y + th + 8, i == gsel ? C_TEXT : C_TEXT2, 255, 0, tw - 4);
        AddHit(A_ENT + i, x, y, tw, th + 30);
    }
    SDL_RenderSetClipRect(rend, NULL);
    if (!nents) Text(F_M, inplaces ? "No drives found." : "No pictures, videos or music in this folder.", W / 2, H / 2 - 10, C_TEXT3, 255, 1, W - 40);
    if (gmax > 0) { int bh = vh * vh / (vh + gmax); if (bh < 30) bh = 30; FillRR(W - 8, y0 + (int)((double)(vh - bh) * gscroll / gmax), 4, bh, 2, th_icon, 80); }
}

/* ------------------------------------------------------------------------------------------------ photo view */
static void DrawPhoto(void)
{
    ApplyPal(1);
    SDL_Texture *t = anim_n > 1 ? anim_t[anim_i] : ptex; int vis = UiVisible(); char sub[160], ttl[200], b[32];
    FillR(0, 0, W, H, 0x101012, 255);
    if (t) {
        SDL_Rect d; int fl = (p_flip & 1 ? SDL_FLIP_HORIZONTAL : 0) | (p_flip & 2 ? SDL_FLIP_VERTICAL : 0);
        d.w = (int)(pw * sc_cur + 0.5); d.h = (int)(ph * sc_cur + 0.5); d.x = (int)(W / 2.0 + px_cur - d.w / 2.0); d.y = (int)(H / 2.0 + py_cur - d.h / 2.0);
        SDL_SetTextureBlendMode(t, SDL_BLENDMODE_BLEND); SDL_SetTextureAlphaMod(t, (Uint8)p_fade);
        SDL_RenderCopyEx(rend, t, NULL, &d, p_rot * 90.0, NULL, (SDL_RendererFlip)fl);
    } else if (p_loading) {
        int k; Uint32 tk = SDL_GetTicks();
        for (k = 0; k < 8; k++) { double a = k * 0.785398 + tk / 220.0; FillRR(W / 2 + (int)(cos(a) * 22) - 4, H / 2 + (int)(sin(a) * 22) - 4, 8, 8, 4, C_ACCENT, 70 + k * 23); }
        dirty = 1;
    }
    if (!vis) return;
    snprintf(ttl, sizeof ttl, "%s", curnav >= 0 ? ents[nav[curnav]].name : "");
    { char sz[32]; FmtSize(curnav >= 0 ? ents[nav[curnav]].size : 0, sz, sizeof sz); snprintf(sub, sizeof sub, "%d of %d  -  %d x %d  -  %s", curnav + 1, nnav, pw, ph, sz); }
    if (show_info) DrawInfoPanel();
    TopBar(ttl, sub, I_LEFT);
    if (nnav > 1) {                                                     /* side arrows */
        if (mx < 140 || mx > W - 140 || 1) { IBtn(A_PREV, I_LEFT, 40, H / 2, 52, 0xFFFFFF); IBtn(A_NEXT, I_RIGHT, W - 40, H / 2, 52, 0xFFFFFF); }
    }
    {   int ST = 60, BS = 54, PH = 68, TXT = 76, stripOn = show_strip && H > 480 && nnav > 1, by = H - (stripOn ? 92 : 28) - PH, pwid = 8 * ST + TXT + 24, x = (W - pwid) / 2, cx, i, cy = by + PH / 2;
        Pill(x, by, pwid, PH); cx = x + 12 + ST / 2;
        IBtn(A_ZOUT, I_ZOOMOUT, cx, cy, BS, 0xFFFFFF); cx += ST / 2 + TXT / 2;
        snprintf(b, sizeof b, "%d%%", (int)(sc_cur * 100 + .5)); Text(F_M, b, cx, cy - 10, C_TEXT, 255, 1, TXT); AddHit(A_FIT, cx - TXT / 2, by, TXT, PH); cx += TXT / 2 + ST / 2;
        IBtn(A_ZIN, I_ZOOMIN, cx, cy, BS, 0xFFFFFF); cx += ST;
        IBtn(A_FIT, I_FIT, cx, cy, BS, p_fitmode ? C_ACCENT : 0xFFFFFF); cx += ST;
        IBtn(A_ROTL, I_ROTL, cx, cy, BS, 0xFFFFFF); cx += ST;
        IBtn(A_ROTR, I_ROTR, cx, cy, BS, 0xFFFFFF); cx += ST;
        IBtn(A_FLIP, I_FLIP, cx, cy, BS, 0xFFFFFF); cx += ST;
        IBtn(A_SLIDE, I_SLIDE, cx, cy, BS, slideshow ? C_ACCENT : 0xFFFFFF); cx += ST;
        IBtn(A_STRIP, I_GRID, cx, cy, BS, stripOn ? C_ACCENT : 0xFFFFFF);
        if (stripOn) {
            int ty = H - 84, k, ts = 64; Gradient(0, ty - 14, W, 98, 1, 170);
            for (k = 0; k < nnav; k++) {
                int x0 = W / 2 - ts / 2 + (k - curnav) * (ts + 6); Ent *e;
                if (x0 + ts < 0 || x0 > W) continue;
                e = &ents[nav[k]]; EnsureThumb(e);
                if (k == curnav) FillRR(x0 - 3, ty - 3, ts + 6, ts + 6, 6, C_ACCENT, 255);
                FillRR(x0, ty, ts, ts, 5, 0x2A2A2E, 255);
                if (e->thumb) { SDL_Rect s, dd; double kk = fmax((double)ts / e->tw, (double)ts / e->th); int sw = (int)(ts / kk), sh = (int)(ts / kk);
                    s.w = sw > e->tw ? e->tw : sw; s.h = sh > e->th ? e->th : sh; s.x = (e->tw - s.w) / 2; s.y = (e->th - s.h) / 2; dd.x = x0 + 2; dd.y = ty + 2; dd.w = ts - 4; dd.h = ts - 4; SDL_RenderCopy(rend, e->thumb, &s, &dd); }
                else Icon(e->kind == K_VID ? I_BADGE : I_IMAGE, x0 + ts / 2, ty + ts / 2, 26, 0xFFFFFF, 90);
                if (e->kind == K_VID && e->thumb) Icon(I_BADGE, x0 + ts / 2, ty + ts / 2, 24, 0xFFFFFF, 220);
                AddHit(A_FILM + k, x0, ty, ts, ts);
            }
            (void)i;
        }
    }
}

/* ------------------------------------------------------------------------------------------------ video / music view */
static void DrawVideo(void)
{
    ApplyPal(1);
    int vis = UiVisible(), dw, dh; char ttl[200], sub[200], t1[32], t2[32];
    double pos = 0, dur = 0;
    FillR(0, 0, W, H, 0x000000, 255);
    if (vid) { pos = seek_drag ? seek_pos : V_Position(vid); dur = V_Duration(vid); }
    snprintf(ttl, sizeof ttl, "%s", curnav >= 0 ? ents[nav[curnav]].name : "");
    sub[0] = 0; if (vid) V_Describe(vid, sub, sizeof sub);
    if (vid && V_HasVideo(vid) && V_Texture(vid)) {
        double sc; SDL_Rect d; int odd = V_Rotation(vid) % 180 != 0;
        V_Size(vid, &dw, &dh); if (dw < 1) dw = 1; if (dh < 1) dh = 1;
        sc = fmin((double)W / dw, (double)H / dh);
        d.w = (int)((odd ? dh : dw) * sc); d.h = (int)((odd ? dw : dh) * sc); d.x = (W - d.w) / 2; d.y = (H - d.h) / 2;
        SDL_RenderCopyEx(rend, V_Texture(vid), NULL, &d, V_Rotation(vid), NULL, SDL_FLIP_NONE);
    } else if (vid) {                                                   /* music */
        FillRR(W / 2 - 110, H / 2 - 150, 220, 220, 24, 0x25252A, 255);
        Icon(I_MUSIC, W / 2, H / 2 - 40, 110, C_ACCENT, 255);
        Text(F_XL, ttl, W / 2, H / 2 + 90, C_TEXT, 255, 1, W - 80);
    } else {
        Text(F_L, verr[0] ? verr : "Cannot play this file.", W / 2, H / 2 - 12, C_TEXT2, 255, 1, W - 80);
    }
    if (vid && V_Paused(vid) && !seek_drag) {                           /* centre badge */
        FillRR(W / 2 - 38, H / 2 - 38, 76, 76, 38, 0x000000, 150); Icon(V_Ended(vid) ? I_LOOP : I_PLAY, W / 2 + (V_Ended(vid) ? 0 : 3), H / 2, 38, 0xFFFFFF, 255);
    }
    if (!vis) return;
    if (show_info) DrawInfoPanel();
    TopBar(ttl, sub, I_LEFT);
    Gradient(0, H - 150, W, 150, 1, 215);
    if (!vid) return;
    {   int tx = 24, tw = W - 48, ty = H - 78, hov = Over(tx, ty - 12, tw, 30) || seek_drag, cx = W / 2, by = H - 38, bw;
        double f = dur > 0 ? pos / dur : 0; if (f < 0) f = 0; if (f > 1) f = 1;
        FillRR(tx, ty, tw, hov ? 6 : 4, 3, 0xFFFFFF, 85); FillRR(tx, ty, (int)(tw * f) > 1 ? (int)(tw * f) : 2, hov ? 6 : 4, 3, C_ACCENT, 255);
        if (hov && dur > 0) {
            FillRR(tx + (int)(tw * f) - 8, ty - 5, 16, 16, 8, 0xFFFFFF, 255);
            if (!seek_drag && mx >= tx && mx <= tx + tw) { double tt = dur * (mx - tx) / tw; FmtTime(tt, t1, sizeof t1); { int w1 = TextW(F_S, t1) + 20, px = mx - w1 / 2; if (px < 6) px = 6; if (px + w1 > W - 6) px = W - 6 - w1; FillRR(px, ty - 40, w1, 26, 8, 0x303034, 245); Text(F_S, t1, px + w1 / 2, ty - 36, C_TEXT, 255, 1, w1); } }
        }
        AddHit(A_SEEK, tx, ty - 14, tw, 34);
        FmtTime(pos, t1, sizeof t1); FmtTime(dur, t2, sizeof t2);
        { char tt[80]; snprintf(tt, sizeof tt, dur > 0 ? "%s / %s" : "%s", t1, t2); Text(F_M, tt, tx, H - 52, C_TEXT, 255, 0, 200); }
        IBtn(A_PREV, I_PREV, cx - 130, by, 44, 0xFFFFFF); IBtn(A_B10, I_BACK10, cx - 70, by, 44, 0xFFFFFF);
        { int hovp = Over(cx - 28, by - 28, 56, 56); FillRR(cx - 26, by - 26, 52, 52, 26, hovp ? 0xFFFFFF : 0xF2F2F5, 255);
          Icon(V_Paused(vid) ? I_PLAY : I_PAUSE, cx + (V_Paused(vid) ? 2 : 0), by, 26, 0x111114, 255); AddHit(A_PLAY, cx - 28, by - 28, 56, 56); }
        IBtn(A_F10, I_FWD10, cx + 70, by, 44, 0xFFFFFF); IBtn(A_NEXT, I_NEXT, cx + 130, by, 44, 0xFFFFFF);
        IBtn(A_FULL, fullscreen ? I_FULLEXIT : I_FULL, W - 44, by, 44, 0xFFFFFF);
        IBtn(A_LOOP, I_LOOP, W - 94, by, 44, vloop ? C_ACCENT : 0xFFFFFF);
        bw = 96;
        if (W > 780 && V_HasAudio(vid)) {
            int vx = W - 150 - bw;
            FillRR(vx, by - 2, bw, 4, 2, 0xFFFFFF, 85); FillRR(vx, by - 2, (int)(bw * (muted ? 0 : vol)) + 1, 4, 2, 0xFFFFFF, 255);
            FillRR(vx + (int)(bw * (muted ? 0 : vol)) - 6, by - 6, 12, 12, 6, 0xFFFFFF, 255);
            AddHit(A_VOLS, vx - 8, by - 16, bw + 16, 32);
            IBtn(A_MUTE, (muted || vol <= 0.001f) ? I_MUTE : I_VOL, vx - 34, by, 44, 0xFFFFFF);
        }
    }
}

/* ------------------------------------------------------------------------------------------------ frame */
static void Render(void)
{
    nhits = 0;
    SDL_SetRenderDrawColor(rend, CR(C_BG), 255); SDL_RenderClear(rend);
    if (mode == M_GALLERY) DrawGallery(); else if (mode == M_PHOTO) DrawPhoto(); else DrawVideo();
    ApplyPal(1);
    if (toast_until > now_t && toast[0]) {
        int w = TextW(F_M, toast) + 36; Pill((W - w) / 2, mode == M_GALLERY ? H - 70 : (UiVisible() ? H - 180 : H - 70), w, 40);
        Text(F_M, toast, W / 2, (mode == M_GALLERY ? H - 70 : (UiVisible() ? H - 180 : H - 70)) + 9, C_TEXT, 255, 1, w);
    }
    SDL_RenderPresent(rend);
}

/* ------------------------------------------------------------------------------------------------ input */
static int HitAt(int x, int y)
{
    int i; for (i = nhits - 1; i >= 0; i--) { SDL_Rect *r = &hits[i].r; if (x >= r->x && x < r->x + r->w && y >= r->y && y < r->y + r->h) return hits[i].id; }
    return A_NONE;
}
static void SeekFromMouse(void)
{
    double d, f; int tx = 24, tw = W - 48;
    if (!vid) return; d = V_Duration(vid); if (d <= 0) return;
    f = (double)(mx - tx) / tw; if (f < 0) f = 0; if (f > 1) f = 1; seek_pos = d * f; dirty = 1;
}
static void VolFromMouse(void) { int bw = 96, vx = W - 150 - bw; float v = (float)(mx - vx) / bw; if (v < 0) v = 0; if (v > 1) v = 1; vol = v; muted = 0; if (vid) V_SetVolume(vid, vol); dirty = 1; }

static void OnKey(SDL_Keysym k)
{
    int sym = k.sym, shift = (k.mod & KMOD_SHIFT) != 0, ctrl = (k.mod & KMOD_CTRL) != 0;
    if (sym == SDLK_F11 || (sym == SDLK_f && mode != M_GALLERY) || (sym == SDLK_RETURN && (k.mod & KMOD_ALT))) { SetFullscreen(!fullscreen); return; }
    if (sym == SDLK_ESCAPE) { if (fullscreen) SetFullscreen(0); else if (mode != M_GALLERY) BackToGallery(); return; }
    if (sym == SDLK_i && mode != M_GALLERY) { show_info = !show_info; dirty = 1; return; }
    if (mode == M_GALLERY) {
        int n = nents, cols = gcols > 0 ? gcols : 1;
        if (sym == SDLK_BACKSPACE) { Act(A_UP); return; }
        if (!n) return;
        if (gsel < 0) gsel = 0;
        else if (sym == SDLK_LEFT && gsel > 0) gsel--;
        else if (sym == SDLK_RIGHT && gsel < n - 1) gsel++;
        else if (sym == SDLK_UP && gsel - cols >= 0) gsel -= cols;
        else if (sym == SDLK_DOWN && gsel + cols < n) gsel += cols;
        else if (sym == SDLK_HOME) gsel = 0; else if (sym == SDLK_END) gsel = n - 1;
        else if (sym == SDLK_RETURN || sym == SDLK_KP_ENTER) { OpenEntry(gsel); return; }
        else if (sym == SDLK_PAGEDOWN) gscroll += H - 160; else if (sym == SDLK_PAGEUP) gscroll -= H - 160;
        { int rowh = gtile + 38, row = gsel / cols, y = row * rowh;
          if (y < gscroll) gscroll = y; if (y + rowh > gscroll + H - 90) gscroll = y + rowh - (H - 90); }
        dirty = 1; return;
    }
    if (mode == M_PHOTO) {
        switch (sym) {
        case SDLK_LEFT: case SDLK_PAGEUP: Act(A_PREV); break;
        case SDLK_RIGHT: case SDLK_PAGEDOWN: case SDLK_SPACE: Act(A_NEXT); break;
        case SDLK_UP: ZoomTo(sc_tgt * 1.25, W / 2, H / 2); break;
        case SDLK_DOWN: ZoomTo(sc_tgt / 1.25, W / 2, H / 2); break;
        case SDLK_PLUS: case SDLK_EQUALS: case SDLK_KP_PLUS: ZoomTo(sc_tgt * 1.25, W / 2, H / 2); break;
        case SDLK_MINUS: case SDLK_KP_MINUS: ZoomTo(sc_tgt / 1.25, W / 2, H / 2); break;
        case SDLK_0: FitView(0); break;
        case SDLK_1: ZoomTo(1.0, W / 2, H / 2); break;
        case SDLK_r: Act(shift ? A_ROTL : A_ROTR); break;
        case SDLK_h: Act(A_FLIP); break;
        case SDLK_s: Act(A_SLIDE); break;
        case SDLK_t: Act(A_STRIP); break;
        case SDLK_HOME: OpenNav(0); break;
        case SDLK_END: OpenNav(nnav - 1); break;
        }
        return;
    }
    switch (sym) {                                                      /* video / music */
    case SDLK_SPACE: case SDLK_k: TogglePlay(); break;
    case SDLK_LEFT: SeekRel(ctrl ? -30 : (shift ? -10 : -5)); break;
    case SDLK_RIGHT: SeekRel(ctrl ? 30 : (shift ? 10 : 5)); break;
    case SDLK_j: SeekRel(-10); break;
    case SDLK_l: SeekRel(10); break;
    case SDLK_UP: SetVol(vol + 0.05f); break;
    case SDLK_DOWN: SetVol(vol - 0.05f); break;
    case SDLK_m: ToggleMute(); break;
    case SDLK_r: Act(A_LOOP); break;
    case SDLK_n: case SDLK_PAGEDOWN: Act(A_NEXT); break;
    case SDLK_p: case SDLK_PAGEUP: Act(A_PREV); break;
    case SDLK_HOME: if (vid) V_Seek(vid, 0); break;
    }
}

static void OpenPath(const char *p)
{
    struct stat st;
    if (!p || !p[0] || stat(p, &st) != 0) return;
    if (S_ISDIR(st.st_mode)) { LoadDir(p); gscroll = 0; gsel = -1; dirty = 1; }
    else {
        char d[512]; int i; snprintf(d, sizeof d, "%s", p); ParentOf(d); LoadDir(d);
        for (i = 0; i < nents; i++) if (!strcmp(ents[i].path, p)) { OpenEntry(i); break; }
    }
}

int main(int argc, char **argv)
{
    SelfIcon_Ensure(icon_png, icon_png_len, icon_sel_png, icon_sel_png_len);
    int i; SDL_Event e; char path[300];
#ifdef __AROS__
    ((struct Process *)FindTask(NULL))->pr_WindowPtr = (APTR)-1;          /* no "insert volume" requesters while browsing */
#endif
    SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY, "1");
    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO | SDL_INIT_TIMER) != 0) {
        if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_TIMER) != 0) { fprintf(stderr, "SDL_Init: %s\n", SDL_GetError()); return 20; }
    }
    IMG_Init(IMG_INIT_JPG | IMG_INIT_PNG | IMG_INIT_TIF | IMG_INIT_WEBP);
    if (TTF_Init() != 0) { fprintf(stderr, "TTF_Init: %s\n", TTF_GetError()); return 20; }
    win = SDL_CreateWindow(APPNAME, SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED, W, H, SDL_WINDOW_RESIZABLE | SDL_WINDOW_SHOWN);
#ifdef __AROS__
    iwin = FindIWin();
#endif
    if (!win) { fprintf(stderr, "window: %s\n", SDL_GetError()); return 20; }
    rend = SDL_CreateRenderer(win, -1, SDL_RENDERER_SOFTWARE);
    if (!rend) rend = SDL_CreateRenderer(win, -1, 0);
    if (!rend) { fprintf(stderr, "renderer: %s\n", SDL_GetError()); return 20; }
    SDL_GetRendererOutputSize(rend, &W, &H);
    snprintf(path, sizeof path, DATADIR "Inter-Regular.otf");
    { static const int sz[NF] = { 13, 15, 19, 30, 15 };
      for (i = 0; i < NF; i++) {
        snprintf(path, sizeof path, DATADIR "%s", i == F_B ? "Inter-SemiBold.otf" : "Inter-Regular.otf");
        fonts[i] = TTF_OpenFont(path, sz[i]); if (!fonts[i]) fprintf(stderr, "font %s: %s\n", path, TTF_GetError());
      }
    }
    for (i = 0; i < NI; i++) {
        SDL_Surface *s; snprintf(path, sizeof path, DATADIR "icons/%s.png", iconNames[i]);
        s = IMG_Load(path); if (s) { icons[i] = SDL_CreateTextureFromSurface(rend, s); SDL_FreeSurface(s); if (icons[i]) SDL_SetTextureBlendMode(icons[i], SDL_BLENDMODE_BLEND); }
    }
    jmu = SDL_CreateMutex(); jcv = SDL_CreateCond(); jth = SDL_CreateThread(Worker, "smp_loader", NULL);
    SDL_EventState(SDL_DROPFILE, SDL_ENABLE);

    if (argc > 1) OpenPath(argv[1]); else LoadDir("SYS:");
    if (!nents && mode == M_GALLERY && argc <= 1) LoadDir("");
    LoadTheme();
    { int m = SysMode(); if (m >= 0) { use_dark = m; lastSys = m; } }
    now_t = last_move = SDL_GetTicks();

    while (running) {
        int got, moved = 0;
        now_t = SDL_GetTicks();
        if (now_t - sysPollT > 1000) { int m; sysPollT = now_t; m = SysMode(); if (m >= 0 && m != lastSys) { lastSys = m; if (m != use_dark) { use_dark = m; SaveTheme(); } dirty = 1; } }
        { static Uint32 ba = 0; int b = (p_loading || njobs > 0) ? 1 : 0; if (b != busyOn || (b && now_t - ba > 120)) { SetBusy(b); ba = now_t; } }
        got = (mode == M_VIDEO && vid && !V_Paused(vid)) ? SDL_WaitEventTimeout(&e, 5) : SDL_WaitEventTimeout(&e, dirty ? 1 : 25);
        while (got) {
            switch (e.type) {
            case SDL_QUIT: running = 0; break;
            case SDL_WINDOWEVENT:
                if (e.window.event == SDL_WINDOWEVENT_SIZE_CHANGED || e.window.event == SDL_WINDOWEVENT_RESIZED || e.window.event == SDL_WINDOWEVENT_EXPOSED) {
                    SDL_GetRendererOutputSize(rend, &W, &H); if (mode == M_PHOTO && p_fitmode) FitView(1); dirty = 1;
                }
                break;
            case SDL_KEYDOWN: last_move = now_t; OnKey(e.key.keysym); dirty = 1; break;
            case SDL_MOUSEMOTION:
                mx = e.motion.x; my = e.motion.y; last_move = now_t; moved = 1; dirty = 1;
                if (mdown) {
                    if (abs(mx - mdown_x) + abs(my - mdown_y) > 4) dragged = 1;
                    if (seek_drag) SeekFromMouse();
                    else if (vol_drag) VolFromMouse();
                    else if (mode == M_PHOTO && ptex && dragged && !HitAt(mdown_x, mdown_y)) { px_tgt += e.motion.xrel; py_tgt += e.motion.yrel; ClampPan(); px_cur = px_tgt; py_cur = py_tgt; }
                }
                break;
            case SDL_MOUSEBUTTONDOWN:
                if (e.button.button == SDL_BUTTON_LEFT) {
                    int h; mx = e.button.x; my = e.button.y; mdown = 1; dragged = 0; mdown_x = mx; mdown_y = my; last_move = now_t;
                    h = HitAt(mx, my);
                    if (h == A_SEEK) { seek_drag = 1; SeekFromMouse(); }
                    else if (h == A_VOLS) { vol_drag = 1; VolFromMouse(); }
                    dirty = 1;
                } else if (e.button.button == SDL_BUTTON_RIGHT && mode != M_GALLERY) { BackToGallery(); }
                else if (e.button.button == SDL_BUTTON_X1 || e.button.button == SDL_BUTTON_MIDDLE) { if (mode == M_GALLERY) Act(A_UP); }
                break;
            case SDL_MOUSEBUTTONUP:
                if (e.button.button == SDL_BUTTON_LEFT) {
                    int h; mx = e.button.x; my = e.button.y; h = HitAt(mx, my);
                    if (seek_drag) { seek_drag = 0; if (vid) V_Seek(vid, seek_pos); }
                    else if (vol_drag) { vol_drag = 0; }
                    else if (!dragged) {
                        if (h != A_NONE && h != A_SEEK && h != A_VOLS) Act(h);
                        else if (h == A_NONE && mode == M_VIDEO) {
                            if (e.button.clicks >= 2) { TogglePlay(); SetFullscreen(!fullscreen); } else TogglePlay();
                        } else if (h == A_NONE && mode == M_PHOTO && e.button.clicks >= 2) {
                            if (p_fitmode) ZoomTo(1.0, mx, my); else FitView(0);
                        }
                    }
                    mdown = 0; dirty = 1;
                }
                break;
            case SDL_MOUSEWHEEL: {
                int dy = e.wheel.y;
                if (mode == M_GALLERY) { gscroll -= dy * 90; dirty = 1; }
                else if (mode == M_PHOTO) { ZoomTo(sc_tgt * pow(1.18, dy), mx, my); }
                else SetVol(vol + dy * 0.05f);
                last_move = now_t; } break;
            case SDL_DROPFILE: OpenPath(e.drop.file); SDL_free(e.drop.file); break;
            }
            got = SDL_PollEvent(&e);
        }
        (void)moved;
        ProcessResults();
        if (vid) {
            if (V_Poll(vid)) dirty = 1;
            if (!V_Paused(vid)) { static int lastsec = -1; int s = (int)V_Position(vid); if (s != lastsec) { lastsec = s; dirty = 1; } if (UiVisible() && seek_drag) dirty = 1; }
            if (V_Ended(vid) && !V_Paused(vid)) {
                if (vloop) { V_Seek(vid, 0); }
                else {
                    int nx = curnav + 1;
                    if (nx < nnav && ents[nav[nx]].kind != K_IMG) OpenNav(nx); else { V_SetPaused(vid, 1); dirty = 1; }
                }
            }
        }
        if (mode == M_PHOTO) {
            if (p_fade < 255) { p_fade += 45; if (p_fade > 255) p_fade = 255; dirty = 1; }
            if (fabs(sc_cur - sc_tgt) > 0.0005 || fabs(px_cur - px_tgt) > 0.4 || fabs(py_cur - py_tgt) > 0.4) {
                sc_cur += (sc_tgt - sc_cur) * 0.38; px_cur += (px_tgt - px_cur) * 0.38; py_cur += (py_tgt - py_cur) * 0.38; dirty = 1;
            } else { sc_cur = sc_tgt; px_cur = px_tgt; py_cur = py_tgt; }
            if (anim_n > 1 && now_t >= anim_next) { anim_i = (anim_i + 1) % anim_n; anim_next = now_t + (Uint32)anim_d[anim_i]; dirty = 1; }
            if (slideshow && now_t >= slide_next) { slide_next = now_t + 4000; StepNav(1, K_IMG); }
            if (UiVisible() == 0 && fullscreen) SDL_ShowCursor(SDL_DISABLE); else SDL_ShowCursor(SDL_ENABLE);
        } else if (mode == M_VIDEO && fullscreen && !UiVisible()) SDL_ShowCursor(SDL_DISABLE);
        else SDL_ShowCursor(SDL_ENABLE);
        { static int wasvis = -1; int v = UiVisible(); if (v != wasvis) { wasvis = v; dirty = 1; } }
        if (toast[0] && toast_until && now_t > toast_until) { toast[0] = 0; toast_until = 0; dirty = 1; }
        if (dirty) { dirty = 0; Render(); }
    }
    jquit = 1; SDL_CondSignal(jcv); SDL_WaitThread(jth, NULL);
    StopVideo(); FreeEnts();
    TTF_Quit(); IMG_Quit(); SDL_DestroyRenderer(rend); SDL_DestroyWindow(win); SDL_Quit();
    return 0;
}
