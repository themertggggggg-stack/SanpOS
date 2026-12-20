# SanpOS-Setup

The SanpOS installer: a full-screen setup with a disk manager (whole disk or split into SanpOS and Work), written in C.

**Status: alpha. Mostly untested on real hardware. Use a virtual machine.**

Part of [SanpOS](https://github.com/themertggggggg-stack), an AROS x86_64 (ABIv11) distribution.

## Build

Cross-compile with the AROS toolchain:

```
x86_64-aros-gcc -O2 -I. -Ithird_party -o SanpOSSetup SanpOSSetup.c sui_draw.c logo_img.c logo_broken.c fonts/opensans_regular.c fonts/opensans_bold.c -lcybergraphics -lm
```

A host preview build (`-DSETUP_HOST`) draws the pages to an image for design work.

Bundled third-party code: stb_truetype (public domain / MIT) and nanosvg (zlib licence); see `third_party/`. Open Sans is Apache 2.0.

## Licence

AROS Public License 1.1 (file `LICENSE`).

Copyright (c) 2026 Nazmi Mert Ertas (Matt Ertas).
