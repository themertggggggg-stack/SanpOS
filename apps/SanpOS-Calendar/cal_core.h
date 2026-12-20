/* cal_core.h - SanpOS Calendar: pure C core (dates, events, reminders, month, week, day and task renderer).
   No AROS calls in here, so it also builds on any PC for testing. All code is original. */
#ifndef CAL_CORE_H
#define CAL_CORE_H
#define WX_TLMAX 900
#include "wx_core.h"
#include "wx_font_cal.h"
#define C_UI 1.3f                       /* the calendar lays out at 1x and is shown 1.3x bigger, with a bigger font */

/* ---------------------------------------------------------------- dates (serial = days since 1970-01-01) */
static int c_leap(int y) { return (y % 4 == 0 && y % 100 != 0) || y % 400 == 0; }
static int c_dim(int y, int m) { static const int D[] = { 31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31 }; return (m == 2 && c_leap(y)) ? 29 : D[m - 1]; }
static int c_serial(int y, int m, int d)
{
    int era, yoe, doy, doe; y -= m <= 2; era = (y >= 0 ? y : y - 399) / 400; yoe = y - era * 400;
    doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1; doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
    return era * 146097 + doe - 719468;
}
static void c_civil(int z, int *Y, int *M, int *D)
{
    int era, doe, yoe, y, doy, mp;
    z += 719468; era = (z >= 0 ? z : z - 146096) / 146097; doe = z - era * 146097;
    yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365; y = yoe + era * 400; doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
    mp = (5 * doy + 2) / 153; *D = doy - (153 * mp + 2) / 5 + 1; *M = mp + (mp < 10 ? 3 : -9); *Y = y + (*M <= 2);
}
static int c_wday(int s) { int w = (s + 4) % 7; return w < 0 ? w + 7 : w; }          /* 0 = Sunday */
static const char *C_MON[] = { "January", "February", "March", "April", "May", "June", "July", "August", "September", "October", "November", "December" };
static const char *C_DAYS[] = { "Sunday", "Monday", "Tuesday", "Wednesday", "Thursday", "Friday", "Saturday" };

/* ---------------------------------------------------------------- data */
#define MAXEV 400
#define MAXRM 300
typedef struct { int id; char title[48]; int day, smin, emin, allday, cal, rep, alert; char notes[96]; } CEvent;      /* rep: 0 none 1 daily 2 weekly 3 monthly 4 yearly ; alert: minutes before, -1 none */
typedef struct { int id; char title[64]; int day, tmin, done; } CRem;                                                  /* day -1 = no date, tmin -1 = no time */
typedef struct { CEvent ev[MAXEV]; int nev; CRem rm[MAXRM]; int nrm; int nextid; int calvis[4]; int firstDow; } CStore;
static const char *C_CALN[] = { "Personal", "Work", "Study", "Birthdays" };
static const u32 C_CALC[] = { 0x2F8FE0, 0xFF8800, 0x2FB36B, 0xD0307F };   /* Workbench-style blue, orange, green, magenta */
#define C_RED wx_acc          /* today and the time line follow the Zune accent */
#define C_SEL wx_acc

static int c_occurs(const CEvent *e, int day)
{
    int y1, m1, d1, y2, m2, d2;
    if (day < e->day) return 0; if (day == e->day) return 1;
    switch (e->rep)
    {
    case 1: return 1;
    case 2: return (day - e->day) % 7 == 0;
    case 3: c_civil(e->day, &y1, &m1, &d1); c_civil(day, &y2, &m2, &d2); return d2 == d1 || (d1 > c_dim(y2, m2) && d2 == c_dim(y2, m2));
    case 4: c_civil(e->day, &y1, &m1, &d1); c_civil(day, &y2, &m2, &d2); return m1 == m2 && d1 == d2;
    }
    return 0;
}
static int c_events_on(const CStore *S, int day, int *idx, int max)     /* sorted: all-day first, then by start */
{
    int n = 0, i, j;
    for (i = 0; i < S->nev && n < max; i++) if (S->calvis[S->ev[i].cal & 3] && c_occurs(&S->ev[i], day)) idx[n++] = i;
    for (i = 1; i < n; i++) { int v = idx[i], k = (S->ev[v].allday ? -1 : S->ev[v].smin); j = i - 1; while (j >= 0 && (S->ev[idx[j]].allday ? -1 : S->ev[idx[j]].smin) > k) { idx[j + 1] = idx[j]; j--; } idx[j + 1] = v; }
    return n;
}
static void c_fmt_time(int m, char *o)
{
    int h = m / 60, mi = m % 60, h12 = h % 12; if (!h12) h12 = 12;
    snprintf(o, 12, "%d:%02d %s", h12, mi, h < 12 ? "AM" : "PM");
}
static void c_fmt_short(int m, char *o)     /* 9 AM / 9:30 */
{
    int h = m / 60, mi = m % 60, h12 = h % 12; if (!h12) h12 = 12;
    if (mi) snprintf(o, 12, "%d:%02d", h12, mi); else snprintf(o, 12, "%d%s", h12, h < 12 ? "a" : "p");
}
static int c_add_event(CStore *S, const CEvent *e)
{
    if (S->nev >= MAXEV) return -1; S->ev[S->nev] = *e; S->ev[S->nev].id = S->nextid++; return S->nev++;
}
static void c_del_event(CStore *S, int i) { if (i < 0 || i >= S->nev) return; memmove(&S->ev[i], &S->ev[i + 1], sizeof(CEvent) * (S->nev - i - 1)); S->nev--; }
static int c_add_rem(CStore *S, const CRem *r) { if (S->nrm >= MAXRM) return -1; S->rm[S->nrm] = *r; S->rm[S->nrm].id = S->nextid++; return S->nrm++; }
static void c_del_rem(CStore *S, int i) { if (i < 0 || i >= S->nrm) return; memmove(&S->rm[i], &S->rm[i + 1], sizeof(CRem) * (S->nrm - i - 1)); S->nrm--; }
static void c_clean(char *s) { for (; *s; s++) if (*s == '|' || *s == '\n' || *s == '\r') *s = '/'; }
static void c_demo(CStore *S, int today)
{
    CEvent e; CRem r; memset(S, 0, sizeof *S); S->nextid = 1; S->calvis[0] = S->calvis[1] = S->calvis[2] = S->calvis[3] = 1;
    memset(&e, 0, sizeof e); strcpy(e.title, "Team standup"); e.day = today; e.smin = 9 * 60 + 30; e.emin = 10 * 60; e.cal = 1; e.rep = 1; e.alert = 10; c_add_event(S, &e);
    memset(&e, 0, sizeof e); strcpy(e.title, "Lunch with Sam"); e.day = today; e.smin = 12 * 60 + 30; e.emin = 13 * 60 + 30; e.cal = 2; e.alert = 30; c_add_event(S, &e);
    memset(&e, 0, sizeof e); strcpy(e.title, "CS 110 lecture"); e.day = today + 1; e.smin = 14 * 60; e.emin = 15 * 60 + 15; e.cal = 1; e.rep = 2; e.alert = 15; c_add_event(S, &e);
    memset(&e, 0, sizeof e); strcpy(e.title, "Gym"); e.day = today + 2; e.smin = 18 * 60; e.emin = 19 * 60; e.cal = 0; e.alert = -1; c_add_event(S, &e);
    memset(&e, 0, sizeof e); strcpy(e.title, "Sister's birthday"); e.day = today + 4; e.allday = 1; e.cal = 3; e.rep = 4; e.alert = -1; c_add_event(S, &e);
    memset(&e, 0, sizeof e); strcpy(e.title, "SanpOS release"); e.day = today + 6; e.smin = 11 * 60; e.emin = 12 * 60; e.cal = 2; e.alert = 60; c_add_event(S, &e);
    memset(&r, 0, sizeof r); strcpy(r.title, "Submit MATH 104 homework"); r.day = today; r.tmin = 17 * 60; c_add_rem(S, &r);
    memset(&r, 0, sizeof r); strcpy(r.title, "Buy a USB stick for SanpOS tests"); r.day = today + 2; r.tmin = -1; c_add_rem(S, &r);
    memset(&r, 0, sizeof r); strcpy(r.title, "Back up ENVARC"); r.day = -1; r.tmin = -1; c_add_rem(S, &r);
}
/* text file store: one record per line */
static void c_save(const CStore *S, FILE *f)
{
    int i; fprintf(f, "SANPCAL1\nN|%d\nF|%d\nV|%d|%d|%d|%d\n", S->nextid, S->firstDow, S->calvis[0], S->calvis[1], S->calvis[2], S->calvis[3]);
    for (i = 0; i < S->nev; i++) { const CEvent *e = &S->ev[i]; fprintf(f, "E|%d|%s|%d|%d|%d|%d|%d|%d|%d|%s\n", e->id, e->title, e->day, e->smin, e->emin, e->allday, e->cal, e->rep, e->alert, e->notes); }
    for (i = 0; i < S->nrm; i++) { const CRem *r = &S->rm[i]; fprintf(f, "R|%d|%s|%d|%d|%d\n", r->id, r->title, r->day, r->tmin, r->done); }
}
static int c_split(char *line, char **f, int max) { int n = 0; f[n++] = line; for (; *line && n < max; line++) if (*line == '|') { *line = 0; f[n++] = line + 1; } return n; }
static int c_load(CStore *S, FILE *fp)
{
    char line[400], *f[16]; int n; memset(S, 0, sizeof *S); S->nextid = 1; S->calvis[0] = S->calvis[1] = S->calvis[2] = S->calvis[3] = 1;
    if (!fgets(line, sizeof line, fp) || strncmp(line, "SANPCAL1", 8)) return 0;
    while (fgets(line, sizeof line, fp))
    {
        int l = (int)strlen(line); while (l && (line[l - 1] == '\n' || line[l - 1] == '\r')) line[--l] = 0;
        n = c_split(line, f, 16);
        if (f[0][0] == 'N' && n >= 2) S->nextid = atoi(f[1]);
        else if (f[0][0] == 'F' && n >= 2) S->firstDow = atoi(f[1]) ? 1 : 0;
        else if (f[0][0] == 'V' && n >= 5) { int i; for (i = 0; i < 4; i++) S->calvis[i] = atoi(f[1 + i]); }
        else if (f[0][0] == 'E' && n >= 10 && S->nev < MAXEV) { CEvent *e = &S->ev[S->nev++]; memset(e, 0, sizeof *e); e->id = atoi(f[1]); snprintf(e->title, sizeof e->title, "%s", f[2]); e->day = atoi(f[3]); e->smin = atoi(f[4]); e->emin = atoi(f[5]); e->allday = atoi(f[6]); e->cal = atoi(f[7]) & 3; e->rep = atoi(f[8]); e->alert = atoi(f[9]); if (n >= 11) snprintf(e->notes, sizeof e->notes, "%s", f[10]); }
        else if (f[0][0] == 'R' && n >= 6 && S->nrm < MAXRM) { CRem *r = &S->rm[S->nrm++]; memset(r, 0, sizeof *r); r->id = atoi(f[1]); snprintf(r->title, sizeof r->title, "%s", f[2]); r->day = atoi(f[3]); r->tmin = atoi(f[4]); r->done = atoi(f[5]); }
    }
    return 1;
}


/* rounded box: soft corners everywhere (radius is scaled up so the whole UI feels round and modern) */
static void c_sq(Img *im, float x, float y, float w, float h, float r, u32 c, float a, u32 bc, float ba)
{
    float rr = r <= 0 ? 5.0f : r * 1.0f + 1.5f, mx = (w < h ? w : h) * 0.5f;
    if (rr > mx) rr = mx;
    wx_rrect(im, x, y, w, h, rr, c, a, bc, ba * 0.7f);
}
/* ---------------------------------------------------------------- rendering */
typedef struct { int x, y, w, h, kind, val, val2; } CHit;
enum { H_DAY = 1, H_EVENT, H_MINI, H_CAL, H_RCHECK, H_RROW, H_SLOT, H_BTN };
typedef struct { CHit h[1400]; int n; } CHits;
static void c_hit(CHits *H, int x, int y, int w, int h, int kind, int val, int val2)
{
    CHit *p; if (H->n >= 1400) return; p = &H->h[H->n++]; p->x = x; p->y = y; p->w = w; p->h = h; p->kind = kind; p->val = val; p->val2 = val2;
}
typedef struct { u32 fg, bg, sub; int today, nowmin, sel, dispDay; int dark, firstDow; } CView;      /* dispDay: any day of the displayed month/week */
static u32 c_tint(u32 base, const CView *v, float a) { return wx_mix(v->bg, base, a); }
#define SB_W 240
static int c_ox = 0;

/* ---- buttons drawn by the view itself (ids: 1 prev 2 next 3 today 4-7 Day Week Month Tasks 8 week start 9 new event 10 new task) */
static void c_btn(Img *im, TList *L, CHits *H, const CView *v, int x, int y, int w, int h, const char *s, int on, int id, int font)
{
    int ty = y + (h - (font == TF_SMALL ? 16 : 18)) / 2;
    if (on) wx_rrect(im, (float)x, (float)y, (float)w, (float)h, 6, wx_acc, 1.0f, 0, 0);
    else wx_rrect(im, (float)x, (float)y, (float)w, (float)h, 6, v->fg, 0.0f, v->fg, 0.30f);
    wx_text(L, x + w / 2, ty, font, TA_CENTER, on ? wx_on(wx_acc) : v->fg, 0, s);
    c_hit(H, x, y, w, h, H_BTN, id, 0);
}
static void c_link(Img *im, TList *L, CHits *H, const CView *v, int x, int y, int w, int h, const char *s, int id, int font, int act)
{
    wx_text(L, x + w / 2, y + (h - (font == TF_SMALL ? 16 : 18)) / 2, font, TA_CENTER, act ? v->fg : v->sub, 0, s);
    if (act == 1) wx_rrect(im, (float)x + 8, (float)y + h - 1, (float)w - 16, 3, 1.5f, wx_acc, 1.0f, 0, 0);
    c_hit(H, x, y, w, h, H_BTN, id, 0); (void)im;
}
static void c_toolbar(Img *im, TList *L, CHits *H, const CView *v, int right, int mode)
{
    static const char *VN[4] = { "Day", "Week", "Month", "Tasks" }; static const int VW[4] = { 52, 62, 68, 62 };
    int y = 10, x = right - 244, i;
    for (i = 0; i < 4; i++) { c_link(im, L, H, v, x, y, VW[i], 32, VN[i], 4 + i, TF_NORMAL, i == mode); x += VW[i]; }
    x = right - 244 - 14 - 112;
    c_link(im, L, H, v, x, y, 30, 32, "<", 1, TF_NORMAL, 2); c_link(im, L, H, v, x + 30, y, 52, 32, "Today", 3, TF_SMALL, 2); c_link(im, L, H, v, x + 82, y, 30, 32, ">", 2, TF_NORMAL, 2);
}
static int c_first_of_grid(const CView *v, int y, int m)         /* serial of the first cell of a month grid */
{
    int s1 = c_serial(y, m, 1), off = c_wday(s1) - v->firstDow; if (off < 0) off += 7; return s1 - off;
}
static void c_daynum(Img *im, TList *L, const CView *v, int cx, int cy, int num, int istoday, int dim, int align, int font)
{
    char b[8]; snprintf(b, sizeof b, "%d", num);
    if (istoday) { c_sq(im, (float)cx - 13, (float)cy - 3, 26, 24, 7, C_RED, 1.0f, 0, 0); wx_text(L, cx, cy, font, TA_CENTER, wx_on(wx_acc), 2, b); }
    else wx_text(L, cx, cy, font, align, dim ? v->sub : v->fg, 0, b);
}
static void c_sidebar(Img *im, const CStore *S, const CView *v, TList *L, CHits *H, int h)
{
    int y, m, d, i, x0 = c_ox + 14, mw = SB_W - 28, cw = mw / 7, rows, s, ty, k, idx[16], n; char b[64];
    wx_line(im, (float)c_ox + 3, 12, (float)c_ox + 3, (float)(h - 12), 1.0f, v->fg, 0.14f);
    c_btn(im, L, H, v, x0, 18, 104, 30, "New Event", 1, 9, TF_SMALL); c_btn(im, L, H, v, x0 + 108, 18, 104, 30, "New Task", 0, 10, TF_SMALL);
    c_civil(v->dispDay, &y, &m, &d);
    snprintf(b, sizeof b, "%s %d", C_MON[m - 1], y); wx_text(L, x0 + 4, 62, TF_NORMAL, TA_LEFT, v->fg, 2, b);
    ty = 98;
    for (i = 0; i < 7; i++) { char w[2] = { C_DAYS[(i + v->firstDow) % 7][0], 0 }; wx_text(L, x0 + i * cw + cw / 2, ty, TF_SMALL, TA_CENTER, v->sub, 0, w); }
    s = c_first_of_grid(v, y, m); { int first = c_serial(y, m, 1), off = first - s; rows = (off + c_dim(y, m) + 6) / 7; }
    for (k = 0; k < rows * 7; k++)
    {
        int day = s + k, yy, mm, dd, cx = x0 + (k % 7) * cw + cw / 2, cy = ty + 26 + (k / 7) * 28;
        c_civil(day, &yy, &mm, &dd);
        if (day == v->sel && day != v->today) wx_rrect(im, (float)cx - 12, (float)cy - 3, 24, 22, 8, wx_acc, 0.28f, wx_acc, 0.85f);
        c_daynum(im, L, v, cx, cy, dd, day == v->today, mm != m, TA_CENTER, TF_SMALL);
        c_hit(H, cx - cw / 2, cy - 4, cw, 28, H_MINI, day, 0);
    }
    ty += 26 + rows * 28 + 16;
    wx_text(L, x0 + 4, ty, TF_SMALL, TA_LEFT, v->sub, 2, "CALENDARS"); ty += 26;
    for (i = 0; i < 4; i++)
    {
        c_sq(im, (float)x0 + 7, (float)ty + 2, 14, 14, 4, C_CALC[i], S->calvis[i] ? 1.0f : 0.0f, 0, 0);
        if (!S->calvis[i]) c_sq(im, (float)x0 + 7, (float)ty + 2, 14, 14, 4, v->bg, 1.0f, C_CALC[i], 0.9f);
        wx_text(L, x0 + 30, ty, TF_NORMAL, TA_LEFT, v->fg, 0, C_CALN[i]);
        c_hit(H, c_ox + 8, ty - 3, SB_W - 16, 28, H_CAL, i, 0); ty += 30;
    }
    ty += 12; wx_text(L, x0 + 4, ty, TF_SMALL, TA_LEFT, v->sub, 2, "UPCOMING"); ty += 28;
    { int shown = 0, day;
      for (day = v->today; day < v->today + 30 && shown < 6 && ty < h - 96; day++)
      {
          n = c_events_on(S, day, idx, 16);
          for (i = 0; i < n && shown < 6 && ty < h - 96; i++)
          {
              const CEvent *e = &S->ev[idx[i]]; char tt[16]; int yy, mm, dd;
              c_sq(im, (float)x0, (float)ty + 8, 8, 8, 2, C_CALC[e->cal & 3], 1.0f, 0, 0);
              snprintf(b, sizeof b, "%.40s", e->title); wx_text(L, x0 + 16, ty, TF_NORMAL, TA_LEFT, v->fg, 0, b); wx_clip(L, SB_W - 56);
              c_civil(day, &yy, &mm, &dd); if (e->allday) strcpy(tt, "all-day"); else c_fmt_time(e->smin, tt);
              if (day == v->today) snprintf(b, sizeof b, "Today  %s", tt); else snprintf(b, sizeof b, "%.3s %d  %s", C_DAYS[c_wday(day)], dd, tt);
              wx_text(L, x0 + 16, ty + 22, TF_SMALL, TA_LEFT, v->sub, 0, b);
              c_hit(H, c_ox + 8, ty - 2, SB_W - 16, 46, H_EVENT, idx[i], day); ty += 50; shown++;
          }
      }
      if (!shown) wx_text(L, x0 + 4, ty, TF_SMALL, TA_LEFT, v->sub, 0, "Nothing coming up");
    }
    c_link(im, L, H, v, x0, h - 44, 212, 26, v->firstDow ? "Week starts Monday" : "Week starts Sunday", 8, TF_SMALL, 0);
}
static void c_month(Img *im, const CStore *S, const CView *v, TList *L, CHits *H, int W, int Hh)
{
    int x0 = 12, y0 = 8, gw = W - SB_W - x0 - 22, y, m, d, i, k, rows, s, top, cw, ch; char b[64];
    c_civil(v->dispDay, &y, &m, &d);
    snprintf(b, sizeof b, "%s %d", C_MON[m - 1], y); wx_text(L, x0 + 12, y0 + 8, TF_HUGE, TA_LEFT, v->fg, 2, b); c_toolbar(im, L, H, v, x0 + gw, 2);
    s = c_first_of_grid(v, y, m); { int first = c_serial(y, m, 1); rows = ((first - s) + c_dim(y, m) + 6) / 7; }
    top = y0 + 66; cw = gw / 7; ch = (Hh - top - 12 - 30) / rows;
    for (i = 0; i < 7; i++) { char wd[8]; int q; snprintf(wd, sizeof wd, "%.3s", C_DAYS[(i + v->firstDow) % 7]); for (q = 0; wd[q]; q++) if (wd[q] >= 97) wd[q] -= 32; wx_text(L, x0 + i * cw + 10, top, TF_SMALL, TA_LEFT, v->sub, 2, wd); }
    top += 28;
    for (k = 0; k < rows * 7; k++)
    {
        int day = s + k, yy, mm, dd, cx = x0 + (k % 7) * cw, cy = top + (k / 7) * ch, idx[40], n, maxp, j;
        c_civil(day, &yy, &mm, &dd);
        if (day == v->sel) wx_rrect(im, (float)cx + 2, (float)cy + 2, (float)cw - 4, (float)ch - 4, 4, wx_acc, 0.13f, 0, 0);
        wx_line(im, (float)cx, (float)cy, (float)(cx + cw), (float)cy, 1.0f, v->fg, 0.11f); wx_line(im, (float)cx, (float)cy, (float)cx, (float)(cy + ch), 1.0f, v->fg, 0.07f);
        c_daynum(im, L, v, cx + 20, cy + 6, dd, day == v->today, mm != m, TA_CENTER, TF_NORMAL);
        c_hit(H, cx, cy, cw, ch, H_DAY, day, 0);
        n = c_events_on(S, day, idx, 40); maxp = (ch - 40) / 22; if (maxp < 0) maxp = 0;
        for (j = 0; j < n && j < maxp; j++)
        {
            const CEvent *e = &S->ev[idx[j]]; int py = cy + 36 + j * 22; u32 col = C_CALC[e->cal & 3]; char tt[16], t2[72];
            if (e->allday) { c_sq(im, (float)cx + 5, (float)py, (float)cw - 10, 20, 4, col, 0.95f, 0, 0); wx_text(L, cx + 11, py + 2, TF_SMALL, TA_LEFT, 0xFFFFFF, 0, e->title); wx_clip(L, cw - 22); }
            else
            {
                wx_rrect(im, (float)cx + 5, (float)py, (float)cw - 10, 20, 3, col, v->dark ? 0.18f : 0.13f, 0, 0); wx_rrect(im, (float)cx + 5, (float)py + 2, 3, 16, 1.5f, col, 1.0f, 0, 0);
                c_fmt_short(e->smin, tt); snprintf(t2, sizeof t2, "%s %.40s", tt, e->title); wx_text(L, cx + 14, py + 2, TF_SMALL, TA_LEFT, v->fg, 0, t2); wx_clip(L, cw - 26);
            }
            c_hit(H, cx + 5, py, cw - 10, 20, H_EVENT, idx[j], day);
        }
        if (n > maxp && maxp >= 0) { snprintf(b, sizeof b, "%d more", n - maxp); wx_text(L, cx + 10, cy + 36 + maxp * 22, TF_SMALL, TA_LEFT, v->sub, 0, b); }
    }
}
static void c_week(Img *im, const CStore *S, const CView *v, TList *L, CHits *H, int W, int Hh, int ndays)
{
    int x0 = 12, y0 = 8, tl = 54, gx = x0 + tl, gw = W - SB_W - gx - 22, y, m, d, i, cw, start, top, hrs0 = 6, hrs1 = 23, nh, hh, adh = 30, nowy = -1, e0, k; char b[64];
    c_civil(v->dispDay, &y, &m, &d);
    if (ndays == 7) { int off = c_wday(v->dispDay) - v->firstDow; if (off < 0) off += 7; start = v->dispDay - off; } else start = v->dispDay;
    c_civil(start, &y, &m, &d); snprintf(b, sizeof b, "%s %d", C_MON[m - 1], y); wx_text(L, x0 + 12, y0 + 8, TF_HUGE, TA_LEFT, v->fg, 2, b); c_toolbar(im, L, H, v, gx + gw, ndays == 1 ? 0 : 1);
    cw = gw / ndays; top = y0 + 66;
    for (i = 0; i < ndays; i++)
    {
        int day = start + i, yy, mm, dd, cx = gx + i * cw; char nb[8];
        c_civil(day, &yy, &mm, &dd); snprintf(b, sizeof b, "%.3s", C_DAYS[c_wday(day)]);
        wx_text(L, cx + cw / 2 - 18, top, TF_SMALL, TA_CENTER, day == v->today ? C_RED : v->sub, 2, b);
        snprintf(nb, sizeof nb, "%d", dd);
        if (day == v->today) { c_sq(im, (float)cx + cw / 2 - 1, (float)top - 3, 26, 24, 7, C_RED, 1.0f, 0, 0); wx_text(L, cx + cw / 2 + 12, top + 1, TF_NORMAL, TA_CENTER, wx_on(wx_acc), 2, nb); }
        else wx_text(L, cx + cw / 2 + 12, top + 1, TF_NORMAL, TA_CENTER, v->fg, 0, nb);
        if (day == v->sel) c_sq(im, (float)cx + 2, (float)top - 4, (float)cw - 4, 28, 6, C_SEL, 0.12f, C_SEL, 0.5f);
        c_hit(H, cx, top - 4, cw, 30, H_DAY, day, 0);
    }
    top += 40;
    /* all-day row */
    wx_text(L, x0 + tl - 8, top + 5, TF_SMALL, TA_RIGHT, v->sub, 0, "all-day");
    for (i = 0; i < ndays; i++)
    {
        int day = start + i, idx[40], n, j, cx = gx + i * cw, row = 0;
        n = c_events_on(S, day, idx, 40);
        for (j = 0; j < n; j++) if (S->ev[idx[j]].allday && row < 1) { const CEvent *e = &S->ev[idx[j]]; c_sq(im, (float)cx + 3, (float)top + 2, (float)cw - 6, 24, 5, C_CALC[e->cal & 3], 0.95f, 0, 0); wx_text(L, cx + 9, top + 5, TF_SMALL, TA_LEFT, 0xFFFFFF, 0, e->title); wx_clip(L, cw - 18); c_hit(H, cx + 3, top + 2, cw - 6, 24, H_EVENT, idx[j], day); row++; }
    }
    top += adh; wx_line(im, (float)x0 + 8, (float)top, (float)(gx + gw), (float)top, 1.0f, v->fg, 0.14f);
    nh = hrs1 - hrs0; hh = (Hh - top - 14) / nh; if (hh < 20) hh = 20;
    for (k = 0; k <= nh; k++)
    {
        int yy2 = top + k * hh; char tb[12]; int hr = hrs0 + k, h12 = hr % 12; if (!h12) h12 = 12;
        wx_line(im, (float)gx, (float)yy2, (float)(gx + gw), (float)yy2, 1.0f, v->fg, 0.09f);
        if (k > 0 && k < nh) { snprintf(tb, sizeof tb, "%d %s", h12, hr < 12 ? "AM" : "PM"); wx_text(L, gx - 8, yy2 - 10, TF_SMALL, TA_RIGHT, v->sub, 0, tb); }
    }
    for (i = 0; i <= ndays; i++) wx_line(im, (float)(gx + i * cw), (float)top, (float)(gx + i * cw), (float)(top + nh * hh), 1.0f, v->fg, 0.09f);
    for (i = 0; i < ndays; i++)
    {
        int day = start + i, idx[40], n, j, cx = gx + i * cw;
        for (k = 0; k < nh; k++) c_hit(H, cx, top + k * hh, cw, hh, H_SLOT, day, (hrs0 + k) * 60);
        if (day == v->sel) c_sq(im, (float)cx + 1, (float)top, (float)cw - 1, (float)(nh * hh), 0, C_SEL, 0.05f, 0, 0);
        n = c_events_on(S, day, idx, 40);
        for (j = 0; j < n; j++)
        {
            const CEvent *e = &S->ev[idx[j]]; int a, bb, ey, eh; u32 col = C_CALC[e->cal & 3]; char tt[16], t2[80];
            if (e->allday) continue;
            a = e->smin < hrs0 * 60 ? hrs0 * 60 : e->smin; bb = e->emin > hrs1 * 60 ? hrs1 * 60 : e->emin; if (bb <= a) bb = a + 30; if (a >= hrs1 * 60) continue;
            ey = top + (a - hrs0 * 60) * hh / 60; eh = (bb - a) * hh / 60 - 2; if (eh < 22) eh = 22;
            wx_rrect(im, (float)cx + 3, (float)ey + 1, (float)cw - 6, (float)eh, 4, col, v->dark ? 0.24f : 0.16f, 0, 0); wx_rrect(im, (float)cx + 3, (float)ey + 3, 3, (float)eh - 4, 1.5f, col, 1.0f, 0, 0);
            wx_text(L, cx + 12, ey + 7, TF_SMALL, TA_LEFT, v->fg, 2, e->title); wx_clip(L, cw - 22);
            if (eh >= 50) { c_fmt_time(e->smin, tt); snprintf(t2, sizeof t2, "%s", tt); wx_text(L, cx + 12, ey + 26, TF_SMALL, TA_LEFT, v->sub, 0, t2); }
            c_hit(H, cx + 3, ey, cw - 6, eh, H_EVENT, idx[j], day);
        }
        if (day == v->today && v->nowmin >= hrs0 * 60 && v->nowmin < hrs1 * 60) nowy = top + (v->nowmin - hrs0 * 60) * hh / 60;
        if (day == v->today && nowy >= 0) { wx_line(im, (float)cx, (float)nowy, (float)(cx + cw), (float)nowy, 2.0f, C_RED, 1.0f); wx_disc(im, (float)cx, (float)nowy, 4.5f, C_RED, 1.0f, 2); { char tb[12]; c_fmt_short(v->nowmin, tb); } }
    }
    (void)e0;
}
static void c_reminders(Img *im, const CStore *S, const CView *v, TList *L, CHits *H, int W, int Hh)
{
    int x0 = 12, y0 = 8, y = y0 + 74, i, pass, total = 0, left = 0; char b[96]; int rw = W - SB_W - x0 - 34;
    for (i = 0; i < S->nrm; i++) { total++; if (!S->rm[i].done) left++; }
    wx_text(L, x0 + 12, y0 + 8, TF_HUGE, TA_LEFT, C_CALC[1], 2, "Tasks"); c_toolbar(im, L, H, v, W - SB_W - 22, 3);
    snprintf(b, sizeof b, "%d to do, %d completed", left, total - left); wx_text(L, x0 + 12 + 130, y0 + 22, TF_NORMAL, TA_LEFT, v->sub, 0, b);
    for (pass = 0; pass < 3; pass++)
    {
        const char *title = pass == 0 ? "Overdue and today" : (pass == 1 ? "Scheduled and anytime" : "Completed"); int any = 0;
        for (i = 0; i < S->nrm; i++)
        {
            const CRem *r = &S->rm[i]; int in = r->done ? (pass == 2) : (pass == 0 ? (r->day >= 0 && r->day <= v->today) : (pass == 1 && !(r->day >= 0 && r->day <= v->today)));
            if (r->done && pass != 2) in = 0; if (!in) continue;
            if (!any) { wx_text(L, x0 + 12, y, TF_NORMAL, TA_LEFT, v->fg, 2, title); y += 32; wx_line(im, (float)x0 + 12, (float)y - 6, (float)(x0 + rw), (float)y - 6, 1, v->fg, 0.12f); any = 1; }
            if (y > Hh - 40) break;
            wx_line(im, (float)x0 + 12, (float)y + 44, (float)(x0 + rw), (float)y + 44, 1.0f, v->fg, 0.09f);
            c_sq(im, (float)x0 + 13, (float)y + 2, 22, 22, 10, r->done ? C_CALC[1] : v->bg, 1.0f, C_CALC[1], 1.0f);
            if (r->done) { wx_line(im, (float)x0 + 19, (float)y + 12, (float)x0 + 23, (float)y + 16, 2.0f, 0xFFFFFF, 1); wx_line(im, (float)x0 + 23, (float)y + 16, (float)x0 + 30, (float)y + 7, 2.0f, 0xFFFFFF, 1); }
            wx_text(L, x0 + 46, y, TF_NORMAL, TA_LEFT, r->done ? v->sub : v->fg, 0, r->title); wx_clip(L, rw - 60);
            if (r->done) wx_line(im, (float)x0 + 46, (float)y + 11, (float)x0 + 46 + 8.0f * (float)strlen(r->title), (float)y + 11, 1.0f, v->sub, 0.9f);
            if (r->day >= 0) { int yy, mm, dd; char tt[16] = ""; c_civil(r->day, &yy, &mm, &dd); if (r->tmin >= 0) c_fmt_time(r->tmin, tt); snprintf(b, sizeof b, "%s %d %s", r->day == v->today ? "Today" : C_MON[mm - 1], dd, tt); if (r->day == v->today) snprintf(b, sizeof b, "Today %s", tt);
                wx_text(L, x0 + 46, y + 24, TF_SMALL, TA_LEFT, (!r->done && r->day < v->today) ? C_RED : v->sub, 0, b); }
            c_hit(H, x0 + 12, y - 2, 26, 30, H_RCHECK, i, 0); c_hit(H, x0 + 40, y - 2, rw - 28, 48, H_RROW, i, 0);
            y += 54;
        }
        if (any) y += 10;
    }
    if (!total) wx_text(L, x0 + 12, y, TF_NORMAL, TA_LEFT, v->sub, 0, "No tasks yet. Press New Task to add one.");
}
/* mode: 0 day 1 week 2 month 3 tasks */
static void c_render(Img *im, const CStore *S, const CView *v, int mode, TList *L, CHits *H)
{
    int i, n = im->w * im->h; H->n = 0; L->n = 0;
    (void)n; wx_glassbg(im, v->bg, wx_acc, v->dark);
    c_ox = im->w - SB_W; c_sidebar(im, S, v, L, H, im->h);
    if (mode == 2) c_month(im, S, v, L, H, im->w, im->h);
    else if (mode == 1) c_week(im, S, v, L, H, im->w, im->h, 7);
    else if (mode == 0) c_week(im, S, v, L, H, im->w, im->h, 1);
    else c_reminders(im, S, v, L, H, im->w, im->h);
}
/* bilinear enlargement of the 1x drawing to the final window size */
static void c_upscale(const Img *a, Img *b)
{
    int x, y;
    for (y = 0; y < b->h; y++)
    {
        float fy = (y + 0.5f) * a->h / b->h - 0.5f; int y0 = (int)floorf(fy), y1 = y0 + 1; float ty = fy - y0;
        if (y0 < 0) { y0 = 0; ty = 0; } if (y1 >= a->h) y1 = a->h - 1; if (y0 >= a->h) y0 = a->h - 1;
        for (x = 0; x < b->w; x++)
        {
            float fx = (x + 0.5f) * a->w / b->w - 0.5f; int x0 = (int)floorf(fx), x1 = x0 + 1; float tx = fx - x0; u32 top, bot;
            if (x0 < 0) { x0 = 0; tx = 0; } if (x1 >= a->w) x1 = a->w - 1; if (x0 >= a->w) x0 = a->w - 1;
            top = wx_mix(a->p[y0 * a->w + x0], a->p[y0 * a->w + x1], tx); bot = wx_mix(a->p[y1 * a->w + x0], a->p[y1 * a->w + x1], tx);
            b->p[y * b->w + x] = wx_mix(top, bot, ty);
        }
    }
}
#endif
