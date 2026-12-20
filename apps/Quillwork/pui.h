/* pui.h - Quillwork user interface (portable: draws into the gfx frame buffer, gets events from the platform layer) */
#ifndef PUI_H
#define PUI_H
enum { K_NONE = 0, K_UP = 1, K_DOWN, K_LEFT, K_RIGHT, K_HOME, K_END, K_PGUP, K_PGDN, K_ENTER, K_ESC, K_BACKSPACE, K_DEL, K_TAB, K_INS };
#define Q_SHIFT 1
#define Q_CTRL  2
#define Q_ALT   4

void  UI_Init(int w, int h, const char *openPath);
void  UI_Shutdown(void);
void  UI_Resize(int w, int h);
void  UI_Draw(void);
int   UI_Dirty(void);
void  UI_MouseMove(int x, int y);
void  UI_MouseDown(int x, int y, int button, int qual);
void  UI_MouseUp(int x, int y, int button);
void  UI_Wheel(int x, int y, int dir);
void  UI_Key(int key, int ch, int qual);       /* key: K_*, or ch = a character (Latin-1) typed; ctrl combinations arrive as the plain letter with Q_CTRL */
void  UI_Tick(void);                           /* ~10 times a second */
void  UI_PollMode(void);                       /* re-read the system dark/light mode */
int   UI_TryClose(void);                       /* window close gadget: 1 = quit now, 0 = a question is showing */
int   UI_WantsQuit(void);
const char *UI_Title(void);
void  UI_OpenPath(const char *path);          /* open a file (from the command line or a Workbench drop) */

/* platform hooks (set by main_aros.c; may be NULL on the host) */
extern int (*UI_AskOpen)(char *path, int n);                         /* file requester; 1 = a path was chosen */
extern int (*UI_AskSave)(char *path, int n, const char *suggest);    /* file requester; 1 = chosen */
extern int (*Plat_IsDark)(void);
#endif
