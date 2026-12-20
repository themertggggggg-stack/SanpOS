/*
 * SanpOS Cleaner - finds broken / misnamed / outdated files by comparing SYS: with the newest AROS build.
 *   SanpCleaner [manifest]      manifest = lines "size|path" of the newest build (default SYS:System/SanpCleaner.manifest)
 * Nothing is deleted for good: chosen files are MOVED to SYS:SanpTrash/<path>, and "Restore from trash" puts them back.
 */
#include <exec/types.h>
#include <exec/memory.h>
#include <dos/dos.h>
#include <dos/dosextens.h>
#include <intuition/intuition.h>
#include <intuition/screens.h>
#include <graphics/gfx.h>
#include <graphics/rastport.h>
#include <graphics/rpattr.h>
#include <graphics/text.h>
#include <proto/exec.h>
#include <proto/dos.h>
#include <proto/intuition.h>
#include <proto/graphics.h>
#include <proto/diskfont.h>
#include <string.h>
#include <stdio.h>
#include <stdlib.h>
#include <ctype.h>

#define GREEN   0x2EE86B
#define GREEN2  0x1E9E4A
#define GREEN3  0x0F4A25
#define PANEL   0x07140C
#define GREY    0x35453B
#define WHITEG  0xD8F5E2
#define REDC    0xFF5C5C
#define AMBER   0xE8C32E

enum { ID_SCAN = 100, ID_CLEAN, ID_RESTORE, ID_PREV, ID_NEXT, ID_CLOSE, NBTN = 6 };
struct Btn { const char *label; int id; LONG x, y, w, h; };
struct Ent { LONG size; char path[200]; };
struct Row { char path[200]; char reason[110]; BOOL sel; UBYTE kind; };      /* kind 0 broken name, 1 leftover, 2 other version, 3 unknown */

#define MAXROWS 900
static struct Ent *man = NULL; static LONG nman = 0;
static struct Row *rows = NULL; static LONG nrows = 0, top = 0, scanned = 0, hover = -1;
static char manPath[160] = "SYS:System/SanpCleaner.manifest";
static char status[260] = "Press Scan. Nothing is deleted for good - removed files go to SYS:SanpTrash.";
static BOOL busy = FALSE, scannedOnce = FALSE;

static struct Screen *scr = NULL; static BOOL ownScreen = FALSE;
static struct Window *win = NULL; static struct RastPort *rp;
static struct TextFont *fBig = NULL, *fMid = NULL, *fSmall = NULL;
static LONG W, H, listX, listY, listW, listH, rowH;
static struct Btn btn[NBTN] = { { "Scan", ID_SCAN }, { "Clean selected", ID_CLEAN }, { "Restore from trash", ID_RESTORE },
                                { "Page up", ID_PREV }, { "Page down", ID_NEXT }, { "Close", ID_CLOSE } };

static void Col(ULONG rgb) { SetRPAttrs(rp, RPTAG_PenMode, FALSE, RPTAG_FgColor, rgb, TAG_DONE); }
static void Txt(struct TextFont *f, LONG x, LONG y, const char *s, ULONG rgb, BOOL bold)
{
    LONG n = (LONG)strlen(s);
    SetFont(rp, f); SetDrMd(rp, JAM1); Col(rgb);
    Move(rp, x, y + f->tf_Baseline); Text(rp, (STRPTR)s, n);
    if (bold) { Move(rp, x + 1, y + f->tf_Baseline); Text(rp, (STRPTR)s, n); }
}
static LONG TW(struct TextFont *f, const char *s) { SetFont(rp, f); return TextLength(rp, (STRPTR)s, (LONG)strlen(s)); }
static LONG Cl2(LONG v, LONG lo, LONG hi) { return v < lo ? lo : (v > hi ? hi : v); }

static LONG PerPage(void) { LONG n = listH / rowH; return n < 1 ? 1 : n; }
static LONG NSel(void) { LONG i, n = 0; for (i = 0; i < nrows; i++) if (rows[i].sel) n++; return n; }

static BOOL Enabled(int id)
{
    if (busy) return FALSE;
    if (id == ID_CLEAN) return nrows > 0 && NSel() > 0;
    if (id == ID_PREV) return top > 0;
    if (id == ID_NEXT) return top + PerPage() < nrows;
    return TRUE;
}

static void PaintButton(int i)
{
    struct Btn *b = &btn[i];
    BOOL en = Enabled(b->id), hv = (hover == i) && en;
    Col(hv ? GREEN3 : PANEL); RectFill(rp, b->x, b->y, b->x + b->w - 1, b->y + b->h - 1);
    Col(en ? (hv ? GREEN : GREEN2) : GREY);
    RectFill(rp, b->x, b->y, b->x + b->w - 1, b->y); RectFill(rp, b->x, b->y + b->h - 1, b->x + b->w - 1, b->y + b->h - 1);
    RectFill(rp, b->x, b->y, b->x, b->y + b->h - 1); RectFill(rp, b->x + b->w - 1, b->y, b->x + b->w - 1, b->y + b->h - 1);
    if (hv) RectFill(rp, b->x, b->y, b->x + 4, b->y + b->h - 1);
    Txt(fMid, b->x + 22, b->y + (b->h - fMid->tf_YSize) / 2, b->label, en ? (hv ? GREEN : WHITEG) : GREY, FALSE);
}

static void Trunc(char *s, LONG maxw)
{
    LONG n = (LONG)strlen(s);
    while (n > 4 && TW(fSmall, s) > maxw) { n--; s[n] = 0; s[n-1] = '.'; s[n-2] = '.'; }
}

static void PaintList(void)
{
    LONG i, y = listY, last = top + PerPage();
    char head[200];
    Col(0x000000); RectFill(rp, listX - 6, listY - 70, W - 1, H - 1);
    snprintf(head, sizeof(head), "%ld files found, %ld selected%s", (long)nrows, (long)NSel(), nrows > PerPage() ? "   (use Page up / Page down)" : "");
    Txt(fMid, listX, listY - 64, head, GREEN, FALSE);
    Txt(fSmall, listX, listY - 30, status, GREEN2, FALSE);
    if (last > nrows) last = nrows;
    for (i = top; i < last; i++)
    {
        struct Row *r = &rows[i];
        ULONG c = r->kind <= 1 ? REDC : AMBER;
        char line[330];
        LONG bx = listX, by = y + (rowH - 14) / 2;
        Col(GREEN2);
        RectFill(rp, bx, by, bx + 13, by); RectFill(rp, bx, by + 13, bx + 13, by + 13);
        RectFill(rp, bx, by, bx, by + 13); RectFill(rp, bx + 13, by, bx + 13, by + 13);
        if (r->sel) { Col(GREEN); RectFill(rp, bx + 3, by + 3, bx + 10, by + 10); }
        snprintf(line, sizeof(line), "%s   -   %s", r->path, r->reason);
        Trunc(line, listW - 30);
        Txt(fSmall, listX + 26, y + (rowH - fSmall->tf_YSize) / 2, line, c, FALSE);
        y += rowH;
    }
    if (nrows == 0 && scannedOnce) Txt(fMid, listX, listY + 10, "Everything matches the newest AROS files. Nothing to clean.", GREEN, FALSE);
}

static void PaintAll(void)
{
    LONG i;
    Col(0x000000); RectFill(rp, 0, 0, W - 1, H - 1);
    Txt(fBig, W / 16, H / 12, "SanpOS", GREEN, TRUE);
    Txt(fBig, W / 16 + TW(fBig, "SanpOS "), H / 12, "Cleaner", WHITEG, FALSE);
    Txt(fSmall, W / 16 + 4, H / 12 + fBig->tf_YSize + 14, "Red = broken names and leftovers (selected).  Amber = different version / unknown (not selected).", GREEN2, FALSE);
    for (i = 0; i < NBTN; i++) PaintButton((int)i);
    PaintList();
}

static void Pump(void)
{
    struct IntuiMessage *m;
    while ((m = (struct IntuiMessage *)GetMsg(win->UserPort))) ReplyMsg((struct Message *)m);
}
static void Say(const char *s) { snprintf(status, sizeof(status), "%s", s); PaintList(); Pump(); }

/* ---------------------------------------------------------------- files */
static BOOL Exists(const char *p) { BPTR l = Lock((STRPTR)p, SHARED_LOCK); if (l) { UnLock(l); return TRUE; } return FALSE; }
static void MakeDirs(const char *path)
{
    char tmp[320]; int i;
    strncpy(tmp, path, sizeof(tmp) - 1); tmp[sizeof(tmp) - 1] = 0;
    for (i = 0; tmp[i]; i++)
        if (tmp[i] == '/') { BPTR l; tmp[i] = 0; if (!Exists(tmp)) { l = CreateDir((STRPTR)tmp); if (l) UnLock(l); } tmp[i] = '/'; }
}
static BOOL CopyFile(const char *from, const char *to)
{
    BPTR in, out; UBYTE *buf; LONG n; BOOL ok = TRUE;
    if (!(buf = AllocVec(65536, MEMF_ANY))) return FALSE;
    if (!(in = Open((STRPTR)from, MODE_OLDFILE))) { FreeVec(buf); return FALSE; }
    if (!(out = Open((STRPTR)to, MODE_NEWFILE))) { Close(in); FreeVec(buf); return FALSE; }
    while ((n = Read(in, buf, 65536)) > 0) if (Write(out, buf, n) != n) { ok = FALSE; break; }
    if (n < 0) ok = FALSE;
    Close(out); Close(in); FreeVec(buf);
    return ok;
}
static BOOL MoveFile(const char *from, const char *to)
{
    if (Exists(to)) DeleteFile((STRPTR)to);
    if (Rename((STRPTR)from, (STRPTR)to)) return TRUE;
    if (CopyFile(from, to)) { if (DeleteFile((STRPTR)from)) return TRUE; DeleteFile((STRPTR)to); }
    return FALSE;
}

static BOOL LoadManifest(void)
{
    char line[260]; BPTR f; LONG cap = 30000;
    if (!(f = Open((STRPTR)manPath, MODE_OLDFILE))) return FALSE;
    man = AllocVec(cap * sizeof(struct Ent), MEMF_CLEAR);
    if (!man) { Close(f); return FALSE; }
    while (FGets(f, (STRPTR)line, sizeof(line)) && nman < cap)
    {
        char *bar = strchr(line, '|'); int n = (int)strlen(line);
        while (n > 0 && (line[n-1] == '\n' || line[n-1] == '\r')) line[--n] = 0;
        if (!bar || strlen(bar + 1) >= sizeof(man[0].path)) continue;
        *bar = 0; man[nman].size = atol(line); strcpy(man[nman].path, bar + 1); nman++;
    }
    Close(f);
    return nman > 0;
}

static void Norm(const char *s, char *out, int n)             /* lower case letters and digits only */
{
    int j = 0;
    for (; *s && j < n - 1; s++) if (isalnum((unsigned char)*s)) out[j++] = (char)tolower((unsigned char)*s);
    out[j] = 0;
}
static const char *Base(const char *p) { const char *b = strrchr(p, '/'); return b ? b + 1 : p; }
static int DirLen(const char *p) { const char *b = strrchr(p, '/'); return b ? (int)(b - p) : 0; }

static BOOL Protected(const char *rel)       /* your own look / mods are never touched */
{
    static const char *skip[] = { "wanderer", "deco", "theme", "icon", "png", "datatype", "workbench.library", "z.library",
                                  "cybergraphics", "about", "sanp", "zune", ".info", ".backdrop", NULL };
    char low[220]; int i, n;
    for (n = 0; rel[n] && n < 219; n++) low[n] = (char)tolower((unsigned char)rel[n]);
    low[n] = 0;
    for (i = 0; skip[i]; i++) if (strstr(low, skip[i])) return TRUE;
    return FALSE;
}

static void AddRow(const char *rel, const char *why, UBYTE kind, BOOL sel)
{
    if (nrows >= MAXROWS) return;
    strncpy(rows[nrows].path, rel, sizeof(rows[0].path) - 1);
    strncpy(rows[nrows].reason, why, sizeof(rows[0].reason) - 1);
    rows[nrows].kind = kind; rows[nrows].sel = sel; nrows++;
}

static void Check(const char *rel, LONG size, BOOL inCore)
{
    LONG i; char why[120]; const char *b = Base(rel); int bl = (int)strlen(b), dl = DirLen(rel);
    char na[80], nm[80]; int lena, lenm;
    if (Protected(rel)) return;
    for (i = 0; i < nman; i++)                                          /* exact match (ignoring upper/lower case) */
        if (!stricmp(man[i].path, rel))
        {
            if (man[i].size != size) { snprintf(why, sizeof(why), "different version (yours %ld bytes, newest %ld) - run the update", (long)size, (long)man[i].size); AddRow(rel, why, 2, FALSE); }
            return;
        }
    if ((bl > 5 && !stricmp(b + bl - 5, ".orig")) || (bl > 8 && !stricmp(b + bl - 8, ".sanpold")) || (bl > 8 && !stricmp(b + bl - 8, ".sanpnew")))
    { AddRow(rel, "leftover backup copy (can cause driver errors at boot)", 1, TRUE); return; }
    if (strchr(b, ';') || strchr(b, '~') || b[bl - 1] == '.') { AddRow(rel, "broken file name", 0, TRUE); return; }
    Norm(b, na, sizeof(na)); lena = (int)strlen(na);
    for (i = 0; i < nman; i++)                                          /* looks like a mangled copy of a real file in the same folder? */
    {
        const char *mb = Base(man[i].path);
        if (DirLen(man[i].path) != dl || strnicmp(man[i].path, rel, dl)) continue;
        Norm(mb, nm, sizeof(nm)); lenm = (int)strlen(nm);
        if ((lena == lenm && !strcmp(na, nm)) ||
            (lena >= 4 && lenm > lena && !strncmp(nm, na, lena)) ||
            (lenm >= 4 && lena > lenm && lena - lenm <= 3 && !strncmp(na, nm, lenm)))
        {
            snprintf(why, sizeof(why), "broken copy of %s (%s size)", mb, man[i].size == size ? "same" : "different");
            AddRow(rel, why, 0, TRUE); return;
        }
    }
    if (inCore) AddRow(rel, "not part of the newest AROS (unknown - kept unless you select it)", 3, FALSE);
}

static void Walk(const char *abs, const char *rel, BOOL inCore)
{
    BPTR l = Lock((STRPTR)abs, SHARED_LOCK);
    struct FileInfoBlock *fib;
    if (!l) return;
    if (!(fib = AllocDosObject(DOS_FIB, NULL))) { UnLock(l); return; }
    if (Examine(l, fib))
        while (ExNext(l, fib))
        {
            char a[300], r[260];
            snprintf(a, sizeof(a), "%s%s%s", abs, abs[strlen(abs) - 1] == ':' ? "" : "/", fib->fib_FileName);
            snprintf(r, sizeof(r), "%s/%s", rel, fib->fib_FileName);
            if (fib->fib_DirEntryType > 0) Walk(a, r, inCore);
            else
            {
                scanned++;
                if ((scanned & 31) == 0) { char s[260]; snprintf(s, sizeof(s), "Scanning %ld files...  %s", (long)scanned, r); Say(s); }
                Check(r, fib->fib_Size, inCore);
            }
        }
    FreeDosObject(DOS_FIB, fib); UnLock(l);
}

static void DoScan(void)
{
    static const char *roots[] = { "Libs", "Devs", "Classes", "C", "L", "Tools", "Utilities", "System", "Rexxc", "Contrib", "Extras", NULL };
    int i;
    busy = TRUE; nrows = 0; top = 0; scanned = 0;
    for (i = 0; i < NBTN; i++) PaintButton(i);
    for (i = 0; roots[i]; i++)
    {
        char a[40], s[100];
        snprintf(a, sizeof(a), "SYS:%s", roots[i]);
        snprintf(s, sizeof(s), "Scanning %s ...", roots[i]); Say(s);
        Walk(a, roots[i], i < 3);
    }
    busy = FALSE; scannedOnce = TRUE;
    snprintf(status, sizeof(status), "Scan finished: %ld files checked. Click a row to select or unselect it, then press Clean selected.", (long)scanned);
    PaintAll();
}

static void DoClean(void)
{
    LONG i, ok = 0, bad = 0; BPTR lst;
    busy = TRUE; PaintAll();
    lst = Open((STRPTR)"SYS:SanpTrash/trash.list", MODE_READWRITE);
    if (!lst) { MakeDirs("SYS:SanpTrash/x"); lst = Open((STRPTR)"SYS:SanpTrash/trash.list", MODE_READWRITE); }
    if (lst) Seek(lst, 0, OFFSET_END);
    for (i = 0; i < nrows; i++)
        if (rows[i].sel)
        {
            char from[260], to[260];
            snprintf(from, sizeof(from), "SYS:%s", rows[i].path);
            snprintf(to, sizeof(to), "SYS:SanpTrash/%s", rows[i].path);
            MakeDirs(to);
            if (MoveFile(from, to)) { ok++; if (lst) { FPuts(lst, (STRPTR)rows[i].path); FPuts(lst, (STRPTR)"\n"); } rows[i].sel = FALSE; rows[i].kind = 9; }
            else bad++;
            if ((ok + bad) % 4 == 0) { char s[260]; snprintf(s, sizeof(s), "Moved %ld files to SYS:SanpTrash...", (long)ok); Say(s); }
        }
    if (lst) Close(lst);
    { LONG j = 0; for (i = 0; i < nrows; i++) if (rows[i].kind != 9) rows[j++] = rows[i]; nrows = j; }
    top = 0; busy = FALSE;
    snprintf(status, sizeof(status), "Moved %ld files to SYS:SanpTrash (%ld could not be moved: in use). Reboot to finish.", (long)ok, (long)bad);
    PaintAll();
}

static void DoRestore(void)
{
    BPTR f; char line[260]; LONG ok = 0;
    busy = TRUE; PaintAll();
    if ((f = Open((STRPTR)"SYS:SanpTrash/trash.list", MODE_OLDFILE)))
    {
        while (FGets(f, (STRPTR)line, sizeof(line)))
        {
            char from[300], to[300]; int n = (int)strlen(line);
            while (n > 0 && (line[n-1] == '\n' || line[n-1] == '\r')) line[--n] = 0;
            if (!n) continue;
            snprintf(from, sizeof(from), "SYS:SanpTrash/%s", line); snprintf(to, sizeof(to), "SYS:%s", line);
            if (Exists(from)) { MakeDirs(to); if (MoveFile(from, to)) ok++; }
        }
        Close(f);
        DeleteFile((STRPTR)"SYS:SanpTrash/trash.list");
    }
    busy = FALSE;
    snprintf(status, sizeof(status), "Restored %ld files from SYS:SanpTrash.", (long)ok);
    PaintAll();
}

static struct TextFont *OpenBig(LONG size)
{
    static const char *names[] = { "arial.font", "Roboto.font", "DejaVuSans.font", "verdana.font", "helvetica.font", NULL };
    struct TextAttr ta; struct TextFont *f; int i;
    for (i = 0; names[i]; i++)
    {
        ta.ta_Name = (STRPTR)names[i]; ta.ta_YSize = (UWORD)size; ta.ta_Style = 0; ta.ta_Flags = 0;
        if ((f = OpenDiskFont(&ta))) return f;
    }
    return NULL;
}

int main(int argc, char **argv)
{
    BOOL run = TRUE; LONG i, colX, bh, gap;
    if (argc > 1) { strncpy(manPath, argv[1], sizeof(manPath) - 20); manPath[sizeof(manPath) - 20] = 0; if (manPath[strlen(manPath) - 1] == ':') strcat(manPath, "Manifest.txt"); }
    if (!LoadManifest()) { printf("Can't read the file list %s\n", manPath); return RETURN_FAIL; }
    rows = AllocVec(MAXROWS * sizeof(struct Row), MEMF_CLEAR);
    if (!rows) return RETURN_FAIL;

    scr = OpenScreenTags(NULL, SA_LikeWorkbench, TRUE, SA_ShowTitle, FALSE, SA_Quiet, TRUE, SA_Title, (IPTR)"SanpOS Cleaner", TAG_DONE);
    if (scr) ownScreen = TRUE; else scr = LockPubScreen(NULL);
    if (!scr) return RETURN_FAIL;
    W = scr->Width; H = scr->Height;
    win = OpenWindowTags(NULL, WA_Left, 0, WA_Top, 0, WA_Width, W, WA_Height, H,
        ownScreen ? WA_CustomScreen : WA_PubScreen, (IPTR)scr,
        WA_Borderless, TRUE, WA_Backdrop, TRUE, WA_Activate, TRUE, WA_RMBTrap, TRUE, WA_SmartRefresh, TRUE, WA_NoCareRefresh, TRUE, WA_ReportMouse, TRUE,
        WA_IDCMP, IDCMP_MOUSEBUTTONS | IDCMP_MOUSEMOVE | IDCMP_RAWKEY, TAG_DONE);
    if (!win) return RETURN_FAIL;
    rp = win->RPort;
    fBig = OpenBig(Cl2(H / 18, 30, 64)); fMid = OpenBig(Cl2(H / 40, 16, 28)); fSmall = OpenBig(Cl2(H / 54, 12, 20));
    if (!fBig) fBig = scr->RastPort.Font;
    if (!fMid) fMid = scr->RastPort.Font;
    if (!fSmall) fSmall = scr->RastPort.Font;

    colX = W / 16; bh = Cl2(H / 15, 40, 70); gap = bh / 3;
    for (i = 0; i < NBTN; i++) { btn[i].x = colX; btn[i].w = Cl2(W / 5, 260, 420); btn[i].h = bh; btn[i].y = H / 4 + i * (bh + gap); }
    listX = colX + btn[0].w + W / 14; listW = W - listX - W / 14; listY = H / 4 + 70; rowH = fSmall->tf_YSize + 10; listH = H - listY - H / 14;
    PaintAll();

    while (run)
    {
        struct IntuiMessage *m;
        ULONG sig = Wait((1UL << win->UserPort->mp_SigBit) | SIGBREAKF_CTRL_C);
        if (sig & SIGBREAKF_CTRL_C) break;
        while ((m = (struct IntuiMessage *)GetMsg(win->UserPort)))
        {
            ULONG cls = m->Class; UWORD code = m->Code; WORD mx = m->MouseX, my = m->MouseY; LONG hit = -1;
            ReplyMsg((struct Message *)m);
            for (i = 0; i < NBTN; i++) if (mx >= btn[i].x && mx < btn[i].x + btn[i].w && my >= btn[i].y && my < btn[i].y + btn[i].h) hit = i;
            if (cls == IDCMP_MOUSEMOVE && hit != hover)
            {
                LONG old = hover; hover = hit;
                if (old >= 0) PaintButton((int)old);
                if (hover >= 0) PaintButton((int)hover);
            }
            else if (cls == IDCMP_MOUSEBUTTONS && code == SELECTUP)
            {
                if (hit >= 0 && Enabled(btn[hit].id))
                {
                    switch (btn[hit].id)
                    {
                        case ID_SCAN: DoScan(); break;
                        case ID_CLEAN: DoClean(); break;
                        case ID_RESTORE: DoRestore(); break;
                        case ID_PREV: top -= PerPage(); if (top < 0) top = 0; PaintAll(); break;
                        case ID_NEXT: top += PerPage(); PaintAll(); break;
                        case ID_CLOSE: run = FALSE; break;
                    }
                }
                else if (hit < 0 && !busy && mx >= listX && my >= listY && my < listY + PerPage() * rowH)
                {
                    LONG r = top + (my - listY) / rowH;
                    if (r < nrows) { rows[r].sel = !rows[r].sel; PaintList(); for (i = 0; i < NBTN; i++) PaintButton((int)i); }
                }
            }
            else if (cls == IDCMP_RAWKEY && !busy)
            {
                if (code == 0x45) run = FALSE;
                else if (code == 0x4D || code == 0x7A) { if (top + PerPage() < nrows) { top += 3; PaintAll(); } }
                else if (code == 0x4C || code == 0x7B) { if (top > 0) { top -= 3; if (top < 0) top = 0; PaintAll(); } }
            }
        }
    }
    if (win) CloseWindow(win);
    if (fBig && fBig != scr->RastPort.Font) CloseFont(fBig);
    if (fMid && fMid != scr->RastPort.Font) CloseFont(fMid);
    if (fSmall && fSmall != scr->RastPort.Font) CloseFont(fSmall);
    if (ownScreen) CloseScreen(scr); else UnlockPubScreen(NULL, scr);
    FreeVec(rows); FreeVec(man);
    return RETURN_OK;
}
