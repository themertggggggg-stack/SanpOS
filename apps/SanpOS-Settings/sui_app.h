/* sui_app.h - the Settings application state shared by the UI (portable) and the AROS shell */
#ifndef SUI_APP_H
#define SUI_APP_H
#include "sui.h"
#define MAXN 160
#define NLEN 108
#define NWP 9
#define NSRC 96
#define NSW 14
enum { P_HOME, P_PERSONAL, P_WALL, P_PTR, P_DISPLAY, P_INPUT, P_NET, P_DEVICES, P_LANG, P_SYSTEM, P_ABOUT, NPAGES, P_SEARCH = NPAGES, P_STARTUP };   /* P_STARTUP is no longer a page: the Workbench start list is hidden */
enum { A_NONE, A_THEME, A_CLASSIC, A_MENUS, A_SRC, A_PREV, A_NEXT, A_SEARCHWP, A_SETWALL, A_BROWSE, A_SOLID, A_WAND, A_TOOL, A_PTRFOLDER, A_PTRFILE, A_PTRUSE, A_PTRPREFS,
       A_STARTUP_RUN, A_BARCFG, A_LAUNCHCFG, A_REFRESH, A_REBOOT, A_SHUTDOWN, A_CELL, A_RES, A_INPUT, A_FONTS, A_CLOCK, A_CLOCKNOW, A_PTRPICK, A_PTRSAVE, A_PALSAVE, A_PALRESET, A_ZUNE, A_SERIAL, A_ICTL, A_ASL, A_COMP, A_LOCALE, A_REQT, A_NET, A_SCRM, A_BIB, A_PRINTER, A_TRACK, A_SOUND, A_WANDERER, A_OPENURL, A_ZUNEOPT, A_JANO };
#define NRES 4
static const int SUI_RES[NRES][2] = { { 1280, 720 }, { 1366, 768 }, { 1920, 1080 }, { 2560, 1440 } };   /* the screen sizes Settings offers */
typedef struct { char label[NLEN]; int kind; } SrcE;          /* kind: -1 heading, 0 my drawer, 1 online category, 2 solid colour */
typedef struct { Rect r, clip; int id; } Hit;
typedef struct { float cur; int id; } AnimE;

typedef struct App {
    /* ---- set by the shell ---- */
    int night, classic, sticky, popup;
    int selNight;           /* the theme chosen (saved, takes place after a restart); night = the one that is running now */
    int nsrc; SrcE src[NSRC]; int cursrc, curkind;
    int nwp; char wpTitle[NWP][NLEN]; u32 *wpPix[NWP]; int wpW[NWP], wpH[NWP]; int wpSel; char wpStatus[240], wpInfo[320]; int wpLoading;
    int solid[3];
    int nptrF; char ptrF[MAXN][NLEN]; int ptrFSel; int nptrFiles; char ptrFiles[MAXN][NLEN]; int ptrFileSel; char ptrInfo[400]; u32 *ptrPix; int ptrW, ptrH; int ptrFlat;
    int ntools; char tools[MAXN][NLEN];
    int nstart; char startup[MAXN][NLEN];
    char version[80], execver[40]; int memFreeMB, memTotMB, scrW, scrH, scrD;
    u32 *wallImg; int wallW, wallH; int wallGen;                     /* small copy of the current wallpaper: the window backdrop and the Home picture */
    u32 accent;
    int inRate, inDelay, inDbl, inSpeed, inAccel, inSwap;           /* keyboard and mouse: the same scales the AROS Input applet uses */
    int nfont; char fontList[64][NLEN]; int fontSel[3], fontSize[3];   /* Fonts: the installed .font files and the choice for Workbench icons, system text and screens */
    int dtY, dtMo, dtD, dtH, dtMi;                                  /* Date and time being edited */
    int nptr2[2]; char ptrL[2][96][NLEN]; int ptrSel2[2]; int ptrHx[2], ptrHy[2]; u32 *ptrPix2[2]; int ptrW2[2], ptrH2[2];   /* Pointer: the Normal and Busy pictures in Images:Pointers, the choice, hotspot and preview */
    int bootW, bootH;                                              /* screen size written in the boot menu (0 = not set), used from the next start */
    int palSel, palRGB[8][3];                                       /* Colours: the first eight screen colours, 0..255 each */
    int serBaud, serBits, serParity, serStop, serShake;               /* Serial port: baud rate, data bits, parity, stop bits, handshake */
    unsigned int ictl;                                               /* Intuition control flags (menus and windows) */
    int compOn, compBelow, compLeft, compRight, compAlpha;           /* Window effects (the compositor) */
    int aslFirst, aslPos, aslW, aslH;                                 /* File requesters: drawers first, where they open, width and height in percent */
    int nreg; char regList[160][NLEN]; int regSel; int nlang; char langList[64][NLEN]; int langSel; int tzWest;   /* Language and region: country files, language files, minutes west of Greenwich */
    unsigned int rtFlags; int rtPos[6], rtSize[6];                                                         /* Requesters (ReqTools): options, where each opens, how big (per cent) */
    char netBuf[7][64]; int netLen[7]; int netDhcp, netAuto, netHave;                  /* Network: host, domain, address, mask, gateway, name server 1 and 2; automatic address; start with the computer */
    int nmode; unsigned long modeId[64]; int modeW[64], modeH[64], modeD[64]; int modeSel, modeAuto;   /* Screen mode: every mode the graphics system offers, the chosen one, and scrolling */
    int bibN, bibSel; char bibName[10][50]; int bibCnt[10]; char bibProg[10][20][300]; char bibAdd[300]; int bibAddLen; char bibNew[50]; int bibNewLen;   /* Icon bar: docks and their programs */
    int prHave, prSize, prType, prPort, prPitch, prSpace, prQual, prLM, prRM, prLen, prAspect, prShade, prImage, prThr, prDither, prDens, prCenter, prAnti, prInt; int nprd; char prdList[40][NLEN]; int prdSel;   /* Printer */
    int tdHave[2], tdNoClick[2], tdRetry[2];                                                              /* Floppy drives: present, no click, retries */
    int sndUnit, sndHave[4], sndVol[4], sndMon[4], sndFreq[4], sndCh[4];                                   /* Sound (AHI) */
    int wnHave, wnView, wnNav, wnDrop, wnNet, wnFiles, wnDesk, wnVHave[2], wnMode[2], wnShowHid[2], wnShowInfo[2], wnSort[2], wnRev[2], wnAuto[2], wnDirs[2], wnTxt[2], wnLen[2], wnLines[2], wnMulti[2], wnHS[2], wnVS[2], wnIS[2], wnList[2];   /* Wanderer: desktop and drawer views */
    int ouKind, ouSel, ouExists, ouCnt[3], ouOff[3][12], ouSrc[3][12], ouFlags, ouDef[4], ouNewNameLen, ouNewCmdLen; char ouName[3][12][32], ouPath[3][12][256], ouNewName[32], ouNewCmd[256];   /* Web links (OpenURL) */
    int znHave, znVal[17];   /* Zune options */
    int jnHave, jnTab, jnIndent, jnMargin, jnKeypad, jnWhole, jnBack;   /* text editor */
    int resSel;                                                    /* chosen screen size + 1 (0 = none chosen yet) */
    u32 zbg, ztext, zfill; int zdark, zvalid;                    /* the live Zune pens: background, text, fill (selection colour) */
    /* ---- output: what the user asked for ---- */
    int act, actArg; char actStr[160];
    /* ---- UI internals ---- */
    int page, prevPage; float scale; int W, H, scr[NPAGES + 1]; float scrollT[NPAGES + 1], contentH[NPAGES + 1];
    int mx, my, down, pressed, released, wheel; int active, topHit, focus; long long now_ms; float dt;
    Hit hits[600]; int nhits;
    AnimE an[1024]; int nan; int animating;
    char q[100]; int qlen, qcaret; int forceWide; char wpq[100]; int wpqlen; int wpqfocus;
    char toast[200]; float toastT; int toastKind;
    u32 *bgL, *bgN, *bgCur; int bgW, bgH; int bgGen; u32 bgZ; float pt;      /* window background layers: light, night and the current blend */
    int toolCat; int ptrScrollSel;
    int sidebarW;
    char tin[64]; int keyq[16]; int nkey; float pageAnim; int tipw;
} App;

App *app_new(void);
void app_free(App *a);
int  app_input_mouse(App *a, int x, int y, int down);        /* 1 = redraw needed */
void app_input_wheel(App *a, int dy);
void app_input_text(App *a, const char *utf8);
void app_input_key(App *a, int special);                         /* 1 backspace 2 enter 3 esc 4 left 5 right 6 home 7 end 8 delete 9 tab */
int  app_frame(App *a, u32 *px, int w, int h, int dt_ms);        /* draws everything; returns 1 while something is still animating */
void app_toast(App *a, const char *msg, int kind);               /* kind 0 info, 1 ok, 2 error */
void app_goto(App *a, int page);
int  app_take_action(App *a, int *arg, char *str, int strn);     /* the pending action (A_*) or A_NONE */
void app_backdrop_changed(App *a);
const char *tool_friendly(const char *raw, const char **desc, int *cat, int *icon);
#endif
