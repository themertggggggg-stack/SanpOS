#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "parch.h"
static int fails=0;
#define CHECK(c,msg) do{ if(!(c)){ printf("FAIL: %s (line %d)\n",msg,__LINE__); fails++; } }while(0)

static int LayEq(const Lay*a,const Lay*b){
  if(a->n!=b->n) return 0; if(a->totalH!=b->totalH) return 0;
  for(int i=0;i<a->n;i++){ const Line*x=&a->l[i],*y=&b->l[i];
    if(x->s!=y->s||x->e!=y->e||x->y!=y->y||x->h!=y->h||x->first!=y->first||x->last!=y->last) return 0; }
  return 1; }

static unsigned rs=12345; static unsigned rnd(void){ rs=rs*1664525u+1013904223u; return rs>>8; }

static void test_layout_and_undo(void){
  Ed e; Ed_Init(&e); Ed_Resize(&e,420,300);
  const char *words[]={"alpha","beta","gamma","delta","epsilon","zeta","eta","theta","iota","kappa","lambda","mu"};
  /* snapshot function */
  int steps=600;
  for(int s=0;s<steps;s++){
    int len=Doc_Len(&e.d); int op=rnd()%10;
    if(op<5){ /* type a word or newline at random place */
      Ed_SetCaret(&e,rnd()%(len+1),0,0);
      if(rnd()%6==0) Ed_InsertNewline(&e);
      else { const char*w=words[rnd()%12]; u32 c[16]; int n=0; for(;w[n];n++) c[n]=w[n]; c[n++]=' '; Ed_InsertChars(&e,c,n,0); }
    } else if(op<7 && len>0){ int a=rnd()%len, b=a+rnd()%12; if(b>len) b=len; Ed_SetCaret(&e,a,0,0); Ed_SetCaret(&e,b,1,0); Ed_Backspace(&e,0); }
    else if(op==7 && len>0){ int a=rnd()%len, b=a+1+rnd()%30; if(b>len) b=len; Ed_SetCaret(&e,a,0,0); Ed_SetCaret(&e,b,1,0); Ed_ToggleFlag(&e,rnd()%2?FM_BOLD:FM_ITALIC); if(rnd()%3==0) Ed_SetSize(&e,8+rnd()%30); }
    else if(op==8 && len>0){ int a=rnd()%len; Ed_SetCaret(&e,a,0,0); int w=rnd()%4; if(w==0) Ed_SetAlign(&e,rnd()%3); else if(w==1) Ed_ToggleBullet(&e); else if(w==2) Ed_Indent(&e,1); else Ed_Indent(&e,-1); }
    else { if(rnd()%2) Ed_Undo(&e); else Ed_Redo(&e); }
    Lay fresh; Lay_Init(&fresh); Lay_All(&fresh,&e.d,e.zoom,e.viewW-2*MARGIN_X);
    if(!LayEq(&e.L,&fresh)){ printf("layout mismatch at step %d op %d (n=%d vs %d)\n",s,op,e.L.n,fresh.n); fails++; Lay_Free(&fresh); break; }
    Lay_Free(&fresh);
    /* the end mark must survive */
    if(e.d.c[e.d.n-1]!=10){ printf("end mark lost\n"); fails++; break; }
  }
  /* undo everything: must give the empty document */
  int guard=0; while(e.upos>0 && guard++<100000) Ed_Undo(&e);
  CHECK(Doc_Len(&e.d)==0,"undo to empty");
  { Lay fresh; Lay_Init(&fresh); Lay_All(&fresh,&e.d,e.zoom,e.viewW-2*MARGIN_X); CHECK(LayEq(&e.L,&fresh),"layout after full undo"); Lay_Free(&fresh); }
  Ed_Free(&e);
}

static int DocEq(const Doc*a,const Doc*b,int cmpFmt){
  if(a->n!=b->n) return 0;
  for(int i=0;i<a->n;i++){
    if(a->c[i]!=b->c[i]) return 0;
    u32 fa=a->f[i], fb=b->f[i];
    if(cmpFmt){ if((fa&~(0xFFu<<16))!=(fb&~(0xFFu<<16))) return 0; if(Doc_ColorRGB(a,FM_COL(fa))!=Doc_ColorRGB(b,FM_COL(fb))) return 0; }
    if(a->c[i]==10 && a->p[i]!=b->p[i]) return 0; }
  return 1; }

static void test_rtf(void){
  Ed e; Ed_Init(&e); Ed_Resize(&e,500,300);
  const char *txt="Title line\nBody text with \xC3\xA9 accents, \"quotes\", {braces} and \\backslash\n\tTabbed line\nA bullet\nLast para";
  Ed_PastePlain(&e,txt,(int)strlen(txt));
  /* format: title big bold centred; coloured word; mono; bullet */
  Ed_SetCaret(&e,0,0,0); Ed_SetCaret(&e,10,1,0); Ed_ToggleFlag(&e,FM_BOLD); Ed_SetSize(&e,24); Ed_SetAlign(&e,1);
  int col=Doc_Color(&e.d,0xC03020); Ed_SetCaret(&e,18,0,0); Ed_SetCaret(&e,22,1,0); Ed_SetColor(&e,col); Ed_ToggleFlag(&e,FM_UNDER); Ed_ToggleFlag(&e,FM_STRIKE);
  Ed_SetCaret(&e,25,0,0); Ed_SetCaret(&e,29,1,0); Ed_SetFamily(&e,FAM_MONO); Ed_ToggleFlag(&e,FM_ITALIC);
  int p=Doc_Len(&e.d)-9; Ed_SetCaret(&e,p-5,0,0); Ed_ToggleBullet(&e); Ed_Indent(&e,1);
  size_t n; char*r=Rtf_Save(&e.d,&n);
  CHECK(Rtf_Is(r,n),"saved rtf recognised");
  Doc d2; Doc_Init(&d2); int rc=Rtf_Load(&d2,r,n);
  CHECK(rc==0,"rtf load rc");
  if(!DocEq(&e.d,&d2,1)){ printf("RTF roundtrip differs. orig n=%d new n=%d\n",e.d.n,d2.n);
    for(int i=0;i<e.d.n&&i<d2.n;i++){ if(e.d.c[i]!=d2.c[i]||(e.d.f[i]&0xFFFF)!=(d2.f[i]&0xFFFF)||(e.d.c[i]==10&&e.d.p[i]!=d2.p[i])){ printf(" first diff at %d: c %u/%u f %x/%x p %u/%u\n",i,e.d.c[i],d2.c[i],e.d.f[i],d2.f[i],e.d.p[i],d2.p[i]); break; } }
    fails++; }
  /* second generation must be byte-identical */
  size_t n2; char*r2=Rtf_Save(&d2,&n2); CHECK(n2==n && !memcmp(r,r2,n),"rtf second generation identical");
  free(r2); free(r); Doc_Free(&d2); Ed_Free(&e);
  /* a Word-style file */
  const char *w="{\\rtf1\\ansi\\ansicpg1252\\deff0\\nouicompat\\deflang1033{\\fonttbl{\\f0\\fnil\\fcharset0 Calibri;}{\\f1\\fnil\\fcharset0 Times New Roman;}}\n{\\*\\generator Riched20 10.0.22621}\\viewkind4\\uc1 \n\\pard\\sa200\\sl276\\slmult1\\f0\\fs22\\lang9 Hello \\b bold\\b0  and \\i italic\\i0\\par\n\\pard\\li720 Indented \\f1 serif \\u8364?\\'e9\\par\n{\\pntext\\f2\\'B7\\tab}{\\*\\pn\\pnlvlblt\\pnf2\\pnindent0{\\pntxtb\\'B7}}\\fi-360\\li720 Item one\\par\n\\pard\\qr Right aligned\\par\n}";
  Doc d3; Doc_Init(&d3); rc=Rtf_Load(&d3,w,strlen(w)); CHECK(rc==0,"word rtf load");
  char flat[256]; int k=0; for(int i=0;i<d3.n;i++) flat[k++]= d3.c[i]<128?(char)d3.c[i]:'#'; flat[k]=0;
  CHECK(strcmp(flat,"Hello bold and italic\nIndented serif ##\nItem one\nRight aligned\n")==0,"word rtf text");
  if(strcmp(flat,"Hello bold and italic\nIndented serif ##\nItem one\nRight aligned\n")) printf("  got: [%s]\n",flat);
  CHECK(d3.c[6]=='b' && (d3.f[6]&FM_BOLD),"bold run"); CHECK(!(d3.f[10]&FM_BOLD),"bold ended");
  CHECK(FM_SIZE(d3.f[0])==11,"size 11");
  { int m1=0; for(int i=0;i<d3.n;i++) if(d3.c[i]==10){ m1++; if(m1==2) CHECK(PP_IND(d3.p[i])==1 && !(d3.p[i]&PP_BULLET),"indent para"); if(m1==3) CHECK((d3.p[i]&PP_BULLET) && PP_IND(d3.p[i])==0,"bullet para"); if(m1==4) CHECK(PP_ALIGN(d3.p[i])==2,"right aligned"); } }
  { int i=0; while(d3.c[i]!='s'||d3.c[i+1]!='e') i++; CHECK(FM_FAM(d3.f[i])==FAM_SERIF,"serif font from Times New Roman"); }
  Doc_Free(&d3);
}

static void test_txt(void){
  Doc d; Doc_Init(&d);
  const char *s="line one\r\nline two\r\n\r\nlast \xC3\xA9";
  Txt_Load(&d,s,strlen(s),FM_DEFAULT);
  CHECK(d.c[d.n-2]==0xE9,"utf8 decoded"); CHECK(d.enc==0,"enc utf8");
  size_t n; char*o=Txt_Save(&d,&n); CHECK(!strcmp(o,"line one\nline two\n\nlast \xC3\xA9\n"),"txt save"); free(o); Doc_Reset(&d);
  const char *l="caf\xE9 \x93q\x94\n"; Txt_Load(&d,l,strlen(l),FM_DEFAULT);
  CHECK(d.enc==1,"enc latin1"); CHECK(d.c[3]==0xE9 && d.c[5]==0x201C,"cp1252 mapped");
  CHECK(d.n==9,"trailing newline becomes the end mark");
  Doc_Free(&d);
}

static void test_find(void){
  Ed e; Ed_Init(&e); Ed_Resize(&e,500,300);
  const char*t="The cat and the Cat and THE CAT"; Ed_PastePlain(&e,t,(int)strlen(t));
  strcpy(e.findS,"cat"); strcpy(e.replS,"dog"); Ed_SetCaret(&e,0,0,0);
  CHECK(Ed_Find(&e,1,1),"find 1"); int a,b; Ed_Sel(&e,&a,&b); CHECK(a==4&&b==7,"find pos");
  CHECK(Ed_Find(&e,1,1),"find 2"); Ed_Sel(&e,&a,&b); CHECK(a==16,"second");
  e.matchCase=1; Ed_SetCaret(&e,0,0,0); Ed_Find(&e,1,1); Ed_Sel(&e,&a,&b); CHECK(a==4,"case sensitive first");
  Ed_Find(&e,1,1); Ed_Sel(&e,&a,&b); CHECK(a==4,"case sensitive wraps (only one match)");
  e.matchCase=0; int n=Ed_ReplaceAll(&e); CHECK(n==3,"replace all count");
  char flat[128]; int k=0; for(int i=0;i<Doc_Len(&e.d);i++) flat[k++]=(char)e.d.c[i]; flat[k]=0;
  CHECK(!strcmp(flat,"The dog and the dog and THE dog"),"replace all text"); if(strcmp(flat,"The dog and the dog and THE dog")) printf("  got [%s]\n",flat);
  Ed_Undo(&e); k=0; for(int i=0;i<Doc_Len(&e.d);i++) flat[k++]=(char)e.d.c[i]; flat[k]=0; CHECK(!strcmp(flat,t),"replace all undone in one step");
  Ed_Free(&e);
}

static void test_edit_misc(void){
  Ed e; Ed_Init(&e); Ed_Resize(&e,300,200);
  u32 c[]={'a','b','c'}; Ed_InsertChars(&e,c,1,1); Ed_InsertChars(&e,c+1,1,1); Ed_InsertChars(&e,c+2,1,1);
  CHECK(e.nu==1,"typing merges into one undo step");
  Ed_Undo(&e); CHECK(Doc_Len(&e.d)==0,"undo typing run"); Ed_Redo(&e); CHECK(Doc_Len(&e.d)==3,"redo typing run");
  Ed_Backspace(&e,0); Ed_Backspace(&e,0); CHECK(Doc_Len(&e.d)==1,"two backspaces"); CHECK(e.nu==2,"backspaces merge"); Ed_Undo(&e); CHECK(Doc_Len(&e.d)==3,"undo backspaces");
  /* pending format */
  Ed_SetCaret(&e,3,0,0); Ed_ToggleFlag(&e,FM_BOLD); u32 x='d'; Ed_InsertChars(&e,&x,1,1); CHECK(e.d.f[3]&FM_BOLD,"typed char bold via pending format"); CHECK(!(e.d.f[2]&FM_BOLD),"previous char unchanged");
  /* newline at end then caret in empty paragraph */
  Ed_InsertNewline(&e); CHECK(Doc_Len(&e.d)==5,"newline added"); 
  { Lay f; Lay_Init(&f); Lay_All(&f,&e.d,e.zoom,e.viewW-2*MARGIN_X); CHECK(LayEq(&e.L,&f),"layout after newline"); Lay_Free(&f); }
  /* word wrap: long text produces several lines */
  Ed e2; Ed_Init(&e2); Ed_Resize(&e2,260,200);
  const char*lt="the quick brown fox jumps over the lazy dog and keeps running through the forest until night"; Ed_PastePlain(&e2,lt,(int)strlen(lt));
  CHECK(e2.L.n>=3,"wraps into lines"); 
  for(int i=0;i<e2.L.n;i++){ CHECK(e2.L.l[i].w<=e2.L.width+1,"line fits"); }
  /* hit test round trip */
  for(int pos=0; pos<=Doc_Len(&e2.d); pos++){ int up=0; int li=Lay_LineOf(&e2.L,pos,0); float x=Lay_X(&e2.L,&e2.d,li,pos), y=e2.L.l[li].y+e2.L.l[li].h/2.0f; int h=Lay_Hit(&e2.L,&e2.d,x+0.5f,y,&up); if(h!=pos){ printf("hit mismatch pos %d -> %d\n",pos,h); fails++; break; } }
  Ed_Free(&e); Ed_Free(&e2);
}

int main(void){
  test_layout_and_undo(); test_rtf(); test_txt(); test_find(); test_edit_misc();
  printf(fails?"%d FAILURES\n":"ALL OK\n",fails); return fails?1:0; }
