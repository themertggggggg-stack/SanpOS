/* wx_panel.h - SanpOS Weather: lower panel (hourly strip + 3-day forecast), themed from the Zune background. */
#ifndef WX_PANEL_H
#define WX_PANEL_H
#include "wx_core.h"
typedef struct { int x, y, w, h, id; } WxHit;
typedef struct { WxHit h[12]; int n; } WxHits;

static int wx_weekday(const char *date)       /* 0=Sunday, date = YYYY-MM-DD */
{
    static const int tt[] = { 0, 3, 2, 5, 0, 3, 5, 1, 4, 6, 2, 4 };
    int y = atoi(date), m = atoi(date + 5), d = atoi(date + 8);
    if (m < 1 || m > 12) return 0;
    if (m < 3) y--;
    return (y + y / 4 - y / 100 + y / 400 + tt[m - 1] + d) % 7;
}
static void wx_dayname(const WxDay *d, int i, char *out, int full)
{
    static const char *N[] = { "Sunday", "Monday", "Tuesday", "Wednesday", "Thursday", "Friday", "Saturday" };
    if (i == 0) { strcpy(out, "Today"); return; }
    if (!d->date[0]) { strcpy(out, "-"); return; }
    if (full) strcpy(out, N[wx_weekday(d->date)]); else { strncpy(out, N[wx_weekday(d->date)], 3); out[3] = 0; }
}
static void wx_hourlabel(int h, char *out)
{
    int hh = h % 12; if (!hh) hh = 12;
    snprintf(out, 12, "%d %s", hh, h < 12 ? "AM" : "PM");
}
static void wx_panel(Img *im, const WX *w, int useF, int sel, int hover, u32 fg, u32 bg, float t, TList *L, WxHits *H)
{
    int W = im->w, Hh = im->h, pad = 22, i; int dark = ((fg >> 16) & 255) + ((fg >> 8) & 255) + (fg & 255) > 3 * 128;
    u32 sub = wx_mix(bg, fg, 0.62f), accent = wx_acc;
    float cardA = dark ? 0.07f : 0.05f, R = 18.0f;
    int top1 = 44, foot = 36, avail = Hh - top1 - foot - 46, ch1 = avail * 44 / 100, ch2 = avail - ch1, top2, tmn = 999, tmx = -999;
    char b[80]; const WxDay *sd;
    H->n = 0; wx_glassbg(im, bg, wx_acc, dark);
    if (!w->valid || !w->nd) { wx_text(L, W / 2, Hh / 2 - 8, TF_BIG, TA_CENTER, sub, 0, "No weather data yet"); return; }
    if (sel < 0 || sel >= w->nd) sel = 0;
    sd = &w->d[sel];
    /* ---- hourly (full width) ---- */
    wx_dayname(sd, sel, b, 1);
    wx_text(L, pad, 10, TF_BIG, TA_LEFT, fg, 2, "Hourly forecast");
    wx_text(L, W - pad, 12, TF_NORMAL, TA_RIGHT, sub, 0, b);
    {
        int n = sd->nh; float gap = 10, cw;
        if (n <= 0)
        {
            wx_rrect(im, (float)pad, (float)top1, (float)(W - 2 * pad), (float)ch1, R, fg, cardA, fg, 0.12f);
            wx_text(L, W / 2, top1 + ch1 / 2 - 10, TF_NORMAL, TA_CENTER, sub, 0, "Hourly detail is available for the next 3 days");
        }
        else
        {
            cw = (W - 2 * pad - gap * (n - 1)) / n;
            wx_rrect(im, (float)pad, (float)top1, (float)(W - 2 * pad), (float)ch1, R, fg, cardA, fg, 0.12f);
            for (i = 1; i < n; i++) wx_line(im, pad + i * (cw + gap) - gap / 2, (float)top1 + 14, pad + i * (cw + gap) - gap / 2, (float)(top1 + ch1 - 14), 1.0f, fg, 0.10f);
            for (i = 0; i < n; i++)
            {
                const WxHr *h = &sd->h[i]; float x = pad + i * (cw + gap), cx = x + cw / 2; int hk = wx_kind(h->code), hr = h->hour, isday = hr >= 6 && hr < 18;
                float is = cw * 0.98f; if (is > ch1 * 0.60f) is = ch1 * 0.60f;
                
                wx_hourlabel(hr, b); wx_text(L, (int)cx, top1 + 10, TF_SMALL, TA_CENTER, sub, 0, b);
                wx_isoicon(im, wx_iso_for(hk, isday), cx, top1 + ch1 * 0.46f + 3.0f * sinf(t * 1.6f + i), is, 1.0f);
                snprintf(b, sizeof b, "%d\xB0", useF ? h->tF : h->tC); wx_text(L, (int)cx, top1 + ch1 - 50, TF_BIG, TA_CENTER, fg, 0, b);
                if (h->chance >= 10) { snprintf(b, sizeof b, "%d%%", h->chance); wx_text(L, (int)cx, top1 + ch1 - 24, TF_SMALL, TA_CENTER, accent, 0, b); }
            }
        }
    }
    /* ---- 7-day forecast (full width, one card per day) ---- */
    top2 = top1 + ch1 + 46;
    snprintf(b, sizeof b, "%d-day forecast", w->nd);
    wx_text(L, pad, top1 + ch1 + 10, TF_BIG, TA_LEFT, fg, 2, b);
    for (i = 0; i < w->nd; i++) { int lo = useF ? w->d[i].loF : w->d[i].loC, hi = useF ? w->d[i].hiF : w->d[i].hiC; if (lo < tmn) tmn = lo; if (hi > tmx) tmx = hi; }
    if (tmx <= tmn) tmx = tmn + 1;
    {
        int nd = w->nd; float gap = 10, cw = (W - 2 * pad - gap * (nd - 1)) / nd;
        for (i = 0; i < nd; i++)
        {
            const WxDay *d = &w->d[i]; float x = pad + i * (cw + gap), cx = x + cw / 2, is = cw * 0.96f; int lo = useF ? d->loF : d->loC, hi = useF ? d->hiF : d->hiC;
            int issel = (i == sel), ishov = (i == hover); float by0, by1, fy0, fy1;
            if (is > ch2 * 0.50f) is = ch2 * 0.50f;
            wx_rrect(im, x, (float)top2, cw, (float)ch2, R, issel ? accent : fg, issel ? 0.16f : (ishov ? cardA * 2.0f : cardA), issel ? accent : fg, issel ? 0.90f : 0.12f);
            wx_dayname(d, i, b, 1); wx_text(L, (int)cx, top2 + 10, TF_NORMAL, TA_CENTER, fg, 2, b); wx_clip(L, (int)cw - 12);
            wx_isoicon(im, wx_iso_for(wx_kind(d->code), 1), cx, top2 + ch2 * 0.38f + 2.5f * sinf(t * 1.6f + i * 0.7f), is, 1.0f);
            if (d->chance >= 10) { snprintf(b, sizeof b, "%d%%", d->chance); wx_text(L, (int)cx, top2 + (int)(ch2 * 0.38f + is * 0.5f) - 4, TF_SMALL, TA_CENTER, accent, 0, b); }
            /* high / low as a vertical range bar on the right edge of the card's lower half */
            snprintf(b, sizeof b, "%d\xB0", hi); wx_text(L, (int)cx - 4, top2 + ch2 - 56, TF_BIG, TA_RIGHT, fg, 0, b);
            snprintf(b, sizeof b, "%d\xB0", lo); wx_text(L, (int)cx + 4, top2 + ch2 - 52, TF_NORMAL, TA_LEFT, sub, 0, b);
            by0 = top2 + ch2 - 14.0f; by1 = by0 + 5.0f; fy0 = x + 14 + (cw - 28) * (lo - tmn) / (float)(tmx - tmn); fy1 = x + 14 + (cw - 28) * (hi - tmn) / (float)(tmx - tmn);
            if (fy1 - fy0 < 10) fy1 = fy0 + 10;
            wx_rrect(im, x + 14, by0, cw - 28, 5, 2.5f, fg, 0.18f, 0, 0);
            { int s2; for (s2 = 0; s2 < (int)(fy1 - fy0); s2 += 2) { float tt2 = (fy1 - fy0) > 1 ? s2 / (fy1 - fy0) : 0; wx_rrect(im, fy0 + s2, by0, 4, 5, 2, wx_mix(0x4DA3FF, 0xFF9A3C, tt2), 1.0f, 0, 0); } }
            (void)by1;
            if (H->n < 12) { H->h[H->n].x = (int)x; H->h[H->n].y = top2; H->h[H->n].w = (int)cw; H->h[H->n].h = ch2; H->h[H->n].id = i; H->n++; }
        }
    }
    /* ---- footer ---- */
    snprintf(b, sizeof b, "Sunrise %s    Sunset %s", w->d[0].sunrise[0] ? w->d[0].sunrise : "-", w->d[0].sunset[0] ? w->d[0].sunset : "-");
    wx_text(L, pad, Hh - 30, TF_SMALL, TA_LEFT, sub, 0, b);
    if (w->demo) snprintf(b, sizeof b, "Sample data - connect to a network and press Refresh");
    else if (w->offline) snprintf(b, sizeof b, "Offline - showing saved data from %s", w->updated[0] ? w->updated : "earlier");
    else snprintf(b, sizeof b, "Updated %s   -   wttr.in%s", w->updated[0] ? w->updated : "just now", w->nd > 3 ? " + Open-Meteo" : "");
    wx_text(L, W - pad, Hh - 30, TF_SMALL, TA_RIGHT, w->offline || w->demo ? 0xFFB347 : sub, 0, b);
}
#endif
