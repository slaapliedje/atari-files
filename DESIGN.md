# Design

- **One window, drawn with the VDI.** Two listers with path bars, the button
  bank and a status line, like DOpus 4's screen. Redraws go through the AES
  rectangle list, so it behaves under multitasking AESes.
- **No resource file.** The menu bar and every dialog are object trees built
  at run time (`main.c`, `dialog.c`), which keeps the program one file and
  lets dialogs size themselves to the system font.
- **Directories** are read with `Dopendir`/`Dxreaddir` when MiNT or MagiC is
  present (long names, one call per entry), otherwise `Fsfirst`/`Fsnext`.
  File work uses GEMDOS directly; there's no stdio, which keeps the program
  small.
- **Listers** store entries in one array plus a name pool. Find results are
  a lister mode whose names are full paths, so all commands work on them
  unchanged.
- **Launching:** `shel_write` in parallel under MiNT/XaAES (`1`) and MagiC
  (`SHW_PARALLEL`). On single-tasking TOS it uses `Pexec`, closing Files'
  windows and menu first and restoring them after. `run = 'output'` redirects
  handles 1 and 2 to a file and shows it in the viewer.
- **Testing:** `make test` adds a script runner (`FILESTST.SCR`) and NatFeats
  output. `tests/run.py` boots Hatari headless with a fresh GEMDOS C: drive,
  plain TOS or FreeMiNT + XaAES, and takes screenshots on request.

## Milestones

1. ✅ **v0.1** Listers, button bank, copy/move/delete/rename/makedir, Read/Hex,
   Info, Find, Locate, Compare, Sync, filetypes and commands. Find also has
   drive buttons, date range and attributes; results sort, save as a list,
   and take new attributes or dates (covering what Find It offers). Tested on
   TOS 1.04, 2.06, 3.06, 4.04, 5.00, FreeMiNT 1.19 + XaAES, MagiC 6.2 and
   MagiC 6.3, in mono and colour.
2. **Next.** AV protocol (VA_START) so desktops and viewers can open files,
   drag and drop between Files and the desktop, saving the lister paths,
   popup menus of filetype actions, searching inside archives.
