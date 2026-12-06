# mega-launcher

**Fast Launcher**: a start menu for any MEGA65 disk. Put it on a disk image and it lists
the programs on that disk, MEGA65 and C64 alike, and starts the one you
pick. It also writes the disk's `AUTOBOOT.C65`, so the MEGA65 comes back
to the menu after every reset.

It is the generic form of the Net-Tools menu (`mega-menu`). It has the
same look and the same way of starting programs, but finds its list on
the disk instead of having it built in.

## Starting

Each release carries two files to copy onto any disk image together,
with a tool such as DirMaster or VICE's `c1541`:

- `MENU.PRG`, saved on the disk as `MENU`;
- `AUTOBOOT.C65`, which starts it.

The disk then boots into the menu: by itself if it is the image the
MEGA65 mounts at power-on, otherwise after you mount it and type `BOOT`.
A demo disk, `LAUNCHER-DEMO.D81`, comes with each release too.

**Keep the name `AUTOBOOT.C65` whole.** Some tools drop the `.C65` when
they copy a file, leaving `AUTOBOOT`, which the ROM does not boot. Check
the directory after copying, and if it is so, either rename it in BASIC
with `RENAME "AUTOBOOT" TO "AUTOBOOT.C65"` or run the menu once: it
finds its own dispatcher under the short name and renames it.

Without `AUTOBOOT.C65`, `RUN "MENU"` starts the menu, and the first time
it runs on a disk with none it writes one, and says so. `build.py
install` (below) puts both files on an image from a computer.

## What it lists

Every PRG file on the disk that loads at `$2001` or `$0801`:

| Loads at | Shown as | Started by |
|---|---|---|
| `$2001` | MEGA65 | `RUN "NAME"` from a fresh BASIC 65: BASIC 65 programs, and machine code with a BASIC line |
| `$0801` | C64 | `GO64`, then `LOAD "NAME",8` and `RUN` in C64 mode |

Other files are left out: data files, overlays, SEQ files, and the
menu's own file and dispatcher. Programs are listed in directory order,
the order a `DIRECTORY` shows them.

## Keys

| Key | Does |
|---|---|
| CRSR up / down | move |
| CRSR left / right | a page back / on |
| HOME / CLR | the first / the last |
| RETURN | start the selected program |
| 1-9, 0, A-Z | start that program: each of the first 36 has its key beside it |
| F1 | autoboot off / on |
| F3 | the next theme |
| F5 | C64 programs at 1 MHz / 40 MHz |
| F7 | a new title: type it, or press F7 again for the disk's own name; RETURN keeps it, RUN/STOP cancels |
| RUN/STOP | quit to BASIC (`RUN "MENU"` brings the menu back) |

The bottom line shows every key but RETURN, which starts the selected
program as you would expect. The line under the title shows the
autoboot state, the C64 speed and the theme. F3, F5 and F7 are kept on
the disk (*Settings*).

The hotkeys go down the whole list, not the page: the first program is
`1`, the tenth `0`, the eleventh `A`, the 36th `Z`. Programs after the
36th have no key; reach them with the cursor keys and RETURN.

## Settings

The menu keeps its settings on the disk, in `LAUNCHER.CFG`, a SEQ file of
`NAME=VALUE` lines you can also write yourself:

```
default=mega65       the disk's own theme: build.py install --theme
theme=dark           the theme chosen with F3
title=FAST LAUNCHER  the large title, up to 30 characters (F7)
usediskname=1        the title is the disk's own name instead (F7, then F7)
c64speed=1           C64 programs at 1 MHz, or 40 (F5)
```

Any line may be missing. With none at all the menu shows the MEGA65
theme and the title FAST LAUNCHER, and runs C64 programs at 1 MHz. The
menu saves F3, F5 and F7 when you leave it (starting a program or
RUN/STOP; the reset button leaves without saving), rewriting only the
`theme`, `title`, `usediskname` and `c64speed` lines and keeping the
rest. If the disk cannot take the file, because it is write-protected or
its directory cannot grow (*Autoboot*, the track 40 message), the menu
says so and waits for a key before it goes on. An empty title, or
FAST LAUNCHER itself, removes the `title` line.

**Themes.** Three, with the same layout and nothing moving; the
selection is a bar in each.

- **MEGA65**, the default: the machine's own look, white on BASIC's
  blue. Its colours are taken from the palette the machine has.
- **Dark**: [Catppuccin](https://catppuccin.com/palette) Mocha: pale
  text on its dark Base, a Lavender title, Blue keys, a Mauve bar and
  Peach C64 tags.
- **Light**: Catppuccin Latte, the same colours for a bright room.

A theme chosen with F3 wins over the disk's default.

**The title** is drawn twice the size of the text, from the ROM's font,
in capitals and small letters as typed. F7 shows it changing as you type.
In the editor, F7 again puts in the disk's own name (the one `HEADER`
gave it) and keeps the title tied to that name; typing over it makes it
an ordinary title again. A disk with a blank name shows FAST LAUNCHER.

**C64 speed.** On the MEGA65, C64 mode runs at whatever speed `GO64`
leaves, which was 40 MHz on the test machine: too fast for most C64
games. The C64 starter sets 1 MHz (`POKE 0,64`) after loading the
program and before running it, unless `c64speed=40` (`POKE 0,65`).

## Getting back to the menu

A program started from the menu comes back to it when the machine is
reset through the KERNAL's reset entry. Every Net-Tools program leaves
that way, and so can your own: `JMP ($FFFC)`, which works in both
modes, as the demo programs do it from BASIC:
`POKE 8112,108:POKE 8113,252:POKE 8114,255:SYS 8112`. In C64 mode that
is `SYS 58552`, but a C64 program run from BASIC 65 (not from the menu)
runs in MEGA65 mode, where `SYS 58552` lands in the monitor. A program that ends at
`READY.` leaves you in BASIC. A reset from there brings the menu back,
and so does `RUN "MENU"`.

## Autoboot

The ROM boots `AUTOBOOT.C65` from the mounted disk at every reset. The
menu's `AUTOBOOT.C65` is a ten-line BASIC dispatcher that starts the
menu (or the program the menu chose). It carries the menu's file name,
so a renamed menu still works.

- **On a disk with no `AUTOBOOT.C65`** the menu writes one the first
  time it runs.
- **An older one of the menu's own** is replaced with the current one.
- **F1 turns it off** by renaming it `AUTOBOOT.OFF`. The menu then
  leaves the disk alone until F1 turns it on again.
- **A copy saved without `.C65`** (as `AUTOBOOT`, say) is recognised
  by its contents, left out of the list, and renamed `AUTOBOOT.C65` if
  the disk has none. The rename reuses its directory entry, so it works
  even on a disk whose directory cannot grow.
- **If the disk already boots another program**, the menu does not
  touch it. F1 asks first, and then keeps the other program's file as
  `AUTOBOOT.OLD`. That file is listed like any other program, so it can
  still be started. Turning autoboot off puts it back as
  `AUTOBOOT.C65`.

The menu writes to the disk only for these, and for `LAUNCHER.CFG`.

**"Track 40 is marked full: COLLECT fixes it."** A 1581 directory lives
on track 40 and grows a block at a time onto that track's free sectors.
Some tools leave the whole of track 40 marked used in the BAM though
most of it is empty. When every directory block is full, the menu
cannot add `AUTOBOOT.C65`, however many blocks the disk has free.
`COLLECT` in BASIC (or VICE's `c1541 -validate`) rebuilds the BAM and
frees them. A directory that really is full (296 files) says so
instead.

## Putting it on a disk

```
python3 build.py                          the menu (bin/menu.prg) and bin/LAUNCHER-DEMO.D81
python3 build.py menu                     the menu only
python3 build.py release                  bin/release: MENU.PRG, AUTOBOOT.C65 and the demo disk
python3 build.py install GAMES.D81        put it on an existing image as MENU, with AUTOBOOT.C65
python3 build.py install GAMES.D81 START  ... as START instead
python3 build.py install GAMES.D81 --theme light --title "My Games" --c64speed 40
                                          ... with settings for LAUNCHER.CFG
python3 build.py install GAMES.D81 --title-from-disk
                                          ... with the disk's name as the title
```

`install` keeps everything else on the image. As on the machine,
another program's `AUTOBOOT.C65` becomes `AUTOBOOT.OLD`. If the disk
already has a `MENU` that is some other program, `install` stops; give
the menu another name. Copying `bin/menu.prg` onto a disk by any other
means works too: the menu writes its `AUTOBOOT.C65` the first time it
runs.

The build needs the llvm-mos SDK, `mega65-libc` beside this folder (or
`LIBC_SRC`), and `petcat` and `c1541` from VICE, as the other mega-
projects do.

`python3 -m unittest discover -s tests` checks the C64 starter, the
dispatcher, the theme names and `install`.

**A compiler bug the build checks for.** llvm-mos (clang 23.0.0git,
c798c31) miscompiled the loop that writes `AUTOBOOT.C65`. Its whole-program
optimisation moved the loop's count to a static zero-page slot
everywhere except in the 45GS02 `DEW` that counted it down. The count
never reached zero, and the loop wrote until the disk was full. On the
demo disk it ran correctly only by luck of register allocation. The
loop now keeps its index in memory, and `build.py` disassembles every
build and stops if any `DEW`, `INW`, `ASW` or `ROW` works on a
zero-page address nothing else in its function uses
(`check_word_ops`). The Net-Tools binaries were checked the same way and
have no such instruction. The check has since caught a second case, in
the loop that draws the list (every row would have shown the first
program); its index is now kept in memory too.

## How it works

The menu (`src/menu.c`) never loads a program itself. It writes the
chosen name into the handoff block, at the end of colour RAM
(`src/handoff.h`), and resets the machine. The ROM then boots
`AUTOBOOT.C65` (`src/autoboot.bas`), which reads the block and does what
it says:

| State | Meaning | The dispatcher |
|---|---|---|
| none | a cold start | runs the menu |
| IDLE | BASIC is in charge | nothing: `READY.` |
| LAUNCH | the menu chose a program | sets RETURN, runs it (C64: `GO64`) |
| RETURN | a program the menu started has left | runs the menu |
| MENU | the menu was on screen at the reset | runs the menu |

The block is the one Net-Tools uses, so the two menus and the Net-Tools
programs understand each other. A Net-Tools program started from this
menu keeps its network up and its screen black between programs, as it
does from its own menu.

**The menu reads the disk itself** (`src/disk.c`), through the F011
controller and the family's CBM DOS code (`src/platform/`, shared with
the Net-Tools clients), with no KERNAL, and it runs with interrupts off.
It knows
which file it is by comparing the disk's files with itself in memory,
so it can leave itself out of the list and put its own name in
`AUTOBOOT.C65`.

**C64 programs** start through a small RAM cartridge, generated by
`tools/make_cart.py`. Before the reset, the menu leaves it at `$8000`
with the program's name in it. The C64 KERNAL's reset jumps through
`$8000` when it finds `CBM80` at `$8004`, and `GO64` ends in that reset.

- **First time in**, straight from the reset vector, the cartridge hands
  over to the MEGA65's own C64 start-up. That sets up the VIC, the speed
  and the ROMs, and then runs the stock reset again.
- **Second time in**, the cartridge clears its signature and does the
  KERNAL's and BASIC's start-up. It then copies its loader into the
  cassette buffer, out of the way of a long program, and loads and runs
  the program there. A failed load leaves C64 BASIC at `READY.`.

Taking over on the first pass instead leaves the screen in 80-column
mode. The entry points were read from ROM 920413's C64 KERNAL and BASIC,
which match the stock C64 ROMs except for IOINIT.

**A real floppy** needed four changes to the shared F011 code
(`src/platform/m65_f011.c`), found by testing in the internal drive:

- **Interrupts off.** The KERNAL's interrupt handler runs the ROM DOS's
  floppy housekeeping. It turned the motor off under the menu's reads,
  and every read then failed and was retried, endlessly. The menu runs
  with interrupts off throughout, and the driver also masks them for
  each sector's transfer, for programs that keep them on.
- **No read of the same sector twice running.** Two CBM blocks share
  each 512-byte sector. The second request for the same sector finished
  without a transfer, and the controller then let the next read do the
  same, so a block came back as its neighbour. The sector last read is
  now kept and not asked for again.
- **A marker in the buffer.** Before each read the buffer is filled with
  `$E5`; a read that leaves all 512 bytes as they were transferred
  nothing, and is retried.
- **Writes are checked by reading them back.** The drive never showed
  WTREQ, so every write was reported as failed although it had landed.
  The write now ends when the controller has been busy and is idle
  again, and `f011_write_block` reads the sector back and compares it,
  retrying up to three times.

A disk image shows none of this, which is why the Net-Tools clients'
copies of the file never needed it. The NTP, FTP, IRC, BBS and Gopher
clients now have the same file (Gopher's and the BBS client's with their
own small differences kept). Gemini, SSH and SFTP do not: the changes
cost them up to 1.3 KB of soft stack they do not have, so they still run
from disk images only.

Memory: the menu takes `$2001`-`$7Bxx`. The list sits at `$9000`-`$A71F`,
between the cartridge and the stack. `build.py` stops if the menu grows
past `$8000`.

## Limits

- **Drive 8 only**: the menu lists, and the dispatcher starts, the disk
  in the first drive.
- **Programs that load elsewhere are not listed**: C128 programs at
  `$1C01`, and machine code without a BASIC line. A C64 program must be
  one that `LOAD "NAME",8` and `RUN` start.
- **No 1581 partitions or subdirectories.**
- **A real floppy works, but slowly.** The menu reads each program's
  first block to learn its load address: about 25 s from `RUN` to the
  menu for the demo disk, most of it the ROM loading the menu.
- **After RUN/STOP, `BOOT` stops at `READY.`** The handoff block then
  says IDLE, and it survives resets, even the Hypervisor's. That is how
  a program started from BASIC returns to BASIC. `RUN "MENU"` starts
  the menu again, and power-off forgets the state.

## Tested

2026-12-05, ROM 920413, on a MEGA65 R6 with keys pressed through
mega-keybridge, and in Xemu.

**Starting and returning:**

- The demo disk booted into the menu.
- RETURN and the hotkeys (`2`, `3`, `Z`, `Y`) started MEGA65 and C64
  programs. HELLO C64 and SPEED C64 ran on a 40-column C64 screen.
- Each came back to the menu with the selection and the page kept.

**Themes and keys:**

- MEGA65 is the default and is drawn as designed.
- F3 changed the theme and redrew the list.
- The choice was kept in `LAUNCHER.CFG` and came back after a reset.
  A disk installed with a `--theme` started in it.
- CRSR right paged, and RUN/STOP quit to `READY.`.

**Autoboot:**

- F1 turned autoboot off (AUTOBOOT.OFF) and on again.
- On a disk that booted another program, the menu left it alone. F1
  asked first, Y made AUTOBOOT.OLD, and F1 again put the original back.
  The image read back from the card held the original byte for byte,
  and VICE's validate found its BAM consistent.
- A disk with no AUTOBOOT.C65 got one on the menu's first run,
  byte-identical to the one `build.py install` writes (Xemu).

**A disk of 289 programs** (every seventh a C64 one), with the menu
installed as START:

- All 289 were listed.
- It paged to the end, and hotkey `Z` started the 36th.
- C64 programs started from both ends of the list.
- `RENAME "START" TO "GO"` in BASIC, then `RUN "GO"`: the menu rewrote
  its AUTOBOOT.C65 to start GO, and launches came back through it. This
  is the run that found the compiler bug.

**A real floppy in the internal drive**, the demo disk copied onto it
with `HEADER` and `COPY U9 TO U8`:

- The menu listed it and recognised itself.
- It started a MEGA65 program and a C64 program from the floppy, and
  both came back.
- On the floppy it turned autoboot off and on, and saved its theme to
  `LAUNCHER.CFG`. Each write was checked by reading it back.
- This is the run that found the four F011 problems above.
- The ROM itself was not reliable with this floppy. One `COPY U9 TO U8`
  wrote a byte of MENU wrong, and one load of MENU by the ROM, after a
  C64 program, came back with three bytes wrong. Loads from SD-card
  images were always exact. Use images where you can.

**Title and C64 speed** (on the MEGA65 R6):

- The menu showed FAST LAUNCHER with no settings file.
- F7 changed the title as typed, mixed case and all, and RETURN kept it.
  It survived a program's launch and return. RUN/STOP put back the old
  title, and an empty title went back to FAST LAUNCHER.
- SPEED C64 took 117 jiffies at the default 1 MHz and 2 at 40 MHz after
  F5. The choice survived a launch.
- `LAUNCHER.CFG` read back from the card held `c64speed=1` and no
  `title` line after the title was cleared.
- F7 then F7 made the title the disk's name (LAUNCHER DEMO), kept
  through a launch. Typing after it made an ordinary title, and clearing
  that went back to FAST LAUNCHER; with every setting at its default the
  menu removed `LAUNCHER.CFG`, and the BAM validated. A disk installed
  with `--title-from-disk` showed its name (Xemu).

**The Net-Tools clients with the new driver**, on a rebuilt Net-Tools
disk image:

- NTP, FTP, IRC, BBS and Gopher each started from mega-menu, read their
  files, and quit back to it.
- NTP saved NTP.CFG twice, changing its server and putting it back. The
  file read back from the card held what was written, and the BAM
  validated.
- Not yet tried from a real floppy.

**Three themes and the two disk repairs** (2026-12-05, Xemu, then the
MEGA65 R6):

- MEGA65, Dark and Light each drawn from a disk installed with that
  `--theme`, with the bar, keys and labels as designed (Xemu).
- On the R6, F3 went MEGA65, Dark, Light and back to MEGA65, the bar
  following the cursor in each. Dark, chosen and then RUN/STOP, came
  back with `RUN "MENU"`. The F7 editor's hint fitted its line, and a
  launch of HELLO MEGA65 by hotkey came back with it selected.
- A disk whose `AUTOBOOT.C65` was renamed `AUTOBOOT` (c1541): the menu
  renamed it back, said so, and showed autoboot on. On the R6 too: the
  image read back from the card held `AUTOBOOT.C65`, the same blocks
  free, and passed VICE's validate.
- A disk with one full directory block and track 40 marked used: the
  menu showed the track 40 message, and the disk was left unchanged
  (no entry, the same blocks free) (Xemu).

**Settings on a disk that cannot take them** (2026-12-06, the R6): on a
copy of a disk whose 24 directory entries were all used and track 40
marked full, F3 then RUN/STOP showed "Track 40 is marked full: COLLECT
fixes it. Settings not saved: press a key." (1.1 reset without a word,
and the theme was forgotten). On the demo disk, Dark chosen and RUN/STOP
came back with `RUN "MENU"`.

**The C64 demos' way back** (2026-12-05, the R6): HELLO C64 and SPEED C64
end with `JMP ($FFFC)`. Started from the menu, both ran in C64 mode
(SPEED C64: 117 jiffies) and came back to it. Started from BASIC 65 with
`RUN "HELLO C64"`, the same program reset to `READY.`, where its old
`SYS 58552` had stopped in the monitor.

**The hardware reset button**, pressed while a program started from the
menu was running, with the demo image as drive 8: the menu came back
with that program selected. The image stayed mounted, and the handoff
block survived.

## Credits

Created by Justin Cameron. Apache License 2.0; see [LICENSE](LICENSE)
and [NOTICE](NOTICE).

The Dark and Light themes use the colours of
[Catppuccin](https://github.com/catppuccin/catppuccin) Mocha and Latte
(MIT License).
