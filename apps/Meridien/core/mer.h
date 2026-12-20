/* Meridien engine core - original code, no third-party sources. Plain C99, no platform dependencies (the platform supplies text + pixels). */
#ifndef MER_H
#define MER_H
#include <stddef.h>
#include <stdint.h>
#include <string.h>
typedef uint8_t  u8;
typedef uint32_t u32;

/* ---- arena: every allocation of a page lives in one block list and dies together (fast, no leaks) ---- */
typedef struct Arena Arena;
Arena *arena_new(void);
void  *arena_alloc(Arena *a, size_t n);
char  *arena_strndup(Arena *a, const char *s, size_t n);
void   arena_free(Arena *a);
void   arena_reset(Arena *a);          /* frees everything in it, keeps it usable */

/* ---- DOM ---- */
typedef struct Attr { const char *name, *value; struct Attr *next; } Attr;
typedef struct Style Style;
typedef struct MNode {
    u8 type;                         /* 1 element, 3 text */
    const char *tag;                 /* element: lower-case name; text: NULL */
    const char *text; int tlen;      /* text */
    Attr *attrs;
    struct MNode *parent, *first, *last, *next, *prev;
    Style *style;                    /* computed (elements) */
    void *img;                       /* decoded image for <img> (Img*), or NULL */
    void *js;                        /* JS wrapper (JSValue*), or NULL */
    void *bgimg;                     /* decoded CSS background-image (Img*), or NULL */
    void *maskimg;                   /* decoded CSS mask-image (Img*), or NULL */
    unsigned svgsig;                 /* inline <svg>: hash of the text last rasterised, so a later restyle (currentColor, var()) redraws it */
    u8 pseudo;                       /* generated ::before/::after node: hidden from scripts, never serialised */
    struct MNode *pb, *pa;           /* cached ::before / ::after nodes of an element */
    int cqw; unsigned mstamp; int mmin, mmax; int boxi; unsigned boxgen;   /* boxi/boxgen: index of this element's OP_BOX op, valid for one layout generation */ /* min/max-content width cache (table cells and tables), valid for one layout */
} MNode;
MNode *html_parse(Arena *a, const char *src, size_t n);
const char *node_attr(const MNode *n, const char *name);

/* ---- colours: 0xAARRGGBB ---- */
/* ---- style ---- */
enum { D_NONE, D_BLOCK, D_INLINE, D_LISTITEM, D_TABLE, D_TROW, D_TCELL, D_FLEX, D_GRID, D_CONTENTS };
struct CVar { const char *name, *val; struct CVar *next; };
struct Style {
    float tindent; signed char valign; float opac; float shx, shy, shblur, shspread; u32 shcol;   /* text-indent (inherited); vertical-align sub/super; opacity; box-shadow */
    const char *creset, *cinc;       /* counter-reset / counter-increment (raw) */
    float tr[2]; u8 trk[2]; float trot, tsx, tsy; u8 tsc, ctype, wfit; short zi; const char *cname;       /* rotate (degrees), scale x/y */
              /* transform: translate x,y (trk: 0 none, 1 px, 2 percent of the box) */
    int order; u8 wbreak, tellip; float lspace;   /* flex order; word-break/overflow-wrap (inherited); text-overflow:ellipsis; letter-spacing px (inherited) */
    u8 pos; u8 offk[4]; float off[4];  /* position: 1 relative 2 absolute 3 fixed 4 sticky; top,right,bottom,left (offk: 0 unset, 1 px, 2 percent) */
    u8 ofit, opx, opy;               /* object-fit (0 fill,1 contain,2 cover,3 none,4 scale-down), object-position percent */
    const char *wx, *mwx;            /* width / max-width written as a math expression with percentages: evaluated at layout */
    float ratio;                     /* aspect-ratio (w/h), 0 = auto */
    float maxh;                      /* max-height px, 0 = none */
    float rad;                       /* border-radius px (a negative value is a percentage); with hasrc the largest corner */
    float radc[4]; u8 hasrc;
    u8 hasfilt; float fgray, fbri, fcon, finv, fsep, fsat;   /* filter: grayscale/brightness/contrast/invert/sepia/saturate */
    u8 hcont;   /* height: min-content / max-content / fit-content: sized by content, never stretched */
    u8 clamp; u8 udk; u32 udc; u8 hassh; short tshx, tshy; u32 tshc;   /* line-clamp, decoration style (0 plain 1 coloured 2 wavy 3 dotted) + colour, text-shadow */
    u8 ncol; float colw, colgap, crw; u32 crc;   /* multi-column: count, width, gap (-1 = normal), rule width and colour */         /* per-corner radii tl tr br bl when they differ */
    u8 ttrans; float minh;           /* text-transform (inherited): 1 upper 2 lower 3 capitalize; min-height px */
    const char *content;             /* raw CSS content value (pseudo-elements), NULL = none */
    u8 gfit;                         /* grid auto-fit: empty tracks collapse */
    struct CVar *vars;               /* CSS custom properties in scope (inherited) */
    unsigned short wfam; u8 rtl; u8 fam, display, bold, italic, underline, strike, align, pre, listtype, nowrap, vis, float_;
    u32 color, bg;
    const char *mkurl; unsigned short mkulen; u8 mksize, mkrep, mkpx, mkpy;   /* mask-image url(); same encoding as the background fields (default: repeat, top left, auto) */
    const char *bgurl; unsigned short bgulen; u8 bgsize, bgrep, bgpx, bgpy;   /* background-image url(); size 0 auto/1 cover/2 contain; repeat 0 both/1 none/2 x/3 y; position in percent */
    float fs, lh, lhk;               /* font size px, line height px (0 = normal); lhk: a unitless line-height, which is inherited as the number and not as pixels */
    float margin[4], padding[4], bw[4]; u32 bc; u32 bcs[4]; u8 bco;   /* top right bottom left; bcs[k] overrides bc where bit k of bco is set */
    float width, maxw;               /* -1 = auto; <= -1000 means percent: -(1000+pct) */
    u8 mauto_l, mauto_r, mauto_t, mauto_b; u8 svgfk, svgsk, svgown; u32 svgfill, svgstroke; float svgsw;   /* svg fill/stroke: kind 0 unset,1 colour,2 none,3 url,4 currentcolor; svgown bit0 fill,1 stroke,2 width set by a rule on this very element */
    float height;
    u8 fdir, fwrap, justify, alignit, alignself, alignc, gcn; float gapr, gapc, grow, shrink, basis, minw; float gcol[12]; u8 gcfr[12]; u8 posabs, ovh, bbox, ib, clear; float gmin;
    const char *grad; u8 gradtop;     /* background-image: *-gradient(...) (text in the style arena); gradtop: it is painted above a url() picture */
    const char *gtc, *gtr, *gta, *gac, *gar, *gcs, *grs, *garea; u8 jitems, jself, gflow;   /* grid: raw template / placement text (parsed at layout), justify-items/-self 0 auto/stretch 1 start 2 center 3 end, auto-flow column */
    float bsx, bsy; u8 bcollapse, tva, tfixed, mozc;   /* tables: border-spacing, border-collapse (inherited), vertical-align of cells 0 baseline 1 top 2 middle 3 bottom, table-layout:fixed; mozc: text-align:-moz-center (centres tables too) */
};
void style_init_root(Style *s);
void css_apply(Arena *a, MNode *root, const char *author_css);   /* UA + <style> + inline style attributes -> node->style */
struct Doc;
void css_free_sheet(struct Doc *d);
void css_restyle(struct Doc *d);          /* cascade for the whole document (parses the stylesheet only when its text changed) */
char *css_collect_styles(Arena *a, MNode *root);
int  css_matches(Arena *a, const char *selector, const MNode *e);   /* selector list (commas ok) vs element */
MNode *html_parse_fragment(Arena *a, const char *src, size_t n);       /* returns a detached #root whose children are the fragment */
int  css_parse_color(const char *v, u32 *out);                     /* any CSS colour -> 0xAARRGGBB */
typedef struct Grad Grad;
Grad *grad_parse(const char *text, size_t unused);
void  grad_free(Grad *g);
void  grad_paint(const Grad *g, int w, int h, int i0, int i1, int j0, int j1, void *ctx, void (*put)(void *ctx, int i, int j, u32 argb));
void css_set_viewport(int w);
float css_calc_len(const char *expr, float fs, int base);
void css_set_viewport_h(int h);
int css_used_vh(void);
void css_reset_used_vh(void);
int css_len(const char *v, float fs, float *px, int *pct);
int html_is_quirks(const char *src, size_t n);   /* no / legacy DOCTYPE -> quirks mode (Firefox quirk.css applies) */
extern int css_noscript_visible;   /* 1 when the page is loaded with scripts off: <noscript> content is shown */

typedef struct Doc Doc_;
/* ---- images (decoded by img.c with the public-domain stb_image) ---- */
typedef struct Img { int w, h; u32 *px; int iw, ih; u32 *cpx; int cw, ch; void *nsvg; } Img;   /* cpx: the picture scaled to the size it is drawn at (cached); nsvg: the parsed SVG, so it can be drawn sharp at any size */   /* iw/ih: natural size for layout (differs from w/h for SVG, which is rasterised larger) */           /* px = 0xAARRGGBB, non-premultiplied */
char *svg_inline_text(const MNode *n, unsigned color);
u32 *svg_raster(void *nsvg, int w, int h);   /* malloc'd w*h pixels of the parsed SVG fitted into w x h */
void svg_free(void *nsvg);   /* malloc'd, ready for svg_decode */
char *node_outer_html(const MNode *n);          /* malloc'd serialisation */
int  looks_like_svg(const unsigned char *d, size_t n);
Img *svg_decode(const unsigned char *d, size_t n);
extern int (*img_mem_ok)(size_t bytes);
Img *img_decode(const unsigned char *data, size_t n);
void img_free(Img *im);
int doc_refresh_svgs(struct Doc *d);   /* re-rasterise inline <svg> whose cascaded colours changed since they were drawn; returns how many */
/* walk the document: calls cb(src, node, user) for every <img src> / <source> */
void img_paint_bg(u32 *px, int pw, int ph, int bx, int by, int bw, int bh, const Img *im, int size, int rep, int posx, int posy);
void img_paint(u32 *px, int pw, int ph, int x, int y, int w, int h, const Img *im);
void img_paint_fit(u32 *px, int pw, int ph, int x, int y, int w, int h, const Img *im, int fit, int opx, int opy);
void doc_each_stylesheet(Doc_ *d, void (*cb)(const char *href, MNode *n, void *u), void *u);   /* <link rel=stylesheet> */
void doc_inline_stylesheet(Doc_ *d, MNode *n, const char *css, size_t len);   /* turns that <link> into an inline <style>; then call doc_restyle */
const char *doc_icon_href(const Doc_ *d);   /* href of <link rel=icon>, or NULL */
void doc_each_maskimage(Doc_ *d, void (*cb)(const char *url, MNode *n, void *u), void *u);
void img_paint_mask(u32 *px, int pw, int ph, int bx, int by, int bw, int bh, const Img *im, int size, int rep, int posx, int posy, u32 color);
void doc_each_bgimage(Doc_ *d, void (*cb)(const char *url, MNode *n, void *u), void *u);   /* elements whose CSS has background-image:url() and no decoded image yet */
void doc_each_image(Doc_ *d, void (*cb)(const char *src, MNode *n, void *u), void *u);

/* ---- built-in text (font.c): the default Plat everywhere ---- */
int  mer_text_width(const char *s, int n, int px, int bold);
int  mer_font_height(int px);
int  mer_text_width_em(const char *s, int n, int px, int bold);
int  mer_font_height_em(int px);
void mer_draw_text_em(u32 *p, int pw, int ph, int x, int y, const char *s, int n, int fsz, int bold, u32 col);
/* web fonts (@font-face): css.c keeps the face table, font.c the loaded font data */
int  mer_face_pick(int famid, int bold, int italic);
int  mer_webfam(const char *famlist);
int  mer_ui_style(int bold);
void mer_each_face(void (*cb)(int idx, const char *url, void *u), void *u);
void mer_face_loaded(int idx, int fontid);
char *mer_css_abs_fonts(const char *css, size_t n, const char *base);
int  mer_webfont_add(const unsigned char *data, size_t len);
int  mer_bidi_has_rtl(const char *s, int n);
char *mer_bidi_word(Arena *a, const char *s, int n, int base_rtl, int *outn);
int  mer_bidi_atom(const char *s, int n);
int  mer_cjk_has(const char *s, int n);
int  mer_cjk_unit(const char *s, int n);
char *mer_case_word(Arena *a, const char *s, int n, int mode, int *outn);
void mer_draw_text(u32 *px, int pw, int ph, int x, int y, const char *s, int n, int fsz, int bold, u32 col);

/* ---- platform ---- */
typedef struct Plat {
    int  (*text_width)(const char *s, int n, int px, int bold);
    void (*draw_text)(u32 *px, int pw, int ph, int x, int y, const char *s, int n, int fsz, int bold, u32 color);
    int  (*font_height)(int px);
} Plat;

/* ---- layout -> display list ---- */
enum { OP_RECT, OP_TEXT, OP_IMG, OP_LINE, OP_BGIMG, OP_CLIP, OP_CLIPEND, OP_BOX };   /* OP_BOX: invisible, records an element's border box for scripts (getBoundingClientRect, offsetWidth) */   /* OP_CLIP..OP_CLIPEND: overflow:hidden region (x,y,w,h) */
typedef struct Op { short rot; int z; unsigned short bold; u8 kind, underline, strike; int x, y, w, h; u32 color; const char *s; int n; int fs; const MNode *node; int rad, cx, cy, cw, ch; short rc[4]; u8 hasrc; u8 shd, ulk; u32 ulc; u8 fixed, sticky, hole, opq; short ls; int stkb, stkh, stkt, stky, hx, hy, hw, hh, hrad; } Op;   /* hole: the box itself (a shadow is only seen outside its element) */   /* sticky: stays stkt px under the top of the window once scrolled past its own top (stky) */   /* rad > 0: only pixels inside the rounded box (cx,cy,cw,ch) are painted */
typedef struct Link { int x, y, w, h; const char *href; u8 fx; int stkt, stky, stkb, stkh; } Link;   /* fx: 1 lives in a position:fixed box, 2 in a position:sticky box */
int mer_sticky_shift(int stkt, int stky, int stkb, int stkh, int sy);
struct Doc {
    int curz, curzd; Arena *arena; MNode *root; Op *ops; int nops, capops; Link *links; int nlinks, caplinks;
    unsigned lay_gen; int scrolly, scroll_set, scroll_req; int repaint, width, height, vh, quirks, style_vw, style_vh, usesvh; const char *title; u32 canvas;   /* vh: viewport height, set by the GUI (position:fixed boxes) */
    const Plat *plat;
    Arena *sarena, *larena, *carena; void *sheet; unsigned long csshash; size_t csslen;   /* styles / layout strings / cached stylesheet: each reset when rebuilt, so restyles and relayouts do not leak */
    int sel_on, sa_op, sa_ch, sb_op, sb_ch;   /* text selection: anchor and focus as (display-list op, byte offset) */
    int popx, popy, popw;   /* where the open <select> sits (set by layout) */
    MNode *focus; int focus_pos; MNode *popup;                                        /* the form control with the keyboard focus */
    void *icon;   /* the tab icon (Img*), set by the loader */
    int fs_on;     /* the window is currently full screen (set by the GUI) */
    int fs_want;   /* set by script: 1 = enter full screen, 2 = leave; the GUI acts on it and clears it */
    char *src; size_t srclen;   /* the page source as received (View source); owned by the Doc */
    int dirty; void *jsrt; char url[2048]; struct NetXferHolder *nx; char *console;
};
typedef struct Doc Doc;
Doc *doc_load(const char *html, size_t n, int viewport_w, const Plat *p);
void doc_relayout(Doc *d, int viewport_w);
extern int mer_zoom;   /* page zoom, percent */
#define MZ(v) ((int)((long long)(v) * mer_zoom / 100))
int doc_find_all(const Doc *d, const char *needle, int *xs, int *ys, int *ws, int *hs, int max);   /* case-insensitive; returns the number of matches (stored up to max) */
void doc_free(Doc *d);
void doc_paint(const Doc *d, u32 *px, int pw, int ph, int scroll_y);
/* ---- form controls (forms.c) ---- */
enum { CTL_NONE, CTL_TEXT, CTL_TEXTAREA, CTL_SELECT, CTL_CHECK, CTL_RADIO, CTL_SUBMIT, CTL_BUTTON, CTL_HIDDEN };
int  ctl_kind(const MNode *n);
MNode *doc_control_at(Doc *d, int x, int y_doc);
int  ctl_checked(const MNode *n);
char *ctl_text(const MNode *n);                         /* malloc'd text content */
char *ctl_value(const MNode *n);                       /* malloc'd: what the user sees / what gets submitted */
const MNode *ctl_selected_option(const MNode *sel);
void doc_set_value(Doc *d, MNode *n, const char *v);
void doc_toggle_check(Doc *d, MNode *n);
MNode *doc_next_control(Doc *d, MNode *cur, int dir);
int  ctl_options(const MNode *sel, const MNode **arr, int max);
void doc_select_index(Doc *d, MNode *sel, int idx);
int  doc_node_rect(const Doc *d, const MNode *n, int *x, int *y, int *w, int *h);   /* the control's box in page coordinates */
void doc_select_next(Doc *d, MNode *sel);
void doc_sel_start(Doc *d, int x, int y);        /* press: anchor the selection under the pointer */
void doc_sel_extend(Doc *d, int x, int y);       /* drag: move the focus end */
void doc_sel_clear(Doc *d);
void doc_sel_all(Doc *d);
char *doc_sel_text(const Doc *d);                /* malloc'd selected text, NULL when nothing is selected */
#define POP_ROWH 22
int  doc_popup_click(Doc *d, int x, int y, MNode **changed);   /* open <select> list: 1 if the click was inside it (an option is chosen), *changed = the select
int  doc_popup_options(const MNode *sel, const MNode **arr, int max);
MNode *doc_form_of(MNode *n);
int  js_take_nav(Doc *d, char *url, size_t um, char *method, char *body, size_t bm);   /* a pending script navigation (location=, form.submit()) -> 1 */
int  doc_form_submit(Doc *d, MNode *src, char *url, size_t umax, char *method, char *body, size_t bmax);   /* 1 = ok; GET puts the data in url, POST in body */
const char *doc_link_at(const Doc *d, int x, int y_doc);
MNode *doc_node_at(const Doc *d, int x, int y_doc);          /* element under a point (for clicks / JS events) */

/* ---- networking (platform supplies the raw transport; http parsing, chunked, redirects live here) ---- */
typedef struct Url { char scheme[8], host[256], path[2048]; int port; } Url;
int  url_parse(const char *s, Url *u);                                       /* absolute URL -> parts; 0 on failure */
void url_resolve(const char *base, const char *ref, char *out, size_t max);  /* ref relative to base */
typedef struct NetResp { int status; char *body; size_t blen; char ctype[96]; char location[2048]; char final_url[2048]; } NetResp;
/* transport: send req, return the raw response (header+body) in out; returns length or <0 */
typedef int (*NetXfer)(int https, const char *host, int port, const char *req, size_t reqlen, char *out, size_t outmax, char *err, size_t errmax);
int net_request(NetXfer x, const char *method, const char *url, const char *body, size_t blen, NetResp *r, char *err, size_t errmax);   /* method GET or POST (form data in body) */
void net_cookies_file(const char *path);   /* load + keep saving the persistent cookies to this file */
void net_cookies_flush(void);
void net_cookies_clear(void);
extern void (*net_lock_fn)(int lock);                                                /* the platform may set this to guard the cookie jar */
extern size_t net_max_response;                                                     /* largest single response accepted (default 12 MB) */
int  net_request_ex(NetXfer x, const char *method, const char *url, const char *body, size_t blen, const char *ctype, const char *extra, NetResp *r, char *err, size_t errmax);
int  net_get(NetXfer x, const char *url, NetResp *r, char *err, size_t errmax);   /* follows up to 8 redirects; r->body malloc'd, free with net_free */
void net_free(NetResp *r);

/* ---- JavaScript (QuickJS-ng, MIT) + DOM bridge ---- */
extern size_t js_mem_limit;                         /* bytes a page's scripts may use (default 96 MB) */
void js_init(Doc *d, NetXfer x);                    /* creates the context, DOM, window, timers; call after doc_load */
void js_resized(Doc *d);
void js_scrolled(Doc *d);                           /* the page was scrolled: fires scroll events, updates IntersectionObservers */                            /* the window changed size: fires the resize event */
void js_run_page_scripts(Doc *d);                   /* runs every <script> in order, then drains microtasks and due timers */
typedef int (*JsAsyncFn)(Doc *d, int id, const char *method, const char *url, const char *body, size_t blen, const char *ctype, const char *extra);
extern JsAsyncFn js_async_fn;                          /* the GUI starts a request on a worker task; returns 0 if it cannot */
void js_net_done(Doc *d, int id, int status, const char *type, const char *url, const char *text, size_t len);   /* the worker's answer, delivered on the page's own task */
int  js_tick(Doc *d, int budget_ms);                /* runs due timers/rAF; returns ms until the next one (-1 none) */
int  js_fire(Doc *d, MNode *n, const char *type);    /* dispatch an event (click, input...) to a node; returns 1 if default prevented */
void mjs_free(Doc *d);
void doc_restyle(Doc *d, int vw);                   /* after DOM changes: re-run the cascade + layout */
#endif

#define BCOL(s, k) (((s)->bco >> (k)) & 1 ? (s)->bcs[k] : (s)->bc)
#define FCODE(s) ((s)->bold | ((s)->italic << 1) | ((s)->fam << 2) | ((s)->wfam ? (mer_face_pick((s)->wfam, (s)->bold, (s)->italic) << 8) : 0))   /* the style code the text functions take in place of a bare bold flag */

extern int g_cq_changed;   /* a size container's width changed since the styles were computed: cascade again (container queries) */
