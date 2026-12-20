/* sui - SanpOS UI: a small portable software renderer and immediate-mode toolkit (no OS calls).
   Settings draws its whole interface with it; the AROS side only forwards mouse/keys and blits the result. */
#ifndef SUI_H
#define SUI_H
typedef unsigned int u32; typedef unsigned char u8;
typedef struct { int x, y, w, h; } Rect;
typedef struct { u32 *px; int w, h; int cx0, cy0, cx1, cy1; } Surf;
enum { W_REG = 0, W_MED = 1, W_SEMI = 2, W_BOLD = 3 };

#define ARGB(a, r, g, b) (((u32)(a) << 24) | ((u32)(r) << 16) | ((u32)(g) << 8) | (u32)(b))
static inline u32 with_alpha(u32 c, int a) { return (c & 0x00FFFFFFu) | ((u32)(a < 0 ? 0 : a > 255 ? 255 : a) << 24); }
u32 col_mix(u32 a, u32 b, float t);                      /* straight mix of two colours (alpha too) */

void s_init(Surf *s, u32 *px, int w, int h);
void s_clip(Surf *s, int x, int y, int w, int h);        /* intersect the clip */
void s_clip_reset(Surf *s);
typedef struct { int x0, y0, x1, y1; } ClipSave;
static inline ClipSave s_clip_save(const Surf *s) { ClipSave c; c.x0 = s->cx0; c.y0 = s->cy0; c.x1 = s->cx1; c.y1 = s->cy1; return c; }
static inline void s_clip_restore(Surf *s, ClipSave c) { s->cx0 = c.x0; s->cy0 = c.y0; s->cx1 = c.x1; s->cy1 = c.y1; }
void s_blendpx(Surf *s, int x, int y, u32 c);
void s_fill_rect(Surf *s, int x, int y, int w, int h, u32 c);
void s_rrect(Surf *s, float x, float y, float w, float h, float r, u32 c);
void s_rrect_grad(Surf *s, float x, float y, float w, float h, float r, u32 c0, u32 c1, float angle_deg);
void s_rrect_stroke(Surf *s, float x, float y, float w, float h, float r, float t, u32 c);
void s_rrect_image(Surf *s, float x, float y, float w, float h, float r, const u32 *img, int iw, int ih, int alpha);   /* image "cover" fit */
void s_rrect_glass(Surf *s, const Surf *blurred, float x, float y, float w, float h, float r, u32 tint);               /* blurred backdrop + tint */
void s_image(Surf *s, const u32 *img, int iw, int ih, float x, float y, float w, float hh);   /* ARGB image scaled into the box, alpha blended */
void s_circle(Surf *s, float cx, float cy, float r, u32 c);
void s_ring(Surf *s, float cx, float cy, float r, float t, u32 c);
void s_arc(Surf *s, float cx, float cy, float r, float t, float a0, float a1, u32 c);   /* degrees, 0 = up, clockwise */
void s_shadow(Surf *s, float x, float y, float w, float h, float r, float blur, float ox, float oy, u32 c);
int  s_text(Surf *s, int x, int ybase, const char *t, float px, int weight, u32 c);       /* returns advance; ybase = baseline */
int  s_text_w(const char *t, float px, int weight);
int  s_text_fit(char *out, int outsz, const char *t, float px, int weight, int maxw);   /* truncates with an ellipsis */
void s_text_c(Surf *s, Rect r, const char *t, float px, int weight, u32 c, int align);  /* vertically centred; align 0 left 1 centre 2 right */
void s_icon(Surf *s, int icon, float cx, float cy, float size, u32 c);
void s_blur_into(Surf *dst, const Surf *src, int radius);                              /* big soft blur (box x3 at reduced size) */
void s_scale_cover(Surf *dst, const u32 *img, int iw, int ih);                         /* fills dst with img, cover fit, bilinear */

enum { I_HOME, I_PALETTE, I_IMAGE, I_POINTER, I_GEAR, I_POWER, I_INFO, I_SEARCH, I_MOON, I_SUN, I_CHECK, I_CHEV_R, I_CHEV_L, I_CHEV_D, I_PLUS,
       I_REFRESH, I_MONITOR, I_NET, I_VOLUME, I_KEYBOARD, I_MOUSE, I_DISK, I_GLOBE, I_CLOCK, I_SLIDERS, I_GRID, I_ROCKET, I_LAYERS, I_FOLDER, I_BAR,
       I_MENU, I_WINDOW, I_FONT, I_TYPE, I_USB, I_PRINTER, I_X, I_PLAY, I_BOLT, I_RESTART, I_PIPETTE, I_COUNT };
#endif
