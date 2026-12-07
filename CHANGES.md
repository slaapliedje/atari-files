# Changes

## 0.6.2 (2026-12-07)

- Menu titles no longer stay highlighted after a copy or move. Under XaAES
  and MagiC the menus still open while Files is busy; a choice made then
  left its title highlighted and the menus stopped working. Files now puts
  the title back (the choice itself is skipped while busy).
- Files is now under the GNU GPL, version 3 or later (LICENSE.TXT).

## 0.6.1 (2026-12-07)

- Only a click on a lister's SOURCE/DEST bar makes it SOURCE, as in
  Directory Opus. You can browse and select in the DEST lister without
  swapping sides. Dragging files out of a lister, or opening a file in it,
  still makes it SOURCE, because those act on that lister's files.

## 0.6 (2026-12-05)

Everything since 0.3, in one release.

**Compare files**
- Compare on two files opens a compare window: both files side by side.
  Text files line by line with the lines lined up (changed lines have their
  number inverted and the changed part marked; a line only in one file faces
  a hatched gap). Other files as hex + ASCII with each differing byte marked.
  Red in colour modes, inverted in monochrome.
- First / Prev / Next / Last jump between differences (N, P).
- Copy the current difference to the left or right file (`<`, `>`), Undo
  (up to 16), Save (the old file is kept as NAME.BAK; line ends kept).
- Edit opens a side in your editor: the program for that file type (a
  `[[filetype]]` or your desktop's assignment), then whatever opens .TXT,
  then `editor =`, otherwise it asks. Changed files are read again when you
  come back.
- Report still gives the `diff`-style list (FILESCMP.TXT).

**Fixes**
- Moving another program's window over Files during a copy (XaAES, MagiC)
  no longer leaves trails: the progress box is a window of its own and Files
  keeps redrawing while it works.
- Buttons act when the mouse button is released over them, like GEM buttons.
- GEM programs started from Files start in their own folder, as from the
  desktop (some, like QED, couldn't find their resource file before).
- The progress box's file name no longer overprints the previous one.

## 0.3

Thing, NeoDesk, MagxDesk (APPLICAT.DAT) and Jinnee program assignments.

## 0.2

"..", Copy As / Move As, Compare Files, opening files with the desktop's
programs and zView, drag and drop to and from the desktop and other programs.
