# SanpOS-MediaPlayer

Photos, videos and music in one app for SanpOS (SDL2 + FFmpeg).

**Status: alpha. Mostly untested on real hardware. Use a virtual machine.**

Part of [SanpOS](https://github.com/themertggggggg-stack), an AROS x86_64 (ABIv11) distribution.

## About

```
SanpOS Media Player - photos, videos and music in one app (SDL2 + FFmpeg)
Build (WSL):  bash build_player.sh          (needs the AROS contrib with SDL2/FFmpeg, default path is on your Desktop\Ndev folder)
ISO:          xorriso -as mkisofs -V SANPMEDIA -J -R -o ${DESKTOP:-$HOME/Desktop}/SanpOSMediaPlayer_$(date +%H%M%S).iso SanpOSMediaPlayer_Install
Install:      run InstallMediaPlayer from the ISO.  Start: SanpOSMediaPlayer [file or folder]

Gallery: folders + thumbnails of pictures and videos.  Click to open, Backspace = up, grid button = Places (drives).
Photos:  mouse wheel zoom at the cursor, drag to pan, double-click fit/100%, R rotate (Shift+R other way), H flip, S slideshow,
         T filmstrip, arrows / space next-previous, 0 fit, 1 actual size, EXIF rotation, animated GIF.
Video/music: Space or K play/pause, arrows seek 5 s (Shift 10, Ctrl 30), J/L +-10 s, Up/Down or wheel volume, M mute, R repeat,
         N/P next/previous, click the bar to seek.  Next file in the folder plays automatically.
Everywhere: F or F11 fullscreen, I details panel, Esc back, right click back.
Font: Inter (SIL Open Font License).
```

## Build

Build (Ubuntu / WSL, with the AROS toolchain): run the build script in this repo (`build_player.sh`). Read the first lines of the script for the toolchain path it expects. Needs the AROS contrib with SDL2 and FFmpeg.

## Licence

AROS Public License 1.1 (file `LICENSE`).

Copyright (c) 2026 Nazmi Mert Ertas (Matt Ertas).
