/* SanpSave 1.0 - the SanpOS "Save As / Open" window.  Starts in "My Workspace".
   Usage:  SanpSave SAVE|OPEN [NAME <file>] [EXT <ext>] [TITLE <text>] TO <file>
   Writes the chosen full path into the TO file.  Exit code 0 = chosen, 5 = cancelled.
   Original code (Zune/MUI). */
#include <exec/types.h>
#include <exec/memory.h>
#include <dos/dos.h>
#include <dos/dosextens.h>
#include <dos/rdargs.h>
#include <libraries/mui.h>
#include <proto/exec.h>
#include <proto/dos.h>
#include <proto/intuition.h>
#include <proto/utility.h>
#include <proto/muimaster.h>
#include <string.h>
#include <stdio.h>
#include <stdlib.h>
#include <ctype.h>

const char verstag[] = "$VER: SanpSave 1.0 (4.11.2026)";

enum { ID_NONE = 0, ID_OK = 1, ID_CANCEL, ID_UP, ID_WS, ID_DESK, ID_SYS, ID_RAM, ID_SEL, ID_DBL, ID_MK };

typedef struct { char name[112]; int dir; } Ent;
static Ent *E = NULL; static int NE = 0, CAP = 0;
static char cur[512], wspath[512], pathtxt[640], namebuf[256];
static Object *app, *win, *list, *pathobj, *nameobj, *mkobj, *warn, *okbtn;
static int saveMode = 1;
static char deftext[64];

static int ci_end(const char *s, const char *suf)
{
    size_t a = strlen(s), b = strlen(suf);
    if (a < b) return 0;
    for (size_t i = 0; i < b; i++) if (tolower((unsigned char)s[a - b + i]) != tolower((unsigned char)suf[i])) return 0;
    return 1;
}
static int ci_cmp(const char *a, const char *b)
{
    while (*a && *b) { int d = tolower((unsigned char)*a) - tolower((unsigned char)*b); if (d) return d; a++; b++; }
    return tolower((unsigned char)*a) - tolower((unsigned char)*b);
}
static int ci_prefix(const char *s, const char *p)
{
    while (*p) { if (tolower((unsigned char)*s) != tolower((unsigned char)*p)) return 0; s++; p++; }
    return 1;
}
static int Exists(const char *p, int *isdir)
{
    BPTR l = Lock((STRPTR)p, SHARED_LOCK);
    struct FileInfoBlock *fib; int ok = 0;
    if (!l) return 0;
    fib = (struct FileInfoBlock *)AllocDosObject(DOS_FIB, NULL);
    if (fib) { if (Examine(l, fib)) { ok = 1; if (isdir) *isdir = fib->fib_DirEntryType > 0; } FreeDosObject(DOS_FIB, fib); }
    UnLock(l);
    return ok;
}
static void WorkspacePath(void)
{
    char t[512];
    if (GetVar((STRPTR)"SanpOS/Workspace", (STRPTR)t, sizeof t, 0) > 0) { strncpy(wspath, t, sizeof wspath - 1); wspath[sizeof wspath - 1] = 0; }
    else if (Exists("SYS:My Workspace", NULL)) strcpy(wspath, "SYS:My Workspace");
    else if (Exists("SYS:Desktop/My Workspace", NULL)) strcpy(wspath, "SYS:Desktop/My Workspace");
    else strcpy(wspath, "SYS:My Workspace");
    if (!Exists(wspath, NULL)) {          /* create it on first use */
        char par[512]; strcpy(par, wspath);
        { STRPTR pp = PathPart((STRPTR)par); if (pp) *pp = 0; }
        if (par[0] && !Exists(par, NULL)) { BPTR l = CreateDir((STRPTR)par); if (l) UnLock(l); }
        { BPTR l = CreateDir((STRPTR)wspath); if (l) UnLock(l); }
    }
}
static int cmpent(const void *a, const void *b)
{
    const Ent *x = a, *y = b;
    if (x->dir != y->dir) return y->dir - x->dir;
    return ci_cmp(x->name, y->name);
}
static void AddEnt(const char *n, int dir)
{
    if (NE >= CAP) { CAP = CAP ? CAP * 2 : 128; E = realloc(E, sizeof(Ent) * CAP); if (!E) { NE = CAP = 0; return; } }
    strncpy(E[NE].name, n, sizeof E[NE].name - 1); E[NE].name[sizeof E[NE].name - 1] = 0; E[NE].dir = dir; NE++;
}
static void Friendly(char *out, size_t n)
{
    size_t wl = strlen(wspath);
    if (ci_prefix(cur, wspath) && (cur[wl] == 0 || cur[wl] == '/')) {
        const char *r = cur + wl; if (*r == '/') r++;
        snprintf(out, n, "My Workspace");
        while (*r) {
            const char *s = strchr(r, '/'); size_t len = s ? (size_t)(s - r) : strlen(r);
            size_t o = strlen(out); if (o + len + 4 >= n) break;
            memcpy(out + o, " > ", 3); memcpy(out + o + 3, r, len); out[o + 3 + len] = 0;
            r += len; if (*r == '/') r++;
        }
    } else snprintf(out, n, "%s", cur);
}
static void Refresh(void)
{
    BPTR l; struct FileInfoBlock *fib; char row[160]; int i;
    NE = 0;
    l = Lock((STRPTR)cur, SHARED_LOCK);
    if (l) {
        fib = (struct FileInfoBlock *)AllocDosObject(DOS_FIB, NULL);
        if (fib) {
            if (Examine(l, fib)) while (ExNext(l, fib)) {
                if (ci_end((char *)fib->fib_FileName, ".info")) continue;       /* hide icon files */
                AddEnt((char *)fib->fib_FileName, fib->fib_DirEntryType > 0);
            }
            FreeDosObject(DOS_FIB, fib);
        }
        UnLock(l);
    }
    if (NE > 1) qsort(E, NE, sizeof(Ent), cmpent);
    set(list, MUIA_List_Quiet, TRUE);
    DoMethod(list, MUIM_List_Clear);
    for (i = 0; i < NE; i++) {
        if (E[i].dir) snprintf(row, sizeof row, "\33b[Folder]  %s", E[i].name);
        else snprintf(row, sizeof row, "%s", E[i].name);
        DoMethod(list, MUIM_List_InsertSingle, (IPTR)row, MUIV_List_Insert_Bottom);
    }
    set(list, MUIA_List_Quiet, FALSE);
    Friendly(pathtxt, sizeof pathtxt);
    set(pathobj, MUIA_Text_Contents, (IPTR)pathtxt);
    set(warn, MUIA_ShowMe, ci_prefix(cur, "RAM:") ? TRUE : FALSE);
}
static void GoTo(const char *p)
{
    strncpy(cur, p, sizeof cur - 1); cur[sizeof cur - 1] = 0;
    Refresh();
}
static void GoUp(void)
{
    size_t n = strlen(cur);
    STRPTR pp;
    if (n == 0 || cur[n - 1] == ':') return;
    pp = PathPart((STRPTR)cur);
    if (pp) { *pp = 0; if (!strchr(cur, ':')) strcat(cur, ":"); }
    Refresh();
}
static int Active(void)
{
    IPTR a = MUIV_List_Active_Off; get(list, MUIA_List_Active, &a);
    if ((LONG)a < 0 || (LONG)a >= NE) return -1;
    return (int)a;
}
static void SaveMsg(const char *t)
{
    char buf[400]; size_t i = 0, j = 0;
    while (t[i] && j < sizeof buf - 2) { if (t[i] == '%') buf[j++] = '%'; buf[j++] = t[i++]; }
    buf[j] = 0;
    MUI_RequestA(app, win, 0, (char *)"SanpSave", (char *)"*_OK", buf, NULL);
}
static int Confirm(const char *t)
{
    char buf[500]; size_t i = 0, j = 0;
    while (t[i] && j < sizeof buf - 2) { if (t[i] == '%') buf[j++] = '%'; buf[j++] = t[i++]; }
    buf[j] = 0;
    return (int)MUI_RequestA(app, win, 0, (char *)"Save As", (char *)"*_Replace|_Cancel", buf, NULL);
}
static void MakeFolder(void)
{
    IPTR s = 0; char nm[128], full[640]; BPTR l;
    get(mkobj, MUIA_String_Contents, &s);
    strncpy(nm, (char *)s, sizeof nm - 1); nm[sizeof nm - 1] = 0;
    if (!nm[0]) { SaveMsg("Type a name for the new folder first."); return; }
    if (strpbrk(nm, ":/")) { SaveMsg("A folder name cannot contain : or /"); return; }
    strcpy(full, cur); AddPart((STRPTR)full, (STRPTR)nm, sizeof full);
    if (Exists(full, NULL)) { SaveMsg("That name is already used here."); return; }
    l = CreateDir((STRPTR)full);
    if (!l) { SaveMsg("Could not create the folder here."); return; }
    UnLock(l);
    set(mkobj, MUIA_String_Contents, (IPTR)"");
    Refresh();
}
static int Accept(char *res, size_t rn)
{
    IPTR s = 0; char nm[256], full[800]; int isdir = 0, ex;
    get(nameobj, MUIA_String_Contents, &s);
    strncpy(nm, (char *)s, sizeof nm - 1); nm[sizeof nm - 1] = 0;
    { size_t k = strlen(nm); while (k && nm[k - 1] == ' ') nm[--k] = 0; }
    if (!nm[0]) { SaveMsg(saveMode ? "Type a name for your file first." : "Pick a file from the list first."); return 0; }
    if (strpbrk(nm, ":/")) { SaveMsg("A file name cannot contain : or /"); return 0; }
    if (saveMode && deftext[0] && !strchr(nm, '.')) { strncat(nm, ".", sizeof nm - strlen(nm) - 1); strncat(nm, deftext, sizeof nm - strlen(nm) - 1); }
    strcpy(full, cur); AddPart((STRPTR)full, (STRPTR)nm, sizeof full);
    ex = Exists(full, &isdir);
    if (ex && isdir) { GoTo(full); return 0; }
    if (saveMode) {
        if (ex) { char q[400]; snprintf(q, sizeof q, "A file named \"%s\" already exists here.\nDo you want to replace it?", nm); if (!Confirm(q)) return 0; }
    } else if (!ex) { SaveMsg("That file does not exist here."); return 0; }
    strncpy(res, full, rn - 1); res[rn - 1] = 0;
    return 1;
}

int main(void)
{
    struct RDArgs *rda; SIPTR args[5] = { 0, 0, 0, 0, 0 };   /* MODE, NAME, EXT, TITLE, TO */
    char title[160], result[800]; int ret = RETURN_WARN, run = 1;
    Object *bws, *bdesk, *bsys, *bram, *bup, *bmk, *bcan;
    ULONG sigs = 0, id;

    rda = ReadArgs((STRPTR)"MODE/A,NAME/K,EXT/K,TITLE/K,TO/K/A", (SIPTR *)args, NULL);
    if (!rda) { PrintFault(IoErr(), (STRPTR)"SanpSave"); return RETURN_FAIL; }
    saveMode = !(args[0] && ci_prefix((char *)args[0], "OPEN"));
    strncpy(namebuf, args[1] ? (char *)args[1] : "", sizeof namebuf - 1);
    strncpy(deftext, args[2] ? (char *)args[2] : "", sizeof deftext - 1);
    if (deftext[0] == '.') memmove(deftext, deftext + 1, strlen(deftext));
    snprintf(title, sizeof title, "%s", args[3] ? (char *)args[3] : (saveMode ? "Save As" : "Open a File"));

    WorkspacePath();
    strcpy(cur, wspath);

    bws = SimpleButton((STRPTR)"My Workspace");
    bdesk = SimpleButton((STRPTR)"Desktop");
    bsys = SimpleButton((STRPTR)"System Disk");
    bram = SimpleButton((STRPTR)"Temporary (RAM)");
    bup = SimpleButton((STRPTR)"Up one level");
    bmk = SimpleButton((STRPTR)"Create");
    bcan = SimpleButton((STRPTR)"_Cancel");
    okbtn = SimpleButton((STRPTR)(saveMode ? "_Save" : "_Open"));
    list = ListObject, InputListFrame, MUIA_List_ConstructHook, MUIV_List_ConstructHook_String, MUIA_List_DestructHook, MUIV_List_DestructHook_String, End;
    pathobj = TextObject, TextFrame, MUIA_Background, MUII_TextBack, MUIA_Text_Contents, (IPTR)"My Workspace", End;
    nameobj = StringObject, StringFrame, MUIA_String_MaxLen, 200, MUIA_String_Contents, (IPTR)namebuf, End;
    mkobj = StringObject, StringFrame, MUIA_String_MaxLen, 100, End;
    warn = TextObject, MUIA_Text_Contents, (IPTR)"\33cFiles in RAM are erased when the computer turns off. Use My Workspace to keep them.", MUIA_ShowMe, FALSE, End;

    app = ApplicationObject,
        MUIA_Application_Title, (IPTR)"SanpSave", MUIA_Application_Version, (IPTR)"$VER: SanpSave 1.0 (4.11.2026)",
        MUIA_Application_Copyright, (IPTR)"SanpOS", MUIA_Application_Author, (IPTR)"SanpOS",
        MUIA_Application_Description, (IPTR)"SanpOS Save As window", MUIA_Application_Base, (IPTR)"SANPSAVE",
        SubWindow, win = WindowObject,
            MUIA_Window_Title, (IPTR)title, MUIA_Window_ID, MAKE_ID('S','S','V','1'),
            MUIA_Window_Width, MUIV_Window_Width_Visible(52), MUIA_Window_Height, MUIV_Window_Height_Visible(62),
            WindowContents, VGroup,
                Child, HGroup,
                    Child, Label2((STRPTR)"Folder:"), Child, pathobj, Child, bup,
                End,
                Child, HGroup,
                    Child, VGroup, GroupFrameT("Places"), MUIA_Weight, 30,
                        Child, bws, Child, bdesk, Child, bsys, Child, bram, Child, HVSpace,
                    End,
                    Child, ListviewObject, MUIA_Listview_List, list, End,
                End,
                Child, warn,
                Child, HGroup, Child, Label2((STRPTR)"New folder:"), Child, mkobj, Child, bmk, End,
                Child, HGroup, Child, Label2((STRPTR)(saveMode ? "File name:" : "File:")), Child, nameobj, End,
                Child, HGroup, Child, okbtn, Child, HSpace(0), Child, bcan, End,
            End,
        End,
    End;
    if (!app) { FreeArgs(rda); PrintFault(ERROR_NO_FREE_STORE, (STRPTR)"SanpSave (needs muimaster.library)"); return RETURN_FAIL; }

    DoMethod(win, MUIM_Notify, MUIA_Window_CloseRequest, TRUE, app, 2, MUIM_Application_ReturnID, ID_CANCEL);
    DoMethod(bws, MUIM_Notify, MUIA_Pressed, FALSE, app, 2, MUIM_Application_ReturnID, ID_WS);
    DoMethod(bdesk, MUIM_Notify, MUIA_Pressed, FALSE, app, 2, MUIM_Application_ReturnID, ID_DESK);
    DoMethod(bsys, MUIM_Notify, MUIA_Pressed, FALSE, app, 2, MUIM_Application_ReturnID, ID_SYS);
    DoMethod(bram, MUIM_Notify, MUIA_Pressed, FALSE, app, 2, MUIM_Application_ReturnID, ID_RAM);
    DoMethod(bup, MUIM_Notify, MUIA_Pressed, FALSE, app, 2, MUIM_Application_ReturnID, ID_UP);
    DoMethod(bmk, MUIM_Notify, MUIA_Pressed, FALSE, app, 2, MUIM_Application_ReturnID, ID_MK);
    DoMethod(okbtn, MUIM_Notify, MUIA_Pressed, FALSE, app, 2, MUIM_Application_ReturnID, ID_OK);
    DoMethod(nameobj, MUIM_Notify, MUIA_String_Acknowledge, MUIV_EveryTime, app, 2, MUIM_Application_ReturnID, ID_OK);
    DoMethod(mkobj, MUIM_Notify, MUIA_String_Acknowledge, MUIV_EveryTime, app, 2, MUIM_Application_ReturnID, ID_MK);
    DoMethod(list, MUIM_Notify, MUIA_List_Active, MUIV_EveryTime, app, 2, MUIM_Application_ReturnID, ID_SEL);
    DoMethod(list, MUIM_Notify, MUIA_Listview_DoubleClick, TRUE, app, 2, MUIM_Application_ReturnID, ID_DBL);
    DoMethod(bcan, MUIM_Notify, MUIA_Pressed, FALSE, app, 2, MUIM_Application_ReturnID, ID_CANCEL);
    Refresh();
    set(win, MUIA_Window_Open, TRUE);
    set(win, MUIA_Window_ActiveObject, (IPTR)nameobj);

    while (run) {
        while (run && (id = DoMethod(app, MUIM_Application_NewInput, &sigs)) != 0) {
            switch (id) {
            case MUIV_Application_ReturnID_Quit: case ID_CANCEL: run = 0; break;
            case ID_WS: GoTo(wspath); break;
            case ID_DESK: { char d[512]; strcpy(d, wspath); { STRPTR pp = PathPart((STRPTR)d); if (pp) *pp = 0; } GoTo(d[0] ? d : "SYS:"); } break;
            case ID_SYS: GoTo("SYS:"); break;
            case ID_RAM: GoTo("RAM:"); break;
            case ID_UP: GoUp(); break;
            case ID_MK: MakeFolder(); break;
            case ID_SEL: { int a = Active(); if (a >= 0 && !E[a].dir) set(nameobj, MUIA_String_Contents, (IPTR)E[a].name); } break;
            case ID_DBL: { int a = Active(); if (a >= 0) {
                    if (E[a].dir) { char d[640]; strcpy(d, cur); AddPart((STRPTR)d, (STRPTR)E[a].name, sizeof d); GoTo(d); }
                    else { set(nameobj, MUIA_String_Contents, (IPTR)E[a].name); if (Accept(result, sizeof result)) { ret = RETURN_OK; run = 0; } }
                } } break;
            case ID_OK: if (Accept(result, sizeof result)) { ret = RETURN_OK; run = 0; } break;
            }
        }
        if (run) { ULONG got = Wait(sigs | SIGBREAKF_CTRL_C); if (got & SIGBREAKF_CTRL_C) run = 0; }
    }
    set(win, MUIA_Window_Open, FALSE);
    MUI_DisposeObject(app);
    if (ret == RETURN_OK) {
        BPTR f = Open((STRPTR)args[4], MODE_NEWFILE);
        if (f) { Write(f, result, strlen(result)); Close(f); } else ret = RETURN_FAIL;
    }
    FreeArgs(rda);
    free(E);
    return ret;
}
