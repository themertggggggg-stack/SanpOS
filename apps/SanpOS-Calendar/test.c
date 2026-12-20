#include "cal_core.h"
static void ppm(const char *fn, Img *im){ FILE*f=fopen(fn,"wb"); int i; fprintf(f,"P6\n%d %d\n255\n",im->w,im->h); for(i=0;i<im->w*im->h;i++){unsigned c=im->p[i]; fputc(c>>16,f);fputc(c>>8,f);fputc(c>>0,f);} fclose(f);}
static TList L; static CHits H; static CStore S;
int main(int argc,char**argv){ int mode=atoi(argv[1]),dark=atoi(argv[2]); const char*out=argv[3]; Img im,big; CView v; (void)argc;
 int W=1240,HH=840; int lw=(int)(W/C_UI), lh=(int)(HH/C_UI);
 int today=c_serial(2026,11,15); c_demo(&S,today); im.w=lw; im.h=lh; im.p=malloc(lw*lh*4); big.w=W; big.h=HH; big.p=malloc(W*HH*4);
 v.dark=dark; v.fg=dark?0xF0F0F4:0x1C1C20; v.bg=dark?0x1E1F24:0xF6F6F8; v.sub=wx_mix(v.bg,v.fg,0.55f); v.today=today; v.nowmin=11*60+20; v.sel=today+1; v.dispDay=today; v.firstDow=0;
 c_render(&im,&S,&v,mode,&L,&H); c_upscale(&im,&big); wx_faces=WXFACES_L; wx_draw_list_s(&big,&L,C_UI); { char fn[200]; snprintf(fn,sizeof fn,"%s.ppm",out); ppm(fn,&big);} return 0; }
