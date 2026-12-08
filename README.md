# Files for the Atari

A Directory Opus style file manager for the Atari ST, STE, TT, Falcon and
compatibles, with a proper **Find**. It's the Atari side of
[Files for the Mac](https://github.com/slaapliedje/files-mac): same SOURCE/DEST listers, button bank, placeholder
commands, filetypes and TOML config, and the two are kept in step.

- Runs on plain **TOS** (1.04 and later, EmuTOS) in medium or high resolution,
  and uses long filenames, `Dxreaddir` and parallel launching under
  **FreeMiNT/XaAES** and **MagiC**. Tested on TOS 1.04 (Mega ST),
  2.06 (Mega STE), 3.06 (TT), 4.04 and 5.00 (Falcon and TT), FreeMiNT 1.19
  + XaAES, MagiC 6.2 and MagiC 6.3, in mono, ST medium and TT medium.
- About 160 KB; fine on a 1 MB ST.

## Using it

Copy `FILES.PRG` anywhere and run it. It writes `FILES.CFG` next to itself
the first time.

| | |
|---|---|
| Click | Toggle a file's selection; drag to carry on selecting (as in Opus) |
| Drag out sideways | Drag the selection (see *Drag and drop*) |
| Double-click, Return | Enter a folder, or open a file (see *Opening files*) |
| `..` at the top, Backspace | Parent folder (turn the row off with `parent_entry = false`) |
| Right-click a folder | Open it in the other lister |
| Click the SOURCE/DEST bar | Makes that lister SOURCE. Browsing and selecting in the DEST lister leaves it DEST; dragging files out of a lister or opening a file there makes it SOURCE |
| Right-click the path bar, Backspace | Parent folder (from a drive's root: the drive list) |
| Double-click the path bar | Type a path |
| Tab | Swap SOURCE and DEST |
| ↑ ↓, Shift for pages, Clr/Home | Move the cursor |
| Space, Insert | Toggle selection at the cursor |
| Esc | Clear selection and Compare marks |
| A letter | Jump to the next name starting with it |

Buttons (left click runs the command, right click the alternative):

| Button | Left | Right | Key |
|---|---|---|---|
| Copy / Move | to DEST | Copy As / Move As | F5 / F6 |
| Delete | asks first, folders too | | F8 |
| Rename, MakeDir | | | F2, F7 |
| Read | text viewer (H toggles hex) | Hex | F3 |
| Info | size of the selection, folders added up, free space | | ^I |
| Find | see below | Locate | ^F |
| All, Select | select all / by pattern | none / deselect by pattern | ^A, ^S |
| Compare | mark new (+), newer (>), different (!) and select them | Sync | F9 |
| Drives | the drive list | Refresh | F10 |

Copying keeps file dates, asks before replacing (Replace, Replace All,
**Rename**, Skip, Skip All, Cancel), deselects files as it goes, and Esc or
Cancel stops it. Rename copies under a new name, suggesting a free one
(`NOTES_1.TXT`). **Copy As** / **Move As** (right-click Copy/Move, Shift-F5 /
Shift-F6, or the File menu) ask for each selected item's new name before it's
copied. Moves on the same drive are renames.

**Compare** compares files instead of folders when you select two files in
SOURCE, or one in each lister (**Tools → Compare Files** also takes the
SOURCE file and DEST's file of the same name). Identical files just say so.
Otherwise the **compare window** shows both files side by side:

- **Text files** line by line, with the lines lined up: a changed line has
  its number inverted and the changed part marked, and a line that is only
  in one file faces a hatched gap in the other. CR LF and LF count as the
  same. The info line counts same, changed, added and deleted lines.
- **Other files** as hex and ASCII (8 bytes a row, 16 on a wide screen),
  with each differing byte marked.

Marked text is red in colour modes and inverted in monochrome. The buttons
(or keys) are:

| Button | Key | |
|---|---|---|
| First, Prev, Next, Last | P, N | jump between differences |
| ◂ Copy, Copy ▸ | `<`, `>` | copy the current difference (the bar between the panes) into the left or right file, then go on to the next |
| Undo | U, Undo, ^Z | take back the last copies (up to 16) |
| Save | S, ^S | write the changed file(s); the old one is kept as `NAME.BAK`, with the file's own line ends (CR LF or LF) |
| Edit | E | open the active side (Tab, or click in it) in your editor |
| Hex / Text | H | show a text file in hex |
| Report | R | the old `diff`-style list, `FILESCMP.TXT`, in the viewer |

Arrows, Shift-arrows, Space and Clr/Home scroll both sides together; Esc
closes (asking about unsaved changes). **Edit** uses the program you have for
that kind of file: a `[[filetype]]` in `FILES.CFG` or your desktop's
assignment, then whatever opens `.TXT` files, then `editor =`, and otherwise
asks (it can remember the answer for `.TXT` files). When you come back the
window reads the file again if it changed.

## Opening files

Double-click or Return on a file uses, in order:
1. a `[[filetype]]` in `FILES.CFG`;
2. the program your **desktop** has for that file type, read from its own
   settings (the running desktop's first):

   | Desktop | File | Looked for in |
   |---|---|---|
   | TeraDesk | `teradesk.inf` | `$HOME`, `/opt/GEM/teradesk`, `C:\TERADESK` |
   | Thing | `thing.inf` (open masks, then view masks) | `$THINGDIR`, `$HOME\defaults\Thing.cnf`, `$HOME`, `C:\THING` |
   | NeoDesk | `NEODESKH/M/L.INF` | `$NEOPATH`, `\NEODESK4`, `\NEODESK` |
   | MagxDesk | `APPLICAT.DAT` (MagiC) | `\GEMSYS\GEMDESK` |
   | Jinnee | `640400.I1`, `640400.INF`, `JINNEE.I1`, `JINNEE.INF` (for the resolution in use; open masks, then view masks) | `$JINNEEPATH`, `$HOME\DEFAULTS\JINNEE`, `\JINNEE` |
   | TOS, EmuTOS | the desktop's own copy (`shel_get`), `NEWDESK.INF`, `DESKTOP.INF`, `EMUDESK.INF` | the boot drive |

   When that desktop is running, Files asks it to open the file (TeraDesk,
   Thing, MagxDesk), so it starts the program the way you set it up there.
   An assignment to a program that isn't on the disk is skipped.
   `desktop_inf` in `FILES.CFG` points at the file if it's somewhere else;
3. **zView** for pictures (TGA, GIF, JPEG, PNG, BMP, TIFF, Degas, NEO, IMG,
   IFF, Tiny, Spectrum…). Files looks in the usual places (`C:\ZVIEW`,
   `X:\ZVIEW` on any partition, `\APPS`, `\GEMAPPS`, next to Files' own
   folder, `/opt/GEM/zview` under MiNT); set `picture_viewer` for another
   program or place. A zView that's already running gets the file instead of
   starting again;
4. the text viewer, if the file looks like text;
5. otherwise Files asks: **Choose Program…** (and *Always* adds a filetype
   for you), **Text**, **Hex**, or **Desktop** (let the desktop decide).

## Drag and drop

Press on a file and move out of the side of the lister: the selection comes
along as a box. Drop it on
- the other lister, or a folder in either lister: copied there (hold
  **Control** to move);
- the **desktop** under TeraDesk, Thing, Jinnee or MagxDesk: a drive or
  folder icon copies there, the trash deletes, a program icon opens the files
  with it, a desktop window copies into its folder (AV protocol,
  `AV_DRAG_ON_WINDOW`);
- another program's window under MiNT or MagiC (GEM drag & drop, `ARGS`).

Files dragged onto Files' window from the desktop or another program are
copied to the folder under the pointer. The TOS desktop can't take files from
programs, so on plain TOS drop on a lister instead.

## Find

Find searches by any mix of:
- name patterns: `*.TXT;*.DOC`, `READ*`, `[A-C]*.PRG`
- text inside files (case-insensitive)
- size (larger / smaller than so many KB)
- date: changed after and/or before `YYYY-MM-DD`, or a number of days ago
  (`7` = the last week)
- attributes: read-only, hidden, system, archive
- folders as well as files

It looks in one or more places (`C:\;D:\GAMES`), with or without
subfolders. The drive buttons (and All, ≥C, None) fill in the drives for you. Results replace the SOURCE lister and keep their
full paths, so every command works on them: Copy them to DEST, Delete, Read,
Run, Info. **Locate** (right-click Find) opens the folder of the result under
the cursor in DEST. Double-clicking a found folder opens it in DEST, so the
results stay. Parent returns to where the search started, and Esc stops a
search, keeping what it found so far.

Results can be sorted by name, size, date, type or folder (Lister menu, or
`Sort size` in a command), saved as a text list (**Tools → Save List…**),
and given new attributes (**Set Attributes…**) or a new date (**Set Date…**).
These work in ordinary listers too.

## Sync

Compare marks one folder level. **Sync** works through subfolders. It plans
first and shows how many files it will copy, folders it will create and (in
Mirror mode) items it will delete, with **Show List** to see each one before
anything happens. Update copies new and newer files; Mirror also deletes from
DEST whatever isn't in SOURCE.

## Commands and filetypes

`FILES.CFG` uses the same layout as the Mac version:

```toml
[[button]]
label = 'LHarc'
command = 'C:\BIN\LHARC.TTP x {f} {d}\'
run = 'output'          # show what it printed in a viewer window

[[filetype]]
name = 'Pictures'
match = ['*.PI?', '*.NEO', '*.IMG']
open = 'C:\ZVIEW\ZVIEW.APP {f}'
```

Placeholders: `{f}` each selected file (one run each), `{F}` all of them,
`{o}`/`{O}` names only, `{s}`/`{d}` the SOURCE/DEST folders, `{Rs:Prompt}`
asks. Under MiNT and MagiC programs start alongside Files; on plain TOS Files
steps aside while they run and comes back afterwards.

## Building

Needs Thorsten Otto's m68k-atari-mint cross tools and gemlib
(https://tho-otto.m68k.eu/crossmint.php):

```sh
make                 # build/FILES.PRG
make test            # build/FILESTST.PRG (script runner + NatFeats output)
tests/run.py tests/ops.scr --tos /path/to/tos206.img          # plain TOS in Hatari
tests/run.py tests/ops.scr --tos ... --mint /path/to/freemint  # FreeMiNT + XaAES
```

Other systems:

```sh
tests/run.py tests/ops.scr --magic-rom MAG62AM.IMG --magic-disk mag62wd.img     # MagiC 6.2 ROM, Mega STE
tests/run.py tests/ops.scr --tos tos206.img --magic-root MAGIC.A --magic-disk mag62wd.img  # MagiC 6.3 from disk
```

MagiC can't use Hatari's emulated folder as a drive, so those runs copy the
disk image, put Files and the test data on its C: and boot from it.
`--magic-root` replaces the MagiC on that disk with a release tree, such as
the open-source 6.3 (localise it first with `LANG/LOCALISE.SH EN`).

`CROSS` in the Makefile points at the tools (default `~/opt/cross-mint`).
The tests run Hatari with no window, drive the program from a script and
check its state through NatFeats. `shot NAME` saves a screenshot to
`tests/out/shots`.

## License

Copyright (C) 2026 slaapliedje

Files is free software: you can redistribute it and/or modify it under the
terms of the GNU General Public License as published by the Free Software
Foundation, either version 3 of the License, or (at your option) any later
version. It comes with ABSOLUTELY NO WARRANTY. See LICENSE (LICENSE.TXT in
the release zip) for the full text. The source is at
https://github.com/slaapliedje/atari-files.
