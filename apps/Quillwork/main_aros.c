/* main_aros.c - Quillwork: Intuition window, input, file requesters, clipboard and main loop */
#include <exec/types.h>
#include <dos/dos.h>
#include <dos/dosextens.h>
#include <workbench/startup.h>
#include <intuition/intuition.h>
#include <devices/inputevent.h>
#include <devices/clipboard.h>
#include <devices/timer.h>
#include <libraries/asl.h>
#include <libraries/iffparse.h>
#include <proto/exec.h>
#include <proto/dos.h>
#include <proto/intuition.h>
#include <proto/keymap.h>
#include <proto/asl.h>
#include <proto/iffparse.h>
#include <string.h>
#include <stdlib.h>
#include <stdio.h>
#include <ctype.h>
#include "gfx.h"
#include "parch.h"
#include "pui.h"
#include "selficon.h"
#include "quillwork_icon.h"

LONG __stacksize = 131072;
void GA_Attach(struct Window *w); void GA_Detach(void); void GA_Resized(void);

static struct Window *win;
static char lastTitle[640];
static char lastDrawer[512];

/* ------------------------------------------------------------------ dark / light mode (the same global variable the rest of SanpOS uses) */
static int IsDark(void)
{
    char v[32];
    if (GetVar((CONST_STRPTR)"SanpOS/mode", (STRPTR)v, sizeof v, GVF_GLOBAL_ONLY) > 0) return tolower((unsigned char)v[0]) == 'd';
    return 0;
}

/* ------------------------------------------------------------------ clipboard (clipboard.device through iffparse, FTXT/CHRS, ISO 8859-1) */
#define ID_FTXT_ MAKE_ID('F', 'T', 'X', 'T')
#define ID_CHRS_ MAKE_ID('C', 'H', 'R', 'S')

static void ClipSet(const char *utf8, int len)
{
    struct IFFHandle *iff = AllocIFF(); char *l1; int i = 0, k = 0;
    if (!iff) return;
    l1 = (char *)malloc((size_t)len + 1);
    if (!l1) { FreeIFF(iff); return; }
    while (i < len) {                                              /* UTF-8 to Latin-1; what does not fit becomes the nearest plain character */
        u32 c; int u = PF_Utf8(utf8 + i, &c); i += u;
        if (c == 0x2018 || c == 0x2019) c = '\''; else if (c == 0x201C || c == 0x201D) c = '"'; else if (c == 0x2013 || c == 0x2014) c = '-'; else if (c == 0x2026) c = '.';
        l1[k++] = (char)(c < 256 ? c : '?');
    }
    iff->iff_Stream = (IPTR)OpenClipboard(0);
    if (iff->iff_Stream) {
        InitIFFasClip(iff);
        if (!OpenIFF(iff, IFFF_WRITE)) {
            if (!PushChunk(iff, ID_FTXT_, ID_FORM, IFFSIZE_UNKNOWN) && !PushChunk(iff, 0, ID_CHRS_, IFFSIZE_UNKNOWN)) {
                WriteChunkBytes(iff, l1, k); PopChunk(iff); PopChunk(iff);
            }
            CloseIFF(iff);
        }
        CloseClipboard((struct ClipboardHandle *)iff->iff_Stream);
    }
    FreeIFF(iff); free(l1);
}

static char *ClipGet(int *outLen)
{
    struct IFFHandle *iff = AllocIFF(); char *res = NULL; int n = 0, cap = 0;
    if (!iff) return NULL;
    iff->iff_Stream = (IPTR)OpenClipboard(0);
    if (iff->iff_Stream) {
        InitIFFasClip(iff);
        if (!OpenIFF(iff, IFFF_READ)) {
            if (!StopChunk(iff, ID_FTXT_, ID_CHRS_)) {
                char *l1 = NULL; int ln = 0, lcap = 0;
                while (!ParseIFF(iff, IFFPARSE_SCAN)) {
                    struct ContextNode *cn = CurrentChunk(iff); LONG got;
                    if (!cn || cn->cn_Type != ID_FTXT_ || cn->cn_ID != ID_CHRS_) continue;
                    for (;;) {
                        char tmp[1024];
                        got = ReadChunkBytes(iff, tmp, sizeof tmp);
                        if (got <= 0) break;
                        if (ln + got > lcap) { lcap = (ln + got) * 2; l1 = (char *)realloc(l1, (size_t)lcap); }
                        memcpy(l1 + ln, tmp, (size_t)got); ln += got;
                    }
                    break;
                }
                if (l1) {
                    int i; cap = ln * 3 + 1; res = (char *)malloc((size_t)cap);
                    if (res) for (i = 0; i < ln; i++) { unsigned char c = (unsigned char)l1[i]; if (c == 0) continue; n += Txt_ToUtf8(c, res + n); }
                    free(l1);
                }
            }
            CloseIFF(iff);
        }
        CloseClipboard((struct ClipboardHandle *)iff->iff_Stream);
    }
    FreeIFF(iff);
    if (res) { res[n] = 0; *outLen = n; }
    return res;
}

/* ------------------------------------------------------------------ file requesters */
static void InitialDrawer(char *out, int n)
{
    if (lastDrawer[0]) { strncpy(out, lastDrawer, (size_t)n - 1); out[n - 1] = 0; return; }
    out[0] = 0;
    if (GetVar((CONST_STRPTR)"SanpOS/Workspace", (STRPTR)out, n, GVF_GLOBAL_ONLY) <= 0) out[0] = 0;   /* the Workbench drawer, when SanpOS defines one */
}

static int AskFile(char *path, int n, int save, const char *suggest)
{
    struct FileRequester *fr; int ok = 0; char drawer[512];
    InitialDrawer(drawer, sizeof drawer);
    fr = (struct FileRequester *)AllocAslRequestTags(ASL_FileRequest,
        ASLFR_Window, (IPTR)win, ASLFR_TitleText, (IPTR)(save ? "Save as" : "Open"),
        ASLFR_PositiveText, (IPTR)(save ? "Save" : "Open"), ASLFR_NegativeText, (IPTR)"Cancel",
        ASLFR_DoSaveMode, (IPTR)(save ? TRUE : FALSE), ASLFR_RejectIcons, TRUE,
        ASLFR_InitialDrawer, (IPTR)drawer, ASLFR_InitialFile, (IPTR)(suggest ? suggest : ""),
        TAG_DONE);
    if (!fr) return 0;
    G_Busy(0);
    if (AslRequest(fr, NULL) && fr->fr_File && fr->fr_File[0]) {
        strncpy(path, (const char *)fr->fr_Drawer, (size_t)n - 1); path[n - 1] = 0;
        if (AddPart((STRPTR)path, fr->fr_File, (ULONG)n)) ok = 1;
        strncpy(lastDrawer, (const char *)fr->fr_Drawer, sizeof lastDrawer - 1); lastDrawer[sizeof lastDrawer - 1] = 0;
    }
    FreeAslRequest(fr);
    return ok;
}
static int AskOpen(char *path, int n) { return AskFile(path, n, 0, NULL); }
static int AskSave(char *path, int n, const char *suggest) { return AskFile(path, n, 1, suggest); }

/* ------------------------------------------------------------------ input */
static int Qual(UWORD q)
{
    int r = 0;
    if (q & (IEQUALIFIER_LSHIFT | IEQUALIFIER_RSHIFT)) r |= Q_SHIFT;
    if (q & IEQUALIFIER_CONTROL) r |= Q_CTRL;
    if (q & (IEQUALIFIER_LALT | IEQUALIFIER_RALT)) r |= Q_ALT;
    return r;
}
static int MapKey(UWORD code)
{
    switch (code) {
    case 0x4C: return K_UP;   case 0x4D: return K_DOWN; case 0x4F: return K_LEFT; case 0x4E: return K_RIGHT;
    case 0x70: return K_HOME; case 0x71: return K_END;  case 0x48: return K_PGUP; case 0x49: return K_PGDN;
    case 0x44: case 0x43: return K_ENTER; case 0x45: return K_ESC; case 0x41: return K_BACKSPACE; case 0x46: return K_DEL;
    case 0x42: return K_TAB;
    }
    return K_NONE;
}

static APTR oldWinPtr; static struct Process *myProc;
static void RestoreWinPtr(void) { if (myProc) myProc->pr_WindowPtr = oldWinPtr; }
static void Redraw(void)
{
    if (!win) return;
    UI_Draw();
    if (strcmp(lastTitle, UI_Title())) { strncpy(lastTitle, UI_Title(), sizeof lastTitle - 1); SetWindowTitles(win, (CONST_STRPTR)lastTitle, (CONST_STRPTR)~0); }
}

int main(int argc, char **argv)
{
    struct MsgPort *tport = NULL; struct timerequest *treq = NULL; int tready = 0;
    struct Screen *scr; int sw, sh, ww, wh, running = 1; char start[512] = "";
    myProc = (struct Process *)FindTask(NULL);
    oldWinPtr = myProc->pr_WindowPtr;
    myProc->pr_WindowPtr = (APTR)-1;                  /* no "Please insert volume ..." requesters */
    atexit(RestoreWinPtr);
    SelfIcon_Ensure(icon_png, icon_png_len, icon_sel_png, icon_sel_png_len);

    if (argc > 1 && argv[1][0]) { strncpy(start, argv[1], sizeof start - 1); start[sizeof start - 1] = 0; }
    else if (argc == 0 && argv) {                                     /* started from Workbench: a document dropped on the icon */
        struct WBStartup *wbs = (struct WBStartup *)argv;
        if (wbs->sm_NumArgs > 1 && wbs->sm_ArgList[1].wa_Lock) {
            BPTR old = CurrentDir(wbs->sm_ArgList[1].wa_Lock);
            if (wbs->sm_ArgList[1].wa_Name && wbs->sm_ArgList[1].wa_Name[0]) {
                NameFromLock(wbs->sm_ArgList[1].wa_Lock, (STRPTR)start, sizeof start);
                AddPart((STRPTR)start, wbs->sm_ArgList[1].wa_Name, sizeof start);
            }
            CurrentDir(old);
        }
    }

    scr = LockPubScreen(NULL);
    if (!scr) return 20;
    sw = scr->Width; sh = scr->Height;
    ww = sw * 4 / 5; wh = sh * 4 / 5;                              /* the UI is drawn 30% larger now, so the window starts wider (the whole toolbar fits) */
    if (ww > 1400) ww = 1400; if (wh > 900) wh = 900;
    if (ww < 1240) ww = sw < 1240 ? sw : 1240;
    win = OpenWindowTags(NULL,
        WA_Left, (sw - ww) / 2, WA_Top, (sh - wh) / 3 + 10, WA_InnerWidth, ww, WA_InnerHeight, wh,
        WA_Title, (IPTR)"Quillwork", WA_ScreenTitle, (IPTR)"Quillwork",
        WA_PubScreen, (IPTR)scr, WA_MinWidth, 760, WA_MinHeight, 380, WA_MaxWidth, ~0, WA_MaxHeight, ~0,
        WA_CloseGadget, TRUE, WA_DragBar, TRUE, WA_DepthGadget, TRUE, WA_SizeGadget, TRUE, WA_SizeBBottom, FALSE,
        WA_Activate, TRUE, WA_RMBTrap, TRUE, WA_ReportMouse, TRUE, WA_SimpleRefresh, TRUE, WA_NoCareRefresh, FALSE,
        WA_IDCMP, IDCMP_CLOSEWINDOW | IDCMP_NEWSIZE | IDCMP_MOUSEMOVE | IDCMP_MOUSEBUTTONS | IDCMP_RAWKEY | IDCMP_INTUITICKS | IDCMP_REFRESHWINDOW,
        TAG_DONE);
    UnlockPubScreen(NULL, scr);
    if (!win) return 20;

    GA_Attach(win);
    Plat_ClipSet = ClipSet; Plat_ClipGet = ClipGet; Plat_IsDark = IsDark; UI_AskOpen = AskOpen; UI_AskSave = AskSave;
    UI_Init(win->GZZWidth, win->GZZHeight, start);
    Redraw();

    tport = CreateMsgPort();                                          /* half-second timer: follows the system dark/light mode even when the window is not active */
    if (tport) treq = (struct timerequest *)CreateIORequest(tport, sizeof(struct timerequest));
    if (treq && OpenDevice((STRPTR)"timer.device", UNIT_VBLANK, (struct IORequest *)treq, 0) == 0) {
        treq->tr_node.io_Command = TR_ADDREQUEST; treq->tr_time.tv_secs = 0; treq->tr_time.tv_micro = 500000;
        SendIO((struct IORequest *)treq); tready = 1;
    }

    while (running) {
        struct IntuiMessage *m;
        ULONG sigs = Wait((1UL << win->UserPort->mp_SigBit) | (tready ? (1UL << tport->mp_SigBit) : 0));
        if (tready && (sigs & (1UL << tport->mp_SigBit))) {
            while (GetMsg(tport)) {
                UI_PollMode();
                treq->tr_node.io_Command = TR_ADDREQUEST; treq->tr_time.tv_secs = 0; treq->tr_time.tv_micro = 500000;
                SendIO((struct IORequest *)treq);
            }
        }
        while ((m = (struct IntuiMessage *)GetMsg(win->UserPort))) {
            ULONG cls = m->Class; UWORD code = m->Code, qual = m->Qualifier; int mx = m->MouseX - win->BorderLeft, my = m->MouseY - win->BorderTop;
            APTR addr = m->IAddress;
            ReplyMsg((struct Message *)m);
            switch (cls) {
            case IDCMP_CLOSEWINDOW: if (UI_TryClose()) running = 0; break;
            case IDCMP_NEWSIZE: GA_Resized(); UI_Resize(win->GZZWidth, win->GZZHeight); break;
            case IDCMP_REFRESHWINDOW: BeginRefresh(win); EndRefresh(win, TRUE); UI_Resize(win->GZZWidth, win->GZZHeight); break;
            case IDCMP_MOUSEMOVE: UI_MouseMove(mx, my); break;
            case IDCMP_INTUITICKS: UI_Tick(); break;
            case IDCMP_MOUSEBUTTONS:
                if (code == IECODE_LBUTTON) UI_MouseDown(mx, my, 0, Qual(qual));
                else if (code == IECODE_RBUTTON) UI_MouseDown(mx, my, 1, Qual(qual));
                else if (code == (IECODE_LBUTTON | IECODE_UP_PREFIX)) UI_MouseUp(mx, my, 0);
                else if (code == (IECODE_RBUTTON | IECODE_UP_PREFIX)) UI_MouseUp(mx, my, 1);
                break;
            case IDCMP_RAWKEY:
                if (code & IECODE_UP_PREFIX) break;
                if (code == 0x7A) { if (qual & IEQUALIFIER_CONTROL) UI_Key(0, '+', Q_CTRL); else UI_Wheel(mx, my, -1); }
                else if (code == 0x7B) { if (qual & IEQUALIFIER_CONTROL) UI_Key(0, '-', Q_CTRL); else UI_Wheel(mx, my, 1); }
                else {
                    int k = MapKey(code), ch = 0;
                    if (!k) {
                        struct InputEvent ie; char buf[8];
                        memset(&ie, 0, sizeof ie);
                        ie.ie_Class = IECLASS_RAWKEY; ie.ie_Code = code; ie.ie_Qualifier = qual & ~IEQUALIFIER_CONTROL; ie.ie_EventAddress = addr;
                        if (MapRawKey(&ie, buf, sizeof buf, NULL) == 1) ch = (unsigned char)buf[0];
                    }
                    if (k || ch) UI_Key(k, ch, Qual(qual));
                }
                break;
            }
        }
        if (UI_WantsQuit()) running = 0;
        if (UI_Dirty()) Redraw();
    }
    if (tready) { AbortIO((struct IORequest *)treq); WaitIO((struct IORequest *)treq); CloseDevice((struct IORequest *)treq); }
    if (treq) DeleteIORequest((struct IORequest *)treq);
    if (tport) DeleteMsgPort(tport);
    UI_Shutdown();
    GA_Detach();
    G_Free();
    CloseWindow(win);
    return 0;
}
