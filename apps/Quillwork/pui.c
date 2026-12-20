/* pui.c - Quillwork user interface: menu strip, toolbar, find bar, text area, scrollbar, status bar, popups and dialogs.
 * Everything is drawn with the portable software renderer and our own fonts. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include "gfx.h"
#include "parch.h"
#include "pui.h"

int (*UI_AskOpen)(char *path, int n) = NULL;
int (*UI_AskSave)(char *path, int n, const char *suggest) = NULL;
int (*Plat_IsDark)(void) = NULL;

/* ------------------------------------------------------------------ theme */
typedef struct { u32 bg, panel, paper, text, sub, accent, hover, press, line, field, selA, danger, onAccent; int selAlpha; } Theme;
static const Theme LIGHT = { RGB(243,243,243), RGB(255,255,255), RGB(255,255,255), RGB(27,27,27), RGB(96,96,96), RGB(0,103,192), RGB(229,229,229), RGB(214,214,214), RGB(224,224,224), RGB(249,249,249), RGB(0,103,192), RGB(196,43,28), RGB(255,255,255), 70 };
static const Theme DARK  = { RGB(32,32,32),   RGB(43,43,43),   RGB(30,30,30),   RGB(240,240,240), RGB(160,160,160), RGB(96,205,255), RGB(62,62,62),   RGB(78,78,78),   RGB(58,58,58),   RGB(50,50,50),   RGB(96,205,255), RGB(255,153,164), RGB(0,0,0), 80 };
static Theme T; static int dark;

#define MB_H 28
#define TB_H 42
#define SB_H 26
#define SCR_W 14
#define PAD 12
#define UIEM 13.5f
#define QSCALE 1.25f              /* the whole window is drawn 30% larger, to match the rest of SanpOS */

/* ------------------------------------------------------------------ state */
static Ed ed;
static int W, H, taTop, taH, findH;
static int dirty = 1, quit = 0, blink = 1, tickN = 0, ticksSinceInput = 0;
static int showStatus = 1;
static char title[640], lastErr[160];
static int hoverBtn = -1, pressBtn = -1;
static int mouseX, mouseY, mouseDown = 0, drag = 0;      /* drag: 0 none, 1 text, 2 scrollbar thumb */
static int dragOff = 0;
static int clickN = 0, lastClickTick = -100, lastClickX, lastClickY;
static int uf, ufb;                                       /* UI faces */

/* ------------------------------------------------------------------ text helpers */
static float UW(const char *s) { return PF_TextW(uf, UIEM, s, -1); }
static float UWB(const char *s) { return PF_TextW(ufb, UIEM, s, -1); }
static void UT(float x, int cy, const char *s, u32 col, int bold, int alpha)
{
    PF_DrawUI(x, cy + (int)(UIEM * 0.36f + 0.5f), bold ? ufb : uf, UIEM, s, col, alpha);
}
static void UTBig(float x, int baseline, const char *s, u32 col, float em, int bold) { PF_DrawUI(x, baseline, bold ? ufb : uf, em, s, col, 255); }
static void UTC(int cx, int cy, const char *s, u32 col, int bold, int alpha) { float w = bold ? UWB(s) : UW(s); UT(cx - w / 2, cy, s, col, bold, alpha); }
static int  Inside(int x, int y, int rx, int ry, int rw, int rh) { return x >= rx && y >= ry && x < rx + rw && y < ry + rh; }

/* ------------------------------------------------------------------ commands */
enum {
    C_NONE = 0, C_NEW, C_OPEN, C_SAVE, C_SAVEAS, C_EXIT, C_UNDO, C_REDO, C_CUT, C_COPY, C_PASTE, C_PASTEPLAIN, C_SELALL, C_FIND, C_REPLACE,
    C_ZOOMIN, C_ZOOMOUT, C_ZOOM100, C_STATUS, C_BOLD, C_ITALIC, C_UNDER, C_STRIKE, C_BIGGER, C_SMALLER, C_LEFT, C_CENTER, C_RIGHT, C_BULLET, C_INDENT, C_OUTDENT,
    C_ABOUT, C_FONTMENU, C_SIZEMENU, C_COLORMENU,
    C_FONT = 900, C_SIZE = 1000, C_COLOR = 2000
};
static const u32 palette[16] = { 0x000000, 0x7F7F7F, 0xC00000, 0xFF0000, 0xFFC000, 0xFFFF00, 0x92D050, 0x00B050, 0x00B0F0, 0x0070C0, 0x002060, 0x7030A0, 0xFF66CC, 0xA5522A, 0xBFBFBF, 0xFFFFFF };
static const int sizes[] = { 8, 9, 10, 11, 12, 14, 16, 18, 20, 24, 28, 36, 48, 72 };

/* ------------------------------------------------------------------ popups (menus, lists, colours) */
typedef struct { const char *label; const char *key; int id; int flags; } MI;      /* flags: 1 separator, 2 checked, 4 disabled, 8 sample in own family (id C_FONT+fam) */
#define MAXMI 24
static struct { int open, kind, x, y, w, h, n, hover, owner; MI it[MAXMI]; } pop;      /* kind: 0 menu, 1 list, 2 colours */
static const char *menuNames[] = { "File", "Edit", "View", "Format", "Help" };
static int menuX[6], menuW[5];

static void PopClose(void) { pop.open = 0; dirty = 1; }
static int  ItemH(const MI *m) { return (m->flags & 1) ? 9 : 26; }
static void PopOpen(int kind, int x, int y, int owner)
{
    int i, wmax = 120, h = 8;
    pop.kind = kind; pop.owner = owner; pop.hover = -1; pop.open = 1;
    if (kind != 2) {
        for (i = 0; i < pop.n; i++) {
            float w = UW(pop.it[i].label) + 44 + (pop.it[i].key ? UW(pop.it[i].key) + 28 : 0);
            if ((pop.it[i].flags & 8)) w += 34;
            if (w > wmax) wmax = (int)w;
            h += ItemH(&pop.it[i]);
        }
        pop.w = wmax; pop.h = h;
    } else { pop.w = 8 * 28 + 16; pop.h = 2 * 28 + 16 + 30; }
    if (x + pop.w > W - 4) x = W - 4 - pop.w;
    if (x < 4) x = 4;
    if (y + pop.h > H - 4) y = H - 4 - pop.h;
    pop.x = x; pop.y = y; dirty = 1;
}
static void PopItem(const char *label, const char *key, int id, int flags)
{
    if (pop.n < MAXMI) { MI *m = &pop.it[pop.n++]; m->label = label; m->key = key; m->id = id; m->flags = flags; }
}
static int PopItemAt(int x, int y)
{
    int i, yy = pop.y + 4;
    if (!Inside(x, y, pop.x, pop.y, pop.w, pop.h)) return -1;
    for (i = 0; i < pop.n; i++) { int h = ItemH(&pop.it[i]); if (y >= yy && y < yy + h) return (pop.it[i].flags & 1) ? -1 : i; yy += h; }
    return -1;
}

/* ------------------------------------------------------------------ dialog */
static struct { int open; char head[64]; char line[3][120]; int nb; char bl[3][24]; int bid[3]; int pending; } dlg;
enum { D_SAVE = 1, D_DISCARD, D_CANCEL, D_OK, D_YES };
enum { PA_NONE = 0, PA_NEW, PA_OPEN, PA_EXIT, PA_OPENPATH };
static char pendingPath[512];
static int  DoSave(int asNew);
static void Dialog(const char *head, const char *l1, const char *l2, const char *l3, int nb, const char *b0, int i0, const char *b1, int i1, const char *b2, int i2)
{
    memset(&dlg, 0, sizeof dlg); dlg.open = 1;
    snprintf(dlg.head, sizeof dlg.head, "%s", head);
    if (l1) snprintf(dlg.line[0], sizeof dlg.line[0], "%s", l1);
    if (l2) snprintf(dlg.line[1], sizeof dlg.line[1], "%s", l2);
    if (l3) snprintf(dlg.line[2], sizeof dlg.line[2], "%s", l3);
    dlg.nb = nb;
    if (nb > 0) { snprintf(dlg.bl[0], 24, "%s", b0); dlg.bid[0] = i0; }
    if (nb > 1) { snprintf(dlg.bl[1], 24, "%s", b1); dlg.bid[1] = i1; }
    if (nb > 2) { snprintf(dlg.bl[2], 24, "%s", b2); dlg.bid[2] = i2; }
    dirty = 1;
}
static void Message(const char *head, const char *text) { Dialog(head, text, NULL, NULL, 1, "OK", D_OK, NULL, 0, NULL, 0); dlg.pending = PA_NONE; }

/* ------------------------------------------------------------------ files */
static const char *BaseName(const char *p) { const char *s = p, *q; for (q = p; *q; q++) if (*q == '/' || *q == ':') s = q + 1; return s; }
static char *ReadAll(const char *path, size_t *n)
{
    FILE *f = fopen(path, "rb"); char *b; long sz;
    if (!f) return NULL;
    fseek(f, 0, SEEK_END); sz = ftell(f); fseek(f, 0, SEEK_SET);
    if (sz < 0) { fclose(f); return NULL; }
    b = (char *)malloc((size_t)sz + 1);
    if (!b) { fclose(f); return NULL; }
    *n = fread(b, 1, (size_t)sz, f); b[*n] = 0; fclose(f);
    return b;
}
static void SetTitle(void)
{
    if (ed.path[0]) snprintf(title, sizeof title, "%s%s - Quillwork", ed.modified ? "*" : "", BaseName(ed.path));
    else snprintf(title, sizeof title, "%sUntitled - Quillwork", ed.modified ? "*" : "");
}
static void LayoutAreas(void)
{
    int fh = findH;
    taTop = MB_H + TB_H + fh;
    taH = H - taTop - (showStatus ? SB_H : 0);
    if (taH < 40) taH = 40;
    Ed_Resize(&ed, W - SCR_W, taH);
}
static void LoadPath(const char *path)
{
    size_t n = 0; char *b; int rc;
    G_Busy(1);
    b = ReadAll(path, &n);
    if (!b) { G_Busy(0); Message("Quillwork", "That file could not be opened."); return; }
    rc = Ed_LoadBuf(&ed, b, n, path); free(b);
    G_Busy(0);
    if (rc) Message("Quillwork", "That file could not be read.");
    LayoutAreas(); dirty = 1;
}
static int HasFormatting(void)
{
    const Doc *d = &ed.d; int i;
    for (i = 0; i < d->n; i++) { if (d->f[i] != d->f[0] || d->f[i] != FM_DEFAULT) return 1; if (d->c[i] == 10 && d->p[i]) return 1; }
    return 0;
}
static int WriteTo(const char *path, int rtf)
{
    size_t n; char *b; FILE *f; int ok;
    G_Busy(1);
    b = Ed_SaveBuf(&ed, rtf, &n);
    f = b ? fopen(path, "wb") : NULL;
    ok = f && fwrite(b, 1, n, f) == n;
    if (f) { if (fclose(f)) ok = 0; }
    free(b);
    G_Busy(0);
    if (!ok) { Message("Quillwork", "The file could not be saved."); return 0; }
    Ed_MarkSaved(&ed, path, rtf); dirty = 1;
    return 1;
}
static int HasExt(const char *p, const char *ext)
{
    size_t a = strlen(p), b = strlen(ext), i;
    if (a < b) return 0;
    for (i = 0; i < b; i++) { char c = p[a - b + i]; if (c >= 'A' && c <= 'Z') c += 32; if (c != ext[i]) return 0; }
    return 1;
}
static int DoSave(int asNew)
{
    char path[512]; int rtf;
    if (!asNew && ed.path[0]) {
        rtf = ed.saveRTF;
        if (!rtf && HasFormatting() && !HasExt(ed.path, ".txt")) rtf = 1;
        return WriteTo(ed.path, rtf);
    }
    if (!UI_AskSave) return 0;
    snprintf(path, sizeof path, "%s", ed.path[0] ? BaseName(ed.path) : "Untitled.rtf");
    if (!UI_AskSave(path, sizeof path, path)) return 0;
    if (HasExt(path, ".txt")) rtf = 0;
    else { rtf = 1; if (!HasExt(path, ".rtf") && !strrchr(BaseName(path), '.')) strncat(path, ".rtf", sizeof path - strlen(path) - 1); }
    if (!rtf && HasFormatting()) {
        snprintf(pendingPath, sizeof pendingPath, "%s", path);
        Dialog("Save as plain text?", "Plain text files cannot keep fonts, colours or other formatting.", "The text is saved; the formatting is left out of the file.", NULL, 2, "Save as text", D_YES, "Cancel", D_CANCEL, NULL, 0);
        dlg.pending = -1;
        return 0;
    }
    return WriteTo(path, rtf);
}
static void DlgResolve(int i);
static void Do(int pa)
{
    if (pa == PA_NEW) { Ed_NewDoc(&ed); LayoutAreas(); }
    else if (pa == PA_OPEN) {
        char path[512] = "";
        if (UI_AskOpen && UI_AskOpen(path, sizeof path)) LoadPath(path);
    }
    else if (pa == PA_OPENPATH) LoadPath(pendingPath);
    else if (pa == PA_EXIT) quit = 1;
    dirty = 1;
}
static void Guard(int pa)
{
    if (ed.modified) {
        char q[200]; snprintf(q, sizeof q, "Do you want to save changes to %s?", ed.path[0] ? BaseName(ed.path) : "Untitled");
        Dialog("Quillwork", q, NULL, NULL, 3, "Save", D_SAVE, "Don't save", D_DISCARD, "Cancel", D_CANCEL);
        dlg.pending = pa;
    } else Do(pa);
}
int UI_TryClose(void) { if (!ed.modified) return 1; Guard(PA_EXIT); return 0; }
int UI_WantsQuit(void) { return quit; }
void UI_OpenPath(const char *path) { snprintf(pendingPath, sizeof pendingPath, "%s", path); Guard(PA_OPENPATH); }

/* ------------------------------------------------------------------ find bar */
static int findOpen = 0, replMode = 0, focusF = 0, findFail = 0, fieldActive = 0, fieldFresh = 0;
static void FindShow(int repl)
{
    int a, b;
    findOpen = 1; fieldActive = 1; fieldFresh = 1; replMode = repl; focusF = 0; findH = repl ? 72 : 40; findFail = 0;
    if (Ed_Sel(&ed, &a, &b) && b - a < 100) {          /* a selection on one line becomes the search text */
        int i, k = 0, ok = 1;
        for (i = a; i < b && k < 120; i++) { if (ed.d.c[i] == 10) { ok = 0; break; } k += Txt_ToUtf8(ed.d.c[i], ed.findS + k); }
        if (ok) { ed.findS[k] = 0; }
    }
    LayoutAreas(); dirty = 1;
}
static void FindHide(void) { findOpen = 0; fieldActive = 0; findH = 0; LayoutAreas(); dirty = 1; }
static void FindNow(int forward, int fromStart)
{
    int a, b;
    if (fromStart && Ed_Sel(&ed, &a, &b)) Ed_SetCaret(&ed, a, 0, 0);
    findFail = ed.findS[0] && !Ed_Find(&ed, forward, 1);
    dirty = 1;
}
#define FB_FIELD_X 70
#define FB_FIELD_W 250
static int FbBtnX(int i) { return FB_FIELD_X + FB_FIELD_W + 12 + i * 34; }

/* ------------------------------------------------------------------ toolbar */
typedef struct { int id, x, w; } Btn;
static Btn btns[40]; static int nbtn;
static int fontBtnX, fontBtnW = 118, sizeBtnX, sizeBtnW = 52;
static void AddBtn(int id, int x, int w) { btns[nbtn].id = id; btns[nbtn].x = x; btns[nbtn].w = w; nbtn++; }
static void BuildToolbar(void)
{
    int x = 8, i; nbtn = 0;
    const int g[] = { C_NEW, C_OPEN, C_SAVE, -1, C_UNDO, C_REDO, -1, C_FONTMENU, C_SIZEMENU, C_BIGGER, C_SMALLER, -1, C_BOLD, C_ITALIC, C_UNDER, C_STRIKE, C_COLORMENU, -1, C_LEFT, C_CENTER, C_RIGHT, -1, C_BULLET, C_OUTDENT, C_INDENT, -1, C_FIND };
    for (i = 0; i < (int)(sizeof g / sizeof g[0]); i++) {
        if (g[i] < 0) { x += 10; continue; }
        if (g[i] == C_FONTMENU) { fontBtnX = x; AddBtn(g[i], x, fontBtnW); x += fontBtnW + 4; }
        else if (g[i] == C_SIZEMENU) { sizeBtnX = x; AddBtn(g[i], x, sizeBtnW); x += sizeBtnW + 4; }
        else { AddBtn(g[i], x, 32); x += 34; }
    }
}
static int BtnAt(int x, int y)
{
    int i;
    if (y < MB_H + 5 || y >= MB_H + TB_H - 5) return -1;
    for (i = 0; i < nbtn; i++) if (x >= btns[i].x && x < btns[i].x + btns[i].w) return i;
    return -1;
}
static int CanUndo(void) { return ed.upos > 0; }
static int CanRedo(void) { return ed.upos < ed.nu; }
static int HasSel(void) { return Ed_Sel(&ed, NULL, NULL); }
static int CmdEnabled(int id)
{
    switch (id) { case C_UNDO: return CanUndo(); case C_REDO: return CanRedo(); case C_CUT: case C_COPY: return HasSel(); default: return 1; }
}
static int CmdChecked(int id)
{
    u32 f = Ed_CurFmt(&ed); u8 p = Ed_CurPara(&ed);
    switch (id) {
    case C_BOLD: return (f & FM_BOLD) != 0; case C_ITALIC: return (f & FM_ITALIC) != 0; case C_UNDER: return (f & FM_UNDER) != 0; case C_STRIKE: return (f & FM_STRIKE) != 0;
    case C_LEFT: return PP_ALIGN(p) == 0; case C_CENTER: return PP_ALIGN(p) == 1; case C_RIGHT: return PP_ALIGN(p) == 2; case C_BULLET: return (p & PP_BULLET) != 0;
    case C_STATUS: return showStatus; case C_FIND: return findOpen;
    default: return 0;
    }
}

static void Cmd(int id);
static void OpenMenu(int m)
{
    int x = menuX[m], y = MB_H;
    pop.n = 0;
    switch (m) {
    case 0:
        PopItem("New", "Ctrl+N", C_NEW, 0); PopItem("Open...", "Ctrl+O", C_OPEN, 0); PopItem("Save", "Ctrl+S", C_SAVE, 0); PopItem("Save as...", "Ctrl+Shift+S", C_SAVEAS, 0);
        PopItem("", NULL, 0, 1); PopItem("Exit", NULL, C_EXIT, 0); break;
    case 1:
        PopItem("Undo", "Ctrl+Z", C_UNDO, CanUndo() ? 0 : 4); PopItem("Redo", "Ctrl+Y", C_REDO, CanRedo() ? 0 : 4); PopItem("", NULL, 0, 1);
        PopItem("Cut", "Ctrl+X", C_CUT, HasSel() ? 0 : 4); PopItem("Copy", "Ctrl+C", C_COPY, HasSel() ? 0 : 4); PopItem("Paste", "Ctrl+V", C_PASTE, 0);
        PopItem("Paste as plain text", "Ctrl+Shift+V", C_PASTEPLAIN, 0); PopItem("Select all", "Ctrl+A", C_SELALL, 0); PopItem("", NULL, 0, 1);
        PopItem("Find...", "Ctrl+F", C_FIND, 0); PopItem("Replace...", "Ctrl+H", C_REPLACE, 0); break;
    case 2:
        PopItem("Zoom in", "Ctrl++", C_ZOOMIN, 0); PopItem("Zoom out", "Ctrl+-", C_ZOOMOUT, 0); PopItem("Actual size", "Ctrl+0", C_ZOOM100, 0); PopItem("", NULL, 0, 1);
        PopItem("Status bar", NULL, C_STATUS, showStatus ? 2 : 0); break;
    case 3:
        PopItem("Bold", "Ctrl+B", C_BOLD, CmdChecked(C_BOLD) ? 2 : 0); PopItem("Italic", "Ctrl+I", C_ITALIC, CmdChecked(C_ITALIC) ? 2 : 0);
        PopItem("Underline", "Ctrl+U", C_UNDER, CmdChecked(C_UNDER) ? 2 : 0); PopItem("Strikethrough", NULL, C_STRIKE, CmdChecked(C_STRIKE) ? 2 : 0); PopItem("", NULL, 0, 1);
        PopItem("Bigger text", "Ctrl+]", C_BIGGER, 0); PopItem("Smaller text", "Ctrl+[", C_SMALLER, 0); PopItem("", NULL, 0, 1);
        PopItem("Align left", "Ctrl+L", C_LEFT, CmdChecked(C_LEFT) ? 2 : 0); PopItem("Centre", "Ctrl+E", C_CENTER, CmdChecked(C_CENTER) ? 2 : 0); PopItem("Align right", "Ctrl+R", C_RIGHT, CmdChecked(C_RIGHT) ? 2 : 0);
        PopItem("", NULL, 0, 1); PopItem("Bullet list", NULL, C_BULLET, CmdChecked(C_BULLET) ? 2 : 0); PopItem("Increase indent", NULL, C_INDENT, 0); PopItem("Decrease indent", NULL, C_OUTDENT, 0); break;
    case 4: PopItem("About Quillwork", NULL, C_ABOUT, 0); break;
    }
    PopOpen(0, x, y, m);
}
static void OpenFontList(int x, int y)
{
    pop.n = 0; PopItem("Sans", NULL, C_FONT + FAM_SANS, 8 | (FM_FAM(Ed_CurFmt(&ed)) == FAM_SANS ? 2 : 0)); PopItem("Serif", NULL, C_FONT + FAM_SERIF, 8 | (FM_FAM(Ed_CurFmt(&ed)) == FAM_SERIF ? 2 : 0));
    PopItem("Mono", NULL, C_FONT + FAM_MONO, 8 | (FM_FAM(Ed_CurFmt(&ed)) == FAM_MONO ? 2 : 0)); PopOpen(1, x, y, -1);
}
static char sizeLbl[14][8];
static void OpenSizeList(int x, int y)
{
    int i, cur = FM_SIZE(Ed_CurFmt(&ed)); pop.n = 0;
    for (i = 0; i < 14; i++) { snprintf(sizeLbl[i], 8, "%d", sizes[i]); PopItem(sizeLbl[i], NULL, C_SIZE + sizes[i], sizes[i] == cur ? 2 : 0); }
    PopOpen(1, x, y, -1);
}
static void OpenColors(int x, int y) { pop.n = 0; PopOpen(2, x, y, -1); }

static void Cmd(int id)
{
    int w, c, l, col;
    PopClose();
    if (id >= C_COLOR && id < C_COLOR + 40) {
        if (id == C_COLOR + 99 || id == C_COLOR + 39) Ed_SetColor(&ed, 0);
        else Ed_SetColor(&ed, Doc_Color(&ed.d, palette[id - C_COLOR]));
        dirty = 1; return;
    }
    if (id >= C_SIZE && id < C_SIZE + 300) { Ed_SetSize(&ed, id - C_SIZE); dirty = 1; return; }
    if (id >= C_FONT && id < C_FONT + NFAM) { Ed_SetFamily(&ed, id - C_FONT); dirty = 1; return; }
    switch (id) {
    case C_NEW: Guard(PA_NEW); break;
    case C_OPEN: Guard(PA_OPEN); break;
    case C_SAVE: DoSave(0); break;
    case C_SAVEAS: DoSave(1); break;
    case C_EXIT: Guard(PA_EXIT); break;
    case C_UNDO: Ed_Undo(&ed); break;
    case C_REDO: Ed_Redo(&ed); break;
    case C_CUT: Ed_Cut(&ed); break;
    case C_COPY: Ed_Copy(&ed); break;
    case C_PASTE: Ed_Paste(&ed); break;
    case C_PASTEPLAIN: if (Plat_ClipGet) { int n; char *s = Plat_ClipGet(&n); if (s) { Ed_PastePlain(&ed, s, n); free(s); } } break;
    case C_SELALL: Ed_SelectAll(&ed); break;
    case C_FIND: if (findOpen && !replMode) FindHide(); else FindShow(0); break;
    case C_REPLACE: FindShow(1); break;
    case C_ZOOMIN: Ed_SetZoom(&ed, ed.zoom + 0.1f); break;
    case C_ZOOMOUT: Ed_SetZoom(&ed, ed.zoom - 0.1f); break;
    case C_ZOOM100: Ed_SetZoom(&ed, 1.0f); break;
    case C_STATUS: showStatus = !showStatus; LayoutAreas(); break;
    case C_BOLD: Ed_ToggleFlag(&ed, FM_BOLD); break;
    case C_ITALIC: Ed_ToggleFlag(&ed, FM_ITALIC); break;
    case C_UNDER: Ed_ToggleFlag(&ed, FM_UNDER); break;
    case C_STRIKE: Ed_ToggleFlag(&ed, FM_STRIKE); break;
    case C_BIGGER: Ed_GrowSize(&ed, 1); break;
    case C_SMALLER: Ed_GrowSize(&ed, -1); break;
    case C_LEFT: Ed_SetAlign(&ed, 0); break;
    case C_CENTER: Ed_SetAlign(&ed, 1); break;
    case C_RIGHT: Ed_SetAlign(&ed, 2); break;
    case C_BULLET: Ed_ToggleBullet(&ed); break;
    case C_INDENT: Ed_Indent(&ed, 1); break;
    case C_OUTDENT: Ed_Indent(&ed, -1); break;
    case C_FONTMENU: OpenFontList(fontBtnX, MB_H + TB_H - 6); break;
    case C_SIZEMENU: OpenSizeList(sizeBtnX, MB_H + TB_H - 6); break;
    case C_COLORMENU: { int i; for (i = 0; i < nbtn; i++) if (btns[i].id == C_COLORMENU) OpenColors(btns[i].x, MB_H + TB_H - 6); } break;
    case C_ABOUT: Dialog("About Quillwork", "Quillwork 1.0", "A rich text editor for SanpOS.", "Reads and writes .rtf and plain .txt files.", 1, "OK", D_OK, NULL, 0, NULL, 0); break;
    }
    (void)w; (void)c; (void)l; (void)col;
    dirty = 1;
}

/* ------------------------------------------------------------------ icons */
static void Ln(float x1, float y1, float x2, float y2, u32 c, float w, int a) { G_Line(x1, y1, x2, y2, w, c, a); }
static void DrawIcon(int id, int cx, int cy, u32 c, int a)
{
    int i;
    switch (id) {
    case C_NEW:  G_RStroke(cx - 6, cy - 8, 13, 16, 2, c, a); Ln(cx - 3, cy - 2, cx + 3, cy - 2, c, 1.2f, a); Ln(cx - 3, cy + 2, cx + 3, cy + 2, c, 1.2f, a); break;
    case C_OPEN: G_RStroke(cx - 9, cy - 5, 18, 12, 2, c, a); Ln(cx - 9, cy - 5, cx - 3, cy - 5, c, 1.2f, a); G_Fill(cx - 8, cy - 1, 16, 1, c, a / 2); break;
    case C_SAVE: G_RStroke(cx - 8, cy - 8, 16, 16, 2, c, a); G_Fill(cx - 4, cy - 8, 8, 5, c, a); G_RStroke(cx - 4, cy + 1, 8, 6, 1, c, a); break;
    case C_UNDO: Ln(cx + 6, cy + 4, cx + 6, cy - 1, c, 1.6f, a); Ln(cx + 6, cy - 1, cx - 3, cy - 1, c, 1.6f, a); G_Tri(cx - 7, cy - 1, cx - 2, cy - 5, cx - 2, cy + 3, c, a); break;
    case C_REDO: Ln(cx - 6, cy + 4, cx - 6, cy - 1, c, 1.6f, a); Ln(cx - 6, cy - 1, cx + 3, cy - 1, c, 1.6f, a); G_Tri(cx + 7, cy - 1, cx + 2, cy - 5, cx + 2, cy + 3, c, a); break;
    case C_BIGGER: UTC(cx - 3, cy, "A", c, 1, a); Ln(cx + 5, cy - 7, cx + 5, cy - 2, c, 1.3f, a); Ln(cx + 2.5f, cy - 4.5f, cx + 7.5f, cy - 4.5f, c, 1.3f, a); break;
    case C_SMALLER: UTC(cx - 3, cy, "A", c, 0, a); Ln(cx + 2.5f, cy - 4.5f, cx + 7.5f, cy - 4.5f, c, 1.3f, a); break;
    case C_BOLD: UTC(cx, cy, "B", c, 1, a); break;
    case C_ITALIC: { float w = PF_TextW(PF_Face(FAM_SERIF, 0, 1), 16, "I", -1); PF_DrawUI(cx - w / 2, cy + 6, PF_Face(FAM_SERIF, 0, 1), 16, "I", c, a); } break;
    case C_UNDER: UTC(cx, cy - 1, "U", c, 0, a); Ln(cx - 5, cy + 8, cx + 5, cy + 8, c, 1.3f, a); break;
    case C_STRIKE: UTC(cx, cy, "S", c, 0, a); Ln(cx - 7, cy, cx + 7, cy, c, 1.3f, a); break;
    case C_LEFT:   for (i = 0; i < 4; i++) Ln(cx - 8, cy - 6 + i * 4, cx - 8 + ((i & 1) ? 10 : 16), cy - 6 + i * 4, c, 1.5f, a); break;
    case C_CENTER: for (i = 0; i < 4; i++) { float w = (i & 1) ? 10 : 16; Ln(cx - w / 2, cy - 6 + i * 4, cx + w / 2, cy - 6 + i * 4, c, 1.5f, a); } break;
    case C_RIGHT:  for (i = 0; i < 4; i++) Ln(cx + 8, cy - 6 + i * 4, cx + 8 - ((i & 1) ? 10 : 16), cy - 6 + i * 4, c, 1.5f, a); break;
    case C_BULLET: for (i = 0; i < 3; i++) { G_Circle(cx - 7, cy - 5 + i * 5, 1, c, a); Ln(cx - 3, cy - 5 + i * 5, cx + 8, cy - 5 + i * 5, c, 1.5f, a); } break;
    case C_INDENT: for (i = 0; i < 3; i++) Ln(cx, cy - 6 + i * 6, cx + 8, cy - 6 + i * 6, c, 1.5f, a); G_Tri(cx - 8, cy - 4, cx - 8, cy + 4, cx - 2, cy, c, a); break;
    case C_OUTDENT: for (i = 0; i < 3; i++) Ln(cx, cy - 6 + i * 6, cx + 8, cy - 6 + i * 6, c, 1.5f, a); G_Tri(cx - 2, cy - 4, cx - 2, cy + 4, cx - 8, cy, c, a); break;
    case C_FIND: G_RStroke(cx - 7, cy - 7, 11, 11, 5, c, a); Ln(cx + 2, cy + 2, cx + 7, cy + 7, c, 2.0f, a); break;
    case C_COLORMENU: {
        u32 cur = Doc_ColorRGB(&ed.d, FM_COL(Ed_CurFmt(&ed)));
        UTC(cx, cy - 2, "A", c, 1, a); G_Fill(cx - 7, cy + 6, 14, 3, cur ? cur : T.accent, a);
    } break;
    }
}

/* ------------------------------------------------------------------ drawing the document */
static int FaceOfF(u32 f) { return PF_Face(FM_FAM(f), (f & FM_BOLD) != 0, (f & FM_ITALIC) != 0); }
static float AdvAt(const Doc *d, int i, float pen, float zoom)
{
    u32 f = d->f[i], c = d->c[i];
    if (c == '\t') { float tw = Lay_TabW(zoom); return tw - fmodf(pen, tw); }
    return PF_Adv(FaceOfF(f), Lay_Em(f, zoom), c);
}
static int FirstLine(const Lay *L, int y)
{
    int lo = 0, hi = L->n - 1, r = 0;
    while (lo <= hi) { int m = (lo + hi) / 2; if (L->l[m].y + L->l[m].h > y) { r = m; hi = m - 1; } else lo = m + 1; }
    return r;
}
static u32 TextCol(u32 f)
{
    u32 c = Doc_ColorRGB(&ed.d, FM_COL(f));
    if (!c) return T.text;
    if (dark) {                                          /* colours picked for white paper stay readable on the dark paper: lift very dark ones */
        int r = (c >> 16) & 255, g = (c >> 8) & 255, b = c & 255, lum = (r * 30 + g * 59 + b * 11) / 100;
        if (lum < 70) { r += (255 - r) * 55 / 100; g += (255 - g) * 55 / 100; b += (255 - b) * 55 / 100; c = RGB(r, g, b); }
    }
    return c;
}
static int caretVisible;
static void DrawDoc(void)
{
    const Lay *L = &ed.L; const Doc *d = &ed.d; int i, li0, a, b, hasSel, w = W - SCR_W, top = taTop, sy = ed.scrollY;
    float z = ed.zoom;
    G_Clip(0, top, w, taH);
    G_Fill(0, top, w, taH, T.paper, 255);
    hasSel = Ed_Sel(&ed, &a, &b);
    li0 = FirstLine(L, sy - PAD);
    for (i = li0; i < L->n; i++) {
        const Line *ln = &L->l[i]; int ty = top + PAD + ln->y - sy, base = ty + ln->asc, k; float pen = 0;
        if (ty > top + taH) break;
        if (hasSel && b > ln->s - 0 && a <= ln->e && !(a == ln->e && !ln->last && b <= ln->e)) {
            int s0 = a > ln->s ? a : ln->s, e0 = b < ln->e ? b : ln->e;
            float x1 = Lay_X(L, d, i, s0), x2 = Lay_X(L, d, i, e0);
            if (b > ln->e && ln->last) x2 += 7 * z;                         /* the paragraph mark is selected too */
            if (e0 > s0 || (b > ln->e && ln->last && a <= ln->e)) G_Fill((int)(MARGIN_X + x1), ty, (int)(x2 - x1 + 0.5f), ln->h, T.selA, T.selAlpha);
        }
        if (ln->first) {                                                      /* bullet */
            int pe = Doc_ParaEnd(d, ln->s);
            if (d->p[pe] & PP_BULLET) {
                u32 bf = d->f[ln->e > ln->s ? ln->s : pe]; float bx = MARGIN_X + PP_IND(d->p[pe]) * 48.0f * z + 8.0f * z;
                PF_DrawGlyph(bx, base, FaceOfF(bf & ~(FM_BOLD | FM_ITALIC)), Lay_Em(bf, z), 0x2022, TextCol(bf), 255);
            }
        }
        for (k = ln->s; k < ln->e; k++) {
            u32 f = d->f[k], c = d->c[k]; float adv = AdvAt(d, k, pen, z), x = MARGIN_X + ln->x0 + pen;
            if (c != ' ' && c != '\t' && c != 0xA0) PF_DrawGlyph(x, base, FaceOfF(f), Lay_Em(f, z), c, TextCol(f), 255);
            if (f & (FM_UNDER | FM_STRIKE)) {
                float em = Lay_Em(f, z); int th = em > 30 ? 2 : 1;
                if (f & FM_UNDER) G_Fill((int)(x + 0.5f), base + (int)(em * 0.12f) + 1, (int)(adv + 1.0f), th, TextCol(f), 255);
                if (f & FM_STRIKE) G_Fill((int)(x + 0.5f), base - (int)(em * 0.28f), (int)(adv + 1.0f), th, TextCol(f), 255);
            }
            pen += adv;
        }
    }
    if (!hasSel && caretVisible) {
        int li = Lay_LineOf(L, ed.caret, ed.upstream);
        if (li >= 0 && li < L->n) {
            const Line *ln = &L->l[li]; int cx = (int)(MARGIN_X + Lay_X(L, d, li, ed.caret) + 0.5f), cy = top + PAD + ln->y - sy;
            u32 f = Ed_CurFmt(&ed), cc = TextCol(f);
            G_Fill(cx, cy + 1, z > 1.6f ? 2 : 1, ln->h - 2, cc, 255);
            if (z <= 1.6f) G_Fill(cx + 1, cy + 1, 1, ln->h - 2, cc, 90);
        }
    }
    G_ClipReset();
}

/* ------------------------------------------------------------------ scrollbar */
static void SbGeom(int *ty, int *th, int *trackY, int *trackH)
{
    int tH = taH, dh = ed.L.totalH + 24, vh = ed.viewH, mx = dh - vh;
    *trackY = taTop; *trackH = tH;
    if (mx <= 0) { *ty = taTop; *th = 0; return; }
    *th = tH * vh / dh; if (*th < 36) *th = 36; if (*th > tH) *th = tH;
    *ty = taTop + (int)((long)(tH - *th) * ed.scrollY / mx);
}
static void DrawScroll(void)
{
    int ty, th, tr, trh, x = W - SCR_W;
    G_Fill(x, taTop, SCR_W, taH, T.bg, 255);
    SbGeom(&ty, &th, &tr, &trh);
    if (th > 0) {
        int over = Inside(mouseX, mouseY, x, ty, SCR_W, th) || drag == 2;
        G_RRect(x + 3, ty + 2, SCR_W - 6, th - 4, (SCR_W - 6) / 2, dark ? RGB(130, 130, 130) : RGB(150, 150, 150), over ? 255 : 170);
    }
}

/* ------------------------------------------------------------------ chrome */
static void DrawPopup(void)
{
    int i, yy; if (!pop.open) return;
    G_Glass(pop.x, pop.y, pop.w, pop.h, 14, dark ? 0x242428 : 0xFAFAFA, dark ? 0.46f : 0.52f, 0.30f, dark ? 0.22f : 0.60f);       /* SanpOS glass, like the Workbench menus */
    if (pop.kind == 2) {
        int r, c;
        for (r = 0; r < 2; r++) for (c = 0; c < 8; c++) {
            int x = pop.x + 8 + c * 28, y = pop.y + 8 + r * 28, idx = r * 8 + c;
            int hv = Inside(mouseX, mouseY, x, y, 28, 28);
            if (hv) G_Tint(x, y, 28, 28, 7, dark ? 0xFFFFFF : 0x000000, 0.14f);
            G_RRect(x + 5, y + 5, 18, 18, 4, palette[idx], 255); G_RStroke(x + 5, y + 5, 18, 18, 4, T.line, 255);
        }
        { int y = pop.y + 8 + 56 + 2; int hv = Inside(mouseX, mouseY, pop.x + 8, y, pop.w - 16, 28); if (hv) G_Tint(pop.x + 8, y, pop.w - 16, 28, 8, dark ? 0xFFFFFF : 0x000000, 0.14f); UT(pop.x + 16, y + 14, "Automatic", T.text, 0, 255); }
        return;
    }
    yy = pop.y + 4;
    for (i = 0; i < pop.n; i++) {
        const MI *m = &pop.it[i]; int h = ItemH(m);
        if (m->flags & 1) { G_Fill(pop.x + 10, yy + 4, pop.w - 20, 1, T.line, 255); }
        else {
            int dis = (m->flags & 4) != 0, al = dis ? 100 : 255;
            if (i == pop.hover && !dis) G_Tint(pop.x + 4, yy, pop.w - 8, h, 8, dark ? 0xFFFFFF : 0x000000, 0.14f);
            if (m->flags & 2) { Ln(pop.x + 12, yy + 13, pop.x + 15, yy + 17, T.text, 1.8f, al); Ln(pop.x + 15, yy + 17, pop.x + 21, yy + 9, T.text, 1.8f, al); }
            if (m->flags & 8) {
                int fam = m->id - C_FONT; PF_DrawUI(pop.x + 30, yy + 18, PF_Face(fam, 0, 0), 16.0f, "Aa", T.text, 255);
                PF_DrawUI(pop.x + 64, yy + 18, uf, UIEM, m->label, T.text, 255);
            } else UT(pop.x + 30, yy + h / 2, m->label, T.text, 0, al);
            if (m->key) UT(pop.x + pop.w - 14 - UW(m->key), yy + h / 2, m->key, T.sub, 0, al);
        }
        yy += h;
    }
}
static void DrawMenuBar(void)
{
    int i, x = 8;
    G_Fill(0, 0, W, MB_H, T.bg, 255);
    for (i = 0; i < 5; i++) {
        int w = (int)UW(menuNames[i]) + 20; menuX[i] = x; menuW[i] = w;
        if ((pop.open && pop.kind == 0 && pop.owner == i) || (!pop.open && Inside(mouseX, mouseY, x, 2, w, MB_H - 4) && !dlg.open)) G_RRect(x, 3, w, MB_H - 6, 5, T.hover, 255);
        UT(x + 10, MB_H / 2, menuNames[i], T.text, 0, 255); x += w + 2;
    }
}
static void DrawToolbar(void)
{
    int i, y = MB_H, cy = MB_H + TB_H / 2; u32 cur;
    G_Fill(0, y, W, TB_H, T.panel, 255); G_Fill(0, y + TB_H - 1, W, 1, T.line, 255);
    BuildToolbar();
    cur = FM_FAM(Ed_CurFmt(&ed));
    for (i = 0; i < nbtn; i++) {
        const Btn *b = &btns[i]; int id = b->id, en = CmdEnabled(id), on = CmdChecked(id), hv = (i == hoverBtn && !dlg.open && !pop.open) || (pop.open && ((id == C_FONTMENU && pop.kind == 1 && pop.owner == -1 && pop.x == fontBtnX) || (id == C_SIZEMENU && pop.kind == 1 && pop.x == sizeBtnX && pop.x != fontBtnX)));
        int bx = b->x, bw = b->w, by = y + 6, bh = TB_H - 12;
        u32 col = en ? T.text : T.sub; int al = en ? 255 : 110;
        if (id == C_FONTMENU || id == C_SIZEMENU) {
            char sz[8];
            G_RRect(bx, by, bw, bh, 5, T.field, 255); G_RStroke(bx, by, bw, bh, 5, hv ? T.accent : T.line, 255);
            if (id == C_FONTMENU) { const char *nm = cur == FAM_SERIF ? "Serif" : cur == FAM_MONO ? "Mono" : "Sans"; UT(bx + 10, cy, nm, T.text, 0, 255); }
            else { snprintf(sz, sizeof sz, "%d", FM_SIZE(Ed_CurFmt(&ed))); UT(bx + 10, cy, sz, T.text, 0, 255); }
            Ln(bx + bw - 16, cy - 2, bx + bw - 12, cy + 2, T.sub, 1.5f, 255); Ln(bx + bw - 12, cy + 2, bx + bw - 8, cy - 2, T.sub, 1.5f, 255);
            continue;
        }
        if (on) G_RRect(bx, by, bw, bh, 6, T.accent, dark ? 70 : 45);
        else if (hv && en) G_RRect(bx, by, bw, bh, 6, T.hover, 255);
        if (on) G_RStroke(bx, by, bw, bh, 6, T.accent, 160);
        DrawIcon(id, bx + bw / 2, cy, col, al);
    }
}
static void DrawField(int x, int y, int w, int h, const char *s, int focus)
{
    G_RRect(x, y, w, h, 5, T.field, 255); G_RStroke(x, y, w, h, 5, focus ? T.accent : T.line, 255);
    if (focus && fieldFresh && s[0]) G_Fill(x + 8, y + 5, (int)UW(s) + 3, h - 10, T.selA, T.selAlpha);
    if (focus) G_Fill(x + 6, y + h - 2, w - 12, 2, T.accent, 255);
    G_Clip(x + 2, y, w - 4, h);
    UT(x + 9, y + h / 2, s, (findFail && s == ed.findS) ? T.danger : T.text, 0, 255);
    if (focus && blink) G_Fill(x + 10 + (int)UW(s), y + 6, 1, h - 12, T.text, 255);
    G_ClipReset();
}
static void DrawButton(int x, int y, int w, int h, const char *s, int hv, int accent)
{
    if (accent) G_RRect(x, y, w, h, 5, hv ? T.accent : T.accent, hv ? 255 : 235); else { G_RRect(x, y, w, h, 5, hv ? T.hover : T.field, 255); G_RStroke(x, y, w, h, 5, T.line, 255); }
    UTC(x + w / 2, y + h / 2, s, accent ? T.onAccent : T.text, 0, 255);
}
static void DrawFindBar(void)
{
    int y = MB_H + TB_H; char info[48];
    if (!findOpen) return;
    G_Fill(0, y, W, findH, T.bg, 255); G_Fill(0, y + findH - 1, W, 1, T.line, 255);
    UT(14, y + 20, "Find", T.sub, 0, 255); DrawField(FB_FIELD_X, y + 6, FB_FIELD_W, 28, ed.findS, focusF == 0);
    { int hv0 = Inside(mouseX, mouseY, FbBtnX(0), y + 6, 30, 28), hv1 = Inside(mouseX, mouseY, FbBtnX(1), y + 6, 30, 28);
      DrawButton(FbBtnX(0), y + 6, 30, 28, "", hv0, 0); Ln(FbBtnX(0) + 9, y + 23, FbBtnX(0) + 15, y + 17, T.text, 1.6f, 255); Ln(FbBtnX(0) + 15, y + 17, FbBtnX(0) + 21, y + 23, T.text, 1.6f, 255);
      DrawButton(FbBtnX(1), y + 6, 30, 28, "", hv1, 0); Ln(FbBtnX(1) + 9, y + 17, FbBtnX(1) + 15, y + 23, T.text, 1.6f, 255); Ln(FbBtnX(1) + 15, y + 23, FbBtnX(1) + 21, y + 17, T.text, 1.6f, 255); }
    { int cx = FbBtnX(2) + 6, cyy = y + 20;
      G_RRect(cx, cyy - 8, 16, 16, 4, ed.matchCase ? T.accent : T.field, 255); G_RStroke(cx, cyy - 8, 16, 16, 4, ed.matchCase ? T.accent : T.sub, 255);
      if (ed.matchCase) { Ln(cx + 4, cyy, cx + 7, cyy + 3, T.onAccent, 1.8f, 255); Ln(cx + 7, cyy + 3, cx + 12, cyy - 4, T.onAccent, 1.8f, 255); }
      UT(cx + 24, cyy, "Match case", T.text, 0, 255); }
    if (findFail) { UT(FbBtnX(2) + 6 + 24 + UW("Match case") + 24, y + 20, "Not found", T.danger, 0, 255); }
    (void)info;
    { int xx = W - 40; int hv = Inside(mouseX, mouseY, xx, y + 6, 28, 28); if (hv) G_RRect(xx, y + 6, 28, 28, 6, T.hover, 255); Ln(xx + 9, y + 15, xx + 19, y + 25, T.text, 1.6f, 255); Ln(xx + 19, y + 15, xx + 9, y + 25, T.text, 1.6f, 255); }
    if (replMode) {
        UT(14, y + 52, "Replace", T.sub, 0, 255); DrawField(FB_FIELD_X, y + 38, FB_FIELD_W, 28, ed.replS, focusF == 1);
        DrawButton(FbBtnX(0), y + 38, 74, 28, "Replace", Inside(mouseX, mouseY, FbBtnX(0), y + 38, 74, 28), 0);
        DrawButton(FbBtnX(0) + 82, y + 38, 74, 28, "All", Inside(mouseX, mouseY, FbBtnX(0) + 82, y + 38, 74, 28), 0);
    }
}
static void DrawStatus(void)
{
    int y = H - SB_H, words, chars, ln, col; char s[96]; float zx;
    if (!showStatus) return;
    G_Fill(0, y, W, SB_H, T.bg, 255); G_Fill(0, y, W, 1, T.line, 255);
    Ed_Stats(&ed, &words, &chars, &ln, &col);
    snprintf(s, sizeof s, "Line %d, column %d", ln, col); UT(12, y + SB_H / 2 + 1, s, T.sub, 0, 255);
    snprintf(s, sizeof s, "%d words   %d characters", words, chars); UT(190, y + SB_H / 2 + 1, s, T.sub, 0, 255);
    zx = (float)(W - 150);
    snprintf(s, sizeof s, "%d%%", (int)(ed.zoom * 100 + 0.5f));
    { int hv = Inside(mouseX, mouseY, (int)zx, y + 3, 24, SB_H - 6); if (hv) G_RRect((int)zx, y + 3, 24, SB_H - 6, 5, T.hover, 255); Ln(zx + 7, y + SB_H / 2 + 1, zx + 17, y + SB_H / 2 + 1, T.text, 1.6f, 255); }
    UTC((int)zx + 24 + 30, y + SB_H / 2 + 1, s, T.text, 0, 255);
    { int px = (int)zx + 24 + 60, hv = Inside(mouseX, mouseY, px, y + 3, 24, SB_H - 6); if (hv) G_RRect(px, y + 3, 24, SB_H - 6, 5, T.hover, 255);
      Ln(px + 7, y + SB_H / 2 + 1, px + 17, y + SB_H / 2 + 1, T.text, 1.6f, 255); Ln(px + 12, y + SB_H / 2 - 4, px + 12, y + SB_H / 2 + 6, T.text, 1.6f, 255); }
}
static void DialogGeom(int *x, int *y, int *w, int *h)
{
    int i, lines = 0, bw = 0;
    for (i = 0; i < 3; i++) if (dlg.line[i][0]) lines++;
    *w = 420; *h = 56 + lines * 22 + 64;
    bw = dlg.nb * 112; (void)bw;
    *x = (W - *w) / 2; *y = (H - *h) / 3;
}
static void DrawDialog(void)
{
    int x, y, w, h, i, by;
    if (!dlg.open) return;
    G_Fill(0, 0, W, H, 0, dark ? 120 : 70);
    DialogGeom(&x, &y, &w, &h);
    G_Glass(x, y, w, h, 24, dark ? 0x242428 : 0xFAFAFA, dark ? 0.50f : 0.56f, 0.30f, dark ? 0.22f : 0.60f);
    if (!strcmp(dlg.head, "About Quillwork")) {
        UTBig(x + 24, y + 44, "Quillwork", T.text, 24, 1);
        for (i = 0; i < 3; i++) if (dlg.line[i][0]) UT(x + 24, y + 70 + i * 22, dlg.line[i], i == 0 ? T.accent : T.sub, 0, 255);
    } else {
        UT(x + 24, y + 26, dlg.head, T.text, 1, 255);
        for (i = 0; i < 3; i++) if (dlg.line[i][0]) UT(x + 24, y + 56 + i * 22, dlg.line[i], T.text, 0, 255);
    }
    by = y + h - 50;
    for (i = 0; i < dlg.nb; i++) {
        int bw2 = 104, bx = x + w - 20 - (dlg.nb - i) * (bw2 + 8) + 8;
        DrawButton(bx, by, bw2, 32, dlg.bl[i], Inside(mouseX, mouseY, bx, by, bw2, 32), i == 0);
    }
}

/* ------------------------------------------------------------------ main draw */
void UI_Draw(void)
{
    if (W <= 0) return;
    caretVisible = blink;
    G_Fill(0, 0, W, H, T.bg, 255);
    DrawMenuBar(); DrawToolbar(); DrawFindBar();
    DrawDoc(); DrawScroll(); DrawStatus();
    DrawPopup(); DrawDialog();
    SetTitle();
    G_Present(0);
    dirty = 0;
}
int UI_Dirty(void) { return dirty; }
const char *UI_Title(void) { SetTitle(); return title; }

/* ------------------------------------------------------------------ theme */
static void ApplyTheme(int d) { dark = d; T = d ? DARK : LIGHT; G_IconShadow(d); dirty = 1; }
void UI_PollMode(void) { int d = Plat_IsDark ? Plat_IsDark() : 0; if (d != dark) ApplyTheme(d); }

/* ------------------------------------------------------------------ init */
void UI_Init(int w, int h, const char *openPath)
{
    uf = PF_UI; ufb = PF_UIB;
    Ed_Init(&ed);
    dark = Plat_IsDark ? Plat_IsDark() : 0; T = dark ? DARK : LIGHT;
    G_SetScale(QSCALE);
    W = (int)(w / G_Scale); H = (int)(h / G_Scale); findH = 0;
    if (!G_Init(w, h)) { quit = 1; return; }
    LayoutAreas();
    if (openPath && openPath[0]) LoadPath(openPath);
    dirty = 1;
}
void UI_Shutdown(void) { Ed_Free(&ed); }
void UI_Resize(int w, int h) { W = (int)(w / G_Scale); H = (int)(h / G_Scale); G_Init(w, h); LayoutAreas(); dirty = 1; }

/* ------------------------------------------------------------------ input */
static void TypeBlinkReset(void) { blink = 1; ticksSinceInput = 0; dirty = 1; }
static void TextPos(int x, int y, int *pos, int *up)
{
    *pos = Lay_Hit(&ed.L, &ed.d, (float)(x - MARGIN_X), (float)(y - taTop - PAD + ed.scrollY), up);
}
static void DragScrollTo(int my)
{
    int ty, th, tr, trh, mx = ed.L.totalH + 24 - ed.viewH, ny;
    SbGeom(&ty, &th, &tr, &trh);
    if (mx <= 0 || trh - th <= 0) return;
    ny = my - dragOff - taTop; if (ny < 0) ny = 0; if (ny > trh - th) ny = trh - th;
    ed.scrollY = (int)((long)ny * mx / (trh - th)); Ed_Scroll(&ed, 0);
}

static void PopHoverAt(int x, int y)
{
    if (pop.kind == 2) { pop.hover = -1; return; }
    pop.hover = PopItemAt(x, y);
}

void UI_MouseMove(int x, int y)
{
    x = (int)(x / G_Scale); y = (int)(y / G_Scale);
    int old = hoverBtn;
    mouseX = x; mouseY = y;
    if (dlg.open) { dirty = 1; return; }
    if (pop.open) {
        int oh = pop.hover; PopHoverAt(x, y);
        if (pop.kind == 0 && y < MB_H) { int i; for (i = 0; i < 5; i++) if (Inside(x, y, menuX[i], 0, menuW[i], MB_H) && i != pop.owner) { OpenMenu(i); break; } }
        if (pop.kind == 2) dirty = 1;
        if (oh != pop.hover) dirty = 1;
        return;
    }
    hoverBtn = BtnAt(x, y);
    if (hoverBtn != old) dirty = 1;
    if (drag == 1) {
        int pos, up;
        if (y < taTop) Ed_Scroll(&ed, -20); else if (y > taTop + taH) Ed_Scroll(&ed, 20);
        TextPos(x, y, &pos, &up); Ed_SetCaret(&ed, pos, 1, up); TypeBlinkReset();
    } else if (drag == 2) { DragScrollTo(y); dirty = 1; }
    else if (y < MB_H || Inside(x, y, W - SCR_W, taTop, SCR_W, taH) || (findOpen && y < taTop) || y > H - SB_H) dirty = 1;     /* hover highlights */
}

void UI_MouseDown(int x, int y, int button, int qual)
{
    x = (int)(x / G_Scale); y = (int)(y / G_Scale);
    mouseX = x; mouseY = y;
    if (button != 0) return;
    mouseDown = 1;
    if (dlg.open) {
        int dx, dy, dw, dh, i, by; DialogGeom(&dx, &dy, &dw, &dh); by = dy + dh - 50;
        for (i = 0; i < dlg.nb; i++) {
            int bw2 = 104, bx = dx + dw - 20 - (dlg.nb - i) * (bw2 + 8) + 8;
            if (Inside(x, y, bx, by, bw2, 32)) { pressBtn = 1000 + i; break; }
        }
        dirty = 1; return;
    }
    if (pop.open) {
        int hit = -1;
        if (pop.kind == 2) {
            int r, c;
            for (r = 0; r < 2; r++) for (c = 0; c < 8; c++) if (Inside(x, y, pop.x + 8 + c * 28, pop.y + 8 + r * 28, 28, 28)) hit = C_COLOR + r * 8 + c;
            if (Inside(x, y, pop.x + 8, pop.y + 66, pop.w - 16, 28)) hit = C_COLOR + 39;
            if (hit >= 0) { Cmd(hit); return; }
            PopClose(); return;
        }
        { int it = PopItemAt(x, y);
          if (it >= 0) { if (!(pop.it[it].flags & 4)) Cmd(pop.it[it].id); return; } }
        if (y < MB_H && pop.kind == 0) { int i; for (i = 0; i < 5; i++) if (Inside(x, y, menuX[i], 0, menuW[i], MB_H) && i == pop.owner) { PopClose(); return; } }
        PopClose();
        if (y >= MB_H) return;
    }
    if (y < MB_H) { int i; for (i = 0; i < 5; i++) if (Inside(x, y, menuX[i], 0, menuW[i], MB_H)) { OpenMenu(i); return; } return; }
    if (y < MB_H + TB_H) {
        int b = BtnAt(x, y);
        if (b >= 0 && CmdEnabled(btns[b].id)) {
            int id = btns[b].id; pressBtn = b;
            if (id == C_COLORMENU) Cmd(id);
            else Cmd(id);
        }
        return;
    }
    if (findOpen && y < taTop) {
        int fy = y - (MB_H + TB_H);
        if (fy < 40) {
            if (Inside(x, y, FB_FIELD_X, MB_H + TB_H + 6, FB_FIELD_W, 28)) { focusF = 0; fieldActive = 1; fieldFresh = 0; dirty = 1; }
            else if (Inside(x, y, FbBtnX(0), MB_H + TB_H + 6, 30, 28)) FindNow(0, 0);
            else if (Inside(x, y, FbBtnX(1), MB_H + TB_H + 6, 30, 28)) FindNow(1, 0);
            else if (Inside(x, y, FbBtnX(2), MB_H + TB_H + 6, 140, 28)) { ed.matchCase = !ed.matchCase; FindNow(1, 1); }
            else if (Inside(x, y, W - 40, MB_H + TB_H + 6, 28, 28)) FindHide();
        } else if (replMode) {
            if (Inside(x, y, FB_FIELD_X, MB_H + TB_H + 38, FB_FIELD_W, 28)) { focusF = 1; fieldActive = 1; fieldFresh = 0; dirty = 1; }
            else if (Inside(x, y, FbBtnX(0), MB_H + TB_H + 38, 74, 28)) { findFail = ed.findS[0] && !Ed_ReplaceOne(&ed); dirty = 1; }
            else if (Inside(x, y, FbBtnX(0) + 82, MB_H + TB_H + 38, 74, 28)) { int n = Ed_ReplaceAll(&ed); findFail = ed.findS[0] && n == 0; dirty = 1; }
        }
        return;
    }
    if (y >= H - SB_H && showStatus) {
        float zx = (float)(W - 150);
        if (Inside(x, y, (int)zx, H - SB_H, 24, SB_H)) Cmd(C_ZOOMOUT);
        else if (Inside(x, y, (int)zx + 24 + 60, H - SB_H, 24, SB_H)) Cmd(C_ZOOMIN);
        else if (Inside(x, y, (int)zx + 24 + 10, H - SB_H, 40, SB_H)) Cmd(C_ZOOM100);
        return;
    }
    if (x >= W - SCR_W) {
        int ty, th, tr, trh; SbGeom(&ty, &th, &tr, &trh);
        if (th > 0) {
            if (y >= ty && y < ty + th) { drag = 2; dragOff = y - ty; }
            else { Ed_Scroll(&ed, y < ty ? -(ed.viewH - 40) : (ed.viewH - 40)); }
        }
        dirty = 1; return;
    }
    if (y >= taTop && y < taTop + taH) {
        int pos, up;
        fieldActive = 0; TextPos(x, y, &pos, &up);
        if (tickN - lastClickTick <= 5 && abs(x - lastClickX) < 5 && abs(y - lastClickY) < 5) clickN++; else clickN = 1;
        lastClickTick = tickN; lastClickX = x; lastClickY = y;
        if (clickN == 1) { Ed_SetCaret(&ed, pos, (qual & Q_SHIFT) ? 1 : 0, up); drag = 1; }
        else if (clickN == 2) { Ed_SelectWord(&ed, pos); drag = 1; }
        else { Ed_SelectPara(&ed, pos); clickN = 0; drag = 1; }
        TypeBlinkReset();
    }
}

static void DlgResolve(int i)
{
    int id = dlg.bid[i], pa = dlg.pending; dlg.open = 0; dirty = 1;
    if (pa == -1) { if (id == D_YES) WriteTo(pendingPath, 0); }
    else if (id == D_SAVE) { if (DoSave(0) && !dlg.open) Do(pa); }
    else if (id == D_DISCARD) Do(pa);
}

void UI_MouseUp(int x, int y, int button)
{
    x = (int)(x / G_Scale); y = (int)(y / G_Scale);
    mouseX = x; mouseY = y;
    if (button != 0) return;
    mouseDown = 0; drag = 0; dirty = 1;
    if (dlg.open && pressBtn >= 1000) {
        int i = pressBtn - 1000, dx, dy, dw, dh, bw2 = 104, bx, by; DialogGeom(&dx, &dy, &dw, &dh); by = dy + dh - 50;
        bx = dx + dw - 20 - (dlg.nb - i) * (bw2 + 8) + 8;
        pressBtn = -1;
        if (Inside(x, y, bx, by, bw2, 32)) DlgResolve(i);
        return;
    }
    pressBtn = -1;
}

void UI_Wheel(int x, int y, int dir)
{
    x = (int)(x / G_Scale); y = (int)(y / G_Scale);
    if (dlg.open || pop.open) return;
    (void)y;
    if (x < 0) return;
    Ed_Scroll(&ed, dir * 72); dirty = 1;
}

static void FieldKey(char *buf, int cap, int key, int ch, int qual)
{
    int n;
    if (fieldFresh && ch >= 32 && !(qual & Q_CTRL)) buf[0] = 0;          /* the first typed character replaces the text that was filled in */
    if (key == K_BACKSPACE || (ch >= 32 && !(qual & Q_CTRL))) fieldFresh = 0;
    n = (int)strlen(buf);
    if (key == K_BACKSPACE) { while (n > 0 && ((unsigned char)buf[n - 1] & 0xC0) == 0x80) n--; if (n > 0) n--; buf[n] = 0; }
    else if ((qual & Q_CTRL) && ch == 'v' && Plat_ClipGet) {
        int l; char *s = Plat_ClipGet(&l);
        if (s) { int i; for (i = 0; i < l && s[i] != '\n' && s[i] != '\r' && n < cap - 5; i++) buf[n++] = s[i]; buf[n] = 0; free(s); }
    }
    else if ((qual & Q_CTRL) && ch == 'a') buf[0] = 0;
    else if (ch >= 32 && !(qual & Q_CTRL) && n < cap - 5) { n += Txt_ToUtf8((u32)(unsigned char)ch, buf + n); buf[n] = 0; }
}

void UI_Key(int key, int ch, int qual)
{
    int shift = (qual & Q_SHIFT) != 0, ctrl = (qual & Q_CTRL) != 0;
    TypeBlinkReset();
    if (dlg.open) {
        if (key == K_ENTER) DlgResolve(0);
        else if (key == K_ESC) dlg.open = 0;
        dirty = 1; return;
    }
    if (pop.open) {
        if (key == K_ESC) { PopClose(); return; }
        if (pop.kind != 2) {
            int dirn = key == K_DOWN ? 1 : key == K_UP ? -1 : 0;
            if (dirn) { int i = pop.hover; do { i += dirn; if (i < 0) i = pop.n - 1; if (i >= pop.n) i = 0; } while ((pop.it[i].flags & 1) && i != pop.hover); pop.hover = i; dirty = 1; return; }
            if (key == K_ENTER && pop.hover >= 0 && !(pop.it[pop.hover].flags & 4)) { Cmd(pop.it[pop.hover].id); return; }
            if (pop.kind == 0 && (key == K_LEFT || key == K_RIGHT)) { OpenMenu((pop.owner + (key == K_RIGHT ? 1 : 4)) % 5); return; }
        }
        return;
    }
    if (findOpen && fieldActive && !ctrl && ch == 0 && (key == K_ENTER || key == K_ESC || key == K_TAB || key == K_BACKSPACE)) {
        if (key == K_ESC) { FindHide(); return; }
        if (key == K_ENTER) { if (focusF == 0) FindNow(!shift, 0); else { findFail = ed.findS[0] && !Ed_ReplaceOne(&ed); dirty = 1; } return; }
        if (key == K_TAB) { if (replMode) focusF = !focusF; dirty = 1; return; }
        if (key == K_BACKSPACE) { FieldKey(focusF == 0 ? ed.findS : ed.replS, 128, key, 0, qual); if (focusF == 0) FindNow(1, 1); return; }
    }
    /* shortcuts */
    if (ctrl && ch) {
        int c = ch; if (c >= 'A' && c <= 'Z') c += 32;
        if (findOpen && fieldActive && (c == 'v' || c == 'a') && !shift) { FieldKey(focusF == 0 ? ed.findS : ed.replS, 128, 0, c, qual); if (focusF == 0) FindNow(1, 1); return; }
        switch (c) {
        case 'n': Cmd(C_NEW); return; case 'o': Cmd(C_OPEN); return; case 's': Cmd(shift ? C_SAVEAS : C_SAVE); return;
        case 'z': Cmd(shift ? C_REDO : C_UNDO); return; case 'y': Cmd(C_REDO); return;
        case 'x': Cmd(C_CUT); return; case 'c': Cmd(C_COPY); return; case 'v': Cmd(shift ? C_PASTEPLAIN : C_PASTE); return; case 'a': Cmd(C_SELALL); return;
        case 'f': Cmd(C_FIND); return; case 'h': Cmd(C_REPLACE); return;
        case 'b': Cmd(C_BOLD); return; case 'i': Cmd(C_ITALIC); return; case 'u': Cmd(C_UNDER); return;
        case 'l': Cmd(C_LEFT); return; case 'e': Cmd(C_CENTER); return; case 'r': Cmd(C_RIGHT); return;
        case ']': Cmd(C_BIGGER); return; case '[': Cmd(C_SMALLER); return;
        case '+': case '=': Cmd(C_ZOOMIN); return; case '-': Cmd(C_ZOOMOUT); return; case '0': Cmd(C_ZOOM100); return;
        }
        return;
    }
    if (findOpen && fieldActive && ch >= 32 && !ctrl) { FieldKey(focusF == 0 ? ed.findS : ed.replS, 128, 0, ch, qual); if (focusF == 0) FindNow(1, 1); return; }
    switch (key) {
    case K_LEFT:  Ed_Move(&ed, ctrl ? MV_WORDL : MV_LEFT, shift); return;
    case K_RIGHT: Ed_Move(&ed, ctrl ? MV_WORDR : MV_RIGHT, shift); return;
    case K_UP:    Ed_Move(&ed, MV_UP, shift); return;
    case K_DOWN:  Ed_Move(&ed, MV_DOWN, shift); return;
    case K_HOME:  Ed_Move(&ed, ctrl ? MV_DOCHOME : MV_HOME, shift); return;
    case K_END:   Ed_Move(&ed, ctrl ? MV_DOCEND : MV_END, shift); return;
    case K_PGUP:  Ed_Move(&ed, MV_PGUP, shift); return;
    case K_PGDN:  Ed_Move(&ed, MV_PGDN, shift); return;
    case K_ENTER: Ed_InsertNewline(&ed); return;
    case K_BACKSPACE: Ed_Backspace(&ed, ctrl); return;
    case K_DEL: Ed_DeleteFwd(&ed, ctrl); return;
    case K_ESC: if (findOpen) FindHide(); return;
    case K_TAB: {
        int a, b, pe = Doc_ParaEnd(&ed.d, ed.caret); (void)a; (void)b;
        if (!HasSel() && Doc_ParaStart(&ed.d, ed.caret) == ed.caret && (ed.d.p[pe] & PP_BULLET)) { Ed_Indent(&ed, shift ? -1 : 1); return; }
        { u32 t = '\t'; Ed_InsertChars(&ed, &t, 1, 0); }
        return; }
    }
    if (ch >= 32 && ch != 127) {
        u32 c = (u32)(unsigned char)ch;
        if (c >= 0x80 && c < 0xA0) c = 0x20;
        Ed_InsertChars(&ed, &c, 1, 1);
    }
}

void UI_Tick(void)
{
    tickN++; ticksSinceInput++;
    if (ticksSinceInput >= 5 && (ticksSinceInput % 5) == 0) { blink = !blink; dirty = 1; }
}
