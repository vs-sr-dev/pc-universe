# pc-universe

*Universe* (Core Design, 1994), the Amiga CD32 version, on PC: the game's own
68000 code running on a small CD32 written for it. What is known of the disc and
of the game's formats is in
[cd32-universe-doc](https://github.com/vs-sr-dev/cd32-universe-doc).

It is also the start of **cd32kit**: `amiga/` knows nothing about Universe.

## BYOA — Bring Your Own Assets

This repository contains **tools only**. No game data, no executables, no
assets, no text from the game. You need your own original disc, copied to a cue
sheet with its tracks: one data track and 23 of music (`.iso` or `.bin`, and
`.wav`). The program reads the game's code, pictures and music from that copy
each time it runs, and writes nothing to it.

The work is done on the release in English, French, German and Italian.

## Status

Playable: the introduction, dialogue, walking, the verb menus, going from room
to room, the music, saving and loading. It has been played from the beginning to
the end, with the mouse on. English and Italian have been tried.

Saving is in the game's own menu (the verb bar, OPTIONS, the question mark, DISK
I/O). There is one save, as on the console. It is kept in `nvram/universe.nvr`
beside the program, the 1 KB of a CD32's memory byte for byte.

With F, or `--files`, Save and Load open the system's dialog instead, and there
can be as many saves as wanted (Windows only). Each file is a whole CD32 memory
too, written and read by the game's own code; `universe.nvr` can be opened like
the others, and is not written to while this is on. Either way, what a save
replaces is kept in `nvram/previous`.

Missing:

- Paula, dual playfield, FMODE other than 0, SuperHires, the rest of Akiko. What a
  game asks of them is reported on stderr;
- the time a CD takes to load, and the time a blit takes: both are instant;
- the 68020's own instructions: the core is a 68000 that allows words at odd
  addresses. Universe has not needed more so far;
- native code: everything is interpreted, at about 480 frames a second without a
  window.

## Building and running

With msys2 (ucrt64: `gcc`, `SDL2`):

```sh
./build.sh
build/universe.exe "Universe.cue"
```

| CD32 pad | keyboard | controller |
|---|---|---|
| directions | arrows | d-pad, left stick |
| red, blue | Z, X | A, B |
| green, yellow | A, S | X, Y |
| the two shoulders | Q, W | shoulders |
| play | Enter | Start |

M: the mouse, on or off (`--mouse` starts with it on). F: saves as files, on or off
(`--files`). F11 or Alt+Enter: full screen. Esc: leave it, or quit. Q and W together
skip the introduction.

In the game, a direction pressed twice makes Boris run, yellow goes straight to
loading and saving, and play pauses.

### The mouse

The CD32 version walks with the pad and moves a pointer with it only to choose
what a verb acts on. The engine can still do what a mouse asks: walk to where
the pointer clicks, finding the way, and run there on a second click
(`code.prg`, `$580E`). Nothing on the console asks it to: the routine that read
the mouse (`$3552`) is on the disc but never called, and no longer fits the way
the pad's buttons are read.

With the mouse on, the port reads it in that routine's place. Left click walks,
or is the red button when the pointer is choosing something; the right button is
the blue one, which opens the verbs and skips a line of dialogue. While the mouse
is what was used last, the game cannot move the pointer, as it does in a menu to
step from item to item; a direction on the pad gives it back. A direction also
stops a walk that a click has begun, which the engine alone would finish first;
the walks the game itself orders go on to their end. What counts is the tip of the
small arrow at the pointer's top left, not the middle of the hand. With the mouse
off, the game runs exactly as on the console.

## Tests

Without a window; the same presses always give the same pictures:

```sh
build/universe.exe "Universe.cue" --frames 2600 --every 250 --out shots \
    --press "1150+20:rw;1150+20:ff;1700+6:red" --verbose
```

## How it is made

| | |
|---|---|
| `amiga/m68k.*` | the 68000, from [mdkit](https://github.com/vs-sr-dev/mdkit) |
| `amiga/amiga.*` | chip RAM, copper, Blitter, bitplanes, sprites, CIAs, the CD32 pad, a mouse |
| `amiga/eeprom.*` | the CD32's non-volatile memory, on its two wires |
| `amiga/disc.*`, `cdaudio.*` | cue sheets, ISO 9660, audio tracks |
| `amiga/hunk.*` | AmigaDOS load files |
| `universe/universe.*` | the boot, the game's CD driver, the mouse |
| `universe/window.*` | the SDL window |
| `universe/filedialog.*` | Windows' own dialog to choose a save |

Two things of the original are replaced, and the rest runs as it is on the disc:

1. the half of `loader` that needs AmigaDOS (opening and reading `intro.prg`);
2. the CD-ROM driver. `intro.prg` and `code.prg` carry a copy each, at `$77BD8`
   and `$8AF9C`, with one entry point: `d0` is the command (5 loads a file, 7
   plays tracks, 9 gives a track's length, 11 pauses, 12 resumes, 13 stops).

`tests/eeprom.cpp` checks the memory chip alone, and that what a save replaces is
kept; `tests/click.cpp`, the way short clicks are held. `tests/scenes.cpp` goes to
each of the 58 entries of the game's table of scenes and takes a picture. Four are
dead, and the game never names them: 12, 31, 52 and 53.

MIT licence.
