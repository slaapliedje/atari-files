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
- **Desktop (desk.c):** finds the AV server from `$AVSERVER` or known names
  and signs on with `AV_PROTOKOLL`. Strings for other programs go in global
  memory (`Mxalloc(…, MX_GLOBAL)`). Drops use `AV_DRAG_ON_WINDOW` for the
  desktop's own windows and background, GEM drag & drop pipes for everyone
  else's; Files receives GEM drag & drop too. Program assignments are read
  from each desktop's own file, following its source code: TeraDesk
  `teradesk.inf`, Thing `thing.inf` (`APPL` lines), NeoDesk `NEODESK?.INF`
  (`APPLIC2`), MagiC's binary `APPLICAT.DAT`, Jinnee `JINNEE.INF`
  (`#Application` lines; Jinnee's source is lost, so the format was read from
  its save routine), and the TOS desktop's buffer
  (`shel_get`) or INF file. When the matching desktop is running it opens the
  file (`AV_STARTPROG`); Files never hands it a file with no assignment,
  since TeraDesk would show it in its own text window. Floppies and
  drives that aren't there are never touched, so no "insert disk" alerts.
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
2. ✅ **v0.2** `..` rows; Rename when a copy would replace a file, Copy As for
   several items; comparing two files (text diff or hex); opening files with
   the desktop's program (TeraDesk, TOS), zView for pictures, or a program
   you choose and Files remembers; dragging files to the other lister, the
   desktop (AV) and other programs (GEM drag & drop), and receiving drops;
   VA_START. `FILES.CFG` is found next to the program even when a
   multitasking AES has changed the current folder.
3. ✅ **v0.3** Thing, NeoDesk, MagxDesk (APPLICAT.DAT) and Jinnee assignments;
   assignments to missing programs are skipped.
   **v0.3.1** The progress box is a window of its own and Files keeps
   redrawing its windows during a copy, so other programs' windows can be
   moved over it under MiNT/MagiC; the buttons act when the mouse button is
   released over them, as GEM buttons do.
4. ✅ **v0.4** A compare window like Total Commander's: two files side by
   side, text lined up line by line or hex, differences marked, jumping
   between them; the `diff` list is still there as a report.
5. ✅ **v0.5** Copying differences from one side to the other, Undo, Save
   (with `.BAK`), and Edit in the editor set up for the file type or `.TXT`;
   files changed by the editor are read again.
   **v0.5.1** GEM programs start in their own folder (QED and others found no
   resource file when started from Files); on single-tasking TOS the compare
   window steps aside while the editor runs and comes back on top. Tried with
   a real QED (freemint snapshot) on TOS 2.06.
   **v0.6** Release of all the above (CHANGES.md).
   **v0.6.1** Only the SOURCE/DEST bar swaps sides, as in Opus.
   **v0.6.2** Menu titles chosen during a copy no longer stay highlighted.
6. **Next.** Saving the lister paths, popup menus of filetype actions,
   searching inside archives.
