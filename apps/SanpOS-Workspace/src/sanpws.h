/* sanpws.h - SanpOS "My Workspace" helpers for apps.  Include after the dos/asl headers.
   SanpFileDialog() opens the SanpSave window (starts in My Workspace); if SanpSave is not installed it
   falls back to the normal ASL requester, also starting in My Workspace. */
#ifndef SANPWS_H
#define SANPWS_H
#include <dos/dostags.h>
#include <libraries/asl.h>
#include <proto/asl.h>
#include <string.h>
#include <stdio.h>

static void SanpWsPath(char *out, int n)
{
    if (GetVar((STRPTR)"SanpOS/Workspace", (STRPTR)out, n, 0) <= 0) {
        BPTR l = Lock((STRPTR)"SYS:My Workspace", SHARED_LOCK);
        if (l) { UnLock(l); strncpy(out, "SYS:My Workspace", n - 1); }
        else {
            l = Lock((STRPTR)"SYS:Desktop/My Workspace", SHARED_LOCK);
            if (l) { UnLock(l); strncpy(out, "SYS:Desktop/My Workspace", n - 1); } else strncpy(out, "SYS:My Workspace", n - 1);
        }
        out[n - 1] = 0;
    }
}
static int SanpFileDialog(int save, const char *defname, const char *defext, char *out, int outn)
{
    char ws[400], cmd[900], nm[200]; BPTR l; int i, j = 0;
    for (i = 0; defname && defname[i] && j < (int)sizeof nm - 1; i++) if (defname[i] != '"') nm[j++] = defname[i];
    nm[j] = 0;
    l = Lock((STRPTR)"SYS:Utilities/SanpSave", SHARED_LOCK);
    if (l) {
        long rc;
        UnLock(l);
        { BPTR old = Lock((STRPTR)"T:SanpSave.out", SHARED_LOCK); if (old) { UnLock(old); DeleteFile((STRPTR)"T:SanpSave.out"); } }
        snprintf(cmd, sizeof cmd, "SYS:Utilities/SanpSave %s NAME \"%s\" EXT \"%s\" TO T:SanpSave.out", save ? "SAVE" : "OPEN", nm, defext ? defext : "");
        rc = SystemTags((STRPTR)cmd, TAG_DONE);
        if (rc == 0) {
            BPTR f = Open((STRPTR)"T:SanpSave.out", MODE_OLDFILE);
            if (f) {
                long n = Read(f, out, outn - 1); Close(f); DeleteFile((STRPTR)"T:SanpSave.out");
                if (n > 0) { out[n] = 0; while (n > 0 && (out[n - 1] == '\n' || out[n - 1] == '\r')) out[--n] = 0; return out[0] != 0; }
            }
            return 0;
        }
        if (rc == 5) return 0;          /* cancelled */
        /* anything else: fall through to the ASL requester */
    }
    {
        struct FileRequester *fr; int ok = 0;
        SanpWsPath(ws, sizeof ws);
        fr = (struct FileRequester *)AllocAslRequestTags(ASL_FileRequest,
            ASLFR_TitleText, (IPTR)(save ? "Save As" : "Open"), ASLFR_DoSaveMode, (IPTR)(save ? TRUE : FALSE),
            ASLFR_InitialDrawer, (IPTR)ws, ASLFR_InitialFile, (IPTR)nm, ASLFR_InitialPattern, (IPTR)"#?", TAG_DONE);
        if (!fr) return 0;
        if (AslRequestTags(fr, TAG_DONE) && fr->fr_File && fr->fr_File[0]) {
            strncpy(out, (const char *)fr->fr_Drawer, outn - 1); out[outn - 1] = 0;
            AddPart((STRPTR)out, (STRPTR)fr->fr_File, (ULONG)outn); ok = 1;
        }
        FreeAslRequest(fr);
        return ok;
    }
}
#endif
