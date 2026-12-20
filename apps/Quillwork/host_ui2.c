#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "gfx.h"
#include "parch.h"
#include "pui.h"
extern unsigned char *G_Buf;
void G_Busy(int on){} void G_IconShadow(int d){} void G_Present(int m){}
static int AskSave(char*p,int n,const char*s){ strcpy(p,"/tmp/pa_test.rtf"); return 1; }
static int AskOpen(char*p,int n){ strcpy(p,"/tmp/pa_test.rtf"); return 1; }
static void Type(const char*s){ for(;*s;s++){ if(*s=='\n') UI_Key(K_ENTER,0,0); else UI_Key(0,(unsigned char)*s,0);} }
int main(){
  UI_AskSave=AskSave; UI_AskOpen=AskOpen;
  UI_Init(1000,700,NULL);
  UI_Key(0,'b',Q_CTRL); Type("Bold first\n"); UI_Key(0,'b',Q_CTRL);
  UI_Key(0,'l',Q_CTRL); /* bullets via menu: Format > Bullet */
  Type("caf\xe9 \xfc\n"); 
  for(int i=0;i<300;i++){ Type("lots of text to scroll the view past the bottom "); if(i%5==0) UI_Key(K_ENTER,0,0); }
  for(int i=0;i<40;i++){ UI_Wheel(10,10,1); UI_Draw(); }
  UI_Key(0,'s',Q_CTRL); UI_Draw();
  UI_Key(0,'n',Q_CTRL); UI_Draw();     /* saved so no dialog */
  UI_Key(0,'o',Q_CTRL); UI_Draw();
  UI_Key(0,'a',Q_CTRL); UI_Key(0,'c',Q_CTRL); UI_Key(K_END,0,Q_CTRL); UI_Key(0,'v',Q_CTRL); UI_Draw();
  UI_Key(0,'z',Q_CTRL); UI_Key(0,'z',Q_CTRL); UI_Draw();
  UI_Key(0,'h',Q_CTRL); UI_Key(0,'t',0); UI_Draw(); UI_Key(K_ESC,0,0);
  for(int i=0;i<200;i++){ UI_MouseDown(100+i,100+i%300,0,0); UI_MouseMove(300,400); UI_MouseUp(300,400,0); UI_Draw(); }
  for(int m=0;m<5;m++){ UI_MouseDown(20+m*50,10,0,0); UI_MouseUp(20+m*50,10,0); UI_Draw(); UI_Key(K_DOWN,0,0); UI_Key(K_ENTER,0,0); UI_Draw(); }
  UI_Resize(500,300); UI_Draw(); UI_Resize(1200,800); UI_Draw();
  puts(UI_Title());
  UI_Shutdown(); puts("done"); return 0; }
