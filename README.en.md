# kairocopy

[中文](README.md) | English | [日本語](README.ja.md) · Product page: https://aisnote.github.io/kairocopy/

Fast copying between Windows and external drives: analyse first, then copy; nothing copied twice; a stopped copy goes
on where it was. It also moves and deletes.
Laid out like Total Commander: two panes; select files or folders on one side and press F5 to copy them into the
folder shown on the other side, F6 to move them there, F8 to delete them.

## Use

- Pick a drive at the top of each pane, or type a path in the path box and press Enter. Enter / double-click opens a
  folder, Backspace goes up, and so does the ↑ button.
- **Tab** switches panes. The active pane's path box is blue; the arrow on the F5 button points the way of the copy.
- Selecting: click, Ctrl / Shift for more; or mark items one by one with **Space / Insert** (the cursor moves down),
  **Ctrl+A** for all.
- **F5 Copy**: analyses the selection first, then asks, showing how many files there are, how much to copy, how much is
  skipped as already copied, and the room left at the target.
  - "Copy everything" or "Only what matters" (photos, videos, music, documents, mail, chats, code, designs, archives).
  - "Read each file back and check it after copying" can be ticked.
  - "By category" shows the count and size of each kind.
- **F3 Analyse**: as F5, analyse and ask.
- **F6 Move**: as F5, analyse and ask, but the originals are deleted once they are at the target (see "Moving" below).
- **F8 / Delete**: asks, then moves to the Recycle Bin. **Shift+F8 / Shift+Delete** deletes for good (the dialog's
  default button is Cancel). USB sticks and network drives have no Recycle Bin; the dialog says so.
- While copying, the bottom shows the overall progress (percent, files, size, speed, time left) and the current
  file's; so does the taskbar icon. **Pause / Resume** and **Stop**.
- Ctrl+R lists both panes again. The folders of both panes are remembered for next time.
- **Language**: Chinese, English or Japanese, as Windows is set; another can be chosen in the window menu (the icon at
  the top left, or Alt+Space), and is remembered.

## When the target already has files (also ones another program left half copied)

The analysis puts every file of the same name already at the target in one of these classes:

| At the target | How it is told | What happens |
|---|---|---|
| The same | same size, modified within 2 seconds | skipped |
| Not finished | smaller, and its content is the start of the source's; or the same size with zeros at the end (some programs set the full size first, then write); or modified 1980-01-01 (robocopy's mark of an unfinished file) | copied again |
| Same content, another time | the content compared is the same (some programs do not keep the modification time) | not copied; the target's time is set to the source's, so that next time it is seen at once |
| Conflict | larger and newer than the source, or another content | left alone by default and listed after the copy; or replaced by the source's, or both kept (the source's saved as "name（来自源）.ext") |
| Newer at the source | the source was modified later | overwritten |
| Only at the target | not among the sources | left alone |

- Only files that size and time cannot settle are read and compared: the same size with another time, or smaller and
  newer.
- Files up to 64 MB are compared whole; larger ones at their start, end and 8 places between, 1 MB each.
- The dialog's "Compare in full" button compares the large ones whole too. A comparison reads the file at both ends:
  on a 40 MB/s USB disk, 100 GB takes about 45 minutes.
- A large file found "the same" from samples keeps its time: samples can miss a change in the middle (a .pst mail
  store, a virtual machine's disk: same size, changed inside), and setting its time would hide that the target's was
  changed.

## Nothing copied twice, never half a file

- Each file is written as `name.kcpart` and renamed when complete; the target never holds half a file under its name.
- A file the target has with the same size and modification time is skipped (within 2 seconds: exFAT / FAT keep times
  coarsely).
- A newer source replaces the target's; a newer or different target file is left alone and listed in the dialog.
- Each copied file is recorded in `.kairocopy\manifest.db` at the target drive's root (SQLite, a hidden folder), and
  each run too.
- After a stop, closing the program or a power cut, F5 again copies only what is left.
- At the start the program looks at each drive's record. If the last copy did not finish and its source folders are
  still there, it says "The last copy did not finish", from where to where, and how much was copied then.
  - "Go on copying": analyses again with the choices made then (only what matters, checking, conflicts) and copies
    the rest.
  - "Don't ask again": not asked about that copy again.
- `.kcpart` files left by an earlier copy are removed by the next one.

## Moving (F6)

- On the same drive: moved directly, nothing copied, at once. A folder the target does not have yet moves in one step.
- Across drives: copied as above (`.kcpart` first, renamed when complete, recorded), **each file read back and
  checked**, and only then is the original deleted. A stop or a power cut loses nothing: whatever was not checked yet
  is still at the source. F6 again goes on.
- Files the target already has: both are read whole and compared; the same, the original is deleted. One with the
  same name, size and time but another content keeps its original, and is listed at the end.
- Conflicts (different at the target): both left alone by default; or replaced, or both kept.
- Originals never deleted: when the target turns out to be the original itself (a hard link, a mapped drive: another
  path to it), files that failed, the other files with "Only what matters", files only in the cloud.
- A move skips nothing (the system, program and cache folders a copy skips, Thumbs.db and the like, go too), except
  `.kcpart` files.
- Folders left empty are deleted, and made at the target (an empty folder moves too); folders where files remain stay.
- Not possible: moving a drive's root; moving a folder into itself; moving it to the folder it is already in.

## What a copy skips

- System and programs: Windows, Program Files, ProgramData ... at a drive's root; pagefile.sys, hiberfil.sys; the
  Recycle Bin; System Volume Information.
- Caches: Cache, Temp, GPUCache ... under AppData, the caches of browsers and other programs, and program folders
  under AppData\Local such as Packages and Programs.
- Build output: node_modules, __pycache__, .gradle, .vs, and build / obj / dist ... inside projects.
- Files only in the cloud (OneDrive placeholders) are not downloaded. Thumbs.db, desktop.ini and the like are not
  copied.
- Folder links (junctions, like the old "My Documents") are not followed, so nothing loops.

## Speed

Measured on a USB hard disk (exFAT; Windows' own robocopy reaches 41 MB/s with large files).

| What | kairocopy | robocopy | robocopy /MT:8 |
|---|---|---|---|
| 4 files of 512 MB | 40 MB/s | 41 MB/s (/J) | |
| 500 small files (about 200 KB) | 86 a second (8 threads) | 60 a second | |
| 5004 files, 3.17 GB (mixed sizes) | **110 s** | 135 s | 139 s |

How:
- Large files (8 MB and more) go past the system's cache, straight to the disk.
- Small files on 8 threads.
- On a hard disk, the small files first, then the large ones one at a time, so the heads do not go back and forth.
- In the order of the target's paths: the files of a folder are written one after the other.

## Command line (for scripts and agents)

```
kairocopy-cli analyze <source>... --to <folder> [--important] [--strict] [--json]
kairocopy-cli copy <source>... --to <folder> [--important] [--strict] [--conflict skip|overwrite|keep-both] [--verify] [--writers BIG,SMALL] [--quiet] [--json]
kairocopy-cli move <source>... --to <folder> [--important] [--strict] [--conflict skip|overwrite|keep-both] [--quiet] [--json]
kairocopy-cli status <folder> [--json]          # also shows an unfinished copy
```

Exit codes: 0 done, 1 failed or stopped, 2 wrong usage. Ctrl+C stops; what is copied is kept. Deleting is only in the
window program (F8), not on the command line. See [AGENTS.md](AGENTS.md) for the JSON.

## Building (MSYS2 UCRT64)

```
pacman -S mingw-w64-ucrt-x86_64-{gcc,cmake,ninja,sqlite3,xxhash}
cmake -S . -B build -G Ninja && cmake --build build
build/kc_tests.exe                                   # tests
build/kc_tests.exe --speed <source dir> <target dir> 5000 4 512   # speed: 5000 small files + 4 of 512 MB
cmake -S . -B build-release -G Ninja -DKAIROCOPY_STATIC=ON && cmake --build build-release   # a release: system DLLs only
python tools/check_lang.py                           # every text of the window in all three languages
bash tools/package.sh v0.3.0
```

License: MIT (see LICENSE). Third parties: SQLite (public domain), xxHash (BSD-2).
