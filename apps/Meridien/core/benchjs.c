#include "mer.h"
#ifdef __AROS__
long __stacksize = 4000000;
#endif
#include <stdio.h>
#include <stdlib.h>
#include <sys/time.h>
static double ms(void) { struct timeval t; gettimeofday(&t, NULL); return t.tv_sec * 1000.0 + t.tv_usec / 1000.0; }
int main(void)
{
    static const Plat P = { mer_text_width, mer_draw_text, mer_font_height };
    const char *h = "<html><body><div id=root></div><script>"
      "var t0=performance.now();"
      "function fib(n){return n<2?n:fib(n-1)+fib(n-2)}"
      "var f=fib(27);var t1=performance.now();"
      "var root=document.getElementById('root');"
      "for(var i=0;i<10000;i++){var d=document.createElement('div');d.className='row';d.textContent='item '+i;var s=document.createElement('span');s.setAttribute('data-i',i);d.appendChild(s);root.appendChild(d);}"
      "var t2=performance.now();"
      "var n=document.querySelectorAll('div.row').length;var t3=performance.now();"
      "var a=[];for(var i=0;i<300000;i++)a.push({k:i,v:'x'+i});a.sort(function(x,y){return y.k-x.k});var j=JSON.stringify(a.slice(0,20000)).length;var t4=performance.now();"
      "console.log('fib27='+f+' '+(t1-t0).toFixed(0)+'ms | 10k DOM nodes '+(t2-t1).toFixed(0)+'ms | qsa('+n+') '+(t3-t2).toFixed(0)+'ms | 300k objs+sort+json '+(t4-t3).toFixed(0)+'ms');"
      "</script></body></html>";
    double t0 = ms(), t1, t2; Doc *d = doc_load(h, strlen(h), 1280, &P);
    snprintf(d->url, sizeof d->url, "http://localhost/");
    js_init(d, NULL); t1 = ms(); js_run_page_scripts(d); t2 = ms();
    printf("js_init %.1f ms, scripts %.1f ms\n%s", t1 - t0, t2 - t1, d->console ? d->console : "");
    t0 = ms(); doc_restyle(d, 1280); printf("restyle+layout after 10k nodes: %.1f ms\n", ms() - t0);
    return 0;
}
