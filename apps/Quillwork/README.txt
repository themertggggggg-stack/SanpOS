QUILLWORK  -  rich text editor for SanpOS (AROS), native C
==========================================================
Build (Ubuntu WSL):   bash make_iso.sh   ->  builds Quillwork and an install ISO next to this drawer
Install on SanpOS:    open the ISO drawer in a Shell and run:   Execute InstallQuillwork
Run on its own:       Quillwork is one portable file; it writes its own icon next to itself the first time it runs.
                      Quillwork [file]    or drop a document on its icon.

What it does
  * Opens and saves .rtf (Rich Text Format) and plain .txt files (UTF-8 and Latin-1 text files are both recognised).
  * Fonts: Sans, Serif and Mono, with size 6-200, bold, italic, underline, strikethrough and text colour.
  * Paragraphs: left / centre / right alignment, bullet lists, indent levels, tabs.
  * Cut / copy / paste (formatting is kept inside Quillwork; other programs get plain text), unlimited undo and redo,
    find and replace (Replace all is one undo step), zoom 50% - 300%, word and character count.
  * Follows the SanpOS dark / light mode (the SanpOS/mode variable); shows the busy pointer while it loads and saves.

Keys
  Ctrl+N New   Ctrl+O Open   Ctrl+S Save   Ctrl+Shift+S Save as          Ctrl+Z Undo   Ctrl+Y (or Ctrl+Shift+Z) Redo
  Ctrl+X / C / V Cut, Copy, Paste   Ctrl+Shift+V Paste as plain text      Ctrl+A Select all
  Ctrl+B / I / U Bold, Italic, Underline     Ctrl+] / Ctrl+[ Bigger / smaller text
  Ctrl+L / E / R Align left / centre / right
  Ctrl+F Find   Ctrl+H Replace   Ctrl++ / Ctrl+- / Ctrl+0 Zoom     (mouse wheel scrolls, Ctrl+wheel zooms)
  Double click selects a word, triple click a paragraph.  Tab at the start of a bullet increases its indent (Shift+Tab decreases it).

Save as ... .txt keeps the text and leaves out the formatting (Quillwork asks first).  Any other name is saved as .rtf.
The Save as and Open requesters start in the drawer given by the SanpOS/Workspace variable when it is set.

How it is built
  The text engine (document, layout, undo, RTF/TXT, find, UI) is portable C and has no AROS dependency; only main_aros.c and
  gfx_aros.c talk to the system.  All text is drawn by Quillwork itself from three built-in font families, so it looks and
  measures the same on every machine and never depends on installed fonts.

Font credits (built in, subset to Latin)
  Carlito (sans)                 SIL Open Font License 1.1, (c) Lukasz Dziedzic
  Caladea (serif)                Apache License 2.0 / SIL Open Font License, (c) Huerta Tipografica
  DejaVu Sans Mono (mono)        Bitstream Vera / DejaVu free licence
  stb_truetype.h                 public domain (Sean Barrett)
