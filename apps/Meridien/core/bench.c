#include "mer.h"
#ifdef __AROS__
long __stacksize = 4000000;
#endif
#include <stdio.h>
#include <stdlib.h>
#define OUT stdout
#include <sys/time.h>
#ifdef __AROS__
#include <proto/exec.h>
#endif
static double ms(void) { struct timeval t; gettimeofday(&t, NULL); return t.tv_sec * 1000.0 + t.tv_usec / 1000.0; }
#ifdef __AROS__
static long long base_mem;
static long rss(void) { return (long)((base_mem - (long long)AvailMem(MEMF_ANY)) / 1024); }
#else
#include <sys/resource.h>
static long rss(void) { struct rusage r; getrusage(RUSAGE_SELF, &r); return r.ru_maxrss; }
#endif
static char *gen(int n, size_t *len)
{
    size_t cap = (size_t)n * 400 + 4096, l = 0; char *b = (char *)malloc(cap); int i;
    l += (size_t)sprintf(b + l, "<!doctype html><html><head><title>bench</title><style>body{font-family:sans-serif;margin:0}.nav{display:flex;gap:12px;padding:10px;background:#123}.card{background:#fff;border:1px solid #ddd;margin:8px;padding:10px}.card h3{margin:0 0 6px;color:#06c}.grid{display:grid;grid-template-columns:repeat(3,1fr);gap:8px}.row{display:flex;gap:8px;align-items:center}a{color:#05c}p{margin:4px 0}</style></head><body><div class=nav><a href=/>Home</a><a href=/b>News</a><a href=/c>Video</a></div><div class=grid>");
    for (i = 0; i < n; i++) l += (size_t)sprintf(b + l, "<div class=card><h3>Article %d headline here</h3><p>Lorem ipsum dolor sit amet, <b>consectetur</b> adipiscing elit, <a href=\"/a/%d\">read more</a> sed do eiusmod tempor incididunt ut labore.</p><div class=row><span>by author</span><span>5 min</span><button>Save</button></div></div>\n", i, i);
    l += (size_t)sprintf(b + l, "</div></body></html>"); *len = l; return b;
}
int main(void)
{
    static const Plat P = { mer_text_width, mer_draw_text, mer_font_height };
    int sizes[] = { 100, 1000, 5000, 20000 }, k;
#ifdef __AROS__
    base_mem = (long long)AvailMem(MEMF_ANY);
#endif
    u32 *px = (u32 *)malloc(1280 * 720 * 4);
    printf("%-8s %8s %8s %8s %8s %8s %8s %8s\n", "cards", "html KB", "load ms", "resize", "paint", "paint2", "ops", "RSS MB");
    for (k = 0; k < 4; k++)
    {
        size_t len; char *h = gen(sizes[k], &len); double t0, t1, t2, t3, t4; Doc *d;
        t0 = ms(); d = doc_load(h, len, 1280, &P); t1 = ms();
        doc_relayout(d, 1000); t2 = ms();
        doc_paint(d, px, 1280, 720, 0); t3 = ms();
        doc_paint(d, px, 1280, 720, 2000); t4 = ms();
        printf("%-8d %8zu %8.1f %8.1f %8.2f %8.2f %8d %8.1f\n", sizes[k], len / 1024, t1 - t0, t2 - t1, t3 - t2, t4 - t3, d->nops, rss() / 1024.0);
        doc_free(d); free(h);
    }
    return 0;
}
