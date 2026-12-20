#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "gfx.h"
#include "parch.h"
#include "pui.h"
extern unsigned char *G_Buf;
void G_Busy(int on){(void)on;} void G_IconShadow(int d){(void)d;}
void G_Present(int more){(void)more;}
static char *clip=NULL;
static void CSet(const char*s,int n){free(clip);clip=malloc(n+1);memcpy(clip,s,n);clip[n]=0;}
static char *CGet(int*n){ if(!clip) return NULL; *n=(int)strlen(clip); char*c=malloc(*n+1); strcpy(c,clip); return c; }
static int dk=0; static int IsDark(void){return dk;}
static void Shot(const char*name){ UI_Draw(); FILE*f=fopen(name,"wb"); fprintf(f,"P6\n%d %d\n255\n",G_W(),G_H()); fwrite(G_Buf,3,(size_t)G_W()*G_H(),f); fclose(f);}
static void Type(const char*s){ for(;*s;s++){ if(*s=='\n') UI_Key(K_ENTER,0,0); else UI_Key(0,(unsigned char)*s,0);} }
int main(int argc,char**argv){
  Plat_ClipSet=CSet; Plat_ClipGet=CGet; Plat_IsDark=IsDark;
  UI_Init(1100,720,NULL);
  UI_Key(0,'b',Q_CTRL); UI_Key(0,'e',Q_CTRL);
  Type("Welcome to Quillwork\n");
  UI_Key(0,'b',Q_CTRL); UI_Key(0,'l',Q_CTRL);
  Type("A tidy rich text editor for SanpOS. Select text and use the toolbar to change the font, size, colour and alignment. ");
  Type("Typing stays smooth because only the paragraph you edit is laid out again.\n");
  Type("A second paragraph with a longer run of words to show how wrapping behaves when the window is resized, including hyphen-ated words and tabs:\tdone.\n");
  UI_Key(0,'a',Q_CTRL); /* select all then select first line */
  UI_Key(K_HOME,0,Q_CTRL);
  UI_Key(K_END,0,Q_SHIFT);
  UI_Key(0,'b',Q_CTRL); /* bold off (selection was bold) */
  UI_Key(0,'b',Q_CTRL);
  Shot("ui_light.ppm");
  /* menus + dark */
  dk=1; UI_PollMode(); UI_MouseDown(60,10,0,0); UI_MouseUp(60,10,0); Shot("ui_dark_menu.ppm");
  UI_Key(K_ESC,0,0);
  UI_Key(0,'f',Q_CTRL); Type("rich"); Shot("ui_dark_find.ppm");
  dk=0; UI_PollMode(); UI_Key(K_ESC,0,0);
  UI_MouseDown(300,60,0,0); UI_MouseUp(300,60,0); /* hover somewhere in toolbar? colour menu */
  Shot("ui_light2.ppm");
  return 0; }
