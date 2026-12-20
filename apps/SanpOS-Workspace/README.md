# SanpOS-Workspace

My Workspace and the Save As window for SanpOS (includes SanpSave).

**Status: alpha. Mostly untested on real hardware. Use a virtual machine.**

Part of [SanpOS](https://github.com/themertggggggg-stack), an AROS x86_64 (ABIv11) distribution.

## About

```
SanpOS My Workspace 1.0
=======================
My Workspace = one blue drawer on the Desktop where your files go. The new Save As window opens there by default.

Build (WSL), from this folder:   bash make_all.sh      -> makes SanpWorkspace_<time>.iso on the Desktop

In SanpOS (mount the ISO, volume SANPWORKSPACE), run in this order:
  1. Execute SANPWORKSPACE:SanpWorkspace/InstallWorkspace   (drawer + Save As window)
  2. Execute SANPWORKSPACE:SanpPad/InstallPad               (SanpPad using the new window)
  3. Execute SANPWORKSPACE:SanpNote/InstallSanpNote         (SanpNote using the new window)
Then use File > Save As in SanpPad or SanpNote.

The Save As window: Places (My Workspace, Desktop, System Disk, Temporary), Up one level, New folder, file name box.
It hides .info files and warns when you are saving in RAM:, which is erased at shutdown.
Any program can use it:  SanpSave SAVE NAME Essay.txt EXT txt TO T:result   (path is written to T:result, exit 5 = cancelled)

Where My Workspace lives is stored in ENV:SanpOS/Workspace (default SYS:Desktop/My Workspace).
```

## Licence

AROS Public License 1.1 (file `LICENSE`).

Copyright (c) 2026 Nazmi Mert Ertas (Matt Ertas).
