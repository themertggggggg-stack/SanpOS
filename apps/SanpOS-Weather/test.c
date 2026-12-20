#include "wx_panel.h"
static void ppm(const char *fn, Img *im){ FILE*f=fopen(fn,"wb"); int i; fprintf(f,"P6\n%d %d\n255\n",im->w,im->h); for(i=0;i<im->w*im->h;i++){unsigned c=im->p[i]; fputc(c>>16,f);fputc(c>>8,f);fputc(c,f);} fclose(f);}
int main(int argc,char**argv){
  int kind=atoi(argv[1]), day=atoi(argv[2]), dark=atoi(argv[3]); const char*out=argv[4]; (void)argc;
  int W=1000,HH=400,PH=520; WX w; Scene s; Img h,p; static TList L1,L2; WxHits H; int i; char fn[200];
  wx_demo(&w,kind); h.w=W;h.h=HH;h.p=malloc(W*HH*4); p.w=W;p.h=PH;p.p=malloc(W*PH*4);
  sc_init(&s,W,HH,kind,day); for(i=0;i<90;i++) sc_step(&s,0.05f);
  L1.n=0; sc_render(&s,&h,&w,0,&L1); wx_draw_list(&h,&L1,0,0);
  for(i=0;i<W*PH;i++) p.p[i]= dark?0x1E1F24:0xF2F2F5;
  L2.n=0; wx_panel(&p,&w,0,1,-1,dark?0xF0F0F4:0x1C1C20,dark?0x1E1F24:0xF2F2F5,1.0f,&L2,&H); wx_draw_list(&p,&L2,0,0);
  snprintf(fn,sizeof fn,"%s_hero.ppm",out); ppm(fn,&h); snprintf(fn,sizeof fn,"%s_panel.ppm",out); ppm(fn,&p); return 0; }
