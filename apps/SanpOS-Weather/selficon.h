/* selficon.h - "portable app" icon: the executable carries its own icon and writes <program>.info next to itself
   the first time it runs (an AROS PNG icon is just the normal PNG followed by the selected PNG).
   Usage:  #include "selficon.h"  then call  SelfIcon_Ensure(icon_png, icon_png_len, icon_sel_png, icon_sel_png_len);  early in main(). */
#ifndef SELFICON_H
#define SELFICON_H
#ifdef __AROS__
#include <proto/dos.h>
#include <dos/dos.h>
#include <string.h>
#include <stdio.h>
static void SelfIcon_Ensure(const unsigned char *n, unsigned long nn, const unsigned char *s, unsigned long sn)
{
    char dir[256], prog[128], path[420]; BPTR pd, l, fh; STRPTR fp;
    pd = GetProgramDir(); if (!pd) return;
    if (!NameFromLock(pd, (STRPTR)dir, sizeof dir)) return;
    if (!GetProgramName((STRPTR)prog, sizeof prog)) return;
    fp = FilePart((STRPTR)prog);
    if (!fp || !*fp) return;
    snprintf(path, sizeof path, "%s", dir);
    if (!AddPart((STRPTR)path, fp, sizeof path - 6)) return;
    strncat(path, ".info", sizeof path - strlen(path) - 1);
    fh = Open((STRPTR)path, MODE_OLDFILE);
    if (fh)                                            /* already has an icon: keep it, unless it has no icOn chunk (invalid type) */
    {
        static char buf[24576]; LONG got = Read(fh, buf, sizeof buf), k, ok = 0;
        Close(fh);
        for (k = 0; k + 4 <= got; k++) if (buf[k] == 'i' && buf[k+1] == 'c' && buf[k+2] == 'O' && buf[k+3] == 'n') { ok = 1; break; }
        /* keep the icon only if it is exactly this build's icon; an older one gets replaced */
        if (ok && got >= (LONG)nn && memcmp(buf, n, nn) == 0) return;
    }
    fh = Open((STRPTR)path, MODE_NEWFILE);
    if (!fh) return;
    Write(fh, (APTR)n, (LONG)nn);
    if (s && sn) Write(fh, (APTR)s, (LONG)sn);
    Close(fh);
}
#else
#define SelfIcon_Ensure(a, b, c, d) ((void)0)
#endif
#endif
