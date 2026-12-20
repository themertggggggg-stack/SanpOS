/* SanpOS Weather 1.0 - animated weather for SanpOS (Zune / MUI).
   One self-contained program: carries its own icon, follows the Zune colour preferences (light / dark),
   shows the busy pointer while it fetches the forecast. Data: wttr.in (plain HTTP). All code is original. */
#include <exec/types.h>
#include <exec/memory.h>
#include <exec/io.h>
#include <devices/timer.h>
#include <dos/dos.h>
#include <dos/datetime.h>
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
#include <sys/socket.h>
#include <netdb.h>
#include <netinet/in.h>
#include <proto/socket.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include "selficon.h"
#include "weather_icon.h"
#include "wx_panel.h"

#ifndef XGET
#define XGET(o, a) ({ IPTR x__ = 0; GetAttr((a), (o), &x__); x__; })
#endif
#define PREFS "ENVARC:SanpOS/Weather.prefs"
#define CACHE "ENVARC:SanpOS/Weather.cache"
#define NETBUF (160 * 1024)

struct Library *SocketBase;
static Object *app, *win, *strLoc, *cycUnit, *cycLook, *view, *bSearch, *bLoc, *bRef;
#define MUIM_WX_Tick 0x80427701
static struct MUI_CustomClass *ViewClass;
static WX gW, gLive; static int gUseF, gLook, gSel, gHover = -1, gLoaded;
static char gLoc[96], gMsg[96];
static char *gNet;
enum { ID_REFRESH = 1, ID_SEARCH, ID_LOCATE, ID_UNIT, ID_LOOK };
static const char *LOOKS[] = { "Live", "Sunny", "Partly cloudy", "Cloudy", "Rain", "Heavy rain", "Thunderstorm", "Snow", "Fog", "Clear night", NULL };
static const char *UNITS[] = { "Celsius", "Fahrenheit", NULL };
static const int LOOKKIND[] = { 0, K_CLEAR, K_PARTLY, K_CLOUDY, K_RAIN, K_HEAVY, K_STORM, K_SNOW, K_FOG, K_CLEAR };

/* ------------------------------------------------------------------ prefs / cache */
static void Stamp(char *out, int max)
{
    struct DateStamp ds; struct DateTime dt; char d[16], t[16];
    DateStamp(&ds); dt.dat_Stamp = ds; dt.dat_Format = FORMAT_DOS; dt.dat_Flags = 0; dt.dat_StrDay = NULL; dt.dat_StrDate = (STRPTR)d; dt.dat_StrTime = (STRPTR)t;
    d[0] = t[0] = 0; DateToStr(&dt);
    snprintf(out, max, "%s %.5s", d, t);
}
static void LoadPrefs(void)
{
    BPTR f = Open(PREFS, MODE_OLDFILE); char line[160];
    gLoc[0] = 0; gUseF = 0;
    if (!f) return;
    while (FGets(f, line, sizeof line))
    {
        int n = (int)strlen(line); while (n && (line[n - 1] == '\n' || line[n - 1] == '\r')) line[--n] = 0;
        if (!strncmp(line, "LOC=", 4)) snprintf(gLoc, sizeof gLoc, "%s", line + 4);
        else if (!strncmp(line, "UNIT=", 5)) gUseF = line[5] == 'F';
    }
    Close(f);
}
static void SavePrefs(void)
{
    BPTR f; BPTR l = CreateDir("ENVARC:SanpOS"); if (l) UnLock(l);
    f = Open(PREFS, MODE_NEWFILE); if (!f) return;
    FPrintf(f, "LOC=%s\nUNIT=%s\n", (IPTR)gLoc, (IPTR)(gUseF ? "F" : "C")); Close(f);
}
static void SaveCache(const char *json, const char *stamp)
{
    BPTR f; BPTR l = CreateDir("ENVARC:SanpOS"); if (l) UnLock(l);
    f = Open(CACHE, MODE_NEWFILE); if (!f) return;
    FPrintf(f, "#%s\n", (IPTR)stamp); Write(f, (APTR)json, (LONG)strlen(json)); Close(f);
}
static int LoadCache(WX *w)
{
    BPTR f = Open(CACHE, MODE_OLDFILE); LONG got; char stamp[40] = "";
    if (!f) return 0;
    got = Read(f, gNet, NETBUF - 1); Close(f);
    if (got <= 2) return 0;
    gNet[got] = 0;
    { char *nl = strchr(gNet, '\n'); if (gNet[0] == '#' && nl) { int n = (int)(nl - gNet) - 1; if (n > 39) n = 39; memcpy(stamp, gNet + 1, n); stamp[n] = 0; memmove(gNet, nl + 1, strlen(nl + 1) + 1); } }
    if (!wx_parse(gNet, w)) return 0;
    snprintf(w->updated, sizeof w->updated, "%s", stamp);
    return 1;
}

/* ------------------------------------------------------------------ network (plain HTTP, wttr.in) */
static void UrlEnc(const char *s, char *o, int max)
{
    int n = 0;
    for (; *s && n < max - 4; s++)
    {
        unsigned char c = (unsigned char)*s;
        if ((c >= '0' && c <= '9') || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '-' || c == '_' || c == '.') o[n++] = c;
        else if (c == ' ') o[n++] = '+';
        else n += snprintf(o + n, max - n, "%%%02X", c);
    }
    o[n] = 0;
}
static int HttpGet(const char *host, const char *path, char *buf, int max)    /* returns body length, or -1 and sets gMsg */
{
    struct hostent *he; struct sockaddr_in sa; long s; int total = 0, n; char req[400]; char *body;
    struct timeval tv;
    if (!SocketBase) { snprintf(gMsg, sizeof gMsg, "No network stack (bsdsocket.library) is running"); return -1; }
    he = gethostbyname((char *)host);
    if (!he) { snprintf(gMsg, sizeof gMsg, "Cannot find %s - are you online?", host); return -1; }
    s = socket(AF_INET, SOCK_STREAM, 0);
    if (s < 0) { snprintf(gMsg, sizeof gMsg, "Cannot open a network socket"); return -1; }
    tv.tv_sec = 8; tv.tv_usec = 0;
    setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, (char *)&tv, sizeof tv);
    setsockopt(s, SOL_SOCKET, SO_SNDTIMEO, (char *)&tv, sizeof tv);
    memset(&sa, 0, sizeof sa); sa.sin_family = AF_INET; sa.sin_port = htons(80); memcpy(&sa.sin_addr, he->h_addr, he->h_length);
    if (connect(s, (struct sockaddr *)&sa, sizeof sa) < 0) { CloseSocket(s); snprintf(gMsg, sizeof gMsg, "Cannot connect to %s", host); return -1; }
    snprintf(req, sizeof req, "GET %s HTTP/1.0\r\nHost: %s\r\nUser-Agent: curl/8.4.0\r\nAccept: */*\r\nConnection: close\r\n\r\n", path, host);
    send(s, req, (long)strlen(req), 0);
    while (total < max - 1 && (n = (int)recv(s, buf + total, max - 1 - total, 0)) > 0) total += n;
    CloseSocket(s);
    buf[total] = 0;
    if (total < 16) { snprintf(gMsg, sizeof gMsg, "No answer from %s", host); return -1; }
    if (strncmp(buf, "HTTP/", 5) || !(strstr(buf, " 200 ") && strstr(buf, " 200 ") < buf + 16))
    {
        if (strstr(buf, " 30") && strstr(buf, " 30") < buf + 16) snprintf(gMsg, sizeof gMsg, "The weather server wants HTTPS (not supported yet)");
        else snprintf(gMsg, sizeof gMsg, "The weather server said: %.40s", buf);
        return -1;
    }
    body = strstr(buf, "\r\n\r\n"); if (!body) { snprintf(gMsg, sizeof gMsg, "Bad answer from %s", host); return -1; }
    body += 4; memmove(buf, body, strlen(body) + 1);
    return (int)strlen(buf);
}
static void Redraw(void);
static void Busy(int on)
{
    SetAttrs(app, MUIA_Application_Sleep, on ? TRUE : FALSE, TAG_DONE);
    SetAttrs(win, MUIA_Window_Title, (IPTR)(on ? "SanpOS Weather - updating..." : "SanpOS Weather"), TAG_DONE);
}
static void Refresh(void)
{
    char enc[240], path[300], stamp[40]; WX w; int n;
    Busy(1);
    UrlEnc(gLoc, enc, sizeof enc);
    snprintf(path, sizeof path, "/%s?format=j1", enc);
    n = HttpGet("wttr.in", path, gNet, NETBUF);
    if (n > 0 && wx_parse(gNet, &w) && w.valid)
    {
        /* days 4..7 come from Open-Meteo (plain HTTP); if that fails we simply keep the 3 wttr.in days */
        if (w.lat != 0.0f || w.lon != 0.0f)
        {
            static char om[16000]; int m;
            snprintf(path, sizeof path, "/v1/forecast?latitude=%.3f&longitude=%.3f&daily=weather_code,temperature_2m_max,temperature_2m_min,precipitation_probability_max&timezone=auto&forecast_days=7", w.lat, w.lon);
            m = HttpGet("api.open-meteo.com", path, om, sizeof om);
            if (m > 0 && strlen(gNet) + (size_t)m + 2 < NETBUF) { strcat(gNet, "\n"); strcat(gNet, om); wx_parse(gNet, &w); }
            gMsg[0] = 0;
        }
        Stamp(stamp, sizeof stamp); snprintf(w.updated, sizeof w.updated, "%s", stamp);
        SaveCache(gNet, stamp); gW = w; gW.offline = 0; gW.demo = 0; gLoaded = 1; gMsg[0] = 0; gSel = 0;
    }
    else
    {
        if (n > 0) snprintf(gMsg, sizeof gMsg, "The forecast could not be read");
        if (LoadCache(&w)) { gW = w; gW.offline = 1; gLoaded = 1; }
        else if (!gLoaded) { wx_demo(&gW, K_PARTLY); gW.demo = 1; }
        else gW.offline = 1;
    }
    gLive = gW;
    Busy(0);
    Redraw();
}

/* ------------------------------------------------------------------ the weather view (custom MUI class) */
struct ViewData
{
    struct MUI_EventHandlerNode ehn; int have, shown;
    Scene sc; int sw, sh, sk, sday, scn;
    u32 *hero; unsigned char *rgb; int cap;
    WxHits hits; int panelY; u32 pfg, pbg; int pok, tk;
};
static const WX *Cur(WX *tmp)
{
    if (gLook > 0)
    {
        int k = LOOKKIND[gLook]; wx_demo(tmp, k); tmp->demo = 0; tmp->offline = 0;
        if (gLook == 9) { strcpy(tmp->obs, "2026-11-15 10:30 PM"); strcpy(tmp->desc, "Clear"); }
        return tmp;
    }
    return &gW;
}
static void Blit(struct RastPort *rp, int x, int y, const u32 *px, int w, int h, unsigned char *rgb)
{
    int i, n = w * h; for (i = 0; i < n; i++) { u32 c = px[i]; rgb[i * 3] = (unsigned char)(c >> 16); rgb[i * 3 + 1] = (unsigned char)(c >> 8); rgb[i * 3 + 2] = (unsigned char)c; }
    WritePixelArray(rgb, 0, 0, w * 3, rp, x, y, w, h, RECTFMT_RGB);
}
static u32 PenRGB(Object *obj, int pen, u32 def)
{
    ULONG rgb[3]; struct Screen *scr = _screen(obj);
    if (!scr || !scr->ViewPort.ColorMap) return def;
    GetRGB32(scr->ViewPort.ColorMap, _pens(obj)[pen], 1, rgb);
    return ((rgb[0] >> 24) << 16) | ((rgb[1] >> 24) << 8) | (rgb[2] >> 24);
}
static void ViewPaint(Object *obj, struct ViewData *d, int updateOnly)
{
    struct RastPort *rp = _rp(obj); int x = _mleft(obj), y = _mtop(obj), w = _mwidth(obj), h = _mheight(obj);
    int hh = h * 43 / 100, ph, kind, day; WX tmp; const WX *wd; Img im; static TList L;
    if (!rp || w < 200 || h < 200) return;
    if (hh < 270) hh = 270; if (hh > h - 290) hh = h - 290;
    ph = h - hh; d->panelY = hh;
    wd = Cur(&tmp);
    kind = wx_kind(wd->code); day = wx_isday(wd);
    if (gLook == 9) day = 0;
    if (w * (hh > ph ? hh : ph) > d->cap)
    {
        if (d->hero) FreeVec(d->hero); if (d->rgb) FreeVec(d->rgb);
        d->cap = w * (hh > ph ? hh : ph);
        d->hero = AllocVec(d->cap * 4, MEMF_ANY); d->rgb = AllocVec(d->cap * 3, MEMF_ANY);
        if (!d->hero || !d->rgb) { d->cap = 0; return; }
        d->sw = 0;
    }
    if (d->sw != w || d->sh != hh || d->sk != kind || d->sday != day) { sc_init(&d->sc, w, hh, kind, day); d->sw = w; d->sh = hh; d->sk = kind; d->sday = day; }
    im.p = d->hero; im.w = w; im.h = hh;
    L.n = 0; sc_render(&d->sc, &im, wd, gUseF, &L);
    if (gMsg[0]) { wx_text(&L, w / 2, hh - 34, TF_NORMAL, TA_CENTER, 0xFFD27A, 1, gMsg); }
    wx_draw_list(&im, &L, 0, 0);            /* text is drawn into the image: one blit, no flicker */
    Blit(rp, x, y, d->hero, w, hh, d->rgb);
    if (updateOnly && (!d->pok || (++d->tk & 1))) return;           /* the lower panel animates too: every second frame, from the cached colours */
    /* lower panel: Zune background, themed text */
    {
        u32 fg = PenRGB(obj, MPEN_TEXT, 0x000000), bg; int i; static TList PL;
        if (!updateOnly) { struct Screen *scr = _screen(obj); struct DrawInfo *dri = scr ? GetScreenDrawInfo(scr) : NULL;           /* the Zune accent */
          if (dri) { ULONG a[3]; if (scr->ViewPort.ColorMap) { GetRGB32(scr->ViewPort.ColorMap, dri->dri_Pens[FILLPEN], 1, a); wx_acc = ((a[0] >> 24) << 16) | ((a[1] >> 24) << 8) | (a[2] >> 24); } FreeScreenDrawInfo(scr, dri); } }
        if (updateOnly) { fg = d->pfg; bg = d->pbg; } else {
        DoMethod(obj, MUIM_DrawBackground, x, y + hh, w, ph, 0, 0, 0);
        ReadPixelArray(d->rgb, 0, 0, w * 3, rp, x, y + hh, w, ph, RECTFMT_RGB);
        for (i = 0; i < w * ph; i++) d->hero[i] = ((u32)d->rgb[i * 3] << 16) | ((u32)d->rgb[i * 3 + 1] << 8) | d->rgb[i * 3 + 2];
        bg = d->hero[(ph / 2) * w + 3];
        { int lf = ((fg >> 16) & 255) + ((fg >> 8) & 255) + (fg & 255), lb = ((bg >> 16) & 255) + ((bg >> 8) & 255) + (bg & 255);
          if ((lf > lb ? lf - lb : lb - lf) < 200) fg = lb > 384 ? 0x1C1C20 : 0xF0F0F4; }
        d->pfg = fg; d->pbg = bg; d->pok = 1; }
        im.p = d->hero; im.w = w; im.h = ph;
        PL.n = 0; wx_panel(&im, wd, gUseF, gSel, gHover, fg, bg, d->sc.t, &PL, &d->hits);
        wx_draw_list(&im, &PL, 0, 0);
        Blit(rp, x, y + hh, d->hero, w, ph, d->rgb);
    }
}
static void Redraw(void) { if (view) MUI_Redraw(view, MADF_DRAWOBJECT); }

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
        if (d->hero) FreeVec(d->hero); if (d->rgb) FreeVec(d->rgb);
        break;
    case MUIM_AskMinMax:
    {
        struct MUIP_AskMinMax *m = (struct MUIP_AskMinMax *)msg;
        DoSuperMethodA(cl, obj, msg);
        m->MinMaxInfo->MinWidth += 760; m->MinMaxInfo->DefWidth += 1000; m->MinMaxInfo->MaxWidth = MUI_MAXMAX;
        m->MinMaxInfo->MinHeight += 700; m->MinMaxInfo->DefHeight += 900; m->MinMaxInfo->MaxHeight = MUI_MAXMAX;
        return 0;
    }
    case MUIM_Setup:
        if (!DoSuperMethodA(cl, obj, msg)) return FALSE;
        d = INST_DATA(cl, obj);
        d->ehn.ehn_Priority = 0; d->ehn.ehn_Flags = 0; d->ehn.ehn_Object = obj; d->ehn.ehn_Class = cl; d->ehn.ehn_Events = IDCMP_MOUSEBUTTONS | IDCMP_MOUSEMOVE;
        DoMethod(_win(obj), MUIM_Window_AddEventHandler, (IPTR)&d->ehn); d->have = 1;
        return TRUE;
    case MUIM_Show:
        { IPTR r = DoSuperMethodA(cl, obj, msg); d = INST_DATA(cl, obj); d->shown = 1; return r; }
    case MUIM_Hide:
        d = INST_DATA(cl, obj); d->shown = 0; break;
    case MUIM_Cleanup:
        d = INST_DATA(cl, obj); d->shown = 0;
        if (d->have) { DoMethod(_win(obj), MUIM_Window_RemEventHandler, (IPTR)&d->ehn); d->have = 0; }
        break;
    case MUIM_Draw:
    {
        struct MUIP_Draw *dm = (struct MUIP_Draw *)msg; IPTR r;
        d = INST_DATA(cl, obj);
        if (dm->flags & MADF_DRAWUPDATE) { ViewPaint(obj, d, 1); return 0; }
        r = DoSuperMethodA(cl, obj, msg);
        if (dm->flags & MADF_DRAWOBJECT) ViewPaint(obj, d, 0);
        return r;
    }
    case MUIM_WX_Tick:
        d = INST_DATA(cl, obj);
        /* paint the next frame straight into the window: does not wait for any other redraw */
        if (d->sw > 0 && _rp(obj) && d->shown) { sc_step(&d->sc, 0.06f); ViewPaint(obj, d, 1); }
        return 0;
    case MUIM_HandleEvent:
    {
        struct MUIP_HandleEvent *he = (struct MUIP_HandleEvent *)msg; struct IntuiMessage *im = he->imsg; int mx, my, i, hit = -1;
        d = INST_DATA(cl, obj);
        if (!im) return 0;
        mx = im->MouseX - _mleft(obj); my = im->MouseY - _mtop(obj) - d->panelY;
        if (mx < 0 || mx >= _mwidth(obj) || my < 0) { if (gHover != -1) { gHover = -1; Redraw(); } return 0; }
        for (i = 0; i < d->hits.n; i++) { WxHit *h = &d->hits.h[i]; if (mx >= h->x && mx < h->x + h->w && my >= h->y && my < h->y + h->h) hit = h->id; }
        if (im->Class == IDCMP_MOUSEMOVE) { if (hit != gHover) { gHover = hit; Redraw(); } return 0; }
        if (im->Class == IDCMP_MOUSEBUTTONS && im->Code == SELECTDOWN && hit >= 0) { gSel = hit; Redraw(); return MUI_EventHandlerRC_Eat; }
        return 0;
    }
    }
    return DoSuperMethodA(cl, obj, msg);
}
BOOPSI_DISPATCHER_END

/* ------------------------------------------------------------------ main */
int main(int argc, char **argv)
{
    struct MsgPort *tp = NULL; struct timerequest *tr = NULL; ULONG tsig = 0, sigs; int running = 1, tOpen = 0;
    if (argc > 1 && argv && argv[1] && strcmp(argv[1], "--icon") == 0)      /* used by the install script: only writes the icon */
    { SelfIcon_Ensure(icon_png, icon_png_len, icon_sel_png, icon_sel_png_len); return 0; }
    SelfIcon_Ensure(icon_png, icon_png_len, icon_sel_png, icon_sel_png_len);
    SocketBase = OpenLibrary("bsdsocket.library", 3);
    gNet = AllocVec(NETBUF, MEMF_ANY); if (!gNet) return 20;
    LoadPrefs();
    if (LoadCache(&gW)) { gW.offline = 0; gLoaded = 1; } else { wx_demo(&gW, K_PARTLY); }
    gLive = gW;
    ViewClass = MUI_CreateCustomClass(NULL, MUIC_Area, NULL, sizeof(struct ViewData), (APTR)ViewDispatch);
    if (!ViewClass) return 20;
    app = ApplicationObject,
        MUIA_Application_Title, (IPTR)"SanpOS Weather", MUIA_Application_Version, (IPTR)"$VER: SanpOS Weather 1.0",
        MUIA_Application_Description, (IPTR)"Animated weather", MUIA_Application_Base, (IPTR)"SANPOSWEATHER",
        SubWindow, win = WindowObject,
            MUIA_Window_Title, (IPTR)"SanpOS Weather", MUIA_Window_ID, MAKE_ID('W','E','A','T'),
            WindowContents, VGroup,
                Child, HGroup,
                    Child, strLoc = StringObject, StringFrame, MUIA_String_Contents, (IPTR)gLoc, MUIA_String_MaxLen, 90, MUIA_CycleChain, 1, End,
                    Child, bSearch = SimpleButton("_Search"),
                    Child, bLoc = SimpleButton("My _location"),
                    Child, cycUnit = CycleObject, MUIA_Cycle_Entries, (IPTR)UNITS, MUIA_Cycle_Active, gUseF, MUIA_CycleChain, 1, End,
                    Child, cycLook = CycleObject, MUIA_Cycle_Entries, (IPTR)LOOKS, MUIA_CycleChain, 1, End,
                    Child, bRef = SimpleButton("_Refresh"),
                End,
                Child, view = NewObject(ViewClass->mcc_Class, NULL, TAG_DONE),
            End,
        End,
    End;
    if (!app) { MUI_DeleteCustomClass(ViewClass); return 20; }
    DoMethod(win, MUIM_Notify, MUIA_Window_CloseRequest, TRUE, app, 2, MUIM_Application_ReturnID, MUIV_Application_ReturnID_Quit);
    DoMethod(bSearch, MUIM_Notify, MUIA_Pressed, FALSE, app, 2, MUIM_Application_ReturnID, ID_SEARCH);
    DoMethod(bLoc, MUIM_Notify, MUIA_Pressed, FALSE, app, 2, MUIM_Application_ReturnID, ID_LOCATE);
    DoMethod(bRef, MUIM_Notify, MUIA_Pressed, FALSE, app, 2, MUIM_Application_ReturnID, ID_REFRESH);
    DoMethod(strLoc, MUIM_Notify, MUIA_String_Acknowledge, MUIV_EveryTime, app, 2, MUIM_Application_ReturnID, ID_SEARCH);
    DoMethod(cycUnit, MUIM_Notify, MUIA_Cycle_Active, MUIV_EveryTime, app, 2, MUIM_Application_ReturnID, ID_UNIT);
    DoMethod(cycLook, MUIM_Notify, MUIA_Cycle_Active, MUIV_EveryTime, app, 2, MUIM_Application_ReturnID, ID_LOOK);
    SetAttrs(win, MUIA_Window_Open, TRUE, TAG_DONE);
    if (!XGET(win, MUIA_Window_Open)) { MUI_DisposeObject(app); MUI_DeleteCustomClass(ViewClass); return 20; }
    if ((tp = CreateMsgPort()) && (tr = (struct timerequest *)CreateIORequest(tp, sizeof *tr)) && !OpenDevice("timer.device", UNIT_VBLANK, (struct IORequest *)tr, 0))
    {
        tOpen = 1; tsig = 1UL << tp->mp_SigBit;
        tr->tr_node.io_Command = TR_ADDREQUEST; tr->tr_time.tv_secs = 0; tr->tr_time.tv_micro = 50000; SendIO((struct IORequest *)tr);
    }
    Redraw();
    Refresh();                                  /* first fetch, with the busy pointer */
    while (running)
    {
        ULONG id = DoMethod(app, MUIM_Application_NewInput, (IPTR)&sigs);
        switch (id)
        {
        case MUIV_Application_ReturnID_Quit: running = 0; break;
        case ID_SEARCH: { STRPTR s = (STRPTR)XGET(strLoc, MUIA_String_Contents); snprintf(gLoc, sizeof gLoc, "%s", s ? (char *)s : ""); SavePrefs(); Refresh(); } break;
        case ID_REFRESH: Refresh(); break;
        case ID_LOCATE: gLoc[0] = 0; SetAttrs(strLoc, MUIA_String_Contents, (IPTR)"", TAG_DONE); SavePrefs(); Refresh(); break;
        case ID_UNIT: gUseF = (int)XGET(cycUnit, MUIA_Cycle_Active); SavePrefs(); Redraw(); break;
        case ID_LOOK: gLook = (int)XGET(cycLook, MUIA_Cycle_Active); gMsg[0] = 0; Redraw(); break;
        }
        if (!running) break;
        if (sigs)
        {
            sigs = Wait(sigs | tsig | SIGBREAKF_CTRL_C);
            if (sigs & SIGBREAKF_CTRL_C) break;
            if (tOpen && (sigs & tsig))
            {
                struct Message *m; while ((m = GetMsg(tp))) { }
                tr->tr_node.io_Command = TR_ADDREQUEST; tr->tr_time.tv_secs = 0; tr->tr_time.tv_micro = 50000; SendIO((struct IORequest *)tr);
                if (XGET(win, MUIA_Window_Open) && view) DoMethod(view, MUIM_WX_Tick);
            }
        }
    }
    if (tOpen) { AbortIO((struct IORequest *)tr); WaitIO((struct IORequest *)tr); CloseDevice((struct IORequest *)tr); }
    if (tr) DeleteIORequest((struct IORequest *)tr);
    if (tp) DeleteMsgPort(tp);
    SetAttrs(win, MUIA_Window_Open, FALSE, TAG_DONE);
    MUI_DisposeObject(app);
    MUI_DeleteCustomClass(ViewClass);
    if (SocketBase) CloseLibrary(SocketBase);
    FreeVec(gNet);
    return 0;
}
