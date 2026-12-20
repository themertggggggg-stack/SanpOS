/* SanpOS Setup - the installer of SanpOS.
   Full-screen, glass, Open Sans Bold. It installs the complete system: no questions about what to install.
   Steps (taken from the AROS installer): C:Partition the disk -> restart -> format -> copy everything -> C:Install-grub2.
   The user interface is portable (sui_draw); the AROS part is at the end of the file. */
#include <string.h>
#include <strings.h>
#include <stdio.h>
#include <stdlib.h>
#include <math.h>
#include "sui.h"

extern const unsigned int sanp_logo_px[]; extern const int sanp_logo_w, sanp_logo_h;
extern const unsigned int sanp_logo_broken_px[]; extern const int sanp_logo_broken_w, sanp_logo_broken_h;

/* ------------------------------------------------------------------ shared state (UI task <-> worker task) */
enum { PG_SPLASH, PG_WELCOME, PG_DISK, PG_WORK, PG_RESTART, PG_DONE, PG_ERROR };
enum { B_NONE, B_INSTALL, B_RESTART, B_BACK, B_ERASE, B_AGAIN, B_MODE0, B_MODE1, B_SYSM5, B_SYSM1, B_SYSP1, B_SYSP5, B_RESCAN, B_DISKS, B_DISK0 };
#define MAXDISK 8
typedef struct { char dev[32]; int unit; unsigned long long mb; char label[96]; } DiskInfo;
typedef struct {
    volatile int page, scanned, nDisk, selDisk, resume;          /* resume: the disk is already prepared, go on with format+copy */
    DiskInfo disk[MAXDISK];
    volatile int step;                                           /* 0 prepare, 1 format, 2 copy, 3 boot loader, 4 finish */
    volatile int stepsFrom;                                      /* first step that is shown as work (1 when continuing after the restart) */
    volatile long long bytesDone, bytesTotal; volatile int filesDone, filesTotal, nErr;
    volatile int splitMode, sysGB;                               /* Disk Manager: 0 = one drive on the whole disk, 1 = SanpOS drive (DH0) + Work drive (DH1) */
    char curFile[160]; char err[240]; char logPath[64]; char detail[1800];
    volatile int restartIn;                                      /* seconds until the restart (PG_RESTART) */
    volatile int quit;                                           /* leave the program (UI loop) */
    volatile int workerBusy, workerCmd;                          /* 1 = partition+restart, 2 = format+copy+boot, 3 = copy again */
} Setup;
static Setup SU;

/* ------------------------------------------------------------------ drawing */
static int SW = 1920, SH = 1080; static float K = 1.0f;
#define SC(v) ((int)((v) * K + 0.5f))
#define FS(v) ((float)((v) * K))
static u32 *bgPix, *blPix; static Surf bgS, blS;
static float tPage = 0;                         /* seconds since the page began */
static long long msNow;
typedef struct { Rect r; int id; } HitB; static HitB hits[24]; static int nhits; static int mx = -1, my = -1;

static const u32 C_TEXT = 0xFFF4F6FC, C_DIM = 0xFFA9B2C8, C_ACC = 0xFF6EA8FF, C_ACC2 = 0xFF3F7CE0, C_RED = 0xFFE0645C, C_GRN = 0xFF4FCB8B;

/* every text gets a small soft shadow */
static int shtext(Surf *S, int x, int y, const char *t, float px, int wt, u32 c)
{   int d = (int)(px * 0.045f + 0.5f); if (d < 1) d = 1;
    s_text(S, x + d, y + d, t, px, wt, 0x90000000u); s_text(S, x + d, y + d + 1, t, px, wt, 0x40000000u); return s_text(S, x, y, t, px, wt, c); }
static void shtext_c(Surf *S, Rect r, const char *t, float px, int wt, u32 c, int al)
{   int d = (int)(px * 0.045f + 0.5f); Rect q = r; if (d < 1) d = 1; q.x += d; q.y += d;
    if (((c >> 24) & 0xFF) > 0xB0 && (c & 0xFFFFFF) != 0x12151F) s_text_c(S, q, t, px, wt, 0x90000000u, al); s_text_c(S, r, t, px, wt, c, al); }
#define s_text(...) shtext(__VA_ARGS__)
#define s_text_c(...) shtext_c(__VA_ARGS__)

static float ease(float t) { if (t < 0) t = 0; if (t > 1) t = 1; return 1 - (1 - t) * (1 - t) * (1 - t); }

static void make_bg(int w, int h)
{
    int x, y; Surf s; Surf t; u32 *tmp;
    bgPix = (u32 *)malloc((size_t)w * h * 4); blPix = (u32 *)malloc((size_t)w * h * 4); tmp = (u32 *)malloc((size_t)w * h * 4);
    if (!bgPix || !blPix || !tmp) return;
    for (y = 0; y < h; y++)
    {   float f = y / (float)h; int r = 0, g = 0, b = 0; (void)f;
        for (x = 0; x < w; x++) { float dx = (x - w * 0.5f) / (float)w, dy = (y - h * 0.42f) / (float)h; (void)dx; (void)dy;
            bgPix[(size_t)y * w + x] = 0xFF000000u; } }
    s_init(&s, bgPix, w, h);
    { float R = h * 0.30f, cy = h * 0.5f; int i;                      /* the two SanpOS rings, big and faint, like on the Workbench */
      for (i = 0; i < 0; i++) { float cx = w * 0.5f + (i ? 1 : -1) * R * 0.92f; s_ring(&s, cx, cy, R, R * 0.17f, 0x1C3C74D0u); } }
    { int fs = h / 22, stepx = (int)(fs * 8.2f), stepy = (int)(fs * 2.6f), row, col;    /* "SanpOS Setup" tiled across the wallpaper, slightly rotated, barely visible */
      Surf L; u32 *lp = (u32 *)calloc((size_t)w * h, 4);
      if (lp) {
          float ca = 0.9781f, sa = 0.2079f;   /* +12 degrees */
          for (x = 0; x < w * h; x++) lp[x] = 0xFF000000u;
          s_init(&L, lp, w, h);
          for (row = -4; row * stepy < h + stepy * 4; row++)
              for (col = -4; col * stepx < w + stepx * 2; col++)
                  s_text(&L, col * stepx + ((row & 1) ? stepx / 2 : 0), row * stepy + stepy / 2, "SanpOS Setup", fs, W_BOLD, 0xFFFFFFFFu);
          for (y = 0; y < h; y++) for (x = 0; x < w; x++)
          {   float dx = x - w * 0.5f, dy = y - h * 0.5f; int sx = (int)(w * 0.5f + dx * ca - dy * sa), sy = (int)(h * 0.5f + dx * sa + dy * ca);
              if (sx >= 0 && sy >= 0 && sx < w && sy < h)
              {   int cov = lp[(size_t)sy * w + sx] & 0xFF, k = cov * 34 / 255; u32 *d = &bgPix[(size_t)y * w + x];
                  *d = 0xFF000000u | ((u32)(0x8C * k / 255) << 16) | ((u32)(0x98 * k / 255) << 8) | (u32)(0xB8 * k / 255); } }
          free(lp); } }
    s_init(&t, tmp, w, h); memcpy(tmp, bgPix, (size_t)w * h * 4);
    s_init(&blS, blPix, w, h); s_blur_into(&blS, &t, w / 36 > 10 ? w / 36 : 10);
    s_init(&bgS, bgPix, w, h); free(tmp);
}

static void glass(Surf *S, float x, float y, float w, float h, float r, int strong)
{
    s_shadow(S, x, y, w, h, r, 60 * K, 0, 22 * K, 0x90000000u);
    s_rrect_glass(S, &blS, x, y, w, h, r, ARGB(strong ? 205 : 190, 12, 14, 22));                      /* dark smoked glass */
    s_rrect_grad(S, x, y, w, h * 0.42f, r, 0x2AFFFFFFu, 0x00FFFFFFu, 180.0f);                           /* soft gloss, fading before it reaches the bottom corners */
    s_rrect_stroke(S, x + 0.5f, y + 0.5f, w - 1, h - 1, r, 1.5f, 0x3CFFFFFFu);                           /* bright rim */
    s_rrect_stroke(S, x + 4.0f * K, y + 4.0f * K, w - 8.0f * K, h - 8.0f * K, r - 3.0f * K, 1.0f, 0x10FFFFFFu);   /* faint inner rim */
}

static int over(Rect r) { return mx >= r.x && my >= r.y && mx < r.x + r.w && my < r.y + r.h; }
static void button(Surf *S, Rect r, const char *label, int style, int id, int enabled)
{   /* small and quiet, like a macOS setup assistant: soft light for the main action, glassy grey for the rest */
    int hv = enabled && over(r); u32 fill, txt = C_TEXT, rim = 0x40FFFFFFu; float rad = FS(9);
    if (style == 0) { fill = hv ? 0xFFF4F6FCu : 0xFFDCE1EEu; txt = 0xFF12151Fu; rim = 0x00FFFFFFu; }
    else if (style == 2) { fill = hv ? 0x50E0645Cu : 0x34E0645Cu; txt = 0xFFFF9188u; rim = 0x66E0645Cu; }
    else fill = hv ? 0x40FFFFFFu : 0x1CFFFFFFu;
    if (!enabled) { fill = 0x14FFFFFFu; txt = 0xFF6A738Au; }
    s_shadow(S, (float)r.x, (float)r.y, (float)r.w, (float)r.h, rad, 10 * K, 0, 3 * K, 0x40000000u);
    s_rrect(S, (float)r.x, (float)r.y, (float)r.w, (float)r.h, rad, fill);
    if (rim >> 24) s_rrect_stroke(S, r.x + 0.5f, r.y + 0.5f, (float)r.w - 1, (float)r.h - 1, rad, 1.0f, rim);
    s_text_c(S, r, label, FS(26), W_BOLD, txt, 1);
    if (enabled && nhits < 24) { hits[nhits].r = r; hits[nhits].id = id; nhits++; }
}
/* a row of small buttons, centred in the card: w[i] widths, labels, styles, ids, enabled */
static void button_row(Surf *S, float cx, float cw, float y, int n, const int *w, const char **lb, const int *st, const int *id, const int *en)
{   int i, gap = (int)SC(14), tot = 0, x; for (i = 0; i < n; i++) tot += (int)SC(w[i]); tot += gap * (n - 1); x = (int)(cx + (cw - tot) / 2);
    for (i = 0; i < n; i++) { Rect r = { x, (int)y, (int)SC(w[i]), (int)SC(62) }; button(S, r, lb[i], st[i], id[i], en[i]); x += r.w + gap; } }
static void centered(Surf *S, int y, const char *t, float px, u32 c) { int w = s_text_w(t, px, W_BOLD); s_text(S, (SW - w) / 2, y, t, px, W_BOLD, c); }

static void fmt_size(char *o, int n, unsigned long long mb) { if (mb >= 1024) snprintf(o, n, "%.1f GB", mb / 1024.0); else snprintf(o, n, "%llu MB", mb); }

static void draw_splash(Surf *S, float t)
{
    float e = ease(t / 0.9f), lw = SC(420) * (0.94f + 0.06f * e), lh = lw * sanp_logo_h / sanp_logo_w; int i;
    s_image(S, sanp_logo_px, sanp_logo_w, sanp_logo_h, (SW - lw) / 2, SH * 0.20f - (1 - e) * SC(20), lw, lh);
    centered(S, (int)(SH * 0.60f), "Starting SanpOS Setup", FS(84), ARGB((int)(255 * ease((t - 0.2f) / 0.7f)), 244, 246, 252));
    for (i = 0; i < 3; i++) { float ph = fmodf(t * 1.3f - i * 0.18f, 1.0f); float a = ph < 0.5f ? ph * 2 : (1 - ph) * 2; s_circle(S, SW / 2.0f + (i - 1) * SC(34), SH * 0.70f, FS(7), ARGB((int)(70 + 185 * a), 110, 168, 255)); }
}

static void draw_welcome(Surf *S, float t)
{
    float e = ease(t / 0.55f); float cw = SC(1500), ch = SC(680), cx = (SW - cw) / 2, cy = (SH - ch) / 2 + (1 - e) * SC(40);
    int canInstall = SU.nDisk > 0; Rect b;
    glass(S, cx, cy, cw, ch, FS(30), 1);
    { float lw = SC(360), lh = lw * sanp_logo_h / sanp_logo_w; s_image(S, sanp_logo_px, sanp_logo_w, sanp_logo_h, cx + SC(70), cy + (ch - lh) / 2 - SC(10), lw, lh); }
    s_text(S, (int)(cx + SC(520)), (int)(cy + SC(170)), "Welcome to SanpOS", FS(92), W_BOLD, C_TEXT);
    s_text(S, (int)(cx + SC(524)), (int)(cy + SC(236)), "Version 1.1 Alpha", FS(38), W_BOLD, C_ACC);
    s_text(S, (int)(cx + SC(524)), (int)(cy + SC(318)), canInstall ? "Setup installs the complete system on" : "Setup could not find a hard disk to install on.", FS(38), W_BOLD, C_DIM);
    s_text(S, (int)(cx + SC(524)), (int)(cy + SC(370)), canInstall ? "your computer's hard disk." : "Attach a disk and restart Setup.", FS(38), W_BOLD, C_DIM);
    { static const int w[2] = { 250, 170 }; static const char *lb[2] = { "Install SanpOS", "Restart" }; static const int st[2] = { 0, 1 }, id[2] = { B_INSTALL, B_RESTART }; int en[2]; en[0] = canInstall; en[1] = 1;
      button_row(S, cx, cw, cy + ch - SC(115), 2, w, lb, st, id, en); }
}

static int total_gb(void) { return SU.nDisk > 0 ? (int)(SU.disk[SU.selDisk].mb / 1024ULL) : 0; }
static int split_ok(void) { return total_gb() >= 8; }
static void fix_sys(void)
{   int t = total_gb(), hi = t - 2; if (hi < 6) { SU.splitMode = 0; return; }
    if (SU.sysGB < 6) SU.sysGB = 6; if (SU.sysGB > hi) SU.sysGB = hi; }
static void default_sys(void) { int t = total_gb(); SU.sysGB = t / 2; if (SU.sysGB > 32) SU.sysGB = 32; fix_sys(); }

static void draw_disk(Surf *S, float t)
{
    float e = ease(t / 0.5f); float cw = SC(1640), ch = SC(900), cx = (SW - cw) / 2, cy = (SH - ch) / 2 + (1 - e) * SC(40); int i; Rect b;
    float px0 = cx + SC(700), pw = cw - SC(770); char sz[32], line[200];
    if (SU.selDisk >= SU.nDisk) SU.selDisk = 0;
    glass(S, cx, cy, cw, ch, FS(30), 1);
    s_text(S, (int)(cx + SC(70)), (int)(cy + SC(125)), "Disk Manager", FS(80), W_BOLD, C_TEXT);
    s_text(S, (int)(cx + SC(72)), (int)(cy + SC(180)), "Choose a disk and how SanpOS divides it.", FS(32), W_BOLD, C_DIM);
    for (i = 0; i < SU.nDisk && i < 5; i++)
    {   Rect r = { (int)(cx + SC(70)), (int)(cy + SC(225) + i * SC(108)), SC(580), SC(96) }; int sel = (i == SU.selDisk), hv = over(r);
        s_rrect(S, (float)r.x, (float)r.y, (float)r.w, (float)r.h, FS(14), sel ? 0x553F7CE0u : (hv ? 0x30FFFFFFu : 0x1CFFFFFFu));
        s_rrect_stroke(S, r.x + 0.5f, r.y + 0.5f, (float)r.w - 1, (float)r.h - 1, FS(14), sel ? 2.0f : 1.0f, sel ? C_ACC : 0x30FFFFFFu);
        s_icon(S, I_DISK, r.x + SC(48), r.y + r.h / 2.0f, FS(44), sel ? C_ACC : C_DIM);
        snprintf(line, sizeof line, "Hard disk %d", i); s_text(S, r.x + SC(92), (int)(r.y + SC(42)), line, FS(36), W_BOLD, C_TEXT);
        snprintf(line, sizeof line, "%s", SU.disk[i].label); { char *p = strchr(line, '('); if (p) { memmove(line, p + 1, strlen(p)); p = strchr(line, ')'); if (p) *p = 0; } }
        s_text(S, r.x + SC(92), (int)(r.y + SC(78)), line, FS(26), W_BOLD, C_DIM);
        fmt_size(sz, sizeof sz, SU.disk[i].mb); s_text(S, r.x + r.w - SC(24) - s_text_w(sz, FS(36), W_BOLD), (int)(r.y + SC(58)), sz, FS(36), W_BOLD, C_TEXT);
        if (nhits < 24) { hits[nhits].r = r; hits[nhits].id = B_DISK0 + i; nhits++; } }
    if (SU.nDisk == 0) s_text(S, (int)(cx + SC(72)), (int)(cy + SC(290)), "No hard disk found.", FS(38), W_BOLD, C_RED);
    if (SU.nDisk > 0)
    {   int tgb = total_gb(), sys = SU.splitMode ? SU.sysGB : tgb; float sw = pw * (tgb > 0 ? (float)sys / tgb : 1.0f); if (sw > pw) sw = pw; if (!SU.splitMode) sw = pw;
        fmt_size(sz, sizeof sz, SU.disk[SU.selDisk].mb); snprintf(line, sizeof line, "Hard disk %d   -   %s", SU.selDisk, sz);
        s_text(S, (int)px0, (int)(cy + SC(262)), line, FS(40), W_BOLD, C_TEXT);
        s_rrect(S, px0, cy + SC(290), pw, SC(76), FS(12), 0x22FFFFFFu);
        s_rrect(S, px0 + 3, cy + SC(293), (SU.splitMode ? sw - 5 : pw - 6), SC(70), FS(10), 0xFF3F7CE0u);
        s_text_c(S, (Rect){ (int)px0 + SC(22), (int)(cy + SC(290)), (int)(SU.splitMode ? sw : pw), SC(76) }, "DH0   SanpOS", FS(32), W_BOLD, C_TEXT, 0);
        if (SU.splitMode)
        {   s_rrect(S, px0 + sw + 2, cy + SC(293), pw - sw - 5, SC(70), FS(10), 0xFF2FA374u);
            if (pw - sw > SC(200)) s_text_c(S, (Rect){ (int)(px0 + sw) + SC(18), (int)(cy + SC(290)), (int)(pw - sw), SC(76) }, "DH1   Work", FS(32), W_BOLD, C_TEXT, 0); }
        if (SU.splitMode) { snprintf(line, sizeof line, "DH0  SanpOS   %d GB   (the system, SFS)", sys); s_text(S, (int)px0, (int)(cy + SC(412)), line, FS(32), W_BOLD, C_DIM);
                            snprintf(line, sizeof line, "DH1  Work      %d GB   (your own files, SFS)", tgb - sys); s_text(S, (int)px0, (int)(cy + SC(456)), line, FS(32), W_BOLD, C_DIM); }
        else { snprintf(line, sizeof line, "DH0  SanpOS   %s   (the whole disk, SFS)", sz); s_text(S, (int)px0, (int)(cy + SC(412)), line, FS(32), W_BOLD, C_DIM); }
        b = (Rect){ (int)px0, (int)(cy + SC(510)), (int)(pw / 2 - SC(8)), SC(60) }; button(S, b, "Whole disk", SU.splitMode ? 1 : 0, B_MODE0, 1);
        b = (Rect){ (int)(px0 + pw / 2 + SC(8)), (int)(cy + SC(510)), (int)(pw / 2 - SC(8)), SC(60) }; button(S, b, "Split disk", SU.splitMode ? 0 : 1, B_MODE1, split_ok());
        if (SU.splitMode)
        {   float bx = px0, by = cy + SC(626); static const char *lb[4] = { "-5", "-1", "+1", "+5" }; static const int id[4] = { B_SYSM5, B_SYSM1, B_SYSP1, B_SYSP5 };
            s_text(S, (int)bx, (int)(by - SC(14)), "SanpOS drive size", FS(30), W_BOLD, C_DIM);
            b = (Rect){ (int)bx, (int)by, SC(90), SC(56) }; button(S, b, lb[0], 1, id[0], 1);
            b = (Rect){ (int)bx + SC(102), (int)by, SC(90), SC(56) }; button(S, b, lb[1], 1, id[1], 1);
            snprintf(line, sizeof line, "%d GB", sys); s_text_c(S, (Rect){ (int)bx + SC(200), (int)by, (int)pw - SC(400), SC(56) }, line, FS(50), W_BOLD, C_TEXT, 1);
            b = (Rect){ (int)(bx + pw) - SC(192), (int)by, SC(90), SC(56) }; button(S, b, lb[2], 1, id[2], 1);
            b = (Rect){ (int)(bx + pw) - SC(90), (int)by, SC(90), SC(56) }; button(S, b, lb[3], 1, id[3], 1); }
        else if (!split_ok()) s_text(S, (int)px0, (int)(cy + SC(640)), "Split needs a disk of 8 GB or more.", FS(28), W_BOLD, 0xFF7B86A3);
    }
    { const char *wt = "Everything on this disk will be erased."; int ww = s_text_w(wt, FS(30), W_BOLD) + (int)SC(44); float wx = cx + (cw - ww) / 2;
      s_icon(S, I_INFO, wx + SC(16), cy + ch - SC(152), FS(32), C_RED); s_text(S, (int)(wx + SC(44)), (int)(cy + ch - SC(141)), wt, FS(30), W_BOLD, C_RED); }
    { static const int w[3] = { 130, 200, 310 }; static const char *lb[3] = { "Back", "Rescan disks", "Erase disk and install" }; static const int st[3] = { 1, 1, 2 }, id[3] = { B_BACK, B_RESCAN, B_ERASE }; int en[3]; en[0] = 1; en[1] = 1; en[2] = SU.nDisk > 0;
      button_row(S, cx, cw, cy + ch - SC(112), 3, w, lb, st, id, en); }
}

static const char *STEPS[5] = { "Preparing the disk", "Formatting the disk", "Copying SanpOS", "Installing the boot loader", "Finishing" };
static void draw_work(Surf *S, float t)
{
    float e = ease(t / 0.5f); float cw = SC(1500), ch = SC(820), cx = (SW - cw) / 2, cy = (SH - ch) / 2 + (1 - e) * SC(40); int i; float frac = 0; char buf[200];
    glass(S, cx, cy, cw, ch, FS(30), 1);
    s_text(S, (int)(cx + SC(70)), (int)(cy + SC(135)), SU.resume ? "Continuing setup" : "Installing SanpOS", FS(88), W_BOLD, C_TEXT);
    s_text(S, (int)(cx + SC(72)), (int)(cy + SC(192)), "Please keep the computer on. This takes a few minutes.", FS(34), W_BOLD, C_DIM);
    for (i = 0; i < 5; i++)
    {   float y = cy + SC(270) + i * SC(64); int st = SU.step; u32 c = i < st ? C_GRN : (i == st ? C_TEXT : 0xFF6A738A);
        if (i < st) s_icon(S, I_CHECK, cx + SC(90), y, FS(36), C_GRN);
        else if (i == st) { float a = (float)(msNow % 1100) / 1100.0f * 360.0f; s_arc(S, cx + SC(90), y, FS(16), FS(4.5f), a, a + 250, C_ACC); }
        else s_ring(S, cx + SC(90), y, FS(14), FS(3), 0xFF4A5470);
        s_text(S, (int)(cx + SC(140)), (int)(y + FS(13)), STEPS[i], FS(42), W_BOLD, c);
    }
    if (SU.bytesTotal > 0) frac = (float)SU.bytesDone / (float)SU.bytesTotal; if (frac > 1) frac = 1;
    if (SU.step < 2) frac = 0; if (SU.step > 2) frac = 1;
    { float bx = cx + SC(70), by = cy + ch - SC(150), bw = cw - SC(140), bh = SC(30);
      s_rrect(S, bx, by, bw, bh, FS(6), 0x28FFFFFFu);
      if (frac > 0.004f) { s_rrect(S, bx, by, bw * frac, bh, FS(6), C_ACC2); s_rrect(S, bx, by, bw * frac, bh * 0.5f, FS(6), 0x22FFFFFFu); }
      snprintf(buf, sizeof buf, "%d%%", (int)(frac * 100.0f + 0.5f)); { int w = s_text_w(buf, FS(42), W_BOLD); s_text(S, (int)(bx + bw - w), (int)(by - SC(16)), buf, FS(42), W_BOLD, C_TEXT); }
      if (SU.step == 2 && SU.filesTotal > 0) { snprintf(buf, sizeof buf, "%d of %d files", SU.filesDone, SU.filesTotal); s_text(S, (int)bx, (int)(by - SC(16)), buf, FS(34), W_BOLD, C_DIM); }
      { char fit[200]; s_text_fit(fit, sizeof fit, SU.step == 2 ? SU.curFile : "", FS(28), W_BOLD, (int)bw); s_text(S, (int)bx, (int)(by + bh + SC(48)), fit, FS(28), W_BOLD, 0xFF7B86A3); }
    }
}

static void draw_restart(Surf *S, float t)
{
    float e = ease(t / 0.5f); float cw = SC(1400), ch = SC(520), cx = (SW - cw) / 2, cy = (SH - ch) / 2 + (1 - e) * SC(40); char b[64];
    glass(S, cx, cy, cw, ch, FS(30), 1);
    s_icon(S, I_CHECK, cx + SC(120), cy + SC(170), FS(84), C_GRN);
    s_text(S, (int)(cx + SC(230)), (int)(cy + SC(180)), "The disk is ready", FS(84), W_BOLD, C_TEXT);
    s_text(S, (int)(cx + SC(232)), (int)(cy + SC(256)), "Setup restarts the computer to go on.", FS(38), W_BOLD, C_DIM);
    s_text(S, (int)(cx + SC(232)), (int)(cy + SC(310)), "Keep the SanpOS disc in the drive.", FS(38), W_BOLD, C_DIM);
    snprintf(b, sizeof b, "Restarting in %d", SU.restartIn > 0 ? SU.restartIn : 0); s_text(S, (int)(cx + SC(232)), (int)(cy + SC(420)), b, FS(48), W_BOLD, C_ACC);
}

static void draw_done(Surf *S, float t)
{
    float e = ease(t / 0.6f); float cw = SC(1500), ch = SC(640), cx = (SW - cw) / 2, cy = (SH - ch) / 2 + (1 - e) * SC(40); Rect b;
    glass(S, cx, cy, cw, ch, FS(30), 1);
    s_circle(S, cx + SC(150), cy + SC(190), FS(74), 0x334FCB8Bu); s_icon(S, I_CHECK, cx + SC(150), cy + SC(190), FS(84), C_GRN);
    s_text(S, (int)(cx + SC(270)), (int)(cy + SC(205)), "SanpOS is installed", FS(96), W_BOLD, C_TEXT);
    s_text(S, (int)(cx + SC(274)), (int)(cy + SC(290)), "Remove the install disc, then restart", FS(40), W_BOLD, C_DIM);
    s_text(S, (int)(cx + SC(274)), (int)(cy + SC(342)), "the computer to start SanpOS.", FS(40), W_BOLD, C_DIM);
    { static const int w[1] = { 230 }; static const char *lb[1] = { "Restart now" }; static const int st[1] = { 0 }, id[1] = { B_RESTART }, en[1] = { 1 }; button_row(S, cx, cw, cy + ch - SC(130), 1, w, lb, st, id, en); }
}

/* the SanpOS logo, cracked in two: the right half slipped down and away along a jagged red crack */
/* the broken SanpOS logo, the same picture the Guru crash dialog shows */
static void draw_broken_logo(Surf *S, float x, float y, float w)
{   float h = w * sanp_logo_broken_h / sanp_logo_broken_w; s_image(S, sanp_logo_broken_px, sanp_logo_broken_w, sanp_logo_broken_h, x, y, w, h); }

static void draw_error(Surf *S, float t)
{
    float e = ease(t / 0.5f); float cw = SC(1640), ch = SC(900), cx = (SW - cw) / 2, cy = (SH - ch) / 2 + (1 - e) * SC(40); Rect b; char fit[300]; char ln[320];
    float tx = cx + SC(470), tw = cw - SC(540); const char *p; int row = 0;
    glass(S, cx, cy, cw, ch, FS(30), 1);
    s_rrect_stroke(S, cx + 1.5f, cy + 1.5f, cw - 3, ch - 3, FS(30), 2.0f, 0x66E0645Cu);
    draw_broken_logo(S, cx + SC(60), cy + SC(150), SC(370));
    s_text(S, (int)tx, (int)(cy + SC(130)), "Setup could not finish", FS(80), W_BOLD, C_TEXT);
    s_text_fit(fit, sizeof fit, SU.err, FS(38), W_BOLD, (int)tw); s_text(S, (int)tx, (int)(cy + SC(196)), fit, FS(38), W_BOLD, 0xFFFF7A70);
    s_fill_rect(S, (int)tx, (int)(cy + SC(224)), (int)tw, 2, 0x55E0645Cu);
    for (p = SU.detail; *p && row < 13; row++)
    {   int n = 0; while (p[n] && p[n] != '\n' && n < (int)sizeof ln - 1) { ln[n] = p[n]; n++; } ln[n] = 0; p += n; if (*p == '\n') p++;
        s_text_fit(fit, sizeof fit, ln, FS(29), W_BOLD, (int)tw); s_text(S, (int)tx, (int)(cy + SC(272) + row * SC(40)), fit, FS(29), W_BOLD, 0xFFFF6A5E); }
    if (!SU.detail[0] && SU.logPath[0]) { char l[120]; snprintf(l, sizeof l, "Details: %s", SU.logPath); s_text(S, (int)tx, (int)(cy + SC(272)), l, FS(29), W_BOLD, 0xFFFF6A5E); }
    { static const int w[3] = { 170, 200, 150 }; static const char *lb[3] = { "Try again", "Change disks", "Restart" }; static const int st[3] = { 0, 1, 1 }, id[3] = { B_AGAIN, B_DISKS, B_RESTART }, en[3] = { 1, 1, 1 }; button_row(S, cx, cw, cy + ch - SC(112), 3, w, lb, st, id, en); }
}

/* draws the whole screen into px (SW x SH) */
static void draw_frame(u32 *px, float dt)
{
    Surf S; static int lastPage = -1; float ft;
    if (!bgPix) return;
    s_init(&S, px, SW, SH); memcpy(px, bgPix, (size_t)SW * SH * 4); nhits = 0;
    if (lastPage != SU.page) { tPage = 0; lastPage = SU.page; } tPage += dt; ft = tPage;
    switch (SU.page)
    {   case PG_SPLASH: draw_splash(&S, ft); break; case PG_WELCOME: draw_welcome(&S, ft); break; case PG_DISK: draw_disk(&S, ft); break;
        case PG_WORK: draw_work(&S, ft); break; case PG_RESTART: draw_restart(&S, ft); break; case PG_DONE: draw_done(&S, ft); break; default: draw_error(&S, ft); break; }
    { float fs = FS(24); int m = (int)(SW * 0.02f), yb = SH - (int)(SH * 0.03f);                 /* footer */
      s_text(&S, m, yb, "12/20/2026 build", fs, W_BOLD, 0xFF8A93AB);
      s_text(&S, SW - m - s_text_w("NAZMERTSdev", fs, W_BOLD), yb, "NAZMERTSdev", fs, W_BOLD, 0xFF8A93AB); }
    if (ft < 0.35f) s_fill_rect(&S, 0, 0, SW, SH, ARGB((int)(255 * (1 - ease(ft / 0.35f))), 5, 8, 18));      /* page change: fades up from dark */
}

#ifdef SETUP_HOST
/* ================================================================== host preview: ./setup_host out.ppm page */
int main(int argc, char **argv)
{
    u32 *px; int pg = argc > 2 ? atoi(argv[2]) : 1; int i; FILE *o;
    SW = argc > 3 ? atoi(argv[3]) : 1920; SH = argc > 4 ? atoi(argv[4]) : 1080; K = SH / 1080.0f; if (K > SW / 1700.0f) K = SW / 1700.0f;
    make_bg(SW, SH); px = (u32 *)malloc((size_t)SW * SH * 4);
    SU.nDisk = 2; strcpy(SU.disk[0].label, "Hard disk 0 (ata.device unit 0)"); SU.disk[0].mb = 16384; strcpy(SU.disk[1].label, "Hard disk 1 (ata.device unit 1)"); SU.disk[1].mb = 238000;
    SU.selDisk = 0; SU.step = 2; SU.bytesTotal = 2467446071LL; SU.bytesDone = 1100000000LL; SU.filesTotal = 19205; SU.filesDone = 8211; strcpy(SU.curFile, "SYS:Development/libexec/gcc/x86_64_a/10_5_0/cc1plus");
    SU.restartIn = 4; strcpy(SU.err, "The disk could not be formatted."); strcpy(SU.logPath, "DH0:SanpOS_Setup.log"); SU.splitMode = argc > 5 ? atoi(argv[5]) : 0; SU.sysGB = 8; strcpy(SU.detail, "Stage: Formatting the disk\nDisk: ata.device unit 0, 16384 MB (split into DH0 + DH1)\nDOS error 218: Not a DOS disk\nFormat(\"DH0:\", \"SanpOS\", SFS) returned 0\nThe disk may be damaged or too small.\nFull log: RAM:SanpOS_Setup.log"); SU.page = pg; mx = SW * 0.4f; my = SH * 0.62f;
    for (i = 0; i < 40; i++) { msNow += 50; draw_frame(px, 0.05f); }
    o = fopen(argv[1], "wb"); fprintf(o, "P6\n%d %d\n255\n", SW, SH); for (i = 0; i < SW * SH; i++) { fputc(px[i] >> 16, o); fputc(px[i] >> 8, o); fputc(px[i], o); } fclose(o); return 0;
}
#else
/* ================================================================== AROS part */
#include <exec/types.h>
#include <exec/memory.h>
#include <dos/dos.h>
#include <dos/dosextens.h>
#include <dos/filehandler.h>
#include <dos/dostags.h>
#include <intuition/intuition.h>
#include <intuition/screens.h>
#include <libraries/partition.h>
#include <cybergraphx/cybergraphics.h>
#include <devices/inputevent.h>
#include <devices/rawkeycodes.h>
#include <proto/exec.h>
#include <proto/dos.h>
#include <proto/intuition.h>
#include <proto/graphics.h>
#include <proto/cybergraphics.h>
#include <proto/partition.h>
#include <sys/time.h>
#include <stdarg.h>

struct PartitionBase *PartitionBase;
static BPTR logfh;
static void logmsg(const char *fmt, ...)
{   char line[400]; va_list ap; if (!logfh) return; va_start(ap, fmt); vsnprintf(line, sizeof line, fmt, ap); va_end(ap); strcat(line, "\n"); Write(logfh, line, (LONG)strlen(line)); }
static void seterr(const char *m) { strncpy(SU.err, m, sizeof SU.err - 1); SU.err[sizeof SU.err - 1] = 0; }
static void dadd(const char *fmt, ...)
{   char l[300]; va_list ap; size_t n = strlen(SU.detail); va_start(ap, fmt); vsnprintf(l, sizeof l, fmt, ap); va_end(ap);
    if (n + strlen(l) + 2 < sizeof SU.detail) { strcat(SU.detail, l); strcat(SU.detail, "\n"); } }
static void dosfault(LONG code, char *b, int n) { b[0] = 0; if (code) Fault(code, NULL, (STRPTR)b, n); if (!b[0]) snprintf(b, n, "no DOS error text"); }
/* fills the red failure screen: what stage, which disk, which command, the return code, the DOS error text */
static void failx(const char *stage, const char *summary, const char *cmd, long rc, long ioerr)
{   char fb[120]; seterr(summary); SU.detail[0] = 0; dadd("Stage: %s", stage);
    if (SU.nDisk > 0 && SU.selDisk < SU.nDisk) { DiskInfo *d = &SU.disk[SU.selDisk]; dadd("Disk: %s unit %d, %llu MB (%s)", d->dev, d->unit, d->mb, SU.splitMode ? "split into DH0 + DH1" : "one drive on the whole disk"); }
    if (cmd) dadd("Command: %s", cmd);
    if (cmd && rc >= 0) dadd("Return code: %ld (10 or higher means it failed)", rc);
    if (ioerr) { dosfault((LONG)ioerr, fb, sizeof fb); dadd("DOS error %ld: %s", ioerr, fb); } }
#define FAIL(stage, summary, cmd, rc, ioerr) do { failx(stage, summary, cmd, rc, ioerr); dadd("Full log: RAM:SanpOS_Setup.log"); SU.page = PG_ERROR; goto out; } while (0)
static char failedF[8][150]; static long failedE[8];

static int run_cmd(const char *cmd)
{   BPTR nil = Open((CONST_STRPTR)"NIL:", MODE_NEWFILE); LONG rc;
    rc = SystemTags((CONST_STRPTR)cmd, SYS_Input, (IPTR)BNULL, SYS_Output, (IPTR)nil, SYS_Error, (IPTR)BNULL, TAG_DONE);
    if (nil) Close(nil); return (int)rc; }

/* the device and unit that serve a path (a volume: SYS:) or a DOS device (DH0:) - "" if unknown */
static int devunit_of_dosdev(const char *name, char *dev, int devsz, int *unit)
{   struct DosList *dl; int ok = 0; char nm[40]; int i;
    for (i = 0; name[i] && name[i] != ':' && i < 38; i++) nm[i] = name[i]; nm[i] = 0;
    dl = LockDosList(LDF_DEVICES | LDF_READ); dl = FindDosEntry(dl, (CONST_STRPTR)nm, LDF_DEVICES);
    if (dl)
    {   struct FileSysStartupMsg *f = (struct FileSysStartupMsg *)BADDR(dl->dol_misc.dol_handler.dol_Startup);
        if (f && f->fssm_Device) { strncpy(dev, (const char *)AROS_BSTR_ADDR(f->fssm_Device), devsz - 1); dev[devsz - 1] = 0; *unit = (int)f->fssm_Unit; ok = 1; } }
    UnLockDosList(LDF_DEVICES | LDF_READ); return ok;
}
static int devunit_of_volume(const char *path, char *dev, int devsz, int *unit)
{   BPTR l = Lock((CONST_STRPTR)path, SHARED_LOCK); struct DosList *dl; int ok = 0; APTR task;
    if (!l) return 0; task = ((struct FileLock *)BADDR(l))->fl_Task; UnLock(l);
    dl = LockDosList(LDF_DEVICES | LDF_READ);
    while ((dl = NextDosEntry(dl, LDF_DEVICES)))
    {   if (dl->dol_Task == task)
        {   struct FileSysStartupMsg *f = (struct FileSysStartupMsg *)BADDR(dl->dol_misc.dol_handler.dol_Startup);
            if (f && f->fssm_Device) { strncpy(dev, (const char *)AROS_BSTR_ADDR(f->fssm_Device), devsz - 1); dev[devsz - 1] = 0; *unit = (int)f->fssm_Unit; ok = 1; break; } } }
    UnLockDosList(LDF_DEVICES | LDF_READ); return ok;
}

static void scan_disks(void)
{   static const char *devs[] = { "ata.device", "ahci.device", "nvme.device", NULL }; char bdev[40] = ""; int bunit = -1, di, u; int hv = 0;
    SU.nDisk = 0; if (PartitionBase) hv = 1;
    devunit_of_volume("SYS:", bdev, sizeof bdev, &bunit);                      /* the disc we booted from is never a target */
    for (di = 0; hv && devs[di]; di++)
        for (u = 0; u < 8 && SU.nDisk < MAXDISK; u++)
        {   struct PartitionHandle *ph; unsigned long long mb;
            if (bunit == u && !strcmp(bdev, devs[di])) continue;
            ph = OpenRootPartition((CONST_STRPTR)devs[di], u); if (!ph) continue;
            mb = (unsigned long long)ph->dg.dg_TotalSectors * ph->dg.dg_SectorSize / (1024ULL * 1024ULL); CloseRootPartition(ph);
            if (mb < 512) continue;
            strncpy(SU.disk[SU.nDisk].dev, devs[di], 31); SU.disk[SU.nDisk].unit = u; SU.disk[SU.nDisk].mb = mb;
            snprintf(SU.disk[SU.nDisk].label, sizeof SU.disk[0].label, "Hard disk %d  (%s unit %d)", SU.nDisk, devs[di], u); SU.nDisk++; }
}

/* ---- the copy: Examine/ExNext, 3 tries per file, never gives up on the first error */
#define BUFSZ (256 * 1024)
static UBYTE *cbuf;
static void count_tree(const char *dir, int depth)
{   BPTR l = Lock((CONST_STRPTR)dir, SHARED_LOCK); struct FileInfoBlock *fib; if (!l) return;
    fib = (struct FileInfoBlock *)AllocDosObject(DOS_FIB, NULL); if (!fib) { UnLock(l); return; }
    if (Examine(l, fib))
        while (ExNext(l, fib) && !SU.quit)
        {   char p[512]; strncpy(p, dir, sizeof p - 2); p[sizeof p - 2] = 0; if (!AddPart((STRPTR)p, fib->fib_FileName, sizeof p)) continue;
            if (depth == 0 && !strcasecmp((const char *)fib->fib_FileName, ".recycled")) continue;      /* the old recycle bin: deleted leftovers */
            if (fib->fib_DirEntryType > 0) { if (depth < 24) count_tree(p, depth + 1); } else { SU.filesTotal++; SU.bytesTotal += fib->fib_Size; } }
    FreeDosObject(DOS_FIB, fib); UnLock(l);
}
static int copy_file(const char *src, const char *dst, LONG size, ULONG prot, struct DateStamp *ds)
{   BPTR in, out; LONG n, done = 0; int ok = 1; BPTR dl;
    dl = Lock((CONST_STRPTR)dst, SHARED_LOCK);                                     /* already there with the same size (a second run)? */
    if (dl) { struct FileInfoBlock *f = (struct FileInfoBlock *)AllocDosObject(DOS_FIB, NULL); int same = 0; if (f) { if (Examine(dl, f) && f->fib_DirEntryType < 0 && f->fib_Size == size) same = 1; FreeDosObject(DOS_FIB, f); } UnLock(dl); if (same) { SU.bytesDone += size; return 1; } }
    in = Open((CONST_STRPTR)src, MODE_OLDFILE); if (!in) return 0;
    out = Open((CONST_STRPTR)dst, MODE_NEWFILE); if (!out) { Close(in); return 0; }
    while ((n = Read(in, cbuf, BUFSZ)) > 0) { if (Write(out, cbuf, n) != n) { ok = 0; break; } done += n; SU.bytesDone += n; if (SU.quit) { ok = 0; break; } }
    if (n < 0) ok = 0;
    Close(out); Close(in);
    if (ok && done != size) ok = 0;
    if (ok) { SetProtection((CONST_STRPTR)dst, prot & ~FIBF_ARCHIVE); if (ds) SetFileDate((CONST_STRPTR)dst, ds); }
    else SU.bytesDone -= done;
    return ok;
}
static void copy_tree(const char *src, const char *dst, int depth)
{   BPTR l = BNULL; struct FileInfoBlock *fib; int tries;
    for (tries = 0; tries < 3 && !l; tries++) { l = Lock((CONST_STRPTR)src, SHARED_LOCK); if (!l) Delay(50); }
    if (!l) { SU.nErr++; logmsg("cannot open %s (error %ld)", src, (long)IoErr()); return; }
    fib = (struct FileInfoBlock *)AllocDosObject(DOS_FIB, NULL); if (!fib) { UnLock(l); SU.nErr++; return; }
    if (Examine(l, fib))
    {   while (ExNext(l, fib) && !SU.quit)
        {   char s[512], d[512]; strncpy(s, src, sizeof s - 2); s[sizeof s - 2] = 0; strncpy(d, dst, sizeof d - 2); d[sizeof d - 2] = 0;
            if (depth == 0 && (!strcasecmp((const char *)fib->fib_FileName, "boot.catalog") || !strcasecmp((const char *)fib->fib_FileName, ".recycled"))) continue;           /* the disc's own boot catalogue */
            if (!AddPart((STRPTR)s, fib->fib_FileName, sizeof s) || !AddPart((STRPTR)d, fib->fib_FileName, sizeof d)) { SU.nErr++; continue; }
            if (fib->fib_DirEntryType > 0)
            {   BPTR dlk = Lock((CONST_STRPTR)d, SHARED_LOCK); if (dlk) UnLock(dlk); else { dlk = CreateDir((CONST_STRPTR)d); if (dlk) UnLock(dlk); else { SU.nErr++; logmsg("cannot create %s (error %ld)", d, (long)IoErr()); continue; } }
                if (depth < 24) copy_tree(s, d, depth + 1);
                SetProtection((CONST_STRPTR)d, fib->fib_Protection & ~FIBF_ARCHIVE);
            }
            else
            {   int ok = 0; strncpy(SU.curFile, s, sizeof SU.curFile - 1); SU.curFile[sizeof SU.curFile - 1] = 0;
                for (tries = 0; tries < 3 && !ok && !SU.quit; tries++) { ok = copy_file(s, d, fib->fib_Size, fib->fib_Protection, &fib->fib_Date); if (!ok) Delay(25); }
                if (!ok) { LONG fe = IoErr(); if (SU.nErr < 8) { strncpy(failedF[SU.nErr], s, 149); failedF[SU.nErr][149] = 0; failedE[SU.nErr] = fe; } SU.nErr++; logmsg("cannot copy %s (error %ld)", s, (long)fe); }
                SU.filesDone++; }
        }
    }
    FreeDosObject(DOS_FIB, fib); UnLock(l);
}

static void write_text(const char *path, const char *txt) { BPTR f = Open((CONST_STRPTR)path, MODE_NEWFILE); if (f) { Write(f, (APTR)txt, (LONG)strlen(txt)); Close(f); } }

/* ---- worker: 1 = partition and restart; 2 = format, copy, boot loader; 3 = copy again (no format) */
static void restore_boot_res(void)     /* the disc boots in 720p; the installed system goes back to its own 1920x1080 */
{
    BPTR f = Open((CONST_STRPTR)"DH0:boot/grub/grub.cfg", MODE_OLDFILE); char *b, *o; LONG n, i, m = 0, hit = 0;
    if (!f) return;
    b = (char *)malloc(65536); o = (char *)malloc(70000); if (!b || !o) { Close(f); free(b); free(o); return; }
    n = Read(f, b, 65535); Close(f); if (n <= 0) { free(b); free(o); return; }
    for (i = 0; i < n; i++)
    {   if (i + 16 <= n && !memcmp(b + i, "vesa=1280x720x32", 16)) { memcpy(o + m, "vesa=1920x1080x32", 17); m += 17; i += 15; hit++; }
        else o[m++] = b[i]; }
    if (hit && (f = Open((CONST_STRPTR)"DH0:boot/grub/grub.cfg", MODE_NEWFILE))) { Write(f, o, m); Close(f); logmsg("boot resolution restored to 1920x1080 (%ld entries)", (long)hit); }
    free(b); free(o);
}

static void worker_main(void)
{
    ((struct Process *)FindTask(NULL))->pr_WindowPtr = (APTR)-1;      /* no system requesters from DOS probes */   int cmd = SU.workerCmd; char c[300]; char dev[40]; int unit = 0;
    SU.workerBusy = 1; SU.err[0] = 0; SU.nErr = 0; SU.logPath[0] = 0;
    logfh = Open((CONST_STRPTR)"RAM:SanpOS_Setup.log", MODE_NEWFILE);
    if (cmd == 1)
    {   DiskInfo *d = &SU.disk[SU.selDisk]; int rc;
        SU.step = 0; SU.page = PG_WORK; snprintf(SU.logPath, sizeof SU.logPath, "RAM:SanpOS_Setup.log");
        fix_sys();
        if (SU.splitMode) snprintf(c, sizeof c, "C:Partition DEVICE=%s UNIT=%d FORCE QUIET SYSNAME=DH0 SYSTYPE=SFS SYSSIZE=%d WORKNAME=DH1 WORKTYPE=SFS MAXWORK WIPE", d->dev, d->unit, SU.sysGB * 1024);
        else snprintf(c, sizeof c, "C:Partition DEVICE=%s UNIT=%d FORCE QUIET SYSNAME=DH0 SYSTYPE=SFS WIPE", d->dev, d->unit);
        logmsg("run: %s", c);
        rc = run_cmd(c); logmsg("C:Partition returned %ld", (long)rc);
        if (rc >= 10) FAIL("Preparing the disk", "The disk could not be prepared.", c, rc, 0);
        SU.page = PG_RESTART; for (SU.restartIn = 5; SU.restartIn > 0; SU.restartIn--) Delay(50); SU.restartIn = 0;
        if (logfh) { Close(logfh); logfh = BNULL; } run_cmd("C:Reboot"); Delay(500); goto out;
    }
    /* 2 and 3 */
    if (!devunit_of_dosdev("DH0:", dev, sizeof dev, &unit)) { strcpy(dev, SU.disk[SU.selDisk].dev); unit = SU.disk[SU.selDisk].unit; }
    SU.page = PG_WORK; strcpy(SU.logPath, "DH0:SanpOS_Setup.log");
    cbuf = (UBYTE *)AllocVec(BUFSZ, MEMF_ANY); if (!cbuf) FAIL("Copying SanpOS", "Not enough memory for the copy buffer.", NULL, -1, ERROR_NO_FREE_STORE);
    if (cmd == 2)
    {   SU.step = 1; logmsg("format DH0: on %s unit %ld", dev, (long)unit);
        if (!Inhibit((CONST_STRPTR)"DH0:", DOSTRUE)) FAIL("Formatting the disk", "DH0: could not be locked for formatting.", "Inhibit(\"DH0:\", ON)", 0, IoErr());
        { int ok = (int)Format((CONST_STRPTR)"DH0:", (CONST_STRPTR)"SanpOS", 0x53465300UL); LONG fe = IoErr(); Inhibit((CONST_STRPTR)"DH0:", DOSFALSE);
          if (!ok) { failx("Formatting the disk", "The disk could not be formatted.", "Format(\"DH0:\", \"SanpOS\", SFS)", 0, fe); dadd("Format returned 0. The disk may be damaged, too small, or in use."); dadd("Full log: RAM:SanpOS_Setup.log"); SU.page = PG_ERROR; goto out; } }
        { BPTR w = Lock((CONST_STRPTR)"DH1:", SHARED_LOCK);                                  /* the Work drive of a split disk is formatted too */
          if (w) UnLock(w);
          else if (IoErr() == ERROR_NOT_A_DOS_DISK)
          {   int ok2; LONG fe2; logmsg("format DH1: (Work)");
              if (!Inhibit((CONST_STRPTR)"DH1:", DOSTRUE)) FAIL("Formatting the Work drive", "DH1: could not be locked for formatting.", "Inhibit(\"DH1:\", ON)", 0, IoErr());
              ok2 = (int)Format((CONST_STRPTR)"DH1:", (CONST_STRPTR)"Work", 0x53465300UL); fe2 = IoErr(); Inhibit((CONST_STRPTR)"DH1:", DOSFALSE);
              if (!ok2) { failx("Formatting the Work drive", "The Work drive could not be formatted.", "Format(\"DH1:\", \"Work\", SFS)", 0, fe2); dadd("Full log: RAM:SanpOS_Setup.log"); SU.page = PG_ERROR; goto out; } } }
    }
    SU.step = 2; SU.filesTotal = SU.filesDone = 0; SU.bytesTotal = SU.bytesDone = 0; SU.nErr = 0; strcpy(SU.curFile, "Counting the files...");
    count_tree("SYS:", 0); if (SU.bytesTotal < 1) SU.bytesTotal = 1;
    copy_tree("SYS:", "DH0:", 0);
    if (SU.quit) goto out;
    if (SU.nErr > 0)
    {   char m[160]; int k; snprintf(m, sizeof m, "%d files could not be copied from the disc.", (int)SU.nErr);
        failx("Copying SanpOS", m, NULL, -1, 0); dadd("The disc may be dirty or damaged, or the target is full.");
        for (k = 0; k < SU.nErr && k < 6; k++) { char fb[100]; dosfault((LONG)failedE[k], fb, sizeof fb); dadd("File: %s  (%ld: %s)", failedF[k], (long)failedE[k], fb); }
        if (SU.nErr > 6) dadd("... and %d more.", (int)SU.nErr - 6);
        dadd("Full log: DH0:SanpOS_Setup.log"); write_text("DH0:SanpOS_Setup_errors.txt", "see SanpOS_Setup.log\n"); SU.page = PG_ERROR; goto out; }
    /* the installed system does not start the installer again */
    write_text("DH0:S/User-Startup", ";\n"); DeleteFile((CONST_STRPTR)"DH0:S/SanpOS/AutoInstall");
    SU.step = 3; SU.curFile[0] = 0;
    restore_boot_res();
    snprintf(c, sizeof c, "C:Install-grub2 DEVICE \"%s\" UNIT %d GRUB \"DH0:boot/grub\"", dev, unit); logmsg("run: %s", c);
    { int rc = run_cmd(c); logmsg("Install-grub2 returned %ld", (long)rc);
      if (rc >= 10) FAIL("Installing the boot loader", "The boot loader could not be installed.", c, rc, 0); }
    SU.step = 4; Delay(100); SU.step = 5; SU.page = PG_DONE;
out:
    if (logfh) { Close(logfh); logfh = BNULL; }
    if (cbuf) { FreeVec(cbuf); cbuf = NULL; }
    { BPTR a = Lock((CONST_STRPTR)"DH0:", SHARED_LOCK); if (a) { UnLock(a); run_cmd("C:Copy RAM:SanpOS_Setup.log DH0:SanpOS_Setup.log QUIET"); } }
    SU.workerBusy = 0;
}
static void start_worker(int cmd)
{   if (SU.workerBusy) return; SU.workerCmd = cmd; SU.workerBusy = 1;
    if (!CreateNewProcTags(NP_Entry, (IPTR)worker_main, NP_Name, (IPTR)"SanpOS Setup worker", NP_StackSize, 96000, NP_Priority, 0, TAG_DONE)) { SU.workerBusy = 0; seterr("Setup could not start its worker."); SU.detail[0] = 0; dadd("Stage: starting the installer task"); dadd("The system could not create a new process."); dadd("Probably too little free memory."); SU.page = PG_ERROR; } }

static void scan_main(void)
{
    ((struct Process *)FindTask(NULL))->pr_WindowPtr = (APTR)-1;      /* no system requesters from DOS probes */   BPTR l; int prepared = 0;
    scan_disks();
    l = Lock((CONST_STRPTR)"DH0:", SHARED_LOCK);
    if (l) UnLock(l); else if (IoErr() == ERROR_NOT_A_DOS_DISK) prepared = 1;      /* DH0 exists but holds no file system yet: the disk was prepared before the restart */
    SU.resume = prepared; SU.scanned = 1;
}

static volatile int rescanReq;
static void do_restart(void) { run_cmd("C:Reboot"); }

static void on_button(int id)
{   switch (id)
    {   case B_INSTALL: SU.page = PG_DISK; break;
        case B_BACK: SU.page = PG_WELCOME; break;
        case B_DISKS: SU.page = PG_DISK; break;
        case B_MODE0: SU.splitMode = 0; break;
        case B_MODE1: if (split_ok()) { SU.splitMode = 1; if (SU.sysGB < 6) default_sys(); fix_sys(); } break;
        case B_SYSM5: SU.sysGB -= 5; fix_sys(); break; case B_SYSM1: SU.sysGB -= 1; fix_sys(); break;
        case B_SYSP1: SU.sysGB += 1; fix_sys(); break; case B_SYSP5: SU.sysGB += 5; fix_sys(); break;
        case B_RESCAN: rescanReq = 1; break;
        case B_ERASE: if (SU.nDisk > 0) { SU.resume = 0; SU.page = PG_WORK; SU.step = 0; start_worker(1); } break;
        case B_AGAIN: SU.page = PG_WORK; SU.step = 2; start_worker(3); break;
        case B_RESTART: do_restart(); break;
        default: if (id >= B_DISK0 && id < B_DISK0 + SU.nDisk) { SU.selDisk = id - B_DISK0; default_sys(); } }
}

int main(void)
{   struct Screen *scr = LockPubScreen(NULL); struct Window *win; u32 *px; struct timeval tv; long long t0, tl; BOOL run = TRUE; BOOL busy = FALSE; int scanStarted = 0; long long splashEnd; float acc = 0;
    if (!scr) return 20;
    SW = scr->Width; SH = scr->Height; K = SH / 1080.0f; if (K > SW / 1700.0f) K = SW / 1700.0f; if (K < 0.5f) K = 0.5f;
    PartitionBase = (struct PartitionBase *)OpenLibrary((CONST_STRPTR)"partition.library", 1);
    win = OpenWindowTags(NULL, WA_Left, 0, WA_Top, 0, WA_Width, SW, WA_Height, SH, WA_Borderless, TRUE, WA_Activate, TRUE, WA_RMBTrap, TRUE, WA_CustomScreen, (IPTR)scr,
        WA_BackFill, (IPTR)LAYERS_NOBACKFILL, WA_Flags, WFLG_SMART_REFRESH | WFLG_NOCAREREFRESH, WA_ReportMouse, TRUE,
        WA_IDCMP, IDCMP_MOUSEBUTTONS | IDCMP_MOUSEMOVE | IDCMP_RAWKEY, TAG_DONE);
    UnlockPubScreen(NULL, scr); if (!win) return 20;
    px = (u32 *)AllocVec((ULONG)SW * SH * 4, MEMF_ANY); if (!px) { CloseWindow(win); return 20; }
    make_bg(SW, SH); if (!bgPix) { CloseWindow(win); return 20; }
    gettimeofday(&tv, NULL); t0 = tl = (long long)tv.tv_sec * 1000 + tv.tv_usec / 1000; splashEnd = t0 + 2800;
    SU.page = PG_SPLASH; SetWindowPointer(win, WA_BusyPointer, TRUE, TAG_DONE); busy = TRUE;
    while (run)
    {   struct IntuiMessage *im; long long now; float dt; int dirty = 0;
        gettimeofday(&tv, NULL); now = (long long)tv.tv_sec * 1000 + tv.tv_usec / 1000; dt = (now - tl) / 1000.0f; if (dt > 0.2f) dt = 0.2f; tl = now; msNow = now - t0;
        if (rescanReq) { rescanReq = 0; scanStarted = 0; SU.scanned = 0; }
        if (!scanStarted) { scanStarted = 1; CreateNewProcTags(NP_Entry, (IPTR)scan_main, NP_Name, (IPTR)"SanpOS Setup scan", NP_StackSize, 32000, TAG_DONE); }
        if (SU.page == PG_SPLASH && SU.scanned && now >= splashEnd) { if (SU.resume && SU.nDisk >= 0) { SU.page = PG_WORK; SU.step = 1; SU.stepsFrom = 1; start_worker(2); } else SU.page = PG_WELCOME; }
        while ((im = (struct IntuiMessage *)GetMsg(win->UserPort)))
        {   ULONG cl = im->Class; UWORD code = im->Code; int x = im->MouseX, y = im->MouseY; ReplyMsg((struct Message *)im);
            if (cl == IDCMP_MOUSEMOVE) { mx = x; my = y; }
            else if (cl == IDCMP_MOUSEBUTTONS && code == SELECTUP) { int i; mx = x; my = y; for (i = 0; i < nhits; i++) if (x >= hits[i].r.x && y >= hits[i].r.y && x < hits[i].r.x + hits[i].r.w && y < hits[i].r.y + hits[i].r.h) { on_button(hits[i].id); break; } }
            else if (cl == IDCMP_RAWKEY && !(code & 0x80))
            {   if ((code == 0x44 || code == 0x43)) { if (SU.page == PG_WELCOME && SU.nDisk > 0) on_button(B_INSTALL); else if (SU.page == PG_DONE) on_button(B_RESTART); else if (SU.page == PG_DISK && SU.nDisk > 0) on_button(B_ERASE); else if (SU.page == PG_ERROR) on_button(B_AGAIN); }
                if (code == 0x45 && SU.page == PG_DISK) on_button(B_BACK);
                if (SU.page == PG_DISK && code == 0x21) on_button(B_MODE1);
                if (SU.page == PG_DISK && code == 0x11) on_button(B_MODE0);
                if (SU.page == PG_DISK && code == 0x13) on_button(B_RESCAN);
                if (SU.page == PG_DISK && SU.splitMode && code == CURSORRIGHT) { SU.sysGB++; fix_sys(); }
                if (SU.page == PG_DISK && SU.splitMode && code == CURSORLEFT) { SU.sysGB--; fix_sys(); }
                if (SU.page == PG_DISK && code == CURSORDOWN && SU.selDisk + 1 < SU.nDisk) SU.selDisk++;
                if (SU.page == PG_DISK && code == CURSORUP && SU.selDisk > 0) SU.selDisk--; }
        }
        { int wantBusy = (SU.page == PG_SPLASH || SU.page == PG_WORK || SU.page == PG_RESTART); if (wantBusy != busy) { SetWindowPointer(win, WA_BusyPointer, wantBusy ? TRUE : FALSE, TAG_DONE); busy = wantBusy; } }
        acc += dt; dirty = 1; (void)acc;
        draw_frame(px, dt);
        WritePixelArray(px, 0, 0, SW * 4, win->RPort, 0, 0, SW, SH, RECTFMT_BGRA32);
        Delay(SU.page == PG_WORK ? 3 : 1);
        if (SU.quit) run = FALSE;
        (void)dirty;
    }
    CloseWindow(win); FreeVec(px); if (PartitionBase) CloseLibrary((struct Library *)PartitionBase); return 0;
}
#endif
