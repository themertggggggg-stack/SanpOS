/* SanpOS Calendar 1.0 - calendar and tasks for SanpOS (Zune / MUI), month / week / day views.
   One self-contained program: carries its own icon, follows the Zune colour preferences (light / dark),
   shows the busy pointer while it loads or saves. Data lives in ENVARC:SanpOS/Calendar.dat. All code is original. */
#include <exec/types.h>
#include <exec/memory.h>
#include <exec/io.h>
#include <devices/timer.h>
#include <dos/dos.h>
#include <libraries/mui.h>
#include <intuition/intuition.h>
#include <intuition/classes.h>
#include <intuition/classusr.h>
#include <graphics/rastport.h>
#include <graphics/text.h>
#include <graphics/rpattr.h>
#include <utility/tagitem.h>
#include <cybergraphx/cybergraphics.h>
#include <clib/alib_protos.h>
#include <proto/exec.h>
#include <proto/dos.h>
#include <proto/intuition.h>
#include <proto/graphics.h>
#include <proto/utility.h>
#include <proto/cybergraphics.h>
#include <proto/muimaster.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include "selficon.h"
#include "calendar_icon.h"
#include "cal_core.h"

#ifndef XGET
#define XGET(o, a) ({ IPTR x__ = 0; GetAttr((a), (o), &x__); x__; })
#endif
#ifndef CheckMark
#define CheckMark(sel) ImageObject, ImageButtonFrame, MUIA_Image_Spec, MUII_CheckMark, MUIA_Image_FreeVert, TRUE, MUIA_Selected, sel, MUIA_Background, MUII_ButtonBack, MUIA_ShowSelState, FALSE, MUIA_InputMode, MUIV_InputMode_Toggle, End
#endif
#define DATFILE "ENVARC:SanpOS/Calendar.dat"
#define MUIM_CV_Tick 0x80428801

static Object *app, *win, *view, *cycView, *cycFirst, *bPrev, *bNext, *bToday, *bNewEv, *bNewRm;
static Object *wEv, *sTitle, *sDate, *sStart, *sEnd, *sNotes, *kAll, *cCal, *cRep, *cAlert, *tEvErr, *bEvSave, *bEvDel, *bEvCancel;
static Object *wRm, *rTitle, *rDate, *rTime, *tRmErr, *bRmSave, *bRmDel, *bRmCancel;
static Object *wAl, *tAlert, *bAlOK, *bAlSnooze;
static struct MUI_CustomClass *ViewClass;
static CStore S;
static int gMode = 2, gDisp, gSel, gToday, gNow, gEditEv = -1, gEditRm = -1, gEditDay, gEditMin;
static int gAct, gActIdx, gActDay, gActMin, gActDbl;
static char gAlertText[400];
static int gFired[2][256], gNFired;
enum { A_NONE, A_BTN, A_DAY, A_EVENT, A_NEWEV, A_NEWRM_EDIT, A_RCHECK, A_RROW };
enum { ID_PREV = 1, ID_NEXT, ID_TODAY, ID_VIEW, ID_NEWEV, ID_NEWRM, ID_FIRST, ID_EVSAVE, ID_EVDEL, ID_EVCANCEL, ID_RMSAVE, ID_RMDEL, ID_RMCANCEL, ID_ALOK, ID_ALSNOOZE, ID_VIEWACT };
static const char *VIEWS[] = { "Day", "Week", "Month", "Tasks", NULL };
static const char *FIRSTS[] = { "Week starts Sunday", "Week starts Monday", NULL };
static const char *CALS[] = { "Personal", "Work", "Study", "Birthdays", NULL };       /* cycle entries must end with NULL */
static const char *REPS[] = { "Never", "Every day", "Every week", "Every month", "Every year", NULL };
static const char *ALERTS[] = { "None", "At time of event", "5 minutes before", "10 minutes before", "15 minutes before", "30 minutes before", "1 hour before", "1 day before", NULL };
static const int ALVAL[] = { -1, 0, 5, 10, 15, 30, 60, 1440 };

/* ------------------------------------------------------------------ time, storage */
static void Now(void)
{
    struct DateStamp ds; DateStamp(&ds);
    gToday = ds.ds_Days + 2922;          /* AROS days count from 1978-01-01 */
    gNow = ds.ds_Minute;
}
static void Busy(int on) { if (app) SetAttrs(app, MUIA_Application_Sleep, on ? TRUE : FALSE, TAG_DONE); }
static void SaveAll(void)
{
    FILE *f; BPTR l; Busy(1);
    l = CreateDir("ENVARC:SanpOS"); if (l) UnLock(l);
    f = fopen(DATFILE, "w"); if (f) { c_save(&S, f); fclose(f); }
    Busy(0);
}
static void LoadAll(void)
{
    FILE *f = fopen(DATFILE, "r"); int ok = 0;
    Busy(1);
    if (f) { ok = c_load(&S, f); fclose(f); }
    if (!ok)
    {
        CEvent e; memset(&S, 0, sizeof S); S.nextid = 1; S.calvis[0] = S.calvis[1] = S.calvis[2] = S.calvis[3] = 1;
        memset(&e, 0, sizeof e); strcpy(e.title, "Welcome to SanpOS Calendar"); e.day = gToday; e.allday = 1; e.cal = 1; e.alert = -1; c_add_event(&S, &e);
    }
    Busy(0);
}

/* ------------------------------------------------------------------ parsing */
static int ParseDate(const char *s, int *day)
{
    int y, m, d; if (!s || sscanf(s, " %d-%d-%d", &y, &m, &d) != 3) return 0;
    if (y < 1970 || y > 2200 || m < 1 || m > 12 || d < 1 || d > c_dim(y, m)) return 0;
    *day = c_serial(y, m, d); return 1;
}
static int ParseTime(const char *s, int *mins)
{
    int h = 0, m = 0; const char *p = s;
    while (*p == ' ') p++;
    if (*p < '0' || *p > '9') return 0;
    while (*p >= '0' && *p <= '9') h = h * 10 + (*p++ - '0');
    if (*p == ':' || *p == '.') { p++; while (*p >= '0' && *p <= '9') m = m * 10 + (*p++ - '0'); }
    while (*p == ' ') p++;
    if (*p == 'p' || *p == 'P') { if (h < 12) h += 12; } else if (*p == 'a' || *p == 'A') { if (h == 12) h = 0; }
    if (h > 23 || m > 59) return 0;
    *mins = h * 60 + m; return 1;
}
static void FmtDate(int day, char *o) { int y, m, d; c_civil(day, &y, &m, &d); snprintf(o, 16, "%04d-%02d-%02d", y, m, d); }
static void FmtHM(int mins, char *o) { snprintf(o, 8, "%02d:%02d", mins / 60, mins % 60); }
static const char *Str(Object *o) { STRPTR s = (STRPTR)XGET(o, MUIA_String_Contents); return s ? (const char *)s : ""; }
static void SetStr(Object *o, const char *s) { SetAttrs(o, MUIA_String_Contents, (IPTR)s, TAG_DONE); }

/* ------------------------------------------------------------------ the calendar view (custom MUI class) */
struct ViewData
{
    struct MUI_EventHandlerNode ehn; int have;
    u32 *px, *px2; unsigned char *rgb; int cap, cap1;
    CHits hits; ULONG lsec, lmic; int lastKind, lastVal;
};
static void Redraw(void) { if (view) MUI_Redraw(view, MADF_DRAWOBJECT); }
static u32 PenRGB(Object *obj, int pen, u32 def)
{
    ULONG rgb[3]; struct Screen *scr = _screen(obj);
    if (!scr || !scr->ViewPort.ColorMap) return def;
    GetRGB32(scr->ViewPort.ColorMap, _pens(obj)[pen], 1, rgb);
    return ((rgb[0] >> 24) << 16) | ((rgb[1] >> 24) << 8) | (rgb[2] >> 24);
}
static void ViewPaint(Object *obj, struct ViewData *d)
{
    struct RastPort *rp = _rp(obj); int x = _mleft(obj), y = _mtop(obj), w = _mwidth(obj), h = _mheight(obj), i, n = w * h;
    static TList L; CView v; Img im; u32 fg, bg; int lf, lb;
    int lw, lh, n1; Img big;
    if (!rp || w < 400 || h < 300) return;
    lw = (int)(w / C_UI); lh = (int)(h / C_UI); n1 = lw * lh;
    if (n > d->cap || n1 > d->cap1)
    {
        if (d->px) FreeVec(d->px); if (d->px2) FreeVec(d->px2); if (d->rgb) FreeVec(d->rgb);
        d->cap = n; d->cap1 = n1; d->px = AllocVec(n1 * 4, MEMF_ANY); d->px2 = AllocVec(n * 4, MEMF_ANY); d->rgb = AllocVec(n * 3, MEMF_ANY);
        if (!d->px || !d->px2 || !d->rgb) { d->cap = d->cap1 = 0; return; }
    }
    DoMethod(obj, MUIM_DrawBackground, x, y, w, h, 0, 0, 0);
    ReadPixelArray(d->rgb, 0, 0, w * 3, rp, x, y, w, h, RECTFMT_RGB);
    bg = ((u32)d->rgb[((h / 2) * w + w - 6) * 3] << 16) | ((u32)d->rgb[((h / 2) * w + w - 6) * 3 + 1] << 8) | d->rgb[((h / 2) * w + w - 6) * 3 + 2];
    fg = PenRGB(obj, MPEN_TEXT, 0x000000);
    lf = ((fg >> 16) & 255) + ((fg >> 8) & 255) + (fg & 255); lb = ((bg >> 16) & 255) + ((bg >> 8) & 255) + (bg & 255);
    if ((lf > lb ? lf - lb : lb - lf) < 200) fg = lb > 384 ? 0x1C1C20 : 0xF0F0F4;
    { struct Screen *scr = _screen(obj); struct DrawInfo *dri = scr ? GetScreenDrawInfo(scr) : NULL;           /* the Zune accent */
      if (dri) { ULONG a[3]; if (scr->ViewPort.ColorMap) { GetRGB32(scr->ViewPort.ColorMap, dri->dri_Pens[FILLPEN], 1, a); wx_acc = ((a[0] >> 24) << 16) | ((a[1] >> 24) << 8) | (a[2] >> 24); } FreeScreenDrawInfo(scr, dri); } }
    v.fg = fg; v.bg = bg; v.dark = lb < 384; v.sub = wx_mix(bg, fg, 0.55f); v.today = gToday; v.nowmin = gNow; v.sel = gSel; v.dispDay = gDisp; v.firstDow = S.firstDow;
    im.p = d->px; im.w = lw; im.h = lh;
    c_render(&im, &S, &v, gMode, &L, &d->hits);
    big.p = d->px2; big.w = w; big.h = h;
    c_upscale(&im, &big);                               /* drawing: 1.3x bigger */
    wx_faces = WXFACES_L;
    wx_draw_list_s(&big, &L, C_UI);                     /* text: drawn at full size with the bigger font */
    for (i = 0; i < n; i++) { u32 c = d->px2[i]; d->rgb[i * 3] = (unsigned char)(c >> 16); d->rgb[i * 3 + 1] = (unsigned char)(c >> 8); d->rgb[i * 3 + 2] = (unsigned char)c; }
    WritePixelArray(d->rgb, 0, 0, w * 3, rp, x, y, w, h, RECTFMT_RGB);
}
BOOPSI_DISPATCHER(IPTR, ViewDispatch, cl, obj, msg)
{
    struct ViewData *d;
    switch (msg->MethodID)
    {
    case OM_NEW:
        obj = (Object *)DoSuperMethodA(cl, obj, msg);
        if (obj) { d = INST_DATA(cl, obj); memset(d, 0, sizeof *d); }
        return (IPTR)obj;
    case OM_DISPOSE:
        d = INST_DATA(cl, obj);
        if (d->px) FreeVec(d->px); if (d->px2) FreeVec(d->px2); if (d->rgb) FreeVec(d->rgb);
        break;
    case MUIM_AskMinMax:
    {
        struct MUIP_AskMinMax *m = (struct MUIP_AskMinMax *)msg;
        DoSuperMethodA(cl, obj, msg);
        m->MinMaxInfo->MinWidth += 1140; m->MinMaxInfo->DefWidth += 1240; m->MinMaxInfo->MaxWidth = MUI_MAXMAX;
        m->MinMaxInfo->MinHeight += 720; m->MinMaxInfo->DefHeight += 840; m->MinMaxInfo->MaxHeight = MUI_MAXMAX;
        return 0;
    }
    case MUIM_Setup:
        if (!DoSuperMethodA(cl, obj, msg)) return FALSE;
        d = INST_DATA(cl, obj);
        d->ehn.ehn_Priority = 0; d->ehn.ehn_Flags = 0; d->ehn.ehn_Object = obj; d->ehn.ehn_Class = cl; d->ehn.ehn_Events = IDCMP_MOUSEBUTTONS;
        DoMethod(_win(obj), MUIM_Window_AddEventHandler, (IPTR)&d->ehn); d->have = 1;
        return TRUE;
    case MUIM_Cleanup:
        d = INST_DATA(cl, obj);
        if (d->have) { DoMethod(_win(obj), MUIM_Window_RemEventHandler, (IPTR)&d->ehn); d->have = 0; }
        break;
    case MUIM_Draw:
    {
        struct MUIP_Draw *dm = (struct MUIP_Draw *)msg; IPTR r;
        d = INST_DATA(cl, obj);
        r = DoSuperMethodA(cl, obj, msg);
        if (dm->flags & MADF_DRAWOBJECT) ViewPaint(obj, d);
        return r;
    }
    case MUIM_HandleEvent:
    {
        struct MUIP_HandleEvent *he = (struct MUIP_HandleEvent *)msg; struct IntuiMessage *im = he->imsg; int mx, my, i, best = -1;
        d = INST_DATA(cl, obj);
        if (!im || im->Class != IDCMP_MOUSEBUTTONS || im->Code != SELECTDOWN) return 0;
        mx = (int)((im->MouseX - _mleft(obj)) / C_UI); my = (int)((im->MouseY - _mtop(obj)) / C_UI);
        if (mx < 0 || my < 0 || mx >= (int)(_mwidth(obj) / C_UI) || my >= (int)(_mheight(obj) / C_UI)) return 0;
        /* later hits sit on top of earlier ones: events beat cells */
        for (i = 0; i < d->hits.n; i++) { CHit *h = &d->hits.h[i]; if (mx >= h->x && mx < h->x + h->w && my >= h->y && my < h->y + h->h) { if (best < 0 || h->kind == H_EVENT || h->kind == H_RCHECK || h->kind == H_CAL || h->kind == H_BTN || (h->kind != H_DAY && h->kind != H_SLOT && d->hits.h[best].kind == H_DAY) || (d->hits.h[best].kind == H_SLOT && h->kind != H_DAY)) best = i; } }
        if (best < 0) return 0;
        {
            CHit *h = &d->hits.h[best]; int dbl = (d->lastKind == h->kind && d->lastVal == h->val && DoubleClick(d->lsec, d->lmic, im->Seconds, im->Micros));
            d->lsec = im->Seconds; d->lmic = im->Micros; d->lastKind = h->kind; d->lastVal = h->val;
            gActDbl = dbl; gActDay = h->val; gActIdx = h->val; gActMin = h->val2;
            switch (h->kind)
            {
            case H_DAY: gAct = dbl ? A_NEWEV : A_DAY; gActMin = 9 * 60; break;
            case H_SLOT: gAct = dbl ? A_NEWEV : A_DAY; break;
            case H_MINI: gAct = A_DAY; gActMin = -1; break;
            case H_EVENT: gAct = A_EVENT; gActDay = h->val2; break;
            case H_BTN: gAct = A_BTN; break;
            case H_CAL: S.calvis[h->val & 3] ^= 1; SaveAll(); Redraw(); return MUI_EventHandlerRC_Eat;
            case H_RCHECK: gAct = A_RCHECK; break;
            case H_RROW: gAct = A_RROW; break;
            default: return 0;
            }
            if (h->kind == H_MINI) gAct = A_DAY, gActDbl = -1;       /* mini month: also moves the shown month */
            DoMethod(app, MUIM_Application_ReturnID, ID_VIEWACT);
            return MUI_EventHandlerRC_Eat;
        }
    }
    }
    return DoSuperMethodA(cl, obj, msg);
}
BOOPSI_DISPATCHER_END

/* ------------------------------------------------------------------ editors */
static void OpenEvEditor(int idx, int day, int smin)
{
    char b[16]; CEvent e;
    gEditEv = idx;
    if (idx >= 0) e = S.ev[idx];
    else { memset(&e, 0, sizeof e); e.day = day; e.smin = smin >= 0 ? smin : 9 * 60; e.emin = e.smin + 60; if (e.emin > 1439) e.emin = 1439; e.cal = 1; e.alert = 15; }
    SetStr(sTitle, e.title); FmtDate(e.day, b); SetStr(sDate, b); FmtHM(e.smin, b); SetStr(sStart, b); FmtHM(e.emin, b); SetStr(sEnd, b);
    SetStr(sNotes, e.notes); SetAttrs(kAll, MUIA_Selected, e.allday ? TRUE : FALSE, TAG_DONE);
    SetAttrs(cCal, MUIA_Cycle_Active, e.cal, TAG_DONE); SetAttrs(cRep, MUIA_Cycle_Active, e.rep, TAG_DONE);
    { int i, a = 0; for (i = 0; i < 8; i++) if (ALVAL[i] == e.alert) a = i; SetAttrs(cAlert, MUIA_Cycle_Active, a, TAG_DONE); }
    SetAttrs(tEvErr, MUIA_Text_Contents, (IPTR)"", TAG_DONE);
    SetAttrs(bEvDel, MUIA_Disabled, idx < 0 ? TRUE : FALSE, TAG_DONE);
    SetAttrs(wEv, MUIA_Window_Title, (IPTR)(idx >= 0 ? "Edit Event" : "New Event"), MUIA_Window_Open, TRUE, TAG_DONE);
    DoMethod(wEv, MUIM_Window_ToFront); SetAttrs(wEv, MUIA_Window_ActiveObject, (IPTR)sTitle, TAG_DONE);
}
static int SaveEvEditor(void)
{
    CEvent e; int day, a, b2;
    memset(&e, 0, sizeof e);
    snprintf(e.title, sizeof e.title, "%s", Str(sTitle)); if (!e.title[0]) strcpy(e.title, "New Event");
    if (!ParseDate(Str(sDate), &day)) { SetAttrs(tEvErr, MUIA_Text_Contents, (IPTR)"Date must look like 2026-11-24", TAG_DONE); return 0; }
    e.allday = XGET(kAll, MUIA_Selected) ? 1 : 0;
    if (!e.allday)
    {
        if (!ParseTime(Str(sStart), &a) || !ParseTime(Str(sEnd), &b2)) { SetAttrs(tEvErr, MUIA_Text_Contents, (IPTR)"Times look like 14:30 or 2:30pm", TAG_DONE); return 0; }
        if (b2 <= a) b2 = a + 30 > 1439 ? 1439 : a + 30;
        e.smin = a; e.emin = b2;
    }
    e.day = day; e.cal = (int)XGET(cCal, MUIA_Cycle_Active); e.rep = (int)XGET(cRep, MUIA_Cycle_Active); e.alert = ALVAL[XGET(cAlert, MUIA_Cycle_Active) & 7];
    snprintf(e.notes, sizeof e.notes, "%s", Str(sNotes)); c_clean(e.title); c_clean(e.notes);
    if (gEditEv >= 0) { e.id = S.ev[gEditEv].id; S.ev[gEditEv] = e; } else c_add_event(&S, &e);
    gSel = gDisp = day; SaveAll(); return 1;
}
static void OpenRmEditor(int idx)
{
    char b[16]; gEditRm = idx;
    if (idx >= 0) { const CRem *r = &S.rm[idx]; SetStr(rTitle, r->title); if (r->day >= 0) { FmtDate(r->day, b); SetStr(rDate, b); } else SetStr(rDate, ""); if (r->tmin >= 0) { FmtHM(r->tmin, b); SetStr(rTime, b); } else SetStr(rTime, ""); }
    else { SetStr(rTitle, ""); FmtDate(gSel, b); SetStr(rDate, b); SetStr(rTime, ""); }
    SetAttrs(tRmErr, MUIA_Text_Contents, (IPTR)"", TAG_DONE);
    SetAttrs(bRmDel, MUIA_Disabled, idx < 0 ? TRUE : FALSE, TAG_DONE);
    SetAttrs(wRm, MUIA_Window_Title, (IPTR)(idx >= 0 ? "Edit Task" : "New Task"), MUIA_Window_Open, TRUE, TAG_DONE);
    DoMethod(wRm, MUIM_Window_ToFront); SetAttrs(wRm, MUIA_Window_ActiveObject, (IPTR)rTitle, TAG_DONE);
}
static int SaveRmEditor(void)
{
    CRem r; memset(&r, 0, sizeof r); r.day = -1; r.tmin = -1;
    snprintf(r.title, sizeof r.title, "%s", Str(rTitle)); if (!r.title[0]) strcpy(r.title, "New Task"); c_clean(r.title);
    if (Str(rDate)[0] && !ParseDate(Str(rDate), &r.day)) { SetAttrs(tRmErr, MUIA_Text_Contents, (IPTR)"Date must look like 2026-11-24 (or empty)", TAG_DONE); return 0; }
    if (Str(rTime)[0] && !ParseTime(Str(rTime), &r.tmin)) { SetAttrs(tRmErr, MUIA_Text_Contents, (IPTR)"Time looks like 14:30 or 2:30pm (or empty)", TAG_DONE); return 0; }
    if (r.day < 0) r.tmin = -1;
    if (gEditRm >= 0) { r.id = S.rm[gEditRm].id; r.done = S.rm[gEditRm].done; S.rm[gEditRm] = r; } else c_add_rem(&S, &r);
    SaveAll(); return 1;
}

/* ------------------------------------------------------------------ alerts */
static int WasFired(int id, int day) { int i; for (i = 0; i < gNFired; i++) if (gFired[0][i] == id && gFired[1][i] == day) return 1; return 0; }
static void MarkFired(int id, int day) { if (gNFired < 256) { gFired[0][gNFired] = id; gFired[1][gNFired] = day; gNFired++; } }
static void AddAlert(const char *what, const char *title, int when)
{
    char t[16] = "", line[140]; if (when >= 0) c_fmt_time(when, t);
    snprintf(line, sizeof line, "%s: %s %s\n", what, title, t);
    if (strlen(gAlertText) + strlen(line) < sizeof gAlertText - 2) strcat(gAlertText, line);
}
static void CheckAlerts(void)
{
    int i, day, abs; abs = gToday * 1440 + gNow;
    gAlertText[0] = 0;
    for (i = 0; i < S.nev; i++)
    {
        const CEvent *e = &S.ev[i]; if (e->alert < 0 || !S.calvis[e->cal & 3]) continue;
        for (day = gToday - 1; day <= gToday + 1; day++)
        {
            int start, fire; if (!c_occurs(e, day)) continue;
            start = e->allday ? 9 * 60 : e->smin; fire = day * 1440 + start - (e->allday ? 0 : e->alert);
            if (abs >= fire && abs < fire + 10 && !WasFired(e->id, day)) { MarkFired(e->id, day); AddAlert(e->alert == 0 || e->allday ? "Now" : "Soon", e->title, e->allday ? -1 : e->smin); }
        }
    }
    for (i = 0; i < S.nrm; i++)
    {
        const CRem *r = &S.rm[i]; int at;
        if (r->done || r->day < 0 || r->day > gToday) continue;
        at = r->day * 1440 + (r->tmin >= 0 ? r->tmin : 9 * 60);
        if (abs >= at && abs < at + 60 * 24 && !WasFired(r->id, r->day + 100000)) { MarkFired(r->id, r->day + 100000); AddAlert("Task", r->title, r->tmin); }
    }
    if (gAlertText[0] && wAl)
    {
        DisplayBeep(NULL);
        SetAttrs(tAlert, MUIA_Text_Contents, (IPTR)gAlertText, TAG_DONE);
        SetAttrs(wAl, MUIA_Window_Open, TRUE, TAG_DONE); DoMethod(wAl, MUIM_Window_ToFront);
    }
}

static void Step(int dir)
{
    int y, m, d;
    if (gMode == 2) { c_civil(gDisp, &y, &m, &d); m += dir; if (m < 1) { m = 12; y--; } if (m > 12) { m = 1; y++; } if (d > c_dim(y, m)) d = c_dim(y, m); gDisp = c_serial(y, m, d); }
    else if (gMode == 1) gDisp += 7 * dir;
    else gDisp += dir;
    gSel = gDisp;
}

/* ------------------------------------------------------------------ main */
int main(int argc, char **argv)
{
    struct MsgPort *tp = NULL; struct timerequest *tr = NULL; ULONG tsig = 0, sigs = 0; int running = 1, tOpen = 0, lastMin = -1;
    if (argc > 1 && argv && argv[1] && strcmp(argv[1], "--icon") == 0)
    { SelfIcon_Ensure(icon_png, icon_png_len, icon_sel_png, icon_sel_png_len); return 0; }
    SelfIcon_Ensure(icon_png, icon_png_len, icon_sel_png, icon_sel_png_len);
    Now(); gDisp = gSel = gToday;
    ViewClass = MUI_CreateCustomClass(NULL, MUIC_Area, NULL, sizeof(struct ViewData), (APTR)ViewDispatch);
    if (!ViewClass) return 20;
    app = ApplicationObject,
        MUIA_Application_Title, (IPTR)"SanpOS Calendar", MUIA_Application_Version, (IPTR)"$VER: SanpOS Calendar 1.0",
        MUIA_Application_Description, (IPTR)"Calendar and tasks", MUIA_Application_Base, (IPTR)"SANPOSCALENDAR",
        SubWindow, win = WindowObject,
            MUIA_Window_Title, (IPTR)"SanpOS Calendar", MUIA_Window_ID, MAKE_ID('C','A','L','1'),
            WindowContents, VGroup,
                Child, view = NewObject(ViewClass->mcc_Class, NULL, TAG_DONE),
            End,
        End,
        SubWindow, wEv = WindowObject,
            MUIA_Window_Title, (IPTR)"New Event", MUIA_Window_ID, MAKE_ID('C','A','E','V'),
            WindowContents, VGroup,
                Child, ColGroup(2),
                    Child, Label2("Title"), Child, sTitle = StringObject, StringFrame, MUIA_String_MaxLen, 46, MUIA_CycleChain, 1, End,
                    Child, Label2("Date"), Child, sDate = StringObject, StringFrame, MUIA_String_MaxLen, 12, MUIA_CycleChain, 1, End,
                    Child, Label2("All-day"), Child, HGroup, Child, kAll = CheckMark(FALSE), Child, HSpace(0), End,
                    Child, Label2("Starts"), Child, sStart = StringObject, StringFrame, MUIA_String_MaxLen, 10, MUIA_CycleChain, 1, End,
                    Child, Label2("Ends"), Child, sEnd = StringObject, StringFrame, MUIA_String_MaxLen, 10, MUIA_CycleChain, 1, End,
                    Child, Label2("Calendar"), Child, cCal = CycleObject, MUIA_Cycle_Entries, (IPTR)CALS, MUIA_CycleChain, 1, End,
                    Child, Label2("Repeat"), Child, cRep = CycleObject, MUIA_Cycle_Entries, (IPTR)REPS, MUIA_CycleChain, 1, End,
                    Child, Label2("Alert"), Child, cAlert = CycleObject, MUIA_Cycle_Entries, (IPTR)ALERTS, MUIA_CycleChain, 1, End,
                    Child, Label2("Notes"), Child, sNotes = StringObject, StringFrame, MUIA_String_MaxLen, 90, MUIA_CycleChain, 1, End,
                End,
                Child, tEvErr = TextObject, MUIA_Text_PreParse, (IPTR)"\33c", MUIA_Text_Contents, (IPTR)"", End,
                Child, HGroup, Child, bEvSave = SimpleButton("_Save"), Child, bEvDel = SimpleButton("_Delete"), Child, bEvCancel = SimpleButton("_Cancel"), End,
            End,
        End,
        SubWindow, wRm = WindowObject,
            MUIA_Window_Title, (IPTR)"New Task", MUIA_Window_ID, MAKE_ID('C','A','R','M'),
            WindowContents, VGroup,
                Child, ColGroup(2),
                    Child, Label2("Task"), Child, rTitle = StringObject, StringFrame, MUIA_String_MaxLen, 60, MUIA_CycleChain, 1, End,
                    Child, Label2("Date"), Child, rDate = StringObject, StringFrame, MUIA_String_MaxLen, 12, MUIA_CycleChain, 1, End,
                    Child, Label2("Time"), Child, rTime = StringObject, StringFrame, MUIA_String_MaxLen, 10, MUIA_CycleChain, 1, End,
                End,
                Child, tRmErr = TextObject, MUIA_Text_PreParse, (IPTR)"\33c", MUIA_Text_Contents, (IPTR)"", End,
                Child, HGroup, Child, bRmSave = SimpleButton("_Save"), Child, bRmDel = SimpleButton("_Delete"), Child, bRmCancel = SimpleButton("_Cancel"), End,
            End,
        End,
        SubWindow, wAl = WindowObject,
            MUIA_Window_Title, (IPTR)"Calendar alert", MUIA_Window_ID, MAKE_ID('C','A','A','L'),
            WindowContents, VGroup,
                Child, tAlert = TextObject, TextFrame, MUIA_Text_PreParse, (IPTR)"\33c", MUIA_Text_Contents, (IPTR)"", End,
                Child, HGroup, Child, bAlSnooze = SimpleButton("Snooze 5 minutes"), Child, bAlOK = SimpleButton("OK"), End,
            End,
        End,
    End;
    if (!app) { MUI_DeleteCustomClass(ViewClass); return 20; }
    DoMethod(win, MUIM_Notify, MUIA_Window_CloseRequest, TRUE, app, 2, MUIM_Application_ReturnID, MUIV_Application_ReturnID_Quit);
    DoMethod(wEv, MUIM_Notify, MUIA_Window_CloseRequest, TRUE, app, 2, MUIM_Application_ReturnID, ID_EVCANCEL);
    DoMethod(wRm, MUIM_Notify, MUIA_Window_CloseRequest, TRUE, app, 2, MUIM_Application_ReturnID, ID_RMCANCEL);
    DoMethod(wAl, MUIM_Notify, MUIA_Window_CloseRequest, TRUE, app, 2, MUIM_Application_ReturnID, ID_ALOK);
    DoMethod(bEvSave, MUIM_Notify, MUIA_Pressed, FALSE, app, 2, MUIM_Application_ReturnID, ID_EVSAVE);
    DoMethod(bEvDel, MUIM_Notify, MUIA_Pressed, FALSE, app, 2, MUIM_Application_ReturnID, ID_EVDEL);
    DoMethod(bEvCancel, MUIM_Notify, MUIA_Pressed, FALSE, app, 2, MUIM_Application_ReturnID, ID_EVCANCEL);
    DoMethod(bRmSave, MUIM_Notify, MUIA_Pressed, FALSE, app, 2, MUIM_Application_ReturnID, ID_RMSAVE);
    DoMethod(bRmDel, MUIM_Notify, MUIA_Pressed, FALSE, app, 2, MUIM_Application_ReturnID, ID_RMDEL);
    DoMethod(bRmCancel, MUIM_Notify, MUIA_Pressed, FALSE, app, 2, MUIM_Application_ReturnID, ID_RMCANCEL);
    DoMethod(bAlOK, MUIM_Notify, MUIA_Pressed, FALSE, app, 2, MUIM_Application_ReturnID, ID_ALOK);
    DoMethod(bAlSnooze, MUIM_Notify, MUIA_Pressed, FALSE, app, 2, MUIM_Application_ReturnID, ID_ALSNOOZE);
    LoadAll();
    SetAttrs(win, MUIA_Window_Open, TRUE, TAG_DONE);
    if (!XGET(win, MUIA_Window_Open)) { MUI_DisposeObject(app); MUI_DeleteCustomClass(ViewClass); return 20; }
    if ((tp = CreateMsgPort()) && (tr = (struct timerequest *)CreateIORequest(tp, sizeof *tr)) && !OpenDevice("timer.device", UNIT_VBLANK, (struct IORequest *)tr, 0))
    {
        tOpen = 1; tsig = 1UL << tp->mp_SigBit;
        tr->tr_node.io_Command = TR_ADDREQUEST; tr->tr_time.tv_secs = 5; tr->tr_time.tv_micro = 0; SendIO((struct IORequest *)tr);
    }
    Redraw(); CheckAlerts();
    while (running)
    {
        ULONG id = DoMethod(app, MUIM_Application_NewInput, (IPTR)&sigs);
        switch (id)
        {
        case MUIV_Application_ReturnID_Quit: running = 0; break;
        case ID_PREV: Step(-1); Redraw(); break;
        case ID_NEXT: Step(1); Redraw(); break;
        case ID_TODAY: Now(); gDisp = gSel = gToday; Redraw(); break;
        case ID_NEWEV: OpenEvEditor(-1, gSel, -1); break;
        case ID_NEWRM: OpenRmEditor(-1); break;
        case ID_EVSAVE: if (SaveEvEditor()) { SetAttrs(wEv, MUIA_Window_Open, FALSE, TAG_DONE); Redraw(); } break;
        case ID_EVDEL: if (gEditEv >= 0) { c_del_event(&S, gEditEv); SaveAll(); } SetAttrs(wEv, MUIA_Window_Open, FALSE, TAG_DONE); Redraw(); break;
        case ID_EVCANCEL: SetAttrs(wEv, MUIA_Window_Open, FALSE, TAG_DONE); break;
        case ID_RMSAVE: if (SaveRmEditor()) { SetAttrs(wRm, MUIA_Window_Open, FALSE, TAG_DONE); Redraw(); } break;
        case ID_RMDEL: if (gEditRm >= 0) { c_del_rem(&S, gEditRm); SaveAll(); } SetAttrs(wRm, MUIA_Window_Open, FALSE, TAG_DONE); Redraw(); break;
        case ID_RMCANCEL: SetAttrs(wRm, MUIA_Window_Open, FALSE, TAG_DONE); break;
        case ID_ALOK: SetAttrs(wAl, MUIA_Window_Open, FALSE, TAG_DONE); break;
        case ID_ALSNOOZE:
            SetAttrs(wAl, MUIA_Window_Open, FALSE, TAG_DONE);
            { int i; for (i = 0; i < gNFired; i++) { if (gFired[1][i] >= gToday - 1) { gFired[0][i] = -1; } } }      /* alerts may fire again */
            break;
        case ID_VIEWACT:
            switch (gAct)
            {
            case A_BTN:
                switch (gActIdx)
                {
                case 1: Step(-1); break;
                case 2: Step(1); break;
                case 3: Now(); gDisp = gSel = gToday; break;
                case 4: case 5: case 6: case 7: gMode = gActIdx - 4; break;
                case 8: S.firstDow ^= 1; SaveAll(); break;
                case 9: OpenEvEditor(-1, gSel, -1); break;
                case 10: OpenRmEditor(-1); break;
                }
                Redraw(); break;
            case A_DAY:
                gSel = gActDay; if (gActDbl == -1 || gMode == 2) { int y1, m1, y2, m2, d; c_civil(gDisp, &y1, &m1, &d); c_civil(gSel, &y2, &m2, &d); if (gActDbl == -1 && (y1 != y2 || m1 != m2) && gMode == 2) gDisp = gSel; else if (gActDbl == -1) gDisp = gSel; } Redraw(); break;
            case A_NEWEV: gSel = gActDay; OpenEvEditor(-1, gActDay, gActMin); break;
            case A_EVENT: gSel = gActDay; OpenEvEditor(gActIdx, 0, 0); break;
            case A_RCHECK: if (gActIdx >= 0 && gActIdx < S.nrm) { S.rm[gActIdx].done ^= 1; SaveAll(); Redraw(); } break;
            case A_RROW: OpenRmEditor(gActIdx); break;
            }
            gAct = A_NONE; break;
        }
        if (!running) break;
        if (sigs)
        {
            sigs = Wait(sigs | tsig | SIGBREAKF_CTRL_C);
            if (sigs & SIGBREAKF_CTRL_C) break;
            if (tOpen && (sigs & tsig))
            {
                struct Message *m; while ((m = GetMsg(tp))) { }
                tr->tr_node.io_Command = TR_ADDREQUEST; tr->tr_time.tv_secs = 5; tr->tr_time.tv_micro = 0; SendIO((struct IORequest *)tr);
                Now(); CheckAlerts();
                if (gNow != lastMin) { lastMin = gNow; if (XGET(win, MUIA_Window_Open)) Redraw(); }
            }
        }
    }
    if (tOpen) { AbortIO((struct IORequest *)tr); WaitIO((struct IORequest *)tr); CloseDevice((struct IORequest *)tr); }
    if (tr) DeleteIORequest((struct IORequest *)tr);
    if (tp) DeleteMsgPort(tp);
    SetAttrs(win, MUIA_Window_Open, FALSE, TAG_DONE);
    MUI_DisposeObject(app);
    MUI_DeleteCustomClass(ViewClass);
    return 0;
}
