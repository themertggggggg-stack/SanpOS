/* sui_ui.c - immediate-mode toolkit + the Settings window. Portable: no operating-system calls. */
#include "sui_app.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include <stdio.h>

static App *A; static Surf *S; static Surf bgS;
#define SC(v) ((int)((v) * A->scale + 0.5f))
#define FS(v) ((float)((v) * A->scale * 1.34f))      /* text is 34 % larger than the layout grid: easier to read at every screen size */

typedef struct { u32 bg, card, cardHi, line, text, text2, text3, accent, accent2, onAccent, field, shadow, good, bad; } Pal;
static Pal P;
extern const unsigned int sanp_logo_px[]; extern const int sanp_logo_w, sanp_logo_h;

/* SanpOS look: frosted glass cards over the blurred wallpaper, hairline borders, small corners, no gradients, no shadows */
static inline float RRwh(float w, float h) { return (w < h ? w : h) * 0.08f; }   /* a gentle 8% curve on every shape */
#define s_rrect(S_, x_, y_, w_, h_, r_, c_) (s_rrect)(S_, x_, y_, w_, h_, RRwh(w_, h_), c_)
#define s_rrect_stroke(S_, x_, y_, w_, h_, r_, t_, c_) (s_rrect_stroke)(S_, x_, y_, w_, h_, RRwh(w_, h_), t_, c_)
#define s_rrect_image(S_, x_, y_, w_, h_, r_, im_, iw_, ih_, a_) (s_rrect_image)(S_, x_, y_, w_, h_, RRwh(w_, h_), im_, iw_, ih_, a_)
#define s_rrect_grad(S_, x_, y_, w_, h_, r_, c0_, c1_, an_) (s_rrect)(S_, x_, y_, w_, h_, RRwh(w_, h_), c0_)
#define s_rrect_glass(S_, b_, x_, y_, w_, h_, r_, t_) (s_rrect_glass)(S_, b_, x_, y_, w_, h_, RRwh(w_, h_), with_alpha((t_), 168))   /* frosted glass: the blurred wallpaper shows through the card */
#define s_shadow(...) ((void)0)
static const Pal PL = { 0, 0xFFF4F4F6u, 0xFFE6E6EAu, 0xFFA6A6AEu, 0xFF1A1A1Eu, 0xFF50505Au, 0xFF5E5E68u, 0xFF4A6FA5u, 0xFF6F8FBDu, 0xFFFFFFFFu, 0xFFFFFFFFu, 0x00000000u, 0xFF2E9F5Au, 0xFFD94545u };
static const Pal PN = { 0, 0xFF242428u, 0xFF323238u, 0xFF505058u, 0xFFECECF0u, 0xFFB4B4BCu, 0xFF84848Cu, 0xFF7C93B4u, 0xFF9CB0CCu, 0xFF0E0E10u, 0xFF0E0E10u, 0x00000000u, 0xFF3DD68Cu, 0xFFFF6B72u };
static Pal pal_mix(const Pal *a, const Pal *b, float t)
{   Pal r; const u32 *x = (const u32 *)a, *y = (const u32 *)b; u32 *o = (u32 *)&r; int i; for (i = 0; i < (int)(sizeof(Pal) / 4); i++) o[i] = col_mix(x[i], y[i], t); return r; }

/* ---------------------------------------------------------------- animation + hit testing + input */
static float anim(int id, float target, float rate)
{
    int i; AnimE *e = NULL; float k;
    for (i = 0; i < A->nan; i++) if (A->an[i].id == id) { e = &A->an[i]; break; }
    if (!e) { if (A->nan >= 1024) A->nan = 0; e = &A->an[A->nan++]; e->id = id; e->cur = target; return target; }
    k = 1.0f - expf(-rate * A->dt); e->cur += (target - e->cur) * k;
    if (fabsf(target - e->cur) < 0.002f) e->cur = target; else A->animating = 1;
    return e->cur;
}
static void anim_set(int id, float v) { int i; for (i = 0; i < A->nan; i++) if (A->an[i].id == id) { A->an[i].cur = v; return; } if (A->nan < 1024) { A->an[A->nan].id = id; A->an[A->nan++].cur = v; } }
static int inrect(Rect r, int x, int y) { return x >= r.x && y >= r.y && x < r.x + r.w && y < r.y + r.h; }
static int hit_reg(Rect r, int id)
{
    if (A->nhits < 600) { Hit *h = &A->hits[A->nhits++]; h->r = r; h->id = id; h->clip.x = S->cx0; h->clip.y = S->cy0; h->clip.w = S->cx1 - S->cx0; h->clip.h = S->cy1 - S->cy0; }
    return A->topHit == id;
}
static void hit_recompute(App *a)
{
    int i; a->topHit = 0;
    for (i = a->nhits - 1; i >= 0; i--) if (inrect(a->hits[i].r, a->mx, a->my) && inrect(a->hits[i].clip, a->mx, a->my)) { a->topHit = a->hits[i].id; return; }
}
static int click(Rect r, int id)
{
    int hv = hit_reg(r, id), c = 0;
    if (A->pressed && hv) A->active = id;
    if (A->released && A->active == id) { if (hv) c = 1; A->active = 0; }
    return c;
}
static int hovering(int id) { return A->topHit == id; }
#define ID(p, i) ((p) * 1000 + (i) + 1)

/* ---------------------------------------------------------------- shared look */
static const u32 TILEC[8][2] = { {0xFF4DA3FF, 0xFF0A84FF}, {0xFFC77DF0, 0xFFAF52DE}, {0xFFFF6F8E, 0xFFFF375F}, {0xFFFFB84D, 0xFFFF9F0A}, {0xFF5AD97B, 0xFF30B25A}, {0xFF5CD3EA, 0xFF2AB4D0}, {0xFFFF7A70, 0xFFEB4D4B}, {0xFFA6A8B4, 0xFF8588A0} };
static void icon_tile(float cx, float cy, float size, int icon, int ci)
{
    (void)ci; s_rrect(S, cx - size / 2, cy - size / 2, size, size, FS(3), P.cardHi); s_rrect_stroke(S, cx - size / 2, cy - size / 2, size, size, FS(3), 1, P.line);
    s_icon(S, icon, cx, cy, size * 0.54f, P.accent);
}
static void card(float x, float y, float w, float h, float r, float lift)
{
    s_shadow(S, x, y, w, h, r, FS(20) + lift * 8, 0, FS(8) + lift * 3, P.shadow);
    s_rrect_glass(S, &bgS, x, y, w, h, r, lift > 0.01f ? col_mix(P.card, P.cardHi, lift) : P.card);
    s_rrect_stroke(S, x, y, w, h, r, 1.0f, P.line);
}
static void flat_panel(float x, float y, float w, float h, float r, u32 c) { s_rrect(S, x, y, w, h, r, c); }
static int  btn(int id, Rect r, const char *label, int icon, int style)   /* 0 secondary, 1 primary, 2 danger, 3 subtle */
{
    int c = click(r, id), hv = hovering(id), dn = A->active == id; float hvv = anim(id + 500000, hv ? 1.0f : 0.0f, 18), rad = r.h * 0.5f; u32 fg;
    float lift = dn ? 0.0f : hvv * FS(2);
    if (style == 1) { s_shadow(S, r.x, r.y + lift, r.w, r.h, rad, FS(18), 0, FS(5), with_alpha(P.accent, 90)); s_rrect_grad(S, r.x, r.y - lift, r.w, r.h, rad, col_mix(P.accent2, P.accent, 0.35f + hvv * 0.0f), P.accent, 180); if (hvv > 0.01f) s_rrect(S, r.x, r.y - lift, r.w, r.h, rad, with_alpha(0xFFFFFFFFu, (int)(hvv * 40))); fg = P.onAccent; }
    else if (style == 2) { s_rrect(S, r.x, r.y - lift, r.w, r.h, rad, col_mix(with_alpha(P.bad, 38), with_alpha(P.bad, 90), hvv)); s_rrect_stroke(S, r.x, r.y - lift, r.w, r.h, rad, 1, with_alpha(P.bad, 120)); fg = P.bad; }
    else if (style == 3) { if (hvv > 0.01f) s_rrect(S, r.x, r.y, r.w, r.h, rad, with_alpha(P.text, (int)(hvv * 22))); fg = P.text2; }
    else { s_shadow(S, r.x, r.y - lift, r.w, r.h, rad, FS(12), 0, FS(3), with_alpha(P.shadow, (int)((P.shadow >> 24) * 0.7f))); s_rrect_glass(S, &bgS, r.x, r.y - lift, r.w, r.h, rad, col_mix(P.card, P.cardHi, hvv)); s_rrect_stroke(S, r.x, r.y - lift, r.w, r.h, rad, 1, P.line); fg = P.text; }
    { int tw = s_text_w(label, FS(14.5f), W_SEMI), iw = icon >= 0 ? SC(20) : 0, gap = icon >= 0 && label[0] ? SC(8) : 0, x0 = r.x + (r.w - tw - iw - gap) / 2;
      if (icon >= 0) s_icon(S, icon, x0 + iw / 2.0f, r.y - lift + r.h / 2.0f, FS(18), fg);
      s_text_c(S, (Rect){ x0 + iw + gap, (int)(r.y - lift), tw + 4, r.h }, label, FS(14.5f), W_SEMI, fg, 0); }
    return c;
}
static int toggle(int id, float x, float y, int on)    /* 52 x 30 switch; returns 1 when clicked */
{
    Rect r = { (int)x, (int)y, SC(52), SC(30) }; int c = click(r, id); float t = anim(id + 600000, on ? 1.0f : 0.0f, 14), hv = anim(id + 700000, hovering(id) ? 1.0f : 0.0f, 16);
    float rr = r.h / 2.0f;
    (s_rrect)(S, r.x, r.y, r.w, r.h, rr, col_mix(col_mix(P.field, P.cardHi, hv), P.accent, t));                                            /* the track */
    if (t > 0.01f) s_rrect_grad(S, r.x, r.y, r.w, r.h, rr, with_alpha(0xFFFFFFFFu, (int)(46 * t)), with_alpha(0xFF000000u, (int)(26 * t)), 180);   /* a soft sheen on the lit track */
    (s_rrect_stroke)(S, r.x, r.y, r.w, r.h, rr, 1, col_mix(with_alpha(P.text3, 150), with_alpha(P.accent, 0), t));
    { float pad = SC(4), kr = r.h / 2.0f - pad + hv * 0.6f + (A->active == id ? 1.2f : 0), kx = r.x + pad + (r.h / 2.0f - pad) + t * (r.w - r.h), ky = r.y + r.h / 2.0f;
      s_shadow(S, kx - kr, ky - kr, kr * 2, kr * 2, kr, FS(7), 0, FS(2), 0x48000000);
      s_circle(S, kx, ky, kr, 0xFFFFFFFFu);
      if (t > 0.5f) s_icon(S, I_CHECK, kx, ky, kr * 1.05f, with_alpha(P.accent, (int)(255 * (t - 0.5f) * 2))); }
    return c;
}
static int chip(int id, Rect r, const char *label, int sel)
{
    int c = click(r, id); float hv = anim(id + 500000, hovering(id) ? 1.0f : 0.0f, 18), t = anim(id + 600000, sel ? 1.0f : 0.0f, 16);
    u32 bg = col_mix(col_mix(P.field, P.cardHi, hv), P.accent, t), fg = col_mix(P.text, P.onAccent, t);
    s_rrect_glass(S, &bgS, r.x, r.y, r.w, r.h, r.h / 2.0f, col_mix(P.card, P.cardHi, hv));
    if (t > 0.01f) s_rrect(S, r.x, r.y, r.w, r.h, r.h / 2.0f, with_alpha(P.accent, (int)(255 * t)));
    else s_rrect_stroke(S, r.x, r.y, r.w, r.h, r.h / 2.0f, 1, P.line);
    (void)bg; s_text_c(S, r, label, FS(14), sel ? W_SEMI : W_MED, fg, 1);
    return c;
}
static int chip_w(const char *label) { return s_text_w(label, FS(14), W_SEMI) + SC(30); }
static float slider(int id, Rect r, float v)   /* 0..1 */
{
    int hv = hit_reg((Rect){ r.x, r.y - SC(8), r.w, r.h + SC(16) }, id); float h = anim(id + 500000, hv || A->active == id ? 1.0f : 0.0f, 16), x;
    if (A->pressed && hv) A->active = id;
    if (A->active == id && A->down) { v = (A->mx - r.x - SC(2)) / (float)(r.w - SC(4)); if (v < 0) v = 0; if (v > 1) v = 1; }
    if (A->released && A->active == id) A->active = 0;
    (s_rrect)(S, r.x, r.y + r.h / 2.0f - SC(3), r.w, SC(6), SC(3), with_alpha(P.text3, 90));
    x = r.x + SC(2) + v * (r.w - SC(4));
    (s_rrect)(S, r.x, r.y + r.h / 2.0f - SC(3), x - r.x, SC(6), SC(3), P.accent);
    s_shadow(S, x - SC(10), r.y + r.h / 2.0f - SC(10), SC(20), SC(20), SC(10), FS(8), 0, FS(2), 0x50000000);
    s_circle(S, x, r.y + r.h / 2.0f, SC(9) + h * 1.5f, 0xFFFFFFFFu); s_circle(S, x, r.y + r.h / 2.0f, SC(4), P.accent);
    return v;
}
static void caption(int x, int y, const char *t) { s_text(S, x, y + SC(14), t, FS(13), W_SEMI, P.text3); }
static void heading(int x, int y, const char *t) { s_text(S, x, y + SC(20), t, FS(19), W_BOLD, P.text); }
static void subtitle(int x, int y, const char *t) { s_text(S, x, y + SC(42), t, FS(13), W_REG, P.text3); }   /* a muted line under a heading */

/* ---------------------------------------------------------------- text field */
static int input(int id, Rect r, char *buf, int *len, int max, const char *ph, int icon)
{
    int focused = A->focus == id, c = click(r, id), i, ret = 0; float f = anim(id + 600000, focused ? 1.0f : 0.0f, 16), hv = anim(id + 500000, hovering(id) ? 1.0f : 0.0f, 16);
    if (c) { A->focus = id; focused = 1; }
    if (focused)
    {
        for (i = 0; A->tin[i]; i++) { if (*len < max - 1 && (unsigned char)A->tin[i] >= 32) { buf[(*len)++] = A->tin[i]; buf[*len] = 0; ret = 2; } }
        A->tin[0] = 0;
        for (i = 0; i < A->nkey; i++)
        {
            int k = A->keyq[i];
            if (k == 1 && *len > 0) { do { (*len)--; } while (*len > 0 && ((unsigned char)buf[*len] & 0xC0) == 0x80); buf[*len] = 0; ret = 2; }
            else if (k == 2) ret = 1;
            else if (k == 3) { if (*len) { *len = 0; buf[0] = 0; ret = 2; } else A->focus = 0; }
            else if (k == 8) { *len = 0; buf[0] = 0; ret = 2; }
        }
        A->nkey = 0;
    }
    s_shadow(S, r.x, r.y, r.w, r.h, r.h / 2.0f, FS(10), 0, FS(2), with_alpha(P.shadow, (int)((P.shadow >> 24) * 0.5f)));
    s_rrect_glass(S, &bgS, r.x, r.y, r.w, r.h, r.h / 2.0f, col_mix(P.card, P.cardHi, hv * 0.6f + f * 0.6f));
    s_rrect_stroke(S, r.x, r.y, r.w, r.h, r.h / 2.0f, 1.0f + f * 1.0f, col_mix(P.line, P.accent, f));
    s_icon(S, icon, r.x + SC(20), r.y + r.h / 2.0f, FS(18), col_mix(P.text3, P.accent, f));
    { int tx = r.x + SC(38), maxw = r.w - SC(38) - SC(14); char tmp[120];
      if (*len == 0) s_text_c(S, (Rect){ tx, r.y, maxw, r.h }, ph, FS(14.5f), W_REG, P.text3, 0);
      else { int tw; s_text_fit(tmp, sizeof tmp, buf, FS(14.5f), W_MED, maxw); tw = s_text_w(tmp, FS(14.5f), W_MED); s_text_c(S, (Rect){ tx, r.y, maxw, r.h }, tmp, FS(14.5f), W_MED, P.text, 0);
             if (focused && ((A->now_ms / 520) & 1) == 0) s_fill_rect(S, tx + tw + 1, r.y + r.h / 2 - SC(9), SC(2), SC(18), P.accent); A->animating = A->animating | (focused ? 1 : 0); }
      if (*len == 0 && focused && ((A->now_ms / 520) & 1) == 0) s_fill_rect(S, tx, r.y + r.h / 2 - SC(9), SC(2), SC(18), P.accent); }
    return ret;
}

/* ---------------------------------------------------------------- names of the preference tools */
static const struct { const char *key, *title, *desc; int cat, icon; } TF[] = {
    { "screenmode", "Display modes", "Resolution, colour depth and refresh rate", 0, I_MONITOR }, { "palette", "Colours", "Screen palette and pens", 0, I_PIPETTE },
    { "font", "Fonts", "System, screen and text fonts", 0, I_TYPE },
    { "pointer", "Pointer", "Mouse cursor sets", 0, I_POINTER }, { "icontrol", "Intuition", "Menus, windows and screen behaviour", 0, I_WINDOW },
    { "appearance", "Appearance", "Look of windows and gadgets", 0, I_LAYERS }, { "theme", "Themes", "Window decoration themes", 0, I_PALETTE },
    { "backdrop", "Backdrop", "Desktop background", 0, I_IMAGE }, { "boingicon", "Icon bar", "BoingIconBar settings", 0, I_BAR },
    { "input", "Input", "Keyboard, mouse and key repeat", 1, I_KEYBOARD }, { "keyboard", "Keyboard", "Layout and key repeat", 1, I_KEYBOARD }, { "mouse", "Mouse", "Speed and buttons", 1, I_MOUSE },
    { "sound", "Sound", "Audio devices and volume", 1, I_VOLUME }, { "audio", "Audio", "Audio devices and volume", 1, I_VOLUME },
    { "trident", "Network (Trident)", "TCP/IP stack, interfaces and routes", 2, I_NET }, { "isl", "Internet (ISL)", "Internet service login", 2, I_GLOBE },
    { "network", "Network", "Connections and addresses", 2, I_NET }, { "wifi", "Wi-Fi", "Wireless networks", 2, I_NET }, { "ssl", "Security (SSL)", "Certificates and secure connections", 2, I_LAYERS },
    { "trackdisk", "Disk drives (TrackDisk)", "Floppy and removable drive options", 3, I_DISK }, { "serial", "Serial", "Serial port", 3, I_USB }, { "printer", "Printer", "Printers and output", 3, I_PRINTER },
    { "usb", "USB", "USB devices and drivers", 3, I_USB }, { "boot", "Boot", "Startup devices", 3, I_POWER }, { "disk", "Disks", "Drives and partitions", 3, I_DISK },
    { "locale", "Language & region", "Country, language and formats", 4, I_GLOBE }, { "time", "Date & time", "Clock and time zone", 4, I_CLOCK },
    { "reqtools", "Requesters (ReqTools)", "File and information requesters", 4, I_WINDOW }, { "asl", "Requesters (ASL)", "System file requesters", 4, I_WINDOW },
    { "zune", "Zune", "Look of MUI applications", 4, I_LAYERS }, { "env", "Environment", "System variables", 4, I_SLIDERS }, { "system", "System", "Core options", 4, I_GEAR },
    { NULL, NULL, NULL, 0, 0 } };
static const char *CATN[] = { "Display", "Input & Sound", "Network", "Storage & Devices", "System", "Other" };
static int ci_has(const char *hay, const char *nd)
{ size_t n = strlen(nd), h = strlen(hay), i, k; if (!n) return 1; for (i = 0; i + n <= h; i++) { for (k = 0; k < n; k++) { char a = hay[i + k], b = nd[k]; if (a >= 'A' && a <= 'Z') a += 32; if (b >= 'A' && b <= 'Z') b += 32; if (a != b) break; } if (k == n) return 1; } return 0; }
const char *tool_friendly(const char *raw, const char **desc, int *cat, int *icon)
{
    int i; for (i = 0; TF[i].key; i++) if (ci_has(raw, TF[i].key)) { if (desc) *desc = TF[i].desc; if (cat) *cat = TF[i].cat; if (icon) *icon = TF[i].icon; return TF[i].title; }
    if (desc) *desc = "Preferences"; if (cat) *cat = 5; if (icon) *icon = I_GEAR; return raw;
}

/* ---------------------------------------------------------------- building blocks for pages */
static int quick_tile(int id, int x, int y, int w, int h, int icon, int ci, const char *title, const char *state, int on)   /* on: 1 active, 0 off, -1 link */
{
    int c = click((Rect){ x, y, w, h }, id); float hv = anim(id + 500000, hovering(id) ? 1.0f : 0.0f, 16), t = anim(id + 600000, on > 0 ? 1.0f : 0.0f, 12), lift = A->active == id ? 0 : hv * FS(3);
    float yy = y - lift;
    card(x, yy, w, h, FS(20), hv);
    if (t > 0.002f)
    {   s_shadow(S, x, yy, w, h, FS(20), FS(20), 0, FS(8), with_alpha(P.accent, (int)(100 * t)));
        s_rrect(S, x, yy, w, h, FS(3), with_alpha(P.accent, (int)(255 * t))); }
    { u32 tc = col_mix(P.text, 0xFFFFFFFFu, t), sc = col_mix(P.text3, with_alpha(0xFFFFFFFFu, 210), t); float is = SC(44);
      if (t > 0.5f) { s_rrect(S, x + SC(18), yy + SC(18), is, is, is * 0.3f, with_alpha(0xFFFFFFFFu, 48)); s_icon(S, icon, x + SC(18) + is / 2, yy + SC(18) + is / 2, is * 0.54f, 0xFFFFFFFFu); }
      else icon_tile(x + SC(18) + is / 2, yy + SC(18) + is / 2, is, icon, ci);
      if (h < SC(104)) { s_text(S, x + SC(18) + (int)is + SC(14), (int)(yy + SC(36)), title, FS(15.5f), W_SEMI, tc); s_text(S, x + SC(18) + (int)is + SC(14), (int)(yy + SC(58)), state, FS(13), W_REG, sc); }
      else { s_text(S, x + SC(18), (int)(yy + h - SC(36)), title, FS(15.5f), W_SEMI, tc); s_text(S, x + SC(18), (int)(yy + h - SC(16)), state, FS(13), W_REG, sc); }
      if (on < 0 && h >= SC(104)) s_icon(S, I_CHEV_R, x + w - SC(26), yy + h / 2.0f, FS(16), P.text3); }
    return c;
}
static void section(int *y, int x, const char *t) { *y += SC(10); heading(x, *y, t); *y += SC(38); }

static void mock_window(float x, float y, float w, float h, int night, int classic)
{
    u32 body = night ? 0xFF1B2132 : 0xFFF7F9FD, bar = night ? 0xFF2A3350 : 0xFFE6EBF4, side = night ? 0xFF222A3D : 0xFFEBEFF7, ink = night ? 0xFF8B97B3 : 0xFFA3AEC4, ink2 = night ? 0xFF3B4663 : 0xFFD3D9E6;
    float rr = h * 0.075f, bh = h * 0.17f; ClipSave cs = s_clip_save(S); int k;
    s_shadow(S, x, y, w, h, rr, h * 0.16f, 0, h * 0.06f, 0x44000000);
    s_rrect(S, x, y, w, h, rr, body);
    s_clip(S, (int)x, (int)y, (int)w + 1, (int)bh); s_rrect(S, x, y, w, bh + rr * 2, rr, bar); s_clip_restore(S, cs);
    s_rrect_stroke(S, x, y, w, h, rr, 1, night ? 0x38FFFFFF : 0x26101828);
    s_rrect(S, x + w * 0.36f, y + bh * 0.5f - h * 0.012f, w * 0.28f, h * 0.024f, h * 0.012f, ink);                       /* title */
    if (!classic) { for (k = 0; k < 3; k++) { float gx = x + w - w * 0.06f - k * w * 0.06f, gy = y + bh * 0.5f; if (k == 0) { s_icon(S, I_X, gx, gy, h * 0.075f, ink); } else if (k == 1) { s_rrect_stroke(S, gx - h * 0.025f, gy - h * 0.025f, h * 0.05f, h * 0.05f, h * 0.008f, 1.4f, ink); } else s_fill_rect(S, (int)(gx - h * 0.028f), (int)gy, (int)(h * 0.056f), 1, ink); } }
    else { float g = bh * 0.56f; s_rrect(S, x + w * 0.025f, y + bh * 0.22f, g, g, g * 0.18f, ink); s_rrect_stroke(S, x + w * 0.025f + g * 0.25f, y + bh * 0.22f + g * 0.25f, g * 0.5f, g * 0.5f, 0, 1.3f, bar);
           s_rrect(S, x + w - w * 0.025f - g, y + bh * 0.22f, g, g, g * 0.18f, ink); s_rrect(S, x + w - w * 0.025f - g * 2.3f, y + bh * 0.22f, g, g, g * 0.18f, ink); }
    s_rrect(S, x + w * 0.03f, y + bh + h * 0.04f, w * 0.22f, h * 0.72f, h * 0.03f, side);
    for (k = 0; k < 3; k++) s_rrect(S, x + w * 0.30f, y + bh + h * 0.07f + k * h * 0.12f, w * (0.5f - k * 0.1f), h * 0.05f, h * 0.025f, ink2);
    s_rrect_grad(S, x + w * 0.30f, y + h - h * 0.2f, w * 0.2f, h * 0.1f, h * 0.05f, 0xFF74A9FF, 0xFF2F7BFF, 180);
}

/* ---------------------------------------------------------------- pages */
static void act(int a, int arg, const char *str) { A->act = a; A->actArg = arg; if (str) snprintf(A->actStr, sizeof A->actStr, "%s", str); else A->actStr[0] = 0; }

static u32 *wbPix; static int wbW, wbH, wbGen;
static void wall_blur(void)
{   /* a soft, blurred copy of the current wallpaper (rebuilt when the wallpaper changes) */
    if (!A->wallImg) { free(wbPix); wbPix = NULL; return; }
    if (wbPix && wbGen == A->wallGen) return;
    free(wbPix); wbW = A->wallW; wbH = A->wallH; wbPix = (u32 *)malloc((size_t)wbW * wbH * 4); wbGen = A->wallGen;
    if (wbPix) { Surf a, b; s_init(&a, A->wallImg, wbW, wbH); s_init(&b, wbPix, wbW, wbH); s_blur_into(&b, &a, 10); }
}
static int page_home(int x, int y, int w)
{
    int hh = SC(190), cols = w >= SC(860) ? 4 : 2, gap = SC(14), tw = (w - gap * (cols - 1)) / cols, th = SC(120), i; char b[160];
    float used = A->memTotMB > 0 ? 1.0f - (float)A->memFreeMB / A->memTotMB : 0, ua = anim(ID(P_HOME, 90), used, 4);
    /* the top panel: the mark, the version and the memory in use */
    wall_blur();
    if (wbPix) { s_rrect_image(S, x, y, w, hh, 0, wbPix, wbW, wbH, 255); s_rrect(S, x, y, w, hh, 0, A->night ? 0x88101014u : 0x70FFFFFFu); s_rrect_stroke(S, x, y, w, hh, 0, 1, P.line); }
    else card(x, y, w, hh, FS(3), 0);
    { float lw = SC(150), lh = lw * sanp_logo_h / sanp_logo_w; s_image(S, sanp_logo_px, sanp_logo_w, sanp_logo_h, x + SC(34), y + (hh - lh) / 2, lw, lh); }
    s_text(S, x + SC(214), y + SC(84), "SanpOS 1.1", FS(30), W_MED, P.text);
    s_text(S, x + SC(214), y + SC(114), "Based on AROS by Nazmerts", FS(14.5f), W_REG, P.text2);
    { snprintf(b, sizeof b, "%s mode  \xC2\xB7  %d \xC3\x97 %d", A->night ? "Night" : "Light", A->scrW, A->scrH); s_text(S, x + SC(214), y + SC(142), b, FS(14), W_REG, P.text3); }
    { int bx = x + w - SC(260), by = y + SC(96); snprintf(b, sizeof b, "Memory in use  %d%%", (int)(used * 100 + 0.5f)); s_text(S, bx, by - SC(10), b, FS(13.5f), W_MED, P.text2);
      s_rrect(S, bx, by, SC(220), SC(10), SC(3), P.line); if (ua > 0.004f) s_rrect(S, bx, by, SC(220) * ua, SC(10), SC(3), P.accent); }
    y += hh;
    section(&y, x, "Quick settings");
    if (quick_tile(ID(P_HOME, 1), x, y, tw, th, A->selNight ? I_MOON : I_SUN, 1, "Night mode", A->selNight ? "On" : "Off", A->selNight)) act(A_THEME, !A->selNight, NULL);
    if (quick_tile(ID(P_HOME, 2), x + (tw + gap), y, tw, th, I_WINDOW, 0, "Classic buttons", A->classic ? "AROS style" : "Modern", A->classic)) act(A_CLASSIC, !A->classic, NULL);
    if (cols == 4)
    {   if (quick_tile(ID(P_HOME, 3), x + (tw + gap) * 2, y, tw, th, I_MENU, 2, "Sticky menus", A->sticky ? "On" : "Off", A->sticky)) { A->sticky = !A->sticky; act(A_MENUS, 0, NULL); }
        if (quick_tile(ID(P_HOME, 4), x + (tw + gap) * 3, y, tw, th, I_POINTER, 3, "Menus at pointer", A->popup ? "On" : "Off", A->popup)) { A->popup = !A->popup; act(A_MENUS, 0, NULL); }
        y += th + gap;
    }
    else { y += th + gap; if (quick_tile(ID(P_HOME, 3), x, y, tw, th, I_MENU, 2, "Sticky menus", A->sticky ? "On" : "Off", A->sticky)) { A->sticky = !A->sticky; act(A_MENUS, 0, NULL); }
           if (quick_tile(ID(P_HOME, 4), x + (tw + gap), y, tw, th, I_POINTER, 3, "Menus at pointer", A->popup ? "On" : "Off", A->popup)) { A->popup = !A->popup; act(A_MENUS, 0, NULL); } y += th + gap; }
    section(&y, x, "Jump to");
    { int k; static const struct { int page, icon, ci; const char *t, *d; } J[4] = { { P_WALL, I_IMAGE, 4, "Wallpapers", "Pictures and colours" }, { P_PTR, I_POINTER, 0, "Pointers", "Mouse cursor sets" }, { P_SYSTEM, I_GEAR, 7, "System", "All preference tools" }, { P_DISPLAY, I_MONITOR, 3, "Display", "Screen size and fonts" } };
      for (k = 0; k < 4; k++)
      {   int cx = x + (k % cols) * (tw + gap), cy = y + (k / cols) * (th - SC(24) + gap);
          if (quick_tile(ID(P_HOME, 10 + k), cx, cy, tw, th - SC(24), J[k].icon, J[k].ci, J[k].t, J[k].d, -1)) app_goto(A, J[k].page); }
      y += ((4 + cols - 1) / cols) * (th - SC(24) + gap); }
    return y + SC(10);
}

static int theme_card(int id, int x, int y, int w, int h, const char *title, const char *sub, int night, int classic, int sel)
{
    int c = click((Rect){ x, y, w, h }, id); float hv = anim(id + 500000, hovering(id) ? 1.0f : 0.0f, 16), t = anim(id + 600000, sel ? 1.0f : 0.0f, 14), yy = y - hv * FS(3);
    card(x, yy, w, h, FS(16), hv);
    if (t > 0.01f) s_rrect_stroke(S, x, yy, w, h, FS(16), SC(3), with_alpha(P.accent, (int)(255 * t)));
    { float mw = w - SC(44), mh = (h - SC(88)); mock_window(x + SC(22), yy + SC(22), mw, mh, night, classic); }
    s_text(S, x + SC(24), (int)yy + h - SC(36), title, FS(16), W_SEMI, P.text); s_text(S, x + SC(24), (int)yy + h - SC(15), sub, FS(13), W_REG, P.text3);
    if (t > 0.01f) { float bx = x + w - SC(34), by = yy + h - SC(32); s_circle(S, bx, by, SC(13) * t, P.accent); s_icon(S, I_CHECK, bx, by, SC(15) * t, 0xFFFFFFFFu); }
    return c;
}
static int row_toggle(int id, int x, int *y, int w, int icon, int ci, const char *t, const char *d, int on, int last)
{
    int rh = SC(74), c = click((Rect){ x, *y, w, rh }, id); float hv = anim(id + 500000, hovering(id) ? 1.0f : 0.0f, 16);
    if (hv > 0.01f) s_rrect(S, x + SC(6), *y + SC(4), w - SC(12), rh - SC(8), SC(14), with_alpha(P.text, (int)(hv * 14)));
    icon_tile(x + SC(44), *y + rh / 2.0f, SC(40), icon, ci);
    s_text(S, x + SC(80), *y + SC(31), t, FS(15.5f), W_SEMI, P.text); s_text(S, x + SC(80), *y + SC(53), d, FS(13), W_REG, P.text3);
    if (toggle(id + 300000, (float)(x + w - SC(52) - SC(26)), *y + rh / 2.0f - SC(15), on)) c = 1;
    if (!last) s_fill_rect(S, x + SC(80), *y + rh - 1, w - SC(104), 1, P.line);
    *y += rh; return c;
}
static int row_link(int id, int x, int *y, int w, int icon, int ci, const char *t, const char *d, int last)
{
    int rh = SC(74), c = click((Rect){ x, *y, w, rh }, id); float hv = anim(id + 500000, hovering(id) ? 1.0f : 0.0f, 16);
    if (hv > 0.01f) s_rrect(S, x + SC(6), *y + SC(4), w - SC(12), rh - SC(8), SC(14), with_alpha(P.text, (int)(hv * 14)));
    icon_tile(x + SC(44), *y + rh / 2.0f, SC(40), icon, ci);
    s_text(S, x + SC(80), *y + SC(31), t, FS(15.5f), W_SEMI, P.text); s_text(S, x + SC(80), *y + SC(53), d, FS(13), W_REG, P.text3);
    s_icon(S, I_CHEV_R, x + w - SC(34), *y + rh / 2.0f, FS(17), col_mix(P.text3, P.text, hv));
    if (!last) s_fill_rect(S, x + SC(80), *y + rh - 1, w - SC(104), 1, P.line);
    *y += rh; return c;
}

static int page_effects(int x, int y, int w);
static int page_wanderer(int x, int y, int w);
static int page_personal(int x, int y, int w)
{
    int gap = SC(16), cw2 = (w - gap) / 2, ch = SC(250), yy;
    section(&y, x, "Theme");
    if (theme_card(ID(P_PERSONAL, 1), x, y, cw2, ch, "Light", "Bright and clean", 0, A->classic, !A->selNight)) act(A_THEME, 0, NULL);
    if (theme_card(ID(P_PERSONAL, 2), x + cw2 + gap, y, cw2, ch, "Night", "Easy on the eyes, comfortable in the dark", 1, A->classic, A->selNight)) act(A_THEME, 1, NULL);
    y += ch + SC(6);
    section(&y, x, "Window buttons");
    ch = SC(200);
    if (theme_card(ID(P_PERSONAL, 3), x, y, cw2, ch, "Modern", "Minimise, maximise and close icons", A->selNight, 0, !A->classic)) act(A_CLASSIC, 0, NULL);
    if (theme_card(ID(P_PERSONAL, 4), x + cw2 + gap, y, cw2, ch, "Classic (AROS style)", "Square close, zoom and depth gadgets", A->selNight, 1, A->classic)) act(A_CLASSIC, 1, NULL);
    y += ch + SC(6);
    section(&y, x, "Menus");
    yy = y; card(x, yy, w, SC(74) * 2, FS(16), 0);
    if (row_toggle(ID(P_PERSONAL, 10), x, &y, w, I_MENU, 2, "Sticky menus", "Tap the right mouse button once, then choose an entry", A->sticky, 0)) { A->sticky = !A->sticky; act(A_MENUS, 0, NULL); }
    if (row_toggle(ID(P_PERSONAL, 11), x, &y, w, I_POINTER, 3, "Menus open under the pointer", "The menu appears where the pointer is, not at the top", A->popup, 0)) { A->popup = !A->popup; act(A_MENUS, 0, NULL); }
    if (row_toggle(ID(P_PERSONAL, 12), x, &y, w, I_MENU, 2, "Menu titles pull down", "With pop-up menus, the menu names slide down from the top", (A->ictl >> 17) & 1, 0)) act(A_ICTL, 17, NULL);
    if (row_toggle(ID(P_PERSONAL, 13), x, &y, w, I_MENU, 2, "3D menus", "Menus drawn with a raised look", (A->ictl >> 15) & 1, 0)) act(A_ICTL, 15, NULL);
    if (row_toggle(ID(P_PERSONAL, 14), x, &y, w, I_WINDOW, 0, "Windows may leave the screen", "Let windows be dragged partly past the screen edge", (A->ictl >> 28) & 1, 1)) act(A_ICTL, 28, NULL);
    y += SC(30); y = page_effects(x, y, w); y = page_wanderer(x, y, w);
    section(&y, x, "Customise");
    yy = y; card(x, yy, w, SC(74) * 2, FS(16), 0);
    if (row_link(ID(P_PERSONAL, 20), x, &y, w, I_BAR, 0, "Top bar", "Glass, clock, Programs button and login animation", 0)) act(A_BARCFG, 0, NULL);
    if (row_link(ID(P_PERSONAL, 21), x, &y, w, I_ROCKET, 1, "Launcher", "The bottom bar and its icons", 1)) act(A_LAUNCHCFG, 0, NULL);
    return y + SC(10);
}

static const unsigned char SWC[NSW][3] = { {0,0,0}, {30,30,34}, {90,92,98}, {190,192,198}, {245,245,248}, {14,22,52}, {30,90,220}, {56,140,255}, {0,128,128}, {40,150,90}, {235,130,40}, {205,50,60}, {120,70,190}, {225,100,160} };
static int first_src(int kind) { int i; for (i = 0; i < A->nsrc; i++) if (A->src[i].kind == kind) return i; return -1; }
static int seg_control(int id, int x, int y, int w, int h, const char **labels, int n, int sel)   /* returns the clicked segment or -1 */
{
    int i, res = -1, sw = (w - SC(8)) / n; float t = anim(id + 600000, (float)sel, 14);
    s_rrect_glass(S, &bgS, x, y, w, h, h / 2.0f, P.card); s_rrect_stroke(S, x, y, w, h, h / 2.0f, 1, P.line);
    s_shadow(S, x + SC(4) + t * sw, y + SC(4), sw, h - SC(8), (h - SC(8)) / 2.0f, FS(10), 0, FS(3), with_alpha(P.accent, 70));
    s_rrect_grad(S, x + SC(4) + t * sw, y + SC(4), sw, h - SC(8), (h - SC(8)) / 2.0f, P.accent2, P.accent, 180);
    for (i = 0; i < n; i++) { Rect r = { x + SC(4) + i * sw, y + SC(4), sw, h - SC(8) }; float on = 1.0f - fminf(1.0f, fabsf(t - i)); if (click(r, id + 10 + i)) res = i; s_text_c(S, r, labels[i], FS(14.5f), W_SEMI, col_mix(P.text2, P.onAccent, on), 1); }
    return res;
}
static int page_wall(int x, int y, int w)
{
    int kind = A->curkind < 0 ? 0 : A->curkind, i, cols = w >= SC(640) ? 3 : 2, gap = SC(14), cw = (w - gap * (cols - 1)) / cols, chh = (int)(cw * 0.60f);
    static const char *SEGS[3] = { "My drawers", "Online", "Solid colour" }; int sg;
    y += SC(4);
    sg = seg_control(ID(P_WALL, 1), x, y, SC(420) < w ? SC(420) : w, SC(46), SEGS, 3, kind);
    if (sg >= 0 && sg != kind) { int f = first_src(sg); if (f >= 0) act(A_SRC, f, NULL); }
    y += SC(46) + SC(16);
    if (kind != 2)
    {   int cx = x, cy = y;
        for (i = 0; i < A->nsrc; i++)
        {   int cwd, sel; if (A->src[i].kind != kind) continue; cwd = chip_w(A->src[i].label); if (cx + cwd > x + w && cx > x) { cx = x; cy += SC(40); }
            sel = A->cursrc == i; if (chip(ID(P_WALL, 200 + i), (Rect){ cx, cy, cwd, SC(32) }, A->src[i].label, sel)) act(A_SRC, i, NULL); cx += cwd + SC(8); }
        y = cy + SC(32) + SC(14);
        if (kind == 1)
        {   int r = input(ID(P_WALL, 2), (Rect){ x, y, w, SC(44) }, A->wpq, &A->wpqlen, 90, "Search free pictures on Wikimedia Commons", I_SEARCH);
            if (r == 1 && A->wpqlen) act(A_SEARCHWP, 0, A->wpq);
            y += SC(44) + SC(12); }
        s_text(S, x + SC(4), y + SC(14), A->wpStatus, FS(13.5f), W_MED, P.text2); y += SC(26);
        for (i = 0; i < A->nwp; i++)
        {
            int cx = x + (i % cols) * (cw + gap), cy = y + (i / cols) * (chh + gap), id = ID(P_WALL, 100 + i), sel = A->wpSel == i; float hv, t, yy;
            if (click((Rect){ cx, cy, cw, chh }, id)) { A->wpSel = i; act(A_CELL, i, NULL); }
            hv = anim(id + 500000, hovering(id) ? 1.0f : 0.0f, 16); t = anim(id + 600000, sel ? 1.0f : 0.0f, 16); yy = cy - hv * FS(3);
            s_shadow(S, cx, yy, cw, chh, FS(18), FS(16) + hv * 8, 0, FS(8), P.shadow);
            if (A->wpPix[i]) s_rrect_image(S, cx, yy, cw, chh, FS(18), A->wpPix[i], A->wpW[i], A->wpH[i], 255);
            else { float sh = fmodf((float)(A->now_ms % 1400) / 1400.0f, 1.0f); A->animating = 1; s_rrect(S, cx, yy, cw, chh, FS(18), with_alpha(P.text3, 50)); s_rrect_grad(S, cx, yy, cw, chh, FS(18), with_alpha(P.text, 0), with_alpha(P.text, 26), 90 + sh * 0); s_icon(S, I_IMAGE, cx + cw / 2.0f, yy + chh / 2.0f, FS(30), with_alpha(P.text3, 140)); }
            if (hv > 0.01f || sel) { ClipSave cs = s_clip_save(S); s_clip(S, cx, (int)yy + chh - SC(44), cw, SC(44)); s_rrect_grad(S, cx, yy, cw, chh, FS(18), 0x00000000, with_alpha(0xFF000000u, 190), 180); s_clip_restore(S, cs);
                { char tt[120]; s_text_fit(tt, sizeof tt, A->wpTitle[i], FS(13.5f), W_SEMI, cw - SC(28)); s_text(S, cx + SC(14), (int)yy + chh - SC(14), tt, FS(13.5f), W_SEMI, with_alpha(0xFFFFFFFFu, (int)(255 * (sel ? 1.0f : hv)))); } }
            if (t > 0.01f) { s_rrect_stroke(S, cx - SC(1), yy - SC(1), cw + SC(2), chh + SC(2), FS(19), SC(3), with_alpha(P.accent, (int)(255 * t))); s_circle(S, cx + cw - SC(22), yy + SC(22), SC(13) * t, P.accent); s_icon(S, I_CHECK, cx + cw - SC(22), yy + SC(22), SC(15) * t, 0xFFFFFFFFu); }
        }
        y += ((A->nwp + cols - 1) / cols) * (chh + gap) + SC(4);
        if (A->nwp == 0) { card(x, y, w, SC(120), FS(16), 0); s_icon(S, I_IMAGE, x + w / 2.0f, y + SC(44), FS(30), P.text3); s_text_c(S, (Rect){ x, y + SC(68), w, SC(30) }, kind == 0 ? "No pictures in this drawer yet" : "Pick a category or search above", FS(14.5f), W_MED, P.text3, 1); y += SC(130); }
        s_text(S, x + SC(4), y + SC(14), A->wpInfo, FS(13), W_REG, P.text3); y += SC(30);
        if (btn(ID(P_WALL, 3), (Rect){ x, y, SC(52), SC(44) }, "", I_CHEV_L, 0)) act(A_PREV, 0, NULL);
        if (btn(ID(P_WALL, 4), (Rect){ x + SC(60), y, SC(52), SC(44) }, "", I_CHEV_R, 0)) act(A_NEXT, 0, NULL);
        { int bw2 = SC(190); if (btn(ID(P_WALL, 6), (Rect){ x + w - bw2, y, bw2, SC(44) }, "Set as wallpaper", I_CHECK, 1)) act(A_SETWALL, A->wpSel, NULL);
          if (btn(ID(P_WALL, 5), (Rect){ x + w - bw2 - SC(12) - SC(130), y, SC(130), SC(44) }, "Browse\xE2\x80\xA6", I_FOLDER, 0)) act(A_BROWSE, 0, NULL); }
        y += SC(44) + SC(10);
    }
    else
    {
        int sw = SC(64), per = (w - SC(300)) > 0 ? 7 : 7, k; card(x, y, w, SC(330), FS(16), 0);
        (void)per;
        for (k = 0; k < NSW; k++) { int cx = x + SC(24) + (k % 7) * (sw + SC(12)), cy = y + SC(24) + (k / 7) * (SC(56) + SC(12)), id = ID(P_WALL, 300 + k); float hv;
            if (click((Rect){ cx, cy, sw, SC(56) }, id)) { A->solid[0] = SWC[k][0]; A->solid[1] = SWC[k][1]; A->solid[2] = SWC[k][2]; }
            hv = anim(id + 500000, hovering(id) ? 1.0f : 0.0f, 16); s_shadow(S, cx, cy, sw, SC(56), SC(14), FS(12), 0, FS(4), 0x30000000);
            s_rrect(S, cx, cy - hv * 2, sw, SC(56), SC(14), ARGB(255, SWC[k][0], SWC[k][1], SWC[k][2])); s_rrect_stroke(S, cx, cy - hv * 2, sw, SC(56), SC(14), 1, 0x30808080); }
        { int sx = x + SC(24), sy = y + SC(24) + SC(56) * 2 + SC(40), sl_w = w - SC(48) - SC(260); const char *nm[3] = { "Red", "Green", "Blue" }; static const u32 cc[3] = { 0xFFE5484D, 0xFF30A46C, 0xFF3E63DD };
          for (k = 0; k < 3; k++) { float v = slider(ID(P_WALL, 310 + k), (Rect){ sx + SC(70), sy + k * SC(44), sl_w, SC(26) }, A->solid[k] / 255.0f); char vb[8]; A->solid[k] = (int)(v * 255 + 0.5f);
              s_text_c(S, (Rect){ sx, sy + k * SC(44), SC(66), SC(26) }, nm[k], FS(14), W_MED, P.text2, 0); snprintf(vb, sizeof vb, "%d", A->solid[k]); s_text_c(S, (Rect){ sx + SC(70) + sl_w + SC(8), sy + k * SC(44), SC(50), SC(26) }, vb, FS(14), W_MED, P.text, 2); (void)cc; }
          s_shadow(S, x + w - SC(210), y + SC(190), SC(180), SC(104), SC(18), FS(16), 0, FS(5), 0x30000000);
          s_rrect(S, x + w - SC(210), y + SC(190), SC(180), SC(104), SC(18), ARGB(255, A->solid[0], A->solid[1], A->solid[2])); s_rrect_stroke(S, x + w - SC(210), y + SC(190), SC(180), SC(104), SC(18), 1, 0x30808080); }
        y += SC(330) + SC(16);
        if (btn(ID(P_WALL, 7), (Rect){ x + w - SC(210), y, SC(210), SC(44) }, "Use this colour", I_CHECK, 1)) act(A_SOLID, 0, NULL);
        y += SC(54);
    }
    return y;
}

static int list_row(int id, int x, int y, int w, int h, const char *t, int sel, int icon)
{
    int c = click((Rect){ x, y, w, h }, id); float hv = anim(id + 500000, hovering(id) ? 1.0f : 0.0f, 16), s = anim(id + 600000, sel ? 1.0f : 0.0f, 14); char tt[120];
    if (s > 0.01f) s_rrect(S, x + SC(6), y + SC(3), w - SC(12), h - SC(6), SC(12), with_alpha(P.accent, (int)(46 * s)));
    else if (hv > 0.01f) s_rrect(S, x + SC(6), y + SC(3), w - SC(12), h - SC(6), SC(12), with_alpha(P.text, (int)(14 * hv)));
    if (sel) s_rrect(S, x + SC(6), y + h / 2.0f - SC(11), SC(4), SC(22), SC(2), P.accent);
    s_icon(S, icon, x + SC(34), y + h / 2.0f, FS(19), sel ? P.accent : P.text3);
    s_text_fit(tt, sizeof tt, t, FS(15), sel ? W_SEMI : W_MED, w - SC(76)); s_text_c(S, (Rect){ x + SC(58), y, w - SC(66), h }, tt, FS(15), sel ? W_SEMI : W_MED, P.text, 0);
    return c;
}
static int pick_row(int id, int x, int y, int w, const char *txt);
static int page_ptr(int x, int y, int w)
{
    static const char *TT[2] = { "Normal pointer", "Busy pointer" }; int k, i;
    for (k = 0; k < 2; k++)
    {
        int cx = x, cy, pw = SC(176), ph = SC(176); ClipSave cs; int rx = x, ry; char nm[NLEN];
        heading(x, y, TT[k]); subtitle(x, y, k == 0 ? "The arrow you point and click with" : "Shown while the computer is busy"); y += SC(62);
        if (A->nptr2[k] <= 0) { card(x, y, w, SC(70), FS(16), 0); s_text_c(S, (Rect){ x, y, w, SC(70) }, "No pictures found in Images:Pointers", FS(14.5f), W_MED, P.text3, 1); y += SC(90); continue; }
        cy = y;
        for (i = 0; i < A->nptr2[k]; i++)
        {   const char *e = A->ptrL[k][i], *sl = strchr(e, '/'); size_t ln; char lb[NLEN];
            snprintf(lb, sizeof lb, "%s", e);
            if (sl && (!strncmp(e, "Normal/", 7) || !strncmp(e, "Busy/", 5))) snprintf(lb, sizeof lb, "%s", sl + 1);
            ln = strlen(lb); if (ln > 4 && !strcasecmp(lb + ln - 4, ".png")) lb[ln - 4] = 0;
            { int cwd = chip_w(lb); if (cx + cwd > x + w && cx > x) { cx = x; cy += SC(40); }
              if (chip(ID(P_PTR, 100 + k * 100 + i), (Rect){ cx, cy, cwd, SC(32) }, lb, A->ptrSel2[k] == i)) act(A_PTRPICK, k * 1000 + i, NULL);
              cx += cwd + SC(8); }
        }
        y = cy + SC(32) + SC(16);
        card(rx, y, pw, ph, FS(16), 0); cs = s_clip_save(S); s_clip(S, rx + SC(8), y + SC(8), pw - SC(16), ph - SC(16));
        { int a2, b2; for (a2 = 0; a2 < ph / SC(16) + 1; a2++) for (b2 = 0; b2 < pw / SC(16) + 1; b2++) if (((a2 + b2) & 1) == 0) s_fill_rect(S, rx + b2 * SC(16), y + a2 * SC(16), SC(16), SC(16), with_alpha(P.text, 12)); }
        if (A->ptrPix2[k] && A->ptrW2[k] > 0)
        {   int zoom = (int)fmaxf(1.0f, floorf(fminf((pw - SC(24)) / (float)A->ptrW2[k], (ph - SC(24)) / (float)A->ptrH2[k]))); float ix = rx + (pw - A->ptrW2[k] * zoom) / 2.0f, iy = y + (ph - A->ptrH2[k] * zoom) / 2.0f;
            s_rrect_image(S, ix, iy, (float)(A->ptrW2[k] * zoom), (float)(A->ptrH2[k] * zoom), 0, A->ptrPix2[k], A->ptrW2[k], A->ptrH2[k], 255);
            s_circle(S, ix + A->ptrHx[k] * zoom, iy + A->ptrHy[k] * zoom, SC(5), with_alpha(0xFFE5484Du, 230)); s_circle(S, ix + A->ptrHx[k] * zoom, iy + A->ptrHy[k] * zoom, SC(2), 0xFFFFFFFFu); }
        else s_text_c(S, (Rect){ rx, y, pw, ph }, "Pick a picture", FS(13.5f), W_MED, P.text3, 1);
        s_clip_restore(S, cs);
        ry = y + SC(10); rx = x + pw + SC(24);
        s_text(S, rx, ry + SC(14), "Hotspot: the point of the picture that clicks. The red dot shows it.", FS(13), W_REG, P.text3); ry += SC(40);
        { int d; char vb[24]; int ww = SC(300) < w - pw - SC(40) ? SC(300) : w - pw - SC(40);
          s_text_c(S, (Rect){ rx, ry, SC(70), SC(36) }, "Across", FS(14.5f), W_MED, P.text2, 0); snprintf(vb, sizeof vb, "%d", A->ptrHx[k]);
          d = pick_row(ID(P_PTR, 50 + k * 4), rx + SC(80), ry, ww - SC(80), vb); if (d) { A->ptrHx[k] += d; if (A->ptrHx[k] < 0) A->ptrHx[k] = 0; if (A->ptrHx[k] > 255) A->ptrHx[k] = 255; }
          ry += SC(46);
          s_text_c(S, (Rect){ rx, ry, SC(70), SC(36) }, "Down", FS(14.5f), W_MED, P.text2, 0); snprintf(vb, sizeof vb, "%d", A->ptrHy[k]);
          d = pick_row(ID(P_PTR, 52 + k * 4), rx + SC(80), ry, ww - SC(80), vb); if (d) { A->ptrHy[k] += d; if (A->ptrHy[k] < 0) A->ptrHy[k] = 0; if (A->ptrHy[k] > 255) A->ptrHy[k] = 255; } }
        (void)nm;
        y += ph + SC(26);
    }
    if (btn(ID(P_PTR, 1), (Rect){ x, y, SC(250), SC(44) }, "Save the pointers", I_CHECK, 1)) act(A_PTRSAVE, 0, NULL);
    return y + SC(44) + SC(26);
}

/* Preference tools whose controls are built into these pages: they get no shortcut row */
static int tool_embedded(const char *raw)
{
    static const char *const EMB[] = { "screenmode", "palette", "font", "pointer", "icontrol", "appearance", "boingicon", "input", "trackdisk", "serial", "printer", "boot", "locale", "time", "reqtools", "asl", "network", "ahi", "wanderer", "openurl", "editor", NULL };
    int i; for (i = 0; EMB[i]; i++) if (ci_has(raw, EMB[i])) return 1;
    return 0;
}
static int tools_rest(int catf)   /* how many tool shortcuts remain for a category (-1 = any) */
{
    int i, n = 0; for (i = 0; i < A->ntools; i++) { int cat; if (tool_embedded(A->tools[i])) continue; tool_friendly(A->tools[i], NULL, &cat, NULL); if (catf < 0 || cat == catf) n++; }
    return n;
}
static int page_tools(int pg, int x, int y, int w, int catf, const char *info)
{
    static const int CCI[6] = { 0, 2, 5, 3, 4, 7 }; int rh = SC(62), i, n = 0, cx = x, cy = y;
    if (catf < 0)
    {   for (i = 0; i < 7; i++)
        {   const char *lb = i == 0 ? "All" : CATN[i - 1]; int cwd = chip_w(lb);
            if (cx + cwd > x + w && cx > x) { cx = x; cy += SC(40); }
            if (chip(ID(pg, 1 + i), (Rect){ cx, cy, cwd, SC(32) }, lb, A->toolCat == i)) A->toolCat = i; cx += cwd + SC(8); }
        y = cy + SC(32) + SC(14); }
    else if (info && info[0]) { s_text(S, x + SC(4), y + SC(14), info, FS(13.5f), W_REG, P.text3); y += SC(34); }
    for (i = 0; i < A->ntools; i++)
    {
        int cat, icon; const char *desc, *nm = tool_friendly(A->tools[i], &desc, &cat, &icon); int id = ID(pg, 100 + i), ty; float hv; char tt[100], dd[120];
        if (tool_embedded(A->tools[i])) continue;
        if (catf >= 0 ? cat != catf : (A->toolCat && cat != A->toolCat - 1)) continue;
        ty = y + n * rh; n++;
        if (click((Rect){ x, ty, w, rh }, id)) act(A_TOOL, i, NULL);
        hv = anim(id + 500000, hovering(id) ? 1.0f : 0.0f, 16);
        if (hv > 0.01f) s_rrect(S, x, ty + SC(3), w, rh - SC(6), SC(12), with_alpha(P.text, (int)(12 * hv)));
        icon_tile(x + SC(30), ty + rh / 2.0f, SC(34), icon, CCI[cat]);
        s_text_fit(tt, sizeof tt, nm, FS(15), W_SEMI, w - SC(120)); s_text(S, x + SC(64), ty + rh / 2 - SC(2), tt, FS(15), W_SEMI, P.text);
        s_text_fit(dd, sizeof dd, desc, FS(12.5f), W_REG, w - SC(120)); s_text(S, x + SC(64), ty + rh / 2 + SC(18), dd, FS(12.5f), W_REG, P.text3);
        s_icon(S, I_CHEV_R, x + w - SC(20), ty + rh / 2.0f, FS(14), with_alpha(P.text3, (int)(110 + 145 * hv)));
        s_fill_rect(S, x + SC(64), ty + rh - 1, w - SC(64), 1, P.line);
    }
    if (n == 0) { s_text_c(S, (Rect){ x, y, w, SC(80) }, "No preference tools of this kind are installed", FS(14.5f), W_MED, P.text3, 1); y += SC(80); }
    else y += n * rh;
    s_text(S, x + SC(4), y + SC(18), "These open in their own window", FS(12.5f), W_REG, P.text3);
    return y + SC(44);
}
static void warn_card(int x, int y, int w, const char *t1, const char *t2)   /* a calm notice before important settings */
{
    int h = SC(84); u32 amber = 0xFFE0A030u;
    card(x, y, w, h, FS(16), 0);
    s_rrect(S, x, y + SC(14), SC(4), h - SC(28), SC(2), amber);
    icon_tile(x + SC(42), y + h / 2.0f, SC(38), I_INFO, 7);
    s_text(S, x + SC(74), y + SC(34), t1, FS(14.5f), W_SEMI, P.text);
    s_text(S, x + SC(74), y + SC(58), t2, FS(13), W_REG, P.text3);
}
static int page_colours(int x, int y, int w)
{
    static const char *CN[8] = { "Grey", "Black", "White", "Blue", "Red", "Green", "Deep blue", "Orange" }; int i, cx, ch, k;
    heading(x, y, "Colours"); subtitle(x, y, "The system colours that the screen is drawn with"); y += SC(62);
    warn_card(x, y, w, "You are changing important system colours", "To bring the usual look back, switch the theme between Light and Night, or press Reset below."); y += SC(84) + SC(16);
    ch = SC(24) + SC(46) + SC(18) + 3 * SC(44) + SC(70);
    card(x, y, w, ch, FS(18), 0);
    cx = x + SC(24);
    for (i = 0; i < 8; i++)
    {   Rect r = { cx, y + SC(24), SC(46), SC(46) }; int id = ID(P_DISPLAY, 300 + i);
        if (click(r, id)) A->palSel = i;
        s_shadow(S, r.x, r.y, r.w, r.h, SC(12), FS(8), 0, FS(3), 0x30000000);
        s_rrect(S, r.x, r.y, r.w, r.h, SC(12), ARGB(255, A->palRGB[i][0], A->palRGB[i][1], A->palRGB[i][2]));
        s_rrect_stroke(S, r.x - (A->palSel == i ? SC(3) : 0), r.y - (A->palSel == i ? SC(3) : 0), r.w + (A->palSel == i ? SC(6) : 0), r.h + (A->palSel == i ? SC(6) : 0), SC(14), A->palSel == i ? 2.0f : 1.0f, A->palSel == i ? P.accent : 0x30808080);
        cx += SC(46) + SC(14); }
    s_text(S, x + SC(24), y + SC(24) + SC(46) + SC(34), CN[A->palSel & 7], FS(14.5f), W_SEMI, P.text);
    k = y + SC(24) + SC(46) + SC(18) + SC(14);
    { static const char *RN[3] = { "Red", "Green", "Blue" }; int c3;
      for (c3 = 0; c3 < 3; c3++)
      {   int lw = SC(120), sl_w = w - SC(48) - lw - SC(80); float v; char vb[8];
          s_text_c(S, (Rect){ x + SC(24), k + c3 * SC(44), lw, SC(26) }, RN[c3], FS(14.5f), W_MED, P.text2, 0);
          v = slider(ID(P_DISPLAY, 320 + c3), (Rect){ x + SC(24) + lw, k + c3 * SC(44), sl_w, SC(26) }, A->palRGB[A->palSel & 7][c3] / 255.0f); A->palRGB[A->palSel & 7][c3] = (int)(v * 255 + 0.5f);
          snprintf(vb, sizeof vb, "%d", A->palRGB[A->palSel & 7][c3]); s_text_c(S, (Rect){ x + SC(24) + lw + sl_w + SC(10), k + c3 * SC(44), SC(60), SC(26) }, vb, FS(14), W_MED, P.text, 2); } }
    { int by = y + ch - SC(12) - SC(40);
      if (btn(ID(P_DISPLAY, 330), (Rect){ x + w - SC(24) - SC(130), by, SC(130), SC(40) }, "Apply", I_CHECK, 1)) act(A_PALSAVE, 0, NULL);
      if (btn(ID(P_DISPLAY, 331), (Rect){ x + w - SC(24) - SC(130) - SC(12) - SC(130), by, SC(130), SC(40) }, "Reset", I_REFRESH, 0)) act(A_PALRESET, 0, NULL); }
    return y + ch + SC(30);
}
static void slider_n(int id, int x, int y, int w, const char *lbl, int *val, int lo, int hi);
static void zn_cycle(int id, int x, int y, int w, const char *lbl, int *v, const char *const *opts, int n)
{
    int i, cx; s_text_c(S, (Rect){ x, y, SC(210), SC(34) }, lbl, FS(14.5f), W_MED, P.text2, 0); cx = x + SC(220);
    for (i = 0; i < n; i++) { int cw = chip_w(opts[i]); if (cx + cw > x + w) break; if (chip(id + i, (Rect){ cx, y, cw, SC(34) }, opts[i], *v == i)) *v = i; cx += cw + SC(8); }
}
static int page_zune_opts(int x, int y, int w)
{
    static const char *const SB[] = { "Standard", "New look", "Custom" }, *const AR[] = { "Top", "Middle", "Bottom" }, *const MU[] = { "Hold shift", "Always" }, *const WP[] = { "Forget", "Remember", "Save" };
    static const char *const SL[8] = { "Window left", "Window right", "Window top", "Window bottom", "Between groups across", "Between groups down", "Radio buttons across", "Radio buttons down" };
    int i, ch = SC(20) + 8 * SC(46) + SC(14) + 4 * SC(46) + 3 * SC(46) + SC(20) + SC(46) + SC(64), ry, lx = x + SC(24);
    card(x, y, w, ch, FS(18), 0); ry = y + SC(20);
    for (i = 0; i < 8; i++) { slider_n(ID(P_SYSTEM, 100 + i), lx, ry, w - SC(48), SL[i], &A->znVal[i], 0, 16); ry += SC(46); }
    ry += SC(14);
    zn_cycle(ID(P_SYSTEM, 120), lx, ry, w - SC(48), "Scrollbars", &A->znVal[8], SB, 3); ry += SC(46);
    zn_cycle(ID(P_SYSTEM, 125), lx, ry, w - SC(48), "Scrollbar arrows", &A->znVal[9], AR, 3); ry += SC(46);
    zn_cycle(ID(P_SYSTEM, 130), lx, ry, w - SC(48), "Pick several in lists", &A->znVal[10], MU, 2); ry += SC(46);
    zn_cycle(ID(P_SYSTEM, 135), lx, ry, w - SC(48), "Window position", &A->znVal[15], WP, 3); ry += SC(46);
    { static const char *const TG[5] = { "Smooth scrolling in lists", "Cycle menu looks pressed in", "Start dragging when you move the mouse", "", "Clear the window before drawing it again" }; static const int IX[5] = { 11, 12, 13, -1, 16 };
      for (i = 0; i < 5; i++) { if (IX[i] < 0) continue; s_text_c(S, (Rect){ lx, ry, w - SC(140), SC(36) }, TG[i], FS(14.5f), W_MED, P.text2, 0);
        if (toggle(ID(P_SYSTEM, 140 + i), (float)(x + w - SC(24) - SC(52)), (float)(ry + SC(3)), A->znVal[IX[i]] != 0)) A->znVal[IX[i]] = !A->znVal[IX[i]]; ry += SC(46); } }
    slider_n(ID(P_SYSTEM, 150), lx, ry, w - SC(48), "Distance before dragging starts", &A->znVal[14], 1, 20);
    if (btn(ID(P_SYSTEM, 151), (Rect){ x + w - SC(24) - SC(130), y + ch - SC(12) - SC(40), SC(130), SC(40) }, "Apply", I_CHECK, 1)) act(A_ZUNEOPT, 0, NULL);
    return y + ch + SC(20);
}
static int page_editor(int x, int y, int w)
{
    static const char *const TG[4] = { "Indent a new line like the one above", "Leave a margin for picking lines", "Number keys work like a PC keypad", "Search only finds whole words" };
    int i, lx = x + SC(24), ry, ch = SC(20) + SC(46) + 4 * SC(46) + SC(64); int *V[4];
    V[0] = &A->jnIndent; V[1] = &A->jnMargin; V[2] = &A->jnKeypad; V[3] = &A->jnWhole;
    heading(x, y, "Text editor"); subtitle(x, y, "How the text editor behaves"); y += SC(62);
    if (!A->jnHave) { warn_card(x, y, w, "The editor has no settings yet", "Open the text editor once and close it. They show up here afterwards."); return y + SC(84) + SC(30); }
    card(x, y, w, ch, FS(18), 0); ry = y + SC(20);
    slider_n(ID(P_SYSTEM, 200), lx, ry, w - SC(48), "Tab width", &A->jnTab, 1, 16); ry += SC(46);
    for (i = 0; i < 4; i++) { s_text_c(S, (Rect){ lx, ry, w - SC(140), SC(36) }, TG[i], FS(14.5f), W_MED, P.text2, 0);
        if (toggle(ID(P_SYSTEM, 201 + i), (float)(x + w - SC(24) - SC(52)), (float)(ry + SC(3)), *V[i] != 0)) *V[i] = !*V[i]; ry += SC(46); }
    if (btn(ID(P_SYSTEM, 206), (Rect){ x + w - SC(24) - SC(130), y + ch - SC(12) - SC(40), SC(130), SC(40) }, "Apply", I_CHECK, 1)) act(A_JANO, 0, NULL);
    return y + ch + SC(30);
}
static int page_zune(int x, int y, int w)
{
    heading(x, y, "Application look"); subtitle(x, y, "How buttons, frames and backgrounds look in applications (Zune)"); y += SC(62);
    warn_card(x, y, w, "You are changing important system settings", "To bring the usual look back, switch the theme between Light and Night."); y += SC(84) + SC(16);
    card(x, y, w, SC(86), FS(18), 0);
    s_text(S, x + SC(24), y + SC(38), "Quick way back", FS(15), W_SEMI, P.text); s_text(S, x + SC(24), y + SC(62), "Light or Night puts the application look back to the SanpOS default", FS(13), W_REG, P.text3);
    if (btn(ID(P_SYSTEM, 60), (Rect){ x + w - SC(24) - SC(130), y + SC(23), SC(130), SC(40) }, "Night", I_MOON, 0)) act(A_THEME, 1, NULL);
    if (btn(ID(P_SYSTEM, 61), (Rect){ x + w - SC(24) - SC(130) - SC(12) - SC(130), y + SC(23), SC(130), SC(40) }, "Light", I_SUN, 0)) act(A_THEME, 0, NULL);
    y += SC(86) + SC(14);
    y = page_zune_opts(x, y, w);
    s_text(S, x, y + SC(22), "Colours and frames of every control:", FS(13), W_REG, P.text3); y += SC(34);
    if (btn(ID(P_SYSTEM, 62), (Rect){ x, y, SC(260), SC(44) }, "Open the colour editor", I_LAYERS, 0)) act(A_ZUNE, 0, NULL);
    return y + SC(44) + SC(30);
}
static int page_iconbar(int x, int y, int w)
{
    int i, j, s, ch, rows; char b[200];
    heading(x, y, "Icon bar"); subtitle(x, y, "The docks of the icon bar and the programs in each"); y += SC(62);
    if (A->bibSel >= A->bibN) A->bibSel = A->bibN - 1;
    if (A->bibSel < 0) A->bibSel = 0;
    s = A->bibSel; rows = A->bibN > 0 ? A->bibCnt[s] : 0;
    ch = SC(20) + SC(52) + (A->bibN > 0 ? SC(52) + rows * SC(44) + SC(52) : SC(40)) + SC(64);
    card(x, y, w, ch, FS(18), 0);
    { int ry = y + SC(20), lx = x + SC(24), newd = 0, deld = 0, delp = -1, addp = 0, bw = SC(124), fx = x + SC(24) + SC(110), fw = w - SC(48) - SC(110);
      if (A->bibN > 0) { snprintf(b, sizeof b, "Dock %d of %d  \xC2\xB7  %s", s + 1, A->bibN, A->bibName[s][0] ? A->bibName[s] : "no name"); }
      else snprintf(b, sizeof b, "No docks yet");
      if (A->bibN > 0) { int d = pick_row(ID(P_SYSTEM, 100), lx, ry, w - SC(48) - bw * 2 - SC(20), b); if (d) A->bibSel = (s + d + A->bibN) % A->bibN; }
      else s_text_c(S, (Rect){ lx, ry, w - SC(48) - bw * 2 - SC(20), SC(36) }, b, FS(14.5f), W_MED, P.text3, 0);
      if (A->bibN < 10 && btn(ID(P_SYSTEM, 104), (Rect){ x + w - SC(24) - bw * 2 - SC(10), ry, bw, SC(36) }, "New dock", I_FOLDER, 0)) newd = 1;
      if (A->bibN > 0 && btn(ID(P_SYSTEM, 105), (Rect){ x + w - SC(24) - bw, ry, bw, SC(36) }, "Remove", I_X, 2)) deld = 1;
      ry += SC(52);
      if (A->bibN > 0)
      {   int ln = (int)strlen(A->bibName[s]);
          s_text_c(S, (Rect){ lx, ry, SC(100), SC(40) }, "Name", FS(14.5f), W_MED, P.text2, 0);
          input(ID(P_SYSTEM, 106), (Rect){ fx, ry, fw, SC(40) }, A->bibName[s], &ln, 49, "Name of the dock", I_MENU); ry += SC(52);
          for (j = 0; j < A->bibCnt[s]; j++)
          {   char t[200];
              s_fill_rect(S, lx, ry + SC(43), w - SC(48), 1, P.line);
              s_text_fit(t, sizeof t, A->bibProg[s][j], FS(14), W_REG, w - SC(48) - SC(60));
              s_text_c(S, (Rect){ lx, ry, w - SC(48) - SC(52), SC(42) }, t, FS(14), W_REG, P.text, 0);
              if (btn(ID(P_SYSTEM, 120 + j), (Rect){ x + w - SC(24) - SC(40), ry + SC(3), SC(36), SC(36) }, "", I_X, 3)) delp = j;
              ry += SC(44); }
          { int r2 = input(ID(P_SYSTEM, 107), (Rect){ lx, ry + SC(6), w - SC(48) - SC(140), SC(40) }, A->bibAdd, &A->bibAddLen, 299, "Add a program, like SYS:Tools/Calculator", I_FOLDER);
            if (btn(ID(P_SYSTEM, 108), (Rect){ x + w - SC(24) - SC(124), ry + SC(6), SC(124), SC(40) }, "Add", I_CHECK, 0) || r2 == 1) addp = 1; }
          ry += SC(52); }
      else ry += SC(40);
      if (btn(ID(P_SYSTEM, 109), (Rect){ x + w - SC(24) - SC(200), y + ch - SC(12) - SC(40), SC(200), SC(40) }, "Save the icon bar", I_CHECK, 1)) act(A_BIB, 0, NULL);
      if (newd && A->bibN < 10) { int n = A->bibN++; snprintf(A->bibName[n], sizeof A->bibName[n], "New dock"); A->bibCnt[n] = 0; A->bibSel = n; }
      if (deld && A->bibN > 0) { for (i = s; i < A->bibN - 1; i++) { memcpy(A->bibName[i], A->bibName[i + 1], sizeof A->bibName[i]); A->bibCnt[i] = A->bibCnt[i + 1]; memcpy(A->bibProg[i], A->bibProg[i + 1], sizeof A->bibProg[i]); } A->bibN--; A->bibCnt[A->bibN] = 0; A->bibName[A->bibN][0] = 0; if (A->bibSel >= A->bibN) A->bibSel = A->bibN - 1; if (A->bibSel < 0) A->bibSel = 0; }
      if (delp >= 0 && A->bibN > 0) { for (j = delp; j < A->bibCnt[s] - 1; j++) memcpy(A->bibProg[s][j], A->bibProg[s][j + 1], sizeof A->bibProg[s][j]); A->bibCnt[s]--; A->bibProg[s][A->bibCnt[s]][0] = 0; }
      if (addp && A->bibN > 0 && A->bibAdd[0] && A->bibCnt[s] < 20) { snprintf(A->bibProg[s][A->bibCnt[s]], sizeof A->bibProg[s][0], "%s", A->bibAdd); A->bibCnt[s]++; A->bibAdd[0] = 0; A->bibAddLen = 0; }
    }
    return y + ch + SC(30);
}
static int page_system(int x, int y, int w)
{
    int gap = SC(14), hw = (w - gap) / 2;
    if (quick_tile(ID(P_SYSTEM, 50), x, y, hw, SC(104), I_BAR, 0, "Top bar", "Glass, clock, login animation", -1)) act(A_BARCFG, 0, NULL);
    if (quick_tile(ID(P_SYSTEM, 51), x + hw + gap, y, hw, SC(104), I_ROCKET, 1, "Launcher", "The bottom bar and its icons", -1)) act(A_LAUNCHCFG, 0, NULL);
    y += SC(104) + SC(30);
    y = page_iconbar(x, y, w);
    y = page_zune(x, y, w); y = page_editor(x, y, w);
    if (!tools_rest(-1)) return y;
    heading(x, y, "All tools"); y += SC(46);
    return page_tools(P_SYSTEM, x, y, w, -1, NULL);
}

static int pick_row(int id, int x, int y, int w, const char *txt)   /* < text > : returns -1, +1 or 0 */
{
    int bw = SC(36), r = 0; char tt[100];
    if (btn(id, (Rect){ x, y, bw, SC(36) }, "", I_CHEV_L, 0)) r = -1;
    if (btn(id + 1, (Rect){ x + w - bw, y, bw, SC(36) }, "", I_CHEV_R, 0)) r = 1;
    s_text_fit(tt, sizeof tt, txt, FS(14.5f), W_SEMI, w - bw * 2 - SC(16));
    s_text_c(S, (Rect){ x + bw, y, w - bw * 2, SC(36) }, tt, FS(14.5f), W_SEMI, P.text, 1);
    return r;
}
static void slider_n(int id, int x, int y, int w, const char *lbl, int *val, int lo, int hi)
{
    int lw = SC(210), vw = SC(80), sl_w = w - lw - vw - SC(56); float v; char vb[16];
    s_text_c(S, (Rect){ x + SC(24), y, lw, SC(26) }, lbl, FS(14.5f), W_MED, P.text2, 0);
    v = slider(id, (Rect){ x + SC(24) + lw, y, sl_w, SC(26) }, (*val - lo) / (float)(hi - lo)); *val = lo + (int)(v * (hi - lo) + 0.5f);
    snprintf(vb, sizeof vb, "%02d", *val);
    s_text_c(S, (Rect){ x + SC(24) + lw + sl_w + SC(10), y, vw, SC(26) }, vb, FS(14), W_MED, P.text, 2);
}
static int page_fonts(int x, int y, int w)
{
    static const char *FNL[3] = { "Workbench icons", "System text", "Screens and windows" }; int k;
    heading(x, y, "Fonts"); subtitle(x, y, "The look of text in windows, icons and screens"); y += SC(62);
    if (A->nfont <= 0) { card(x, y, w, SC(70), FS(16), 0); s_text_c(S, (Rect){ x, y, w, SC(70) }, "No fonts found in FONTS:", FS(14.5f), W_MED, P.text3, 1); return y + SC(90); }
    card(x, y, w, SC(62 * 3 + 12 + 56), FS(18), 0);
    for (k = 0; k < 3; k++)
    {   int ry = y + SC(12) + k * SC(62), xn = x + SC(24) + SC(200), wn = w - SC(48) - SC(200) - SC(190), d; char nm[NLEN], sz[24]; size_t ln;
        snprintf(nm, sizeof nm, "%s", A->fontList[A->fontSel[k]]); ln = strlen(nm); if (ln > 5 && !strcmp(nm + ln - 5, ".font")) nm[ln - 5] = 0;
        s_text_c(S, (Rect){ x + SC(24), ry, SC(196), SC(36) }, FNL[k], FS(14.5f), W_MED, P.text2, 0);
        d = pick_row(ID(P_DISPLAY, 200 + k * 4), xn, ry, wn, nm); if (d) A->fontSel[k] = (A->fontSel[k] + d + A->nfont) % A->nfont;
        snprintf(sz, sizeof sz, "%d pt", A->fontSize[k]);
        d = pick_row(ID(P_DISPLAY, 202 + k * 4), x + w - SC(24) - SC(170), ry, SC(170), sz); if (d) { A->fontSize[k] += d; if (A->fontSize[k] < 6) A->fontSize[k] = 6; if (A->fontSize[k] > 72) A->fontSize[k] = 72; }
    }
    if (btn(ID(P_DISPLAY, 220), (Rect){ x + w - SC(24) - SC(130), y + SC(62 * 3 + 12) + SC(8), SC(130), SC(40) }, "Apply", I_CHECK, 1)) act(A_FONTS, 0, NULL);
    return y + SC(62 * 3 + 12 + 56) + SC(30);
}
static int page_screenmode(int x, int y, int w)
{
    char b[120]; int ch = SC(170), ry, lx = x + SC(24), fx = x + SC(24) + SC(150), fw = w - SC(48) - SC(150);
    heading(x, y, "Workbench screen mode"); subtitle(x, y, "The mode Workbench opens in. It takes place the next time the computer starts"); y += SC(62);
    if (A->nmode <= 0) { card(x, y, w, SC(70), FS(16), 0); s_text_c(S, (Rect){ x, y, w, SC(70) }, "No screen modes were found", FS(14.5f), W_MED, P.text3, 1); return y + SC(100); }
    card(x, y, w, ch, FS(18), 0); ry = y + SC(20);
    s_text_c(S, (Rect){ lx, ry, SC(140), SC(36) }, "Mode", FS(14.5f), W_MED, P.text2, 0);
    if (A->modeSel >= 0 && A->modeSel < A->nmode) snprintf(b, sizeof b, "%d \xC3\x97 %d  \xC2\xB7  %d-bit", A->modeW[A->modeSel], A->modeH[A->modeSel], A->modeD[A->modeSel]); else snprintf(b, sizeof b, "Not chosen yet");
    { int d = pick_row(ID(P_DISPLAY, 300), fx, ry, fw, b); if (d) A->modeSel = (A->modeSel < 0 || A->modeSel >= A->nmode) ? (d > 0 ? 0 : A->nmode - 1) : (A->modeSel + d + A->nmode) % A->nmode; }
    ry += SC(52); s_text_c(S, (Rect){ lx, ry, w - SC(140), SC(36) }, "Scroll when the screen is bigger than the display", FS(14.5f), W_MED, P.text2, 0);
    if (toggle(ID(P_DISPLAY, 303), (float)(x + w - SC(24) - SC(52)), (float)(ry + SC(3)), A->modeAuto)) A->modeAuto = !A->modeAuto;
    if (btn(ID(P_DISPLAY, 304), (Rect){ x + w - SC(24) - SC(130), y + ch - SC(12) - SC(40), SC(130), SC(40) }, "Apply", I_CHECK, 1)) act(A_SCRM, 0, NULL);
    return y + ch + SC(30);
}
static int page_display(int x, int y, int w)
{
    int i, cx, cy, sel = -1, rows = 1, px, ch; char b[160];
    heading(x, y, "Screen size"); subtitle(x, y, "Takes place the next time the computer starts"); y += SC(62);
    if (A->bootW > 0 && (A->bootW != A->scrW || A->bootH != A->scrH)) snprintf(b, sizeof b, "Now %d \xC3\x97 %d     \xC2\xB7     From the next start %d \xC3\x97 %d", A->scrW, A->scrH, A->bootW, A->bootH);
    else snprintf(b, sizeof b, "Now %d \xC3\x97 %d, %d-bit colour", A->scrW, A->scrH, A->scrD);
    if (A->resSel) sel = A->resSel - 1; else for (i = 0; i < NRES; i++) if (SUI_RES[i][0] == A->scrW && SUI_RES[i][1] == A->scrH) sel = i;
    px = SC(24); cx = px;
    for (i = 0; i < NRES; i++) { char lb[40]; int cwd; snprintf(lb, sizeof lb, "%d \xC3\x97 %d", SUI_RES[i][0], SUI_RES[i][1]); cwd = chip_w(lb) + SC(14); if (cx + cwd > w - px - SC(150) && cx > px) { cx = px; rows++; } cx += cwd + SC(10); }
    ch = SC(24) + SC(24) + SC(16) + rows * SC(44) + SC(12);
    card(x, y, w, ch, FS(18), 0);
    s_text(S, x + px, y + SC(34), b, FS(14.5f), W_MED, P.text2);
    cx = px; cy = y + SC(24) + SC(24) + SC(16);
    for (i = 0; i < NRES; i++)
    {   char lb[40]; int cwd; snprintf(lb, sizeof lb, "%d \xC3\x97 %d", SUI_RES[i][0], SUI_RES[i][1]); cwd = chip_w(lb) + SC(14);
        if (cx + cwd > w - px - SC(150) && cx > px) { cx = px; cy += SC(44); }
        if (chip(ID(P_DISPLAY, 60 + i), (Rect){ x + cx, cy, cwd, SC(36) }, lb, sel == i)) A->resSel = i + 1;
        cx += cwd + SC(10); }
    if (btn(ID(P_DISPLAY, 70), (Rect){ x + w - px - SC(130), y + ch - SC(12) - SC(40), SC(130), SC(40) }, "Apply", I_CHECK, 1)) { if (sel >= 0) act(A_RES, sel, NULL); }
    y += ch + SC(30);
    y = page_screenmode(x, y, w);
    y = page_fonts(x, y, w);
    y = page_colours(x, y, w);
    if (!tools_rest(0)) return y;
    heading(x, y, "Other display tools"); y += SC(46);
    return page_tools(P_DISPLAY, x, y, w, 0, NULL);
}
static void slider_row(int id, int x, int y, int w, const char *lbl, int *val, int vmax, int kind)
{
    int lw = SC(210), vw = SC(110), sl_w = w - lw - vw - SC(56); float v; char vb[40];
    s_text_c(S, (Rect){ x + SC(24), y, lw, SC(26) }, lbl, FS(14.5f), W_MED, P.text2, 0);
    v = slider(id, (Rect){ x + SC(24) + lw, y, sl_w, SC(26) }, *val / (float)vmax); *val = (int)(v * vmax + 0.5f);
    if (kind == 0) snprintf(vb, sizeof vb, "%d ms", 20 + *val * 20); else snprintf(vb, sizeof vb, "%d / 12", *val);
    s_text_c(S, (Rect){ x + SC(24) + lw + sl_w + SC(10), y, vw, SC(26) }, vb, FS(14), W_MED, P.text, 2);
}
static int page_sound(int x, int y, int w)
{
    static const int FQ[6] = { 0, 11025, 22050, 32000, 44100, 48000 }; int i, cx, ch = SC(20) + 6 * SC(52) + SC(12), u = A->sndUnit, ry; char b[40];
    heading(x, y, "Sound"); subtitle(x, y, "Volume and quality of the sound (AHI). New sounds use it straight away"); y += SC(62);
    card(x, y, w, ch, FS(18), 0); ry = y + SC(20);
    s_text_c(S, (Rect){ x + SC(24), ry, SC(140), SC(36) }, "Sound output", FS(14.5f), W_MED, P.text2, 0); cx = x + SC(24) + SC(150);
    for (i = 0; i < 4; i++) { char lb[16]; int cwd; snprintf(lb, sizeof lb, "Unit %d", i); cwd = chip_w(lb); if (chip(ID(P_INPUT, 300 + i), (Rect){ cx, ry, cwd, SC(34) }, lb, u == i)) A->sndUnit = i; cx += cwd + SC(8); }
    u = A->sndUnit;
    ry += SC(52); slider_n(ID(P_INPUT, 310), x, ry, w, "Volume", &A->sndVol[u], 0, 100);
    ry += SC(52); slider_n(ID(P_INPUT, 312), x, ry, w, "Listen to input", &A->sndMon[u], 0, 100);
    ry += SC(52); slider_n(ID(P_INPUT, 314), x, ry, w, "Sounds at once", &A->sndCh[u], 1, 32);
    ry += SC(52); s_text_c(S, (Rect){ x + SC(24), ry, SC(140), SC(36) }, "Quality (Hz)", FS(14.5f), W_MED, P.text2, 0); cx = x + SC(24) + SC(150);
    for (i = 0; i < 6; i++) { int cwd; if (i) snprintf(b, sizeof b, "%d", FQ[i]); else snprintf(b, sizeof b, "Automatic"); cwd = chip_w(b); if (chip(ID(P_INPUT, 320 + i), (Rect){ cx, ry, cwd, SC(34) }, b, A->sndFreq[u] == FQ[i])) A->sndFreq[u] = FQ[i]; cx += cwd + SC(8); }
    if (btn(ID(P_INPUT, 330), (Rect){ x + w - SC(24) - SC(130), y + ch - SC(12) - SC(40), SC(130), SC(40) }, "Apply", I_CHECK, 1)) act(A_SOUND, 0, NULL);
    return y + ch + SC(30);
}
static int page_input(int x, int y, int w)
{
    static const char *SP[3] = { "Slow", "Medium", "Fast" }; int i, cx;
    y = page_sound(x, y, w);
    heading(x, y, "Keyboard"); subtitle(x, y, "How fast keys repeat when you hold them"); y += SC(62);
    card(x, y, w, SC(132), FS(18), 0);
    slider_row(ID(P_INPUT, 80), x, y + SC(24), w, "Key repeat delay", &A->inDelay, 74, 0);
    slider_row(ID(P_INPUT, 81), x, y + SC(76), w, "Key repeat speed", &A->inRate, 12, 1);
    y += SC(132) + SC(26);
    heading(x, y, "Mouse"); subtitle(x, y, "Pointer speed, double-click and buttons"); y += SC(62);
    card(x, y, w, SC(132), FS(18), 0);
    s_text_c(S, (Rect){ x + SC(24), y + SC(24), SC(210), SC(36) }, "Pointer speed", FS(14.5f), W_MED, P.text2, 0);
    cx = x + SC(24) + SC(210);
    for (i = 0; i < 3; i++) { int cwd = chip_w(SP[i]) + SC(14); if (chip(ID(P_INPUT, 90 + i), (Rect){ cx, y + SC(24), cwd, SC(36) }, SP[i], A->inSpeed == i)) A->inSpeed = i; cx += cwd + SC(10); }
    slider_row(ID(P_INPUT, 82), x, y + SC(84), w, "Double-click time", &A->inDbl, 199, 0);
    y += SC(132) + SC(8);
    if (row_toggle(ID(P_INPUT, 95), x, &y, w, I_MOUSE, 3, "Mouse acceleration", "The pointer moves further when you move the mouse faster", A->inAccel, 0)) A->inAccel = !A->inAccel;
    if (row_toggle(ID(P_INPUT, 96), x, &y, w, I_MOUSE, 3, "Left-handed mouse", "Swap the left and right mouse buttons", A->inSwap, 1)) A->inSwap = !A->inSwap;
    y += SC(18);
    { int bw2 = SC(190), bw3 = SC(170);
      if (btn(ID(P_INPUT, 97), (Rect){ x, y, bw2, SC(44) }, "Apply", I_CHECK, 1)) act(A_INPUT, 0, NULL);
      if (btn(ID(P_INPUT, 98), (Rect){ x + bw2 + SC(12), y, bw3, SC(44) }, "Defaults", I_SLIDERS, 0)) { A->inRate = 10; A->inDelay = 24; A->inDbl = 24; A->inSpeed = 2; A->inAccel = 1; A->inSwap = 0; } }
    y += SC(44) + SC(30);
    if (!tools_rest(1)) return y;
    heading(x, y, "Other input tools"); y += SC(46);
    return page_tools(P_INPUT, x, y, w, 1, NULL);
}
static int page_netset(int x, int y, int w)
{
    static const char *LB[7] = { "Computer name", "Domain", "Address", "Mask", "Gateway", "Name server", "Second name server" }; int i, rows, ch, lx = x + SC(24), fx = x + SC(24) + SC(200), fw = w - SC(48) - SC(200);
    heading(x, y, "Network"); subtitle(x, y, "How this computer joins the network and the internet"); y += SC(62);
    if (!A->netHave) { card(x, y, w, SC(80), FS(16), 0); s_text_c(S, (Rect){ x, y, w, SC(80) }, "The network is not set up on this system yet", FS(14.5f), W_MED, P.text3, 1); return y + SC(110); }
    rows = A->netDhcp ? 3 : 8; ch = SC(12) + rows * SC(52) + SC(62);
    card(x, y, w, ch, FS(18), 0);
    { int ry = y + SC(14);
      for (i = 0; i < 2; i++) { s_text_c(S, (Rect){ lx, ry, SC(190), SC(40) }, LB[i], FS(14.5f), W_MED, P.text2, 0); input(ID(P_NET, 20 + i), (Rect){ fx, ry, fw, SC(40) }, A->netBuf[i], &A->netLen[i], 63, "", I_GLOBE); ry += SC(52); }
      s_text_c(S, (Rect){ lx, ry, SC(190), SC(40) }, "Address", FS(14.5f), W_MED, P.text2, 0);
      if (chip(ID(P_NET, 30), (Rect){ fx, ry + SC(3), chip_w("Automatic"), SC(34) }, "Automatic", A->netDhcp)) A->netDhcp = 1;
      if (chip(ID(P_NET, 31), (Rect){ fx + chip_w("Automatic") + SC(8), ry + SC(3), chip_w("Fixed"), SC(34) }, "Fixed", !A->netDhcp)) A->netDhcp = 0;
      ry += SC(52);
      if (!A->netDhcp) for (i = 2; i < 7; i++) { s_text_c(S, (Rect){ lx, ry, SC(190), SC(40) }, LB[i], FS(14.5f), W_MED, P.text2, 0); input(ID(P_NET, 20 + i), (Rect){ fx, ry, fw, SC(40) }, A->netBuf[i], &A->netLen[i], 63, "", I_NET); ry += SC(52); }
      else { s_text_c(S, (Rect){ lx, ry, w - SC(48), SC(40) }, "The address, gateway and name servers are given by the network", FS(13), W_REG, P.text3, 0); } }
    if (btn(ID(P_NET, 40), (Rect){ x + w - SC(24) - SC(130), y + ch - SC(12) - SC(40), SC(130), SC(40) }, "Apply", I_CHECK, 1)) act(A_NET, 0, NULL);
    y += ch + SC(16);
    if (row_toggle(ID(P_NET, 41), x, &y, w, I_NET, 2, "Start the network with the computer", "Connect to the network when SanpOS starts", A->netAuto, 1)) { A->netAuto = !A->netAuto; act(A_NET, 0, NULL); }
    return y + SC(30);
}
static int page_openurl(int x, int y, int w)
{
    static const char *const KN[3] = { "Web browsers", "Mail programs", "FTP programs" }, *const FN[3] = { "Add http:// to links that have none", "Open mail links", "Open ftp links" },
        *const DN[4] = { "Show the program when opening a link", "Bring it to the front", "Open links in a new window", "Start the program if it is not running" };
    int k = A->ouKind, i, n = A->ouCnt[k], ch, ry, lx = x + SC(24), cxs = x + SC(24) + SC(150), mv = 0, rm = 0, addp = 0; char t[160];
    heading(x, y, "Links and web browsers"); subtitle(x, y, "Which programs open web, mail and ftp links (OpenURL). The first one that is on is used"); y += SC(62);
    if (A->ouSel >= n) A->ouSel = n - 1; if (A->ouSel < 0) A->ouSel = 0;
    ch = SC(20) + SC(52) + (n ? n * SC(46) : SC(46)) + SC(14) + (n ? SC(52) + SC(52) : 0) + 2 * SC(52) + 7 * SC(46) + SC(64);
    card(x, y, w, ch, FS(18), 0); ry = y + SC(20);
    { int cx = lx; for (i = 0; i < 3; i++) { int cwd = chip_w(KN[i]); if (chip(ID(P_NET, 500 + i), (Rect){ cx, ry, cwd, SC(34) }, KN[i], A->ouKind == i)) { A->ouKind = i; A->ouSel = 0; } cx += cwd + SC(8); } }
    k = A->ouKind; n = A->ouCnt[k]; ry += SC(52);
    if (!n) { s_text_c(S, (Rect){ lx, ry, w - SC(48), SC(40) }, "None in the list", FS(14), W_REG, P.text3, 0); ry += SC(46); }
    for (i = 0; i < n; i++)
    {   int sel = A->ouSel == i, id = ID(P_NET, 510 + i);
        if (click((Rect){ lx, ry, w - SC(48) - SC(70), SC(44) }, id)) A->ouSel = i;
        if (sel) s_rrect(S, lx, ry, w - SC(48), SC(44), SC(10), with_alpha(P.accent, 36));
        s_text_fit(t, sizeof t, A->ouName[k][i], FS(14.5f), W_SEMI, SC(260)); s_text_c(S, (Rect){ lx + SC(12), ry, SC(280), SC(44) }, t, FS(14.5f), W_SEMI, A->ouOff[k][i] ? P.text3 : P.text, 0);
        s_text_fit(t, sizeof t, A->ouPath[k][i], FS(12.5f), W_REG, w - SC(48) - SC(280) - SC(110)); s_text_c(S, (Rect){ lx + SC(300), ry, w - SC(48) - SC(300) - SC(70), SC(44) }, t, FS(12.5f), W_REG, P.text3, 0);
        if (toggle(ID(P_NET, 530 + i), (float)(x + w - SC(24) - SC(52) - SC(8)), (float)(ry + SC(7)), !A->ouOff[k][i])) A->ouOff[k][i] = !A->ouOff[k][i];
        ry += SC(46); }
    ry += SC(14);
    if (n)
    {   int s = A->ouSel, ln = (int)strlen(A->ouPath[k][s]);
        s_text_c(S, (Rect){ lx, ry, SC(140), SC(40) }, "How it starts", FS(14.5f), W_MED, P.text2, 0);
        input(ID(P_NET, 550), (Rect){ cxs, ry, w - SC(48) - SC(150), SC(40) }, A->ouPath[k][s], &ln, 255, "The command, with %u for the link", I_FOLDER); ry += SC(52);
        if (btn(ID(P_NET, 551), (Rect){ lx, ry, SC(110), SC(40) }, "Up", I_CHEV_L, 0)) mv = -1;
        if (btn(ID(P_NET, 552), (Rect){ lx + SC(122), ry, SC(110), SC(40) }, "Down", I_CHEV_R, 0)) mv = 1;
        if (btn(ID(P_NET, 553), (Rect){ lx + SC(244), ry, SC(120), SC(40) }, "Remove", I_X, 2)) rm = 1;
        ry += SC(52); }
    s_text_c(S, (Rect){ lx, ry, SC(140), SC(40) }, "Add one", FS(14.5f), W_MED, P.text2, 0);
    input(ID(P_NET, 554), (Rect){ cxs, ry, SC(200), SC(40) }, A->ouNewName, &A->ouNewNameLen, 31, "Name", I_FOLDER);
    { int r2 = input(ID(P_NET, 555), (Rect){ cxs + SC(212), ry, w - SC(48) - SC(150) - SC(212) - SC(100), SC(40) }, A->ouNewCmd, &A->ouNewCmdLen, 255, "Command, like Meridien \"%u\"", I_FOLDER);
      if (btn(ID(P_NET, 556), (Rect){ x + w - SC(24) - SC(88), ry, SC(88), SC(40) }, "Add", I_CHECK, 0) || r2 == 1) addp = 1; }
    ry += SC(52);
    for (i = 0; i < 3; i++) { int bit = 2 << i; ry += 0; s_text_c(S, (Rect){ lx, ry, w - SC(140), SC(36) }, FN[i], FS(14.5f), W_MED, P.text2, 0); if (toggle(ID(P_NET, 560 + i), (float)(x + w - SC(24) - SC(52)), (float)(ry + SC(3)), (A->ouFlags & bit) != 0)) A->ouFlags ^= bit; ry += SC(46); }
    for (i = 0; i < 4; i++) { s_text_c(S, (Rect){ lx, ry, w - SC(140), SC(36) }, DN[i], FS(14.5f), W_MED, P.text2, 0); if (toggle(ID(P_NET, 565 + i), (float)(x + w - SC(24) - SC(52)), (float)(ry + SC(3)), A->ouDef[i])) A->ouDef[i] = !A->ouDef[i]; ry += SC(46); }
    if (btn(ID(P_NET, 570), (Rect){ x + w - SC(24) - SC(130), y + ch - SC(12) - SC(40), SC(130), SC(40) }, "Apply", I_CHECK, 1)) act(A_OPENURL, 0, NULL);
    if (mv && n) { int s = A->ouSel, t2 = s + mv; if (t2 >= 0 && t2 < n) { char nm[32], pa[256]; int of, sr; memcpy(nm, A->ouName[k][s], 32); memcpy(pa, A->ouPath[k][s], 256); of = A->ouOff[k][s]; sr = A->ouSrc[k][s];
        memcpy(A->ouName[k][s], A->ouName[k][t2], 32); memcpy(A->ouPath[k][s], A->ouPath[k][t2], 256); A->ouOff[k][s] = A->ouOff[k][t2]; A->ouSrc[k][s] = A->ouSrc[k][t2];
        memcpy(A->ouName[k][t2], nm, 32); memcpy(A->ouPath[k][t2], pa, 256); A->ouOff[k][t2] = of; A->ouSrc[k][t2] = sr; A->ouSel = t2; } }
    if (rm && n) { int s = A->ouSel; for (i = s; i < n - 1; i++) { memcpy(A->ouName[k][i], A->ouName[k][i + 1], 32); memcpy(A->ouPath[k][i], A->ouPath[k][i + 1], 256); A->ouOff[k][i] = A->ouOff[k][i + 1]; A->ouSrc[k][i] = A->ouSrc[k][i + 1]; } A->ouCnt[k]--; }
    if (addp && A->ouNewName[0] && A->ouNewCmd[0] && A->ouCnt[k] < 12) { int j = A->ouCnt[k]++; snprintf(A->ouName[k][j], 32, "%s", A->ouNewName); snprintf(A->ouPath[k][j], 256, "%s", A->ouNewCmd); A->ouOff[k][j] = 0; A->ouSrc[k][j] = -1; A->ouNewName[0] = 0; A->ouNewNameLen = 0; A->ouNewCmd[0] = 0; A->ouNewCmdLen = 0; A->ouSel = j; }
    return y + ch + SC(30);
}
static int page_net(int x, int y, int w) { y = page_netset(x, y, w); y = page_openurl(x, y, w); if (!tools_rest(2)) return y; heading(x, y, "Other network tools"); y += SC(46); return page_tools(P_NET, x, y, w, 2, NULL); }
static int page_serial(int x, int y, int w)
{
    static const char *PN[5] = { "None", "Even", "Odd", "Mark", "Space" }, *HN[3] = { "XON/XOFF", "RTS/CTS", "None" }; int i, cx, ch = SC(24) + 4 * SC(52) + SC(70);
    heading(x, y, "Serial port"); subtitle(x, y, "Speed and format of the serial connection"); y += SC(62);
    card(x, y, w, ch, FS(18), 0);
    { int ry = y + SC(20), lx = x + SC(24), cxs = x + SC(24) + SC(150); char b[24];
      s_text_c(S, (Rect){ lx, ry, SC(140), SC(36) }, "Speed (baud)", FS(14.5f), W_MED, P.text2, 0); cx = cxs;
      { static const unsigned long BV[8] = { 1200, 2400, 4800, 9600, 19200, 38400, 57600, 115200 };
        for (i = 0; i < 8; i++) { int cwd; snprintf(b, sizeof b, "%lu", BV[i]); cwd = chip_w(b);
            if (chip(ID(P_DEVICES, 40 + i), (Rect){ cx, ry, cwd, SC(34) }, b, A->serBaud == i)) A->serBaud = i; cx += cwd + SC(8); } }
      ry += SC(52); s_text_c(S, (Rect){ lx, ry, SC(140), SC(36) }, "Data bits", FS(14.5f), W_MED, P.text2, 0);
      if (chip(ID(P_DEVICES, 50), (Rect){ cxs, ry, chip_w("7"), SC(34) }, "7", A->serBits == 0)) A->serBits = 0;
      if (chip(ID(P_DEVICES, 51), (Rect){ cxs + chip_w("7") + SC(8), ry, chip_w("8"), SC(34) }, "8", A->serBits == 1)) A->serBits = 1;
      ry += SC(52); s_text_c(S, (Rect){ lx, ry, SC(140), SC(36) }, "Parity", FS(14.5f), W_MED, P.text2, 0); cx = cxs;
      for (i = 0; i < 5; i++) { int cwd = chip_w(PN[i]); if (chip(ID(P_DEVICES, 52 + i), (Rect){ cx, ry, cwd, SC(34) }, PN[i], A->serParity == i)) A->serParity = i; cx += cwd + SC(8); }
      ry += SC(52); s_text_c(S, (Rect){ lx, ry, SC(140), SC(36) }, "Stop bits", FS(14.5f), W_MED, P.text2, 0);
      if (chip(ID(P_DEVICES, 60), (Rect){ cxs, ry, chip_w("1"), SC(34) }, "1", A->serStop == 0)) A->serStop = 0;
      if (chip(ID(P_DEVICES, 61), (Rect){ cxs + chip_w("1") + SC(8), ry, chip_w("2"), SC(34) }, "2", A->serStop == 1)) A->serStop = 1;
      cx = cxs + chip_w("2") + chip_w("1") + SC(40); s_text_c(S, (Rect){ cx, ry, SC(100), SC(36) }, "Handshake", FS(14.5f), W_MED, P.text2, 0); cx += SC(110);
      for (i = 0; i < 3; i++) { int cwd = chip_w(HN[i]); if (chip(ID(P_DEVICES, 62 + i), (Rect){ cx, ry, cwd, SC(34) }, HN[i], A->serShake == i)) A->serShake = i; cx += cwd + SC(8); } }
    if (btn(ID(P_DEVICES, 70), (Rect){ x + w - SC(24) - SC(130), y + ch - SC(12) - SC(40), SC(130), SC(40) }, "Apply", I_CHECK, 1)) act(A_SERIAL, 0, NULL);
    return y + ch + SC(30);
}
static void chips_row(int id, int lx, int ry, int cxs, const char *lbl, const char *const *L, int n, int *val)
{
    int i, cx = cxs; s_text_c(S, (Rect){ lx, ry, SC(140), SC(36) }, lbl, FS(14.5f), W_MED, P.text2, 0);
    for (i = 0; i < n; i++) { int cwd = chip_w(L[i]); if (chip(id + i, (Rect){ cx, ry, cwd, SC(34) }, L[i], *val == i)) *val = i; cx += cwd + SC(8); }
}
static int page_printer(int x, int y, int w)
{
    static const char *const PORT[4] = { "Parallel", "Serial", "Print to file", "USB" }, *const PT[2] = { "Fanfold", "Single" }, *const QL[2] = { "Draft (72 dpi)", "Letter (240 dpi)" },
        *const AS[2] = { "Portrait", "Landscape" }, *const SH[4] = { "Black & white", "Greyscale", "Colour", "Greyscale 2" }, *const IM[2] = { "Positive", "Negative" },
        *const DT[3] = { "Ordered", "Halftone", "Floyd-Steinberg" }, *const PI[3] = { "Pica (10 cpi)", "Elite (12 cpi)", "Fine (17.1 cpi)" }, *const SP[2] = { "6 lpi", "8 lpi" },
        *const PZ[6] = { "US Letter", "US Legal", "A3", "A4", "A5", "A6" };
    static const int PZV[6] = { 0, 1, 8, 9, 10, 11 };
    int i, cx, lx, cxs, ch, ry, port; char b[120];
    heading(x, y, "Printer"); subtitle(x, y, "Where and how things are printed"); y += SC(62);
    ch = SC(20) + 12 * SC(52) + SC(12);
    card(x, y, w, ch, FS(18), 0);
    lx = x + SC(24); cxs = x + SC(24) + SC(150); ry = y + SC(20);
    s_text_c(S, (Rect){ lx, ry, SC(140), SC(36) }, "Driver", FS(14.5f), W_MED, P.text2, 0);
    if (A->nprd > 0) { int d; snprintf(b, sizeof b, "%s", A->prdSel >= 0 ? A->prdList[A->prdSel] : "Keep the current driver"); d = pick_row(ID(P_DEVICES, 200), cxs, ry, w - SC(48) - SC(150), b); if (d) A->prdSel = A->prdSel < 0 ? (d > 0 ? 0 : A->nprd - 1) : (A->prdSel + d + A->nprd) % A->nprd; }
    else s_text_c(S, (Rect){ cxs, ry, w - SC(48) - SC(150), SC(36) }, "No printer drivers in DEVS:Printers", FS(14), W_REG, P.text3, 0);
    ry += SC(52); port = A->prPort; chips_row(ID(P_DEVICES, 210), lx, ry, cxs, "Print to", PORT, 4, &port); if (port != A->prPort) A->prPort = port;
    ry += SC(52); s_text_c(S, (Rect){ lx, ry, SC(140), SC(36) }, "Paper", FS(14.5f), W_MED, P.text2, 0); cx = cxs;
    for (i = 0; i < 6; i++) { int cwd = chip_w(PZ[i]); if (chip(ID(P_DEVICES, 220 + i), (Rect){ cx, ry, cwd, SC(34) }, PZ[i], A->prSize == PZV[i])) A->prSize = PZV[i]; cx += cwd + SC(8); }
    ry += SC(52); chips_row(ID(P_DEVICES, 230), lx, ry, cxs, "Paper feed", PT, 2, &A->prType);
    ry += SC(52); chips_row(ID(P_DEVICES, 235), lx, ry, cxs, "Quality", QL, 2, &A->prQual);
    ry += SC(52); chips_row(ID(P_DEVICES, 240), lx, ry, cxs, "Direction", AS, 2, &A->prAspect);
    ry += SC(52); chips_row(ID(P_DEVICES, 245), lx, ry, cxs, "Colour", SH, 4, &A->prShade);
    ry += SC(52); chips_row(ID(P_DEVICES, 250), lx, ry, cxs, "Image", IM, 2, &A->prImage);
    ry += SC(52); chips_row(ID(P_DEVICES, 255), lx, ry, cxs, "Dithering", DT, 3, &A->prDither);
    ry += SC(52); slider_n(ID(P_DEVICES, 260), x, ry, w, "Density", &A->prDens, 1, 7);
    ry += SC(52); slider_n(ID(P_DEVICES, 262), x, ry, w, "Threshold", &A->prThr, 1, 15);
    ry += SC(52); s_text_c(S, (Rect){ lx, ry, SC(140), SC(36) }, "Pictures", FS(14.5f), W_MED, P.text2, 0); cx = cxs;
    { int cw1 = chip_w("Centre"), cw2 = chip_w("Smooth edges"), cw3 = chip_w("Whole-number scale");
      if (chip(ID(P_DEVICES, 265), (Rect){ cx, ry, cw1, SC(34) }, "Centre", A->prCenter)) A->prCenter = !A->prCenter; cx += cw1 + SC(8);
      if (chip(ID(P_DEVICES, 266), (Rect){ cx, ry, cw2, SC(34) }, "Smooth edges", A->prAnti)) A->prAnti = !A->prAnti; cx += cw2 + SC(8);
      if (chip(ID(P_DEVICES, 267), (Rect){ cx, ry, cw3, SC(34) }, "Whole-number scale", A->prInt)) A->prInt = !A->prInt; }
    y += ch + SC(24);
    heading(x, y, "Text printing"); subtitle(x, y, "For plain text, the size of the lines and margins"); y += SC(62);
    ch = SC(20) + 5 * SC(52) + SC(64); card(x, y, w, ch, FS(18), 0); ry = y + SC(20);
    chips_row(ID(P_DEVICES, 270), lx, ry, cxs, "Letter size", PI, 3, &A->prPitch);
    ry += SC(52); chips_row(ID(P_DEVICES, 275), lx, ry, cxs, "Line spacing", SP, 2, &A->prSpace);
    ry += SC(52); slider_n(ID(P_DEVICES, 280), x, ry, w, "Left margin", &A->prLM, 0, 80);
    ry += SC(52); slider_n(ID(P_DEVICES, 282), x, ry, w, "Right margin", &A->prRM, 20, 200);
    ry += SC(52); slider_n(ID(P_DEVICES, 284), x, ry, w, "Lines per page", &A->prLen, 10, 120);
    if (btn(ID(P_DEVICES, 290), (Rect){ x + w - SC(24) - SC(130), y + ch - SC(12) - SC(40), SC(130), SC(40) }, "Apply", I_CHECK, 1)) act(A_PRINTER, 0, NULL);
    return y + ch + SC(30);
}
static int page_floppy(int x, int y, int w)
{
    int i, have = A->tdHave[0] + A->tdHave[1], ch, ry;
    heading(x, y, "Floppy drives"); subtitle(x, y, "How the floppy drives behave"); y += SC(62);
    if (!have) { card(x, y, w, SC(70), FS(16), 0); s_text_c(S, (Rect){ x, y, w, SC(70) }, "There is no floppy drive in this computer", FS(14.5f), W_MED, P.text3, 1); return y + SC(100); }
    ch = SC(20) + have * 2 * SC(52) + SC(64); card(x, y, w, ch, FS(18), 0); ry = y + SC(20);
    for (i = 0; i < 2; i++)
    {   char b[60]; if (!A->tdHave[i]) continue;
        snprintf(b, sizeof b, "Drive %d: no clicking sound", i); s_text_c(S, (Rect){ x + SC(24), ry, w - SC(120), SC(36) }, b, FS(14.5f), W_MED, P.text2, 0);
        if (toggle(ID(P_DEVICES, 400 + i), (float)(x + w - SC(24) - SC(52)), (float)(ry + SC(3)), A->tdNoClick[i])) A->tdNoClick[i] = !A->tdNoClick[i];
        ry += SC(52); slider_n(ID(P_DEVICES, 410 + i * 2), x, ry, w, "Tries to read", &A->tdRetry[i], 1, 10); ry += SC(52);
    }
    if (btn(ID(P_DEVICES, 420), (Rect){ x + w - SC(24) - SC(130), y + ch - SC(12) - SC(40), SC(130), SC(40) }, "Apply", I_CHECK, 1)) act(A_TRACK, 0, NULL);
    return y + ch + SC(30);
}
static int page_wanderer(int x, int y, int w)
{
    static const char *const NV[2] = { "Classic", "Enhanced" }, *const DR[2] = { "Move", "Copy" }, *const MD[3] = { "Icons", "Icons, names on the right", "List" }, *const SO[4] = { "Name", "Date", "Size", "Type" },
        *const DI[3] = { "First", "Mixed in", "Last" }, *const TX[3] = { "Outline", "Plain", "Shadow" }, *const LY[2] = { "On a grid", "Anywhere" }, *const VW[2] = { "Desktop", "Drawers" };
    int ch, ry, lx = x + SC(24), cxs = x + SC(24) + SC(150), v = A->wnView;
    heading(x, y, "Desktop and drawers"); subtitle(x, y, "How Workbench and its drawers look and behave. It takes place the next time the computer starts"); y += SC(62);
    if (!A->wnHave) { card(x, y, w, SC(70), FS(16), 0); s_text_c(S, (Rect){ x, y, w, SC(70) }, "Workbench has not saved its settings yet", FS(14.5f), W_MED, P.text3, 1); return y + SC(100); }
    ch = SC(20) + 5 * SC(52) + SC(12); card(x, y, w, ch, FS(18), 0); ry = y + SC(20);
    chips_row(ID(P_PERSONAL, 400), lx, ry, cxs, "Drawers open", NV, 2, &A->wnNav);
    ry += SC(52); chips_row(ID(P_PERSONAL, 403), lx, ry, cxs, "Dropped icons", DR, 2, &A->wnDrop);
    ry += SC(52); s_text_c(S, (Rect){ lx, ry, w - SC(140), SC(36) }, "Show the network on the desktop", FS(14.5f), W_MED, P.text2, 0); if (toggle(ID(P_PERSONAL, 406), (float)(x + w - SC(24) - SC(52)), (float)(ry + SC(3)), A->wnNet)) A->wnNet = !A->wnNet;
    ry += SC(52); s_text_c(S, (Rect){ lx, ry, w - SC(140), SC(36) }, "Show my files drawer", FS(14.5f), W_MED, P.text2, 0); if (toggle(ID(P_PERSONAL, 407), (float)(x + w - SC(24) - SC(52)), (float)(ry + SC(3)), A->wnFiles)) A->wnFiles = !A->wnFiles;
    ry += SC(52); s_text_c(S, (Rect){ lx, ry, w - SC(140), SC(36) }, "Use the Desktop drawer for the desktop", FS(14.5f), W_MED, P.text2, 0); if (toggle(ID(P_PERSONAL, 408), (float)(x + w - SC(24) - SC(52)), (float)(ry + SC(3)), A->wnDesk)) A->wnDesk = !A->wnDesk;
    y += ch + SC(24);
    ch = SC(20) + 15 * SC(52) + SC(64); card(x, y, w, ch, FS(18), 0); ry = y + SC(20);
    chips_row(ID(P_PERSONAL, 410), lx, ry, cxs, "Settings for", VW, 2, &A->wnView); v = A->wnView;
    if (!A->wnVHave[v]) { s_text_c(S, (Rect){ lx, ry + SC(52), w - SC(48), SC(40) }, "This view has no saved settings yet", FS(14), W_REG, P.text3, 0); if (btn(ID(P_PERSONAL, 499), (Rect){ x + w - SC(24) - SC(130), y + ch - SC(12) - SC(40), SC(130), SC(40) }, "Apply", I_CHECK, 1)) act(A_WANDERER, 0, NULL); return y + ch + SC(30); }
    ry += SC(52); chips_row(ID(P_PERSONAL, 413), lx, ry, cxs, "Show as", MD, 3, &A->wnMode[v]);
    ry += SC(52); chips_row(ID(P_PERSONAL, 417), lx, ry, cxs, "Icons placed", LY, 2, &A->wnList[v]);
    ry += SC(52); chips_row(ID(P_PERSONAL, 420), lx, ry, cxs, "Sort by", SO, 4, &A->wnSort[v]);
    ry += SC(52); chips_row(ID(P_PERSONAL, 425), lx, ry, cxs, "Drawers", DI, 3, &A->wnDirs[v]);
    ry += SC(52); s_text_c(S, (Rect){ lx, ry, w - SC(140), SC(36) }, "Reverse the order", FS(14.5f), W_MED, P.text2, 0); if (toggle(ID(P_PERSONAL, 430), (float)(x + w - SC(24) - SC(52)), (float)(ry + SC(3)), A->wnRev[v])) A->wnRev[v] = !A->wnRev[v];
    ry += SC(52); s_text_c(S, (Rect){ lx, ry, w - SC(140), SC(36) }, "Sort automatically", FS(14.5f), W_MED, P.text2, 0); if (toggle(ID(P_PERSONAL, 431), (float)(x + w - SC(24) - SC(52)), (float)(ry + SC(3)), A->wnAuto[v])) A->wnAuto[v] = !A->wnAuto[v];
    ry += SC(52); s_text_c(S, (Rect){ lx, ry, w - SC(140), SC(36) }, "Show hidden files", FS(14.5f), W_MED, P.text2, 0); if (toggle(ID(P_PERSONAL, 432), (float)(x + w - SC(24) - SC(52)), (float)(ry + SC(3)), A->wnShowHid[v])) A->wnShowHid[v] = !A->wnShowHid[v];
    ry += SC(52); s_text_c(S, (Rect){ lx, ry, w - SC(140), SC(36) }, "Only show files that have an icon", FS(14.5f), W_MED, P.text2, 0); if (toggle(ID(P_PERSONAL, 433), (float)(x + w - SC(24) - SC(52)), (float)(ry + SC(3)), A->wnShowInfo[v])) A->wnShowInfo[v] = !A->wnShowInfo[v];
    ry += SC(52); chips_row(ID(P_PERSONAL, 435), lx, ry, cxs, "Names", TX, 3, &A->wnTxt[v]);
    ry += SC(52); slider_n(ID(P_PERSONAL, 440), x, ry, w, "Name length", &A->wnLen[v], 4, 40);
    ry += SC(52); slider_n(ID(P_PERSONAL, 442), x, ry, w, "Name lines", &A->wnLines[v], 1, 6);
    ry += SC(52); slider_n(ID(P_PERSONAL, 444), x, ry, w, "Space across", &A->wnHS[v], 0, 40);
    ry += SC(52); slider_n(ID(P_PERSONAL, 446), x, ry, w, "Space down", &A->wnVS[v], 0, 40);
    if (btn(ID(P_PERSONAL, 450), (Rect){ x + w - SC(24) - SC(130), y + ch - SC(12) - SC(40), SC(130), SC(40) }, "Apply", I_CHECK, 1)) act(A_WANDERER, 0, NULL);
    return y + ch + SC(30);
}
static int page_devices(int x, int y, int w) { y = page_serial(x, y, w); y = page_printer(x, y, w); y = page_floppy(x, y, w); if (!tools_rest(3)) return y; heading(x, y, "Other drives and devices"); y += SC(46); return page_tools(P_DEVICES, x, y, w, 3, NULL); }
static int page_effects(int x, int y, int w)
{
    heading(x, y, "Window effects"); subtitle(x, y, "Transparency and blending of windows"); y += SC(62);
    if (row_toggle(ID(P_PERSONAL, 30), x, &y, w, I_LAYERS, 3, "Window effects", "Draw windows with the compositor", A->compOn, 0)) { A->compOn = !A->compOn; act(A_COMP, 0, NULL); }
    if (A->compOn)
    {   if (row_toggle(ID(P_PERSONAL, 31), x, &y, w, I_LAYERS, 3, "Blend with what is below", "Windows can be seen through", A->compBelow, 0)) { A->compBelow = !A->compBelow; act(A_COMP, 0, NULL); }
        if (row_toggle(ID(P_PERSONAL, 32), x, &y, w, I_LAYERS, 3, "Blend at the left edge", "Let screens slide in from the left", A->compLeft, 0)) { A->compLeft = !A->compLeft; act(A_COMP, 0, NULL); }
        if (row_toggle(ID(P_PERSONAL, 33), x, &y, w, I_LAYERS, 3, "Blend at the right edge", "Let screens slide in from the right", A->compRight, 0)) { A->compRight = !A->compRight; act(A_COMP, 0, NULL); }
        if (row_toggle(ID(P_PERSONAL, 34), x, &y, w, I_LAYERS, 3, "Soft transparency", "Use the alpha channel of pictures and windows", A->compAlpha, 1)) { A->compAlpha = !A->compAlpha; act(A_COMP, 0, NULL); } }
    return y + SC(30);
}
static int page_requesters(int x, int y, int w)
{
    static const char *PL[6] = { "Default", "Centre in window", "Centre on screen", "Top left of window", "Top left of screen", "At the pointer" }; int i, cx, ch = SC(24) + SC(48) + SC(6) * SC(0) + SC(100) + SC(70);
    heading(x, y, "File requesters"); subtitle(x, y, "The windows that ask you for a file or a drawer"); y += SC(62);
    card(x, y, w, ch, FS(18), 0);
    { int ry = y + SC(20), lx = x + SC(24);
      s_text_c(S, (Rect){ lx, ry, SC(220), SC(36) }, "Drawers listed first", FS(14.5f), W_MED, P.text2, 0);
      if (toggle(ID(P_LANG, 100), (float)(x + w - SC(52) - SC(24)), (float)(ry + SC(3)), A->aslFirst)) A->aslFirst = !A->aslFirst;
      ry += SC(52); s_text_c(S, (Rect){ lx, ry, SC(220), SC(36) }, "Opens", FS(14.5f), W_MED, P.text2, 0); cx = lx + SC(220);
      for (i = 0; i < 6; i++) { int cwd = chip_w(PL[i]); if (cx + cwd > x + w - SC(24) && cx > lx + SC(220)) { cx = lx + SC(220); ry += SC(40); }
          if (chip(ID(P_LANG, 101 + i), (Rect){ cx, ry, cwd, SC(34) }, PL[i], A->aslPos == i)) A->aslPos = i; cx += cwd + SC(8); }
      ry += SC(46);
      slider_n(ID(P_LANG, 110), x, ry, w, "Width, per cent of the screen", &A->aslW, 10, 100); ry += SC(40);
      slider_n(ID(P_LANG, 111), x, ry, w, "Height, per cent of the screen", &A->aslH, 10, 100); }
    if (btn(ID(P_LANG, 112), (Rect){ x + w - SC(24) - SC(130), y + ch - SC(12) - SC(40), SC(130), SC(40) }, "Apply", I_CHECK, 1)) act(A_ASL, 0, NULL);
    return y + ch + SC(30);
}
static int page_locale(int x, int y, int w)
{
    int ch = SC(20) + 4 * SC(52) + SC(70), lx = x + SC(24), px = x + SC(24) + SC(200), pw = w - SC(48) - SC(200), d; char nm[NLEN], tz[24]; int east;
    heading(x, y, "Language and region"); subtitle(x, y, "The language of the system and how dates, numbers and money are written"); y += SC(62);
    card(x, y, w, ch, FS(18), 0);
    { int ry = y + SC(20);
      if (A->nlang <= 0 || A->nreg <= 0) { s_text_c(S, (Rect){ x, y, w, ch }, "No language or country files found in LOCALE:", FS(14.5f), W_MED, P.text3, 1); return y + ch + SC(30); }
      snprintf(nm, sizeof nm, "%s", A->langList[A->langSel]); if (nm[0] >= 'a' && nm[0] <= 'z') nm[0] -= 32;
      s_text_c(S, (Rect){ lx, ry, SC(190), SC(36) }, "Language", FS(14.5f), W_MED, P.text2, 0);
      d = pick_row(ID(P_LANG, 120), px, ry, pw, nm); if (d) A->langSel = (A->langSel + d + A->nlang) % A->nlang;
      ry += SC(52); { char *c; snprintf(nm, sizeof nm, "%s", A->regList[A->regSel]); for (c = nm; *c; c++) if (*c == '_') *c = ' '; if (nm[0] >= 'a' && nm[0] <= 'z') nm[0] -= 32; }
      s_text_c(S, (Rect){ lx, ry, SC(190), SC(36) }, "Region", FS(14.5f), W_MED, P.text2, 0);
      d = pick_row(ID(P_LANG, 122), px, ry, pw, nm); if (d) A->regSel = (A->regSel + d + A->nreg) % A->nreg;
      ry += SC(52); s_text_c(S, (Rect){ lx, ry, SC(190), SC(36) }, "Jump through regions", FS(14.5f), W_MED, P.text2, 0);
      d = pick_row(ID(P_LANG, 124), px, ry, pw, "10 at a time"); if (d) A->regSel = ((A->regSel + d * 10) % A->nreg + A->nreg) % A->nreg;
      ry += SC(52); east = -A->tzWest; snprintf(tz, sizeof tz, "UTC%c%02d:%02d", east < 0 ? '-' : '+', (east < 0 ? -east : east) / 60, (east < 0 ? -east : east) % 60);
      s_text_c(S, (Rect){ lx, ry, SC(190), SC(36) }, "Time zone", FS(14.5f), W_MED, P.text2, 0);
      d = pick_row(ID(P_LANG, 126), px, ry, pw, tz); if (d) { A->tzWest -= d * 30; if (A->tzWest > 14 * 60) A->tzWest = 14 * 60; if (A->tzWest < -14 * 60) A->tzWest = -14 * 60; } }
    if (btn(ID(P_LANG, 128), (Rect){ x + w - SC(24) - SC(130), y + ch - SC(12) - SC(40), SC(130), SC(40) }, "Apply", I_CHECK, 1)) act(A_LOCALE, 0, NULL);
    return y + ch + SC(30);
}
static int page_reqtools(int x, int y, int w)
{
    static const char *RN[6] = { "Files", "Fonts", "Colours", "Screen sizes", "Drives", "Other questions" }, *PN[5] = { "At the pointer", "Centre in window", "Centre on screen", "Top left of window", "Top left of screen" };
    static const struct { int bit, inv; const char *t, *d; } RF[] = {
        { 0, 0, "Drawers first", "List drawers before files" }, { 1, 0, "Drawers mixed with files", "Sort drawers and files together" }, { 2, 0, "Sort as you type", "The list is sorted at once" },
        { 3, 1, "Bring the screen to the front", "Show the requester on top of other screens" }, { 4, 1, "Flash the power light", "Blink while a requester is waiting" }, { 5, 0, "Use the system font", "Draw requesters with the system font" },
        { 6, 0, "Mouse wheel", "Scroll lists with the mouse wheel" }, { 7, 0, "Function keys", "Choose buttons with the function keys" }, { 9, 0, "Middle button goes up", "The middle mouse button opens the parent drawer" } };
    int i, ch = SC(12) + 6 * SC(52) + SC(64);
    heading(x, y, "Requesters"); subtitle(x, y, "The windows applications use to ask for files, fonts, colours and answers"); y += SC(62);
    for (i = 0; i < (int)(sizeof RF / sizeof RF[0]); i++)
    {   int on = ((A->rtFlags >> RF[i].bit) & 1) ^ RF[i].inv;
        if (row_toggle(ID(P_LANG, 140 + i), x, &y, w, I_WINDOW, 0, RF[i].t, RF[i].d, on, i == (int)(sizeof RF / sizeof RF[0]) - 1)) { A->rtFlags ^= 1u << RF[i].bit; if (RF[i].bit == 0 && (A->rtFlags & 1)) A->rtFlags &= ~2u; if (RF[i].bit == 1 && (A->rtFlags & 2)) A->rtFlags &= ~1u; act(A_REQT, 0, NULL); } }
    y += SC(18); card(x, y, w, ch, FS(18), 0);
    for (i = 0; i < 6; i++)
    {   int ry = y + SC(12) + i * SC(52), px = x + SC(24) + SC(170), d; int pw = (w - SC(48) - SC(170)) * 6 / 10 - SC(10), sw = (w - SC(48) - SC(170)) - pw - SC(16); char sz[20];
        s_text_c(S, (Rect){ x + SC(24), ry, SC(166), SC(36) }, RN[i], FS(14.5f), W_MED, P.text2, 0);
        d = pick_row(ID(P_LANG, 160 + i * 4), px, ry, pw, PN[A->rtPos[i]]); if (d) A->rtPos[i] = (A->rtPos[i] + d + 5) % 5;
        if (i == 0 || i == 1 || i == 3 || i == 4) { snprintf(sz, sizeof sz, "%d %%", A->rtSize[i]); d = pick_row(ID(P_LANG, 162 + i * 4), px + pw + SC(16), ry, sw, sz); if (d) { A->rtSize[i] += d * 5; if (A->rtSize[i] < 20) A->rtSize[i] = 20; if (A->rtSize[i] > 100) A->rtSize[i] = 100; } } }
    if (btn(ID(P_LANG, 190), (Rect){ x + w - SC(24) - SC(130), y + ch - SC(12) - SC(40), SC(130), SC(40) }, "Apply", I_CHECK, 1)) act(A_REQT, 0, NULL);
    return y + ch + SC(30);
}
static int page_lang(int x, int y, int w)
{
    y = page_locale(x, y, w);
    y = page_requesters(x, y, w);
    y = page_reqtools(x, y, w);
    heading(x, y, "Date and time"); subtitle(x, y, "Set the clock of this computer"); y += SC(62);
    card(x, y, w, SC(5 * 52 + 12 + 56), FS(18), 0);
    { int ry = y + SC(12), d; char yb[12];
      s_text_c(S, (Rect){ x + SC(24), ry, SC(210), SC(36) }, "Year", FS(14.5f), W_MED, P.text2, 0);
      snprintf(yb, sizeof yb, "%d", A->dtY); d = pick_row(ID(P_LANG, 80), x + SC(24) + SC(210), ry, SC(220), yb);
      if (d) { A->dtY += d; if (A->dtY < 1978) A->dtY = 1978; if (A->dtY > 2099) A->dtY = 2099; }
      slider_n(ID(P_LANG, 82), x, ry + SC(52) + SC(4), w, "Month", &A->dtMo, 1, 12);
      slider_n(ID(P_LANG, 83), x, ry + SC(104) + SC(4), w, "Day", &A->dtD, 1, 31);
      slider_n(ID(P_LANG, 84), x, ry + SC(156) + SC(4), w, "Hour", &A->dtH, 0, 23);
      slider_n(ID(P_LANG, 85), x, ry + SC(208) + SC(4), w, "Minute", &A->dtMi, 0, 59); }
    { int by = y + SC(5 * 52 + 12) + SC(8);
      if (btn(ID(P_LANG, 86), (Rect){ x + w - SC(24) - SC(170), by, SC(170), SC(40) }, "Set the clock", I_CHECK, 1)) act(A_CLOCK, 0, NULL);
      if (btn(ID(P_LANG, 87), (Rect){ x + w - SC(24) - SC(170) - SC(12) - SC(170), by, SC(170), SC(40) }, "Read the clock", I_REFRESH, 0)) act(A_CLOCKNOW, 0, NULL); }
    y += SC(5 * 52 + 12 + 56) + SC(30);
    if (!tools_rest(4)) return y;
    heading(x, y, "Other language and region tools"); y += SC(46);
    return page_tools(P_LANG, x, y, w, 4, NULL);
}

static int page_startup(int x, int y, int w)
{
    int gap = SC(14), hw = (w - gap) / 2, i, rh = SC(66), lh;
    if (quick_tile(ID(P_STARTUP, 1), x, y, hw, SC(104), I_BAR, 0, "Top bar", "Glass, clock, login animation", -1)) act(A_BARCFG, 0, NULL);
    if (quick_tile(ID(P_STARTUP, 2), x + hw + gap, y, hw, SC(104), I_ROCKET, 1, "Launcher", "The bottom bar and its icons", -1)) act(A_LAUNCHCFG, 0, NULL);
    y += SC(104) + SC(8); section(&y, x, "Starts with the Workbench");
    if (btn(ID(P_STARTUP, 3), (Rect){ x + w - SC(130), y - SC(42), SC(130), SC(34) }, "Refresh", I_REFRESH, 3)) act(A_REFRESH, 0, NULL);
    lh = A->nstart * rh + SC(12); if (lh < SC(100)) lh = SC(100); card(x, y, w, lh, FS(16), 0);
    for (i = 0; i < A->nstart; i++)
    {   int id = ID(P_STARTUP, 100 + i), ry = y + SC(6) + i * rh, cc; float hv; char tt[100];
        cc = click((Rect){ x, ry, w, rh }, id); hv = anim(id + 500000, hovering(id) ? 1.0f : 0.0f, 16); if (hv > 0.01f) s_rrect(S, x + SC(6), ry + SC(3), w - SC(12), rh - SC(6), SC(12), with_alpha(P.text, (int)(14 * hv)));
        icon_tile(x + SC(42), ry + rh / 2.0f, SC(38), I_BOLT, i % 8); s_text_fit(tt, sizeof tt, A->startup[i], FS(15.5f), W_SEMI, w - SC(260)); s_text_c(S, (Rect){ x + SC(76), ry, w - SC(260), rh }, tt, FS(15.5f), W_SEMI, P.text, 0);
        { Rect pr = { x + w - SC(120), ry + (rh - SC(34)) / 2, SC(92), SC(34) }; if (btn(id + 200000, pr, "Run", I_PLAY, 0) || cc) { if (A->topHit == id || cc) act(A_STARTUP_RUN, i, NULL); } }
    }
    if (A->nstart == 0) s_text_c(S, (Rect){ x, y, w, lh }, "Nothing starts with the Workbench", FS(14.5f), W_MED, P.text3, 1);
    return y + lh + SC(10);
}

static void logo(float cx, float cy, float r, float t)
{   /* the real SanpOS mark (cut from the 1.1 banner); r sets the size */
    float w = r * 5.6f, h = w * sanp_logo_h / sanp_logo_w; (void)t; s_image(S, sanp_logo_px, sanp_logo_w, sanp_logo_h, cx - w / 2, cy - h / 2, w, h);
}
static int page_about(int x, int y, int w)
{
    int hh = SC(230), gap = SC(14), cols = w >= SC(700) ? 3 : 1, tw = (w - gap * (cols - 1)) / cols, th = SC(150), i; char b[120];
    float used = A->memTotMB > 0 ? 1.0f - (float)A->memFreeMB / A->memTotMB : 0, ua = anim(ID(P_ABOUT, 90), used, 4);
    card(x, y, w, hh, FS(20), 0);
    s_rrect_grad(S, x, y, w, hh, FS(20), with_alpha(P.accent, 40), with_alpha(P.accent2, 0), 160);
    logo(x + w / 2.0f, y + SC(74), SC(30), SC(10));
    s_text_c(S, (Rect){ x, y + SC(122), w, SC(40) }, "SanpOS", FS(32), W_BOLD, P.text, 1);
    s_text_c(S, (Rect){ x, y + SC(160), w, SC(24) }, "Version 1.1  \xC2\xB7  Based on AROS by Nazmerts", FS(14.5f), W_MED, P.text2, 1);
    s_text_c(S, (Rect){ x, y + SC(184), w, SC(24) }, A->version, FS(12.5f), W_REG, P.text3, 1);
    y += hh + gap;
    for (i = 0; i < 3; i++)
    {   int cx = x + (i % cols) * (tw + gap), cy = y + (i / cols) * (th + gap); card(cx, cy, tw, th, FS(16), 0);
        if (i == 0)
        {   icon_tile(cx + SC(40), cy + SC(40), SC(40), I_LAYERS, 1); s_text(S, cx + SC(72), cy + SC(46), "Memory", FS(15.5f), W_SEMI, P.text);
            snprintf(b, sizeof b, "%d MB free of %d MB", A->memFreeMB, A->memTotMB); s_text(S, cx + SC(26), cy + SC(94), b, FS(13.5f), W_MED, P.text2);
            s_rrect(S, cx + SC(26), cy + SC(110), tw - SC(52), SC(12), SC(6), with_alpha(P.text3, 70)); if (ua > 0.004f) s_rrect_grad(S, cx + SC(26), cy + SC(110), (tw - SC(52)) * ua, SC(12), SC(6), P.accent2, P.accent, 90); }
        else if (i == 1) { icon_tile(cx + SC(40), cy + SC(40), SC(40), I_MONITOR, 5); s_text(S, cx + SC(72), cy + SC(46), "Display", FS(15.5f), W_SEMI, P.text); snprintf(b, sizeof b, "%d \xC3\x97 %d", A->scrW, A->scrH); s_text(S, cx + SC(26), cy + SC(100), b, FS(24), W_BOLD, P.text); snprintf(b, sizeof b, "%d-bit colour", A->scrD); s_text(S, cx + SC(26), cy + SC(126), b, FS(13.5f), W_MED, P.text2); }
        else { icon_tile(cx + SC(40), cy + SC(40), SC(40), I_GEAR, 4); s_text(S, cx + SC(72), cy + SC(46), "System", FS(15.5f), W_SEMI, P.text); s_text(S, cx + SC(26), cy + SC(100), "AROS x86_64", FS(20), W_BOLD, P.text); snprintf(b, sizeof b, "Exec %s  \xC2\xB7  Settings 1.1", A->execver); s_text(S, cx + SC(26), cy + SC(126), b, FS(13.5f), W_MED, P.text2); }
    }
    y += ((3 + cols - 1) / cols) * (th + gap); section(&y, x, "Power");
    card(x, y, w, SC(100), FS(16), 0); s_text(S, x + SC(28), y + SC(42), "Restart or shut down", FS(15.5f), W_SEMI, P.text); s_text(S, x + SC(28), y + SC(66), "Save your work first", FS(13), W_REG, P.text3);
    if (btn(ID(P_ABOUT, 1), (Rect){ x + w - SC(330), y + SC(28), SC(150), SC(44) }, "Restart", I_RESTART, 0)) act(A_REBOOT, 0, NULL);
    if (btn(ID(P_ABOUT, 2), (Rect){ x + w - SC(168), y + SC(28), SC(150), SC(44) }, "Shut down", I_POWER, 2)) act(A_SHUTDOWN, 0, NULL);
    return y + SC(120);
}

/* ---------------------------------------------------------------- search over everything */
static const struct { const char *label, *desc, *kw; int icon, ci, type, arg; } SR[] = {
    { "Home", "Overview and quick settings", "overview start", I_HOME, 0, 0, P_HOME }, { "Personalization", "Theme, window buttons, menus", "theme look appearance", I_PALETTE, 1, 0, P_PERSONAL },
    { "Wallpapers", "Pictures, online pictures and solid colours", "background desktop picture image backdrop", I_IMAGE, 4, 0, P_WALL }, { "Pointers", "Mouse cursor sets", "cursor mouse arrow", I_POINTER, 0, 0, P_PTR },
    { "System", "All preference tools", "preferences prefs tools", I_GEAR, 7, 0, P_SYSTEM }, { "Display", "Screen size and fonts", "screen resolution font size monitor", I_MONITOR, 3, 0, P_DISPLAY },
    { "About", "Memory, screen and version", "version memory restart shutdown power", I_INFO, 5, 0, P_ABOUT },
    { "Night mode", "Dark theme for windows and apps", "dark light theme mode", I_MOON, 1, 1, 0 }, { "Classic window buttons", "AROS-style gadgets", "gadgets buttons titlebar", I_WINDOW, 0, 2, 0 },
    { "Sticky menus", "Tap the right mouse button once, then choose", "menu right button", I_MENU, 2, 3, 0 }, { "Menus under the pointer", "Menus open where the pointer is", "menu popup", I_POINTER, 3, 4, 0 },
    { "Top bar", "Glass, clock, Programs button and login animation", "topbar clock glass blur", I_BAR, 0, 5, 0 }, { "Launcher", "The bottom bar and its icons", "dock bar boingiconbar", I_ROCKET, 1, 6, 0 } };
static int page_search(int x, int y, int w)
{
    int i, n = 0, rh = SC(74), total = 0, idx[200], typ[200]; char hdr[120];
    for (i = 0; i < (int)(sizeof SR / sizeof SR[0]); i++) if (ci_has(SR[i].label, A->q) || ci_has(SR[i].desc, A->q) || ci_has(SR[i].kw, A->q)) { idx[total] = i; typ[total++] = 0; }
    for (i = 0; i < A->ntools && total < 200; i++) { const char *d; const char *nm; if (tool_embedded(A->tools[i])) continue; nm = tool_friendly(A->tools[i], &d, NULL, NULL); if (ci_has(nm, A->q) || ci_has(d, A->q) || ci_has(A->tools[i], A->q)) { idx[total] = i; typ[total++] = 1; } }
    if (total) snprintf(hdr, sizeof hdr, "%d results for \xE2\x80\x9C%s\xE2\x80\x9D", total, A->q); else snprintf(hdr, sizeof hdr, "Nothing found for \xE2\x80\x9C%s\xE2\x80\x9D", A->q);
    s_text(S, x + SC(4), y + SC(18), hdr, FS(15), W_SEMI, P.text2); y += SC(34);
    if (!total) { card(x, y, w, SC(120), FS(16), 0); s_icon(S, I_SEARCH, x + w / 2.0f, y + SC(44), FS(30), P.text3); s_text_c(S, (Rect){ x, y + SC(70), w, SC(30) }, "Try a different word, like \xE2\x80\x9Cwallpaper\xE2\x80\x9D or \xE2\x80\x9Cnetwork\xE2\x80\x9D", FS(14.5f), W_MED, P.text3, 1); return y + SC(130); }
    card(x, y, w, total * rh + SC(8), FS(16), 0); y += SC(4);
    for (n = 0; n < total; n++)
    {
        int id = ID(P_SEARCH, 100 + n), cc, ry = y + n * rh; float hv; const char *t, *d; int icon, ci, last = n == total - 1; char dd[140]; (void)last;
        cc = click((Rect){ x, ry, w, rh }, id); hv = anim(id + 500000, hovering(id) ? 1.0f : 0.0f, 16); if (hv > 0.01f) s_rrect(S, x + SC(6), ry + SC(4), w - SC(12), rh - SC(8), SC(14), with_alpha(P.text, (int)(hv * 14)));
        if (typ[n] == 0) { t = SR[idx[n]].label; d = SR[idx[n]].desc; icon = SR[idx[n]].icon; ci = SR[idx[n]].ci; } else { int cat; t = tool_friendly(A->tools[idx[n]], &d, &cat, &icon); ci = cat * 3 % 8; }
        icon_tile(x + SC(44), ry + rh / 2.0f, SC(40), icon, ci); s_text(S, x + SC(80), ry + SC(31), t, FS(15.5f), W_SEMI, P.text);
        snprintf(dd, sizeof dd, "%s%s", typ[n] == 0 ? "" : "Preferences  \xC2\xB7  ", d); s_text(S, x + SC(80), ry + SC(53), dd, FS(13), W_REG, P.text3);
        if (typ[n] == 0 && SR[idx[n]].type >= 1 && SR[idx[n]].type <= 4) { int on = SR[idx[n]].type == 1 ? A->selNight : SR[idx[n]].type == 2 ? A->classic : SR[idx[n]].type == 3 ? A->sticky : A->popup; s_text_c(S, (Rect){ x + w - SC(120), ry, SC(90), rh }, on ? "On" : "Off", FS(13.5f), W_SEMI, on ? P.accent : P.text3, 2); }
        else s_icon(S, I_CHEV_R, x + w - SC(34), ry + rh / 2.0f, FS(17), col_mix(P.text3, P.text, hv));
        if (cc)
        {
            if (typ[n] == 1) act(A_TOOL, idx[n], NULL);
            else { int t2 = SR[idx[n]].type; if (t2 == 0) app_goto(A, SR[idx[n]].arg); else if (t2 == 1) act(A_THEME, !A->selNight, NULL); else if (t2 == 2) act(A_CLASSIC, !A->classic, NULL);
                   else if (t2 == 3) { A->sticky = !A->sticky; act(A_MENUS, 0, NULL); } else if (t2 == 4) { A->popup = !A->popup; act(A_MENUS, 0, NULL); } else if (t2 == 5) act(A_BARCFG, 0, NULL); else if (t2 == 6) act(A_LAUNCHCFG, 0, NULL); }
            if (typ[n] == 0 && SR[idx[n]].type == 0) { A->qlen = 0; A->q[0] = 0; }
        }
    }
    return y + total * rh + SC(14);
}

/* ---------------------------------------------------------------- window backdrop (light + night layers) */
static void build_layer(u32 *dst, int w, int h, int night, App *a)
{
    size_t i, n = (size_t)w * h; u32 base = night ? 0xFF18181Cu : 0xFFE9E9ECu; float keep = night ? 0.66f : 0.60f;
    if (!a->wallImg || w < 8 || h < 8) { for (i = 0; i < n; i++) dst[i] = base; return; }
    {   Surf d, b; u32 *t = (u32 *)malloc(n * 4);
        if (!t) { for (i = 0; i < n; i++) dst[i] = base; return; }
        s_init(&d, dst, w, h); s_scale_cover(&d, a->wallImg, a->wallW, a->wallH);          /* the wallpaper, cover-fit to the window */
        s_init(&b, t, w, h); s_blur_into(&b, &d, w / 28 > 12 ? w / 28 : 12);               /* big soft blur */
        for (i = 0; i < n; i++) dst[i] = col_mix(t[i] | 0xFF000000u, base, keep) | 0xFF000000u;   /* pulled towards the light / dark surface so text stays readable */
        free(t); }
}
static void ensure_backdrop(App *a)
{
    if (a->bgW != a->W || a->bgH != a->H || a->bgGen != a->wallGen || !a->bgL || a->bgZ != 0)
    {
        size_t n = (size_t)a->W * a->H; free(a->bgL); free(a->bgN); free(a->bgCur);
        a->bgL = (u32 *)malloc(n * 4); a->bgN = (u32 *)malloc(n * 4); a->bgCur = (u32 *)malloc(n * 4);
        if (!a->bgL || !a->bgN || !a->bgCur) { free(a->bgL); free(a->bgN); free(a->bgCur); a->bgL = a->bgN = a->bgCur = NULL; a->bgW = a->bgH = 0; return; }
        a->bgW = a->W; a->bgH = a->H; a->bgGen = a->wallGen; a->bgZ = 0; build_layer(a->bgL, a->W, a->H, 0, a); build_layer(a->bgN, a->W, a->H, 1, a); a->pt = -1;
    }
}

/* ---------------------------------------------------------------- the window */
static const int NAVICON[NPAGES] = { I_HOME, I_PALETTE, I_IMAGE, I_POINTER, I_MONITOR, I_KEYBOARD, I_NET, I_DISK, I_GLOBE, I_GEAR, I_INFO };
static void nav_icon(int page, float cx, float cy)
{
    if (page >= 0 && page < NPAGES) s_icon(S, NAVICON[page], cx, cy, FS(24), P.accent);      /* every sidebar icon: the same simple outline style */
}
static const struct { int page, icon, ci; const char *label; } NAV[NPAGES] = {
    { P_HOME, I_HOME, 0, "Home" }, { P_PERSONAL, I_PALETTE, 1, "Personalization" }, { P_WALL, I_IMAGE, 4, "Wallpapers" }, { P_PTR, I_POINTER, 3, "Pointers" },
    { P_DISPLAY, I_MONITOR, 0, "Display" }, { P_INPUT, I_KEYBOARD, 1, "Input & Sound" }, { P_NET, I_NET, 2, "Network" }, { P_DEVICES, I_DISK, 3, "Drives & Devices" }, { P_LANG, I_GLOBE, 4, "Language & Time" },
    { P_SYSTEM, I_GEAR, 7, "All tools" }, { P_ABOUT, I_INFO, 5, "About" } };
static const char *PSUB[NPAGES + 1] = { "", "", "", "", "", "", "", "", "", "", "", "" };

static int draw_page(int p, int x, int y, int w)
{
    switch (p) { case P_HOME: return page_home(x, y, w); case P_PERSONAL: return page_personal(x, y, w); case P_WALL: return page_wall(x, y, w); case P_PTR: return page_ptr(x, y, w);
                 case P_SYSTEM: return page_system(x, y, w); case P_DISPLAY: return page_display(x, y, w); case P_INPUT: return page_input(x, y, w); case P_NET: return page_net(x, y, w); case P_DEVICES: return page_devices(x, y, w); case P_LANG: return page_lang(x, y, w); case P_STARTUP: return page_startup(x, y, w); case P_ABOUT: return page_about(x, y, w); default: return page_search(x, y, w); }
}

App *app_new(void)
{
    App *a = (App *)calloc(1, sizeof *a); if (!a) return NULL;
    a->scale = 1.0f; a->cursrc = -1; a->curkind = 0; a->wpSel = -1; a->pt = -1; a->page = P_HOME; a->prevPage = -1; a->pageAnim = 1; a->active = 0; a->wallGen = 1;
    snprintf(a->version, sizeof a->version, "SanpOS"); snprintf(a->execver, sizeof a->execver, "-");
    return a;
}
void app_free(App *a) { int i; if (!a) return; free(a->bgL); free(a->bgN); free(a->bgCur); free(a->wallImg); free(a->ptrPix); for (i = 0; i < NWP; i++) free(a->wpPix[i]); free(a); }
int app_input_mouse(App *a, int x, int y, int down)
{   /* returns 1 when the picture has to be redrawn: the hovered item changed, a button changed or something is being dragged */
    int old = a->topHit, was = a->down;
    if (down && !a->down) a->pressed = 1; if (!down && a->down) a->released = 1;
    a->mx = x; a->my = y; a->down = down; hit_recompute(a);
    return a->topHit != old || down != was || down || a->active != 0;
}
void app_input_wheel(App *a, int dy) { a->wheel += dy; }
void app_input_text(App *a, const char *u) { size_t n = strlen(a->tin), m = strlen(u); if (n + m < sizeof a->tin) memcpy(a->tin + n, u, m + 1); }
void app_input_key(App *a, int k) { if (a->nkey < 16) a->keyq[a->nkey++] = k; }
void app_toast(App *a, const char *msg, int kind) { snprintf(a->toast, sizeof a->toast, "%s", msg); a->toastT = 3.2f; a->toastKind = kind; }
void app_goto(App *a, int page)
{
    if (page == a->page) return; a->prevPage = a->page; a->page = page; a->pageAnim = 0; a->scrollT[page] = 0; a->scr[page] = 0; a->focus = 0;
}
int app_take_action(App *a, int *arg, char *str, int strn)
{
    int r = a->act; if (arg) *arg = a->actArg; if (str && strn > 0) snprintf(str, strn, "%s", a->actStr); a->act = A_NONE; return r;
}
void app_backdrop_changed(App *a) { a->wallGen++; }

/* accent colour taken from the wallpaper: the dominant saturated hue of the small wallpaper copy */
static int wacGen = -1, wacOk = 0; static float wacH, wacS;
static void rgb2hsl(float r, float g, float b, float *h, float *s, float *l)
{   float mx = fmaxf(r, fmaxf(g, b)), mn = fminf(r, fminf(g, b)), d = mx - mn; *l = (mx + mn) / 2; *s = 0; *h = 0;
    if (d > 1e-5f) { *s = d / (1 - fabsf(2 * *l - 1)); if (mx == r) *h = fmodf((g - b) / d + 6, 6); else if (mx == g) *h = (b - r) / d + 2; else *h = (r - g) / d + 4; *h *= 60; } }
static float hue2c(float p, float q, float t) { if (t < 0) t += 1; if (t > 1) t -= 1; if (t < 1 / 6.0f) return p + (q - p) * 6 * t; if (t < 0.5f) return q; if (t < 2 / 3.0f) return p + (q - p) * (2 / 3.0f - t) * 6; return p; }
static u32 hsl2argb(float h, float s, float l)
{   float q = l < 0.5f ? l * (1 + s) : l + s - l * s, p = 2 * l - q, hh = h / 360.0f;
    return 0xFF000000u | ((u32)(hue2c(p, q, hh + 1 / 3.0f) * 255 + 0.5f) << 16) | ((u32)(hue2c(p, q, hh) * 255 + 0.5f) << 8) | (u32)(hue2c(p, q, hh - 1 / 3.0f) * 255 + 0.5f); }
static void wall_accent(App *a)
{   float bin[24], best = 0; int i, n, bi = -1; float sx = 0, sy = 0, ss = 0, ww = 0;
    if (wacGen == a->wallGen) return; wacGen = a->wallGen; wacOk = 0; if (!a->wallImg) return;
    for (i = 0; i < 24; i++) bin[i] = 0; n = a->wallW * a->wallH;
    for (i = 0; i < n; i += 2) { u32 c = a->wallImg[i]; float h, s, l; rgb2hsl((c >> 16 & 255) / 255.0f, (c >> 8 & 255) / 255.0f, (c & 255) / 255.0f, &h, &s, &l);
        if (s < 0.25f || l < 0.12f || l > 0.9f) continue; { float wt = s * (1 - fabsf(2 * l - 1)); bin[(int)(h / 15) % 24] += wt; } }
    for (i = 0; i < 24; i++) { float v = bin[i] + 0.5f * (bin[(i + 1) % 24] + bin[(i + 23) % 24]); if (v > best) { best = v; bi = i; } }
    if (bi < 0 || best < n * 0.004f) return;
    for (i = 0; i < n; i += 2) { u32 c = a->wallImg[i]; float h, s, l, d; rgb2hsl((c >> 16 & 255) / 255.0f, (c >> 8 & 255) / 255.0f, (c & 255) / 255.0f, &h, &s, &l);
        if (s < 0.25f || l < 0.12f || l > 0.9f) continue; d = fabsf(h - (bi * 15 + 7.5f)); if (d > 180) d = 360 - d; if (d > 22) continue;
        { float wt = s * (1 - fabsf(2 * l - 1)); sx += cosf(h * 0.0174533f) * wt; sy += sinf(h * 0.0174533f) * wt; ss += s * wt; ww += wt; } }
    if (ww <= 0) return; wacH = atan2f(sy, sx) * 57.2958f; if (wacH < 0) wacH += 360; wacS = ss / ww; wacOk = 1;
}

int app_frame(App *a, u32 *px, int w, int h, int dt_ms)
{
    Surf surf; int sbw, mx0, cw, topH, viewY, viewH, sp, ret, i, bar; float tn;
    A = a; S = &surf; a->W = w; a->H = h; a->dt = dt_ms / 1000.0f; if (a->dt > 0.1f) a->dt = 0.1f; a->now_ms += dt_ms; a->animating = 0; a->nhits = 0;
    if (a->scale < 0.5f) a->scale = 1.0f;
    s_init(&surf, px, w, h); ensure_backdrop(a);
    /* palette blend */
    tn = anim(9, a->night ? 1.0f : 0.0f, 7); P = pal_mix(&PL, &PN, tn); wall_accent(a);
    if (wacOk)
    {   float sat = fminf(0.50f, fmaxf(0.32f, wacS)); u32 lt = hsl2argb(wacH, sat, 0.47f), nt = hsl2argb(wacH, sat, 0.68f); P.accent = col_mix(lt, nt, tn); P.accent2 = col_mix(P.accent, 0xFFFFFFFFu, 0.30f); }
    if (a->accent) P.accent = a->accent;
    if (a->bgL && a->pt != tn)
    { size_t n = (size_t)w * h, k; float t = tn; a->pt = tn; for (k = 0; k < n; k++) a->bgCur[k] = col_mix(a->bgL[k], a->bgN[k], t); }
    if (a->bgCur) { memcpy(px, a->bgCur, (size_t)w * h * 4); bgS.px = a->bgCur; bgS.w = w; bgS.h = h; bgS.cx0 = 0; bgS.cy0 = 0; bgS.cx1 = w; bgS.cy1 = h; }
    else { s_fill_rect(&surf, 0, 0, w, h, tn > 0.5f ? 0xFF101526u : 0xFFEEF2FAu); bgS = surf; }
    /* layout */
    a->forceWide = w >= SC(900); sbw = a->forceWide ? SC(262) : SC(84); a->sidebarW = sbw; mx0 = sbw + SC(30); cw = w - mx0 - SC(26); topH = SC(92);
    if (cw < SC(300)) cw = SC(300);
    /* ---- sidebar ---- */
    { int sx = 0, sy = 0, sw = sbw, sh = h, ny, k, gy, nh;
      (s_rrect_glass)(&surf, &bgS, (float)sx, (float)sy, (float)sw, (float)sh, 0, with_alpha(P.card, 150));      /* the side panel: frosted glass, edge to edge */
      for (gy = 0; gy < SC(230); gy++) s_fill_rect(&surf, sx, sy + gy, sw, 1, with_alpha(P.accent, (int)(38.0f * (1.0f - gy / (float)SC(230)) * (1.0f - gy / (float)SC(230)))));   /* a soft accent glow at the top */
      s_fill_rect(&surf, sx + sw - 1, sy, 1, sh, P.line);                                              /* divider to the content */
      s_fill_rect(&surf, sx + sw - SC(3), sy, SC(3), SC(0) + sh, with_alpha(P.accent, 22));            /* a faint accent edge */
      logo(sx + SC(44), sy + SC(40), SC(8), SC(3)); if (a->forceWide) { s_text(&surf, sx + SC(80), sy + SC(48), "SanpOS", FS(20), W_BOLD, P.text); s_text(&surf, sx + SC(81), sy + SC(66), "Settings", FS(12.5f), W_MED, P.text3); }
      ny = sy + SC(92);
      if (a->forceWide) { Rect r = { sx + SC(14), ny, sw - SC(28), SC(42) }; if (input(ID(P_SEARCH, 0), r, a->q, &a->qlen, (int)sizeof a->q, "Search settings", I_SEARCH) == 2 || 0) {} 
          if (a->qlen > 0 && a->page != P_SEARCH) app_goto(a, P_SEARCH); else if (a->qlen == 0 && a->page == P_SEARCH) app_goto(a, P_HOME); }
      else { if (click((Rect){ sx + SC(14), ny, sw - SC(28), SC(42) }, ID(P_SEARCH, 1))) { a->forceWide = 1; } s_icon(&surf, I_SEARCH, sx + sw / 2.0f, ny + SC(21), FS(19), P.text2); }
      ny += SC(58); nh = (h - ny - SC(24)) / NPAGES; if (nh > SC(54)) nh = SC(54); if (nh < SC(30)) nh = SC(30);
      { int cur = a->page == P_SEARCH ? -1 : a->page; float hy = anim(8, cur >= 0 ? ny + cur * nh : -SC(60), 14); if (cur >= 0 || hy > -SC(50)) { s_fill_rect(&surf, sx, (int)hy, sw - 1, nh - SC(4), with_alpha(P.accent, 46)); s_fill_rect(&surf, sx, (int)hy, SC(4), nh - SC(4), P.accent); } }
      for (k = 0; k < NPAGES; k++)
      {   int id = ID(P_SEARCH, 10 + k), iy = ny + k * nh; float hv; int sel = a->page == k;
          if (click((Rect){ sx, iy, sw, nh - SC(4) }, id)) { a->qlen = 0; a->q[0] = 0; app_goto(a, k); }
          hv = anim(id + 500000, hovering(id) ? 1.0f : 0.0f, 16); if (hv > 0.01f && !sel) s_fill_rect(&surf, sx, iy, sw - 1, nh - SC(4), with_alpha(P.text, (int)(14 * hv)));
          nav_icon(k, a->forceWide ? sx + SC(40) : sx + sw / 2.0f, iy + (nh - SC(4)) / 2.0f);
          if (a->forceWide) s_text_c(&surf, (Rect){ sx + SC(68), iy, sw - SC(80), nh - SC(4) }, NAV[k].label, FS(15), W_BOLD, sel ? P.text : col_mix(P.text2, P.text, hv), 0); }
      /* (no light/dark switch here: the theme is chosen in Personalization and takes place after a restart) */ }
    /* ---- header ---- */
    { const char *title = a->page == P_SEARCH ? "Search" : NAV[a->page].label; s_text(&surf, mx0, SC(56), title, FS(26), W_MED, P.text);  }
    if (a->page != P_HOME && a->forceWide == 0) {}
    /* ---- content with smooth scroll ---- */
    viewY = topH; viewH = h - viewY; sp = a->page;
    if (a->wheel && a->mx >= mx0 - SC(10)) { a->scrollT[sp] -= a->wheel * SC(70) / 1.0f; a->wheel = 0; } else a->wheel = 0;
    { float mxs = a->contentH[sp] - viewH + SC(24); if (mxs < 0) mxs = 0; if (a->scrollT[sp] > mxs) a->scrollT[sp] = mxs; if (a->scrollT[sp] < 0) a->scrollT[sp] = 0;
      { float d = a->scrollT[sp] - a->scr[sp]; if (fabsf(d) < 0.6f) a->scr[sp] = (int)a->scrollT[sp]; else { a->scr[sp] += (int)(d * (1.0f - expf(-16 * a->dt)) + (d > 0 ? 0.5f : -0.5f)); a->animating = 1; } } }
    a->pageAnim = a->pageAnim < 1 ? a->pageAnim + a->dt * 5.0f : 1; if (a->pageAnim < 1) a->animating = 1; if (a->pageAnim > 1) a->pageAnim = 1;
    { float e = 1.0f - powf(1.0f - a->pageAnim, 3.0f); int off = (int)((1.0f - e) * SC(22)); ClipSave cs = s_clip_save(&surf);
      s_clip(&surf, mx0 - SC(12), viewY, cw + SC(32), viewH); ret = draw_page(sp, mx0, viewY + SC(6) - a->scr[sp] + off, cw);
      a->contentH[sp] = (float)(ret + a->scr[sp] - viewY); s_clip_restore(&surf, cs);
      if (e < 1.0f) { for (i = 0; i < 0; i++) {} } }
    /* scrollbar */
    bar = a->contentH[sp] > viewH;
    if (bar) { float f = (float)viewH / (a->contentH[sp] + SC(24)); int th = (int)(viewH * f), ty = viewY + (int)((viewH - th) * (a->scr[sp] / (a->contentH[sp] + SC(24) - viewH))); if (th < SC(40)) th = SC(40);
               s_rrect(&surf, w - SC(11), ty, SC(5), th, SC(2.5f), with_alpha(P.text, 70)); }
    /* ---- toast ---- */
    if (a->toastT > 0)
    { float al = a->toastT < 0.4f ? a->toastT / 0.4f : 1.0f, rise = a->toastT > 3.0f ? (3.2f - a->toastT) / 0.2f : 1.0f; int tw = s_text_w(a->toast, FS(14.5f), W_SEMI) + SC(70), tx = mx0 + (cw - tw) / 2, ty = h - SC(70) + (int)((1 - rise) * SC(20));
      u32 c = a->toastKind == 2 ? P.bad : a->toastKind == 1 ? P.good : P.accent;
      s_shadow(&surf, tx, ty, tw, SC(46), SC(23), FS(20), 0, FS(8), with_alpha(0xFF000000u, (int)(90 * al))); s_rrect(&surf, tx, ty, tw, SC(46), SC(23), with_alpha(col_mix(0xFF1A2030u, 0xFF1A2030u, 0), (int)(240 * al)));
      s_circle(&surf, tx + SC(24), ty + SC(23), SC(6), with_alpha(c, (int)(255 * al))); s_text_c(&surf, (Rect){ tx + SC(40), ty, tw - SC(50), SC(46) }, a->toast, FS(14.5f), W_SEMI, with_alpha(0xFFFFFFFFu, (int)(255 * al)), 0);
      a->toastT -= a->dt; a->animating = 1; }
    if (a->wpLoading || a->toastT > 0) a->animating = 1;
    a->pressed = a->released = 0; hit_recompute(a);
    return a->animating;
}
