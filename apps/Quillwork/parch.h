/* parch.h - Quillwork, the SanpOS rich text editor: shared types.
 * The program is split in a portable core (fonts, document, layout, RTF/TXT, editing, UI drawing) that runs the same on the host and on
 * SanpOS, and a thin AROS layer (main_aros.c). All text is drawn by our own rasteriser from embedded fonts, so it looks and measures the
 * same everywhere and never depends on the system font. */
#ifndef QUILL_H
#define QUILL_H
#include <stddef.h>
typedef unsigned int u32;
typedef unsigned char u8;

/* ------------------------------------------------------------------ fonts (pfont.c) */
#define PF_UI  12                 /* the interface font: Open Sans */
#define PF_UIB 13                 /* ... and Open Sans Bold */
enum { FAM_SANS = 0, FAM_SERIF = 1, FAM_MONO = 2, NFAM = 3 };
int   PF_Face(int fam, int bold, int italic);                         /* 0..11 */
void  PF_Metrics(int face, float em, float *asc, float *desc, float *lineh);   /* pixels for an em of `em` pixels */
float PF_Adv(int face, float em, u32 cp);
typedef struct { const unsigned char *cov; int w, h, xo, yo; } PFGlyph;      /* xo,yo: top-left of the bitmap relative to the pen on the baseline */
const PFGlyph *PF_Glyph(int face, float em, u32 cp);                  /* cached; valid until the next PF_Glyph call */
int   PF_Utf8(const char *s, u32 *cp);                                /* decode one code point, returns bytes used (>=1) */
float PF_TextW(int face, float em, const char *utf8, int len);        /* width of a UTF-8 string (len<0: to the end) */
void  PF_DrawUI(float x, int baseline, int face, float em, const char *utf8, u32 col, int alpha);
void  PF_DrawGlyph(float x, int baseline, int face, float em, u32 cp, u32 col, int alpha);   /* draws one glyph, returns nothing; pen moves by PF_Adv */

/* ------------------------------------------------------------------ the document (pdoc.c) */
/* One entry per character: code point, format word and paragraph word.  Every paragraph ends with a paragraph mark (code point 10); the very
 * last character of the document is always such a mark (the "end mark"), so a document is never empty and every paragraph is closed.
 * The paragraph format lives on the paragraph mark. */
#define FM_SIZE(f)   ((int)((f) & 0xFFu))                 /* points */
#define FM_FAM(f)    ((int)(((f) >> 8) & 3u))
#define FM_BOLD      0x0400u
#define FM_ITALIC    0x0800u
#define FM_UNDER     0x1000u
#define FM_STRIKE    0x2000u
#define FM_COL(f)    ((int)(((f) >> 16) & 0xFFu))          /* index into the colour table, 0 = automatic (follows light/dark mode) */
#define FM_MAKE(sz, fam, fl, col) ((u32)(sz) | ((u32)(fam) << 8) | (u32)(fl) | ((u32)(col) << 16))
#define FM_DEFAULT   FM_MAKE(11, FAM_SANS, 0, 0)
#define PP_ALIGN(p)  ((p) & 3)                             /* 0 left, 1 centre, 2 right */
#define PP_BULLET    4u
#define PP_IND(p)    (((p) >> 3) & 7)
#define PP_MAKE(al, bul, ind) ((u8)((al) | ((bul) ? 4 : 0) | ((ind) << 3)))

typedef struct Doc {
    u32 *c, *f; u8 *p; int n, cap;
    u32 col[256]; int ncol;                                /* colour table; index 0 is "automatic" */
    int enc;                                               /* plain text files: 0 UTF-8, 1 Latin-1 (what the file used when it was opened) */
    void *user; void (*onSplice)(void *user, int pos, int ndel, int nins);
} Doc;
void Doc_Init(Doc *d);
void Doc_Free(Doc *d);
void Doc_Reset(Doc *d);                                    /* an empty document: just the end mark */
#define Doc_Len(d) ((d)->n - 1)                            /* number of characters before the end mark */
int  Doc_Splice(Doc *d, int pos, int ndel, const u32 *c, const u32 *f, const u8 *p, int nins);   /* the only way text changes */
int  Doc_Color(Doc *d, u32 rgb);                           /* index of a colour (added if new) */
u32  Doc_ColorRGB(const Doc *d, int idx);                  /* 0 for automatic */
int  Doc_ParaStart(const Doc *d, int pos);                 /* index of the first character of the paragraph holding pos */
int  Doc_ParaEnd(const Doc *d, int pos);                   /* index of the paragraph mark that ends it */

/* ------------------------------------------------------------------ file formats (prtf.c) */
int   Rtf_Is(const char *buf, size_t len);                 /* looks like RTF? */
int   Rtf_Load(Doc *d, const char *buf, size_t len);       /* 0 on success */
char *Rtf_Save(const Doc *d, size_t *len);                 /* malloc'd */
int   Txt_Load(Doc *d, const char *buf, size_t len, u32 fmt);
char *Txt_Save(const Doc *d, size_t *len);
int   Txt_ToUtf8(u32 cp, char *out);                       /* encodes one code point, returns bytes */

/* ------------------------------------------------------------------ layout (play.c) */
typedef struct { int s, e; int y, h, asc; float w, x0; u8 first, last; } Line;     /* [s,e) = characters of the line (paragraph mark excluded) */
typedef struct { Line *l; int n, cap; int totalH; float zoom; float width; } Lay;
#define MARGIN_X 28.0f
void  Lay_Init(Lay *L);
void  Lay_Free(Lay *L);
void  Lay_All(Lay *L, const Doc *d, float zoom, float width);
void  Lay_Edit(Lay *L, const Doc *d, int pos, int ndel, int nins);   /* call after Doc_Splice with the same numbers */
int   Lay_LineOf(const Lay *L, int pos, int upstream);
float Lay_X(const Lay *L, const Doc *d, int li, int pos);          /* x of a caret position, relative to the text area */
int   Lay_Hit(const Lay *L, const Doc *d, float x, float y, int *upstream);   /* position nearest to a point (document coordinates) */
float Lay_Em(u32 fmt, float zoom);
float Lay_TabW(float zoom);

/* ------------------------------------------------------------------ the editor (ped.c) */
typedef struct UndoRec {
    int pos, nold, nnew;
    u32 *oc, *of; u8 *op;      /* what was there */
    u32 *nc, *nf; u8 *np;      /* what is there now */
    int caret0, anchor0, caret1, anchor1;
    int kind;                  /* 0 other, 1 typing, 2 backspace, 3 delete */
} UndoRec;

typedef struct Ed {
    Doc d; Lay L;
    int caret, anchor, upstream;
    float goalX; int goalOn;
    int pendOn; u32 pendFmt;                   /* format for the next typed character (set when you press Bold with nothing selected) */
    UndoRec *u; int nu, capu, upos;            /* records [0,upos) are applied, [upos,nu) can be redone */
    int lastKind;                              /* kind of the previous edit, for merging typing into one undo step */
    int modified; unsigned long docVer;
    char path[512]; int isRTF; int saveRTF;
    float zoom; int scrollY; int viewW, viewH; /* text area in pixels */
    /* internal clipboard (keeps formatting) */
    u32 *cc, *cf; u8 *cp; int cn; char *cplain; u32 ccol[256]; int cncol;
    /* find */
    char findS[128], replS[128]; int matchCase;
} Ed;

void Ed_Init(Ed *e);
void Ed_Free(Ed *e);
void Ed_NewDoc(Ed *e);
void Ed_Resize(Ed *e, int viewW, int viewH);             /* text area size; re-wraps */
void Ed_SetZoom(Ed *e, float z);
int  Ed_Sel(const Ed *e, int *a, int *b);                /* 1 if there is a selection; a<b */
void Ed_Replace(Ed *e, int pos, int ndel, const u32 *c, const u32 *f, const u8 *p, int nins, int kind);   /* undoable edit; caret goes after the new text */
void Ed_InsertChars(Ed *e, const u32 *cp, int n, int kind);   /* types text (replacing a selection) with the current format */
void Ed_InsertNewline(Ed *e);
void Ed_Backspace(Ed *e, int word);
void Ed_DeleteFwd(Ed *e, int word);
void Ed_Undo(Ed *e);
void Ed_Redo(Ed *e);
enum { MV_LEFT, MV_RIGHT, MV_WORDL, MV_WORDR, MV_UP, MV_DOWN, MV_HOME, MV_END, MV_DOCHOME, MV_DOCEND, MV_PGUP, MV_PGDN };
void Ed_Move(Ed *e, int how, int extend);
void Ed_SetCaret(Ed *e, int pos, int extend, int upstream);
void Ed_SelectAll(Ed *e);
void Ed_SelectWord(Ed *e, int pos);
void Ed_SelectPara(Ed *e, int pos);
void Ed_EnsureVisible(Ed *e);
void Ed_Scroll(Ed *e, int dy);
int  Ed_DocHeight(const Ed *e);
/* formatting */
u32  Ed_CurFmt(const Ed *e);                             /* what the toolbar shows */
u8   Ed_CurPara(const Ed *e);
void Ed_ApplyFmt(Ed *e, u32 mask, u32 value);            /* to the selection, or to what is typed next */
void Ed_ToggleFlag(Ed *e, u32 flag);
void Ed_SetSize(Ed *e, int pt);
void Ed_SetFamily(Ed *e, int fam);
void Ed_SetColor(Ed *e, int idx);
void Ed_GrowSize(Ed *e, int dir);
void Ed_SetAlign(Ed *e, int al);
void Ed_ToggleBullet(Ed *e);
void Ed_Indent(Ed *e, int delta);
/* clipboard */
extern void (*Plat_ClipSet)(const char *utf8, int len);
extern char *(*Plat_ClipGet)(int *len);                  /* malloc'd UTF-8 or NULL */
void Ed_Copy(Ed *e);
void Ed_Cut(Ed *e);
void Ed_Paste(Ed *e);
void Ed_PastePlain(Ed *e, const char *utf8, int len);
/* find */
int  Ed_Find(Ed *e, int forward, int wrapAround);        /* selects the next match, 1 if found */
int  Ed_ReplaceOne(Ed *e);                               /* replaces the selection if it matches, then finds the next */
int  Ed_ReplaceAll(Ed *e);                               /* returns the number of replacements */
void Ed_Stats(const Ed *e, int *words, int *chars, int *line, int *col);
/* files */
int  Ed_LoadBuf(Ed *e, const char *buf, size_t len, const char *path);
char *Ed_SaveBuf(Ed *e, int asRTF, size_t *len);
void Ed_MarkSaved(Ed *e, const char *path, int asRTF);
int  Ed_IsEmpty(const Ed *e);

#endif
