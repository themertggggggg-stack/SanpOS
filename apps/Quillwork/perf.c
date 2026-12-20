#include <stdio.h>
#include <string.h>
#include <time.h>
#include "gfx.h"
#include "parch.h"
#include "pui.h"
void G_Busy(int on){} void G_IconShadow(int d){} void G_Present(int m){}
static double now(){struct timespec t;clock_gettime(CLOCK_MONOTONIC,&t);return t.tv_sec*1e3+t.tv_nsec/1e6;}
int main(){
  UI_Init(1100,720,NULL);
  for(int i=0;i<6000;i++){ const char*s="The quick brown fox jumps over the lazy dog and keeps going for a while. "; for(;*s;s++) UI_Key(0,*s,0); if(i%6==5) UI_Key(K_ENTER,0,0);} 
  UI_Key(K_HOME,0,Q_CTRL); for(int i=0;i<3000;i++) UI_Key(K_DOWN,0,0);
  double t=now(); for(int i=0;i<200;i++){ UI_Key(0,'x',0); UI_Draw(); } double dt=(now()-t)/200;
  printf("type+draw in a ~%d char doc: %.2f ms/key\n",6000*75,dt);
  t=now(); for(int i=0;i<100;i++){ UI_Draw(); } printf("draw only: %.2f ms\n",(now()-t)/100);
  t=now(); for(int i=0;i<100;i++){ UI_Wheel(10,10,1); UI_Draw(); } printf("scroll+draw: %.2f ms\n",(now()-t)/100);
  return 0;}
