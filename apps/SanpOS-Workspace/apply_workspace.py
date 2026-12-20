#!/usr/bin/env python3
"""Makes SanpPad and SanpNote use the SanpOS Save As window (My Workspace). Safe to run twice."""
import sys, os, shutil
here = os.path.dirname(os.path.abspath(__file__))
def patch(path, edits, hdr_dst):
    if not os.path.exists(path): print("skip (not found):", path); return
    s = open(path, encoding='utf-8', errors='surrogateescape').read()
    if '"sanpws.h"' in s: print("already patched:", path); return
    shutil.copy(path, path + '.bak_ws')
    for old, new in edits:
        if old not in s: print("!! pattern not found in", path, ":", old[:50]); sys.exit(1)
        s = s.replace(old, new, 1)
    open(path, 'w', encoding='utf-8', errors='surrogateescape').write(s)
    shutil.copy(os.path.join(here, 'src', 'sanpws.h'), hdr_dst)
    print("patched:", path)
pad = sys.argv[1] if len(sys.argv) > 1 else os.path.join(here, '..', 'SanpPad', 'SanpPad')
note = sys.argv[2] if len(sys.argv) > 2 else os.path.join(here, '..', 'SanpNote')
patch(os.path.join(pad, 'src', 'sanppad.c'), [
    ('#include "pad_icons.h"', '#include "pad_icons.h"\n#include "sanpws.h"'),
    ('static int FileReq(int save, char *out, int outn)\n{',
     'static int FileReq(int save, char *out, int outn)\n{\n    return SanpFileDialog(save, save ? "Document.rtf" : "", "rtf", out, outn);\n}\nstatic int FileReqOld(int save, char *out, int outn)\n{'),
], os.path.join(pad, 'src', 'sanpws.h'))
patch(os.path.join(note, 'src', 'sanpnote.c'), [
    ('#include <libraries/gadtools.h>', '#include <libraries/gadtools.h>\n#include "sanpws.h"'),
    ('static int PickFile(int save, char *out, int outsz)\n{',
     'static int PickFile(int save, char *out, int outsz)\n{\n    return SanpFileDialog(save, (save && curfile[0]) ? (const char *)FilePart((STRPTR)curfile) : (save ? "Untitled.txt" : ""), "txt", out, outsz);\n}\nstatic int PickFileOld(int save, char *out, int outsz)\n{'),
], os.path.join(note, 'src', 'sanpws.h'))
