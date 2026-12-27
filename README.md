# pc-universe

*Universe* (Core Design, 1994), the Amiga CD32 version, on PC: the game's own
68000 code running on a small CD32 written for it. What is known of the disc and
of the game's formats is in
[cd32-universe-doc](https://github.com/vs-sr-dev/cd32-universe-doc).

It is also the start of **cd32kit**: `amiga/` knows nothing about Universe.

No game data is here: bring your own disc image, as a cue sheet with its tracks.

## Status

Playable: the introduction, dialogue, walking, the verb menus, going from room
to room, the music, saving and loading. English and Italian have been tried.
Nobody has played it to the end yet.

Saving is in the game's own menu (the verb bar, OPTIONS, the question mark, DISK
I/O). There is one save, as on the console. It is kept in `nvram/universe.nvr`
beside the program, the 1 KB of a CD32's memory byte for byte.

Missing:

- Paula, dual playfield, FMODE other than 0, SuperHires, the rest of Akiko. What a
  game asks of them is reported on stderr;
- the time a CD takes to load, and the time a blit takes: both are instant;
- the 68020's own instructions: the core is a 68000 that allows words at odd
  addresses. Universe has not needed more so far;
- native code: everything is interpreted, at about 480 frames a second without a
  window.

Hardware sprites are written but nothing seen so far uses them.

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

F11 or Alt+Enter: full screen. Esc: leave it, or quit. Q and W together skip the
introduction.

Without a window, for tests; the same presses always give the same pictures:

```sh
build/universe.exe "Universe.cue" --frames 2600 --every 250 --out shots \
    --press "1150+20:rw;1150+20:ff;1700+6:red" --verbose
```

## How it is made

| | |
|---|---|
| `amiga/m68k.*` | the 68000, from [mdkit](https://github.com/vs-sr-dev/mdkit) |
| `amiga/amiga.*` | chip RAM, copper, Blitter, bitplanes, sprites, CIAs, the CD32 pad |
| `amiga/eeprom.*` | the CD32's non-volatile memory, on its two wires |
| `amiga/disc.*`, `cdaudio.*` | cue sheets, ISO 9660, audio tracks |
| `amiga/hunk.*` | AmigaDOS load files |
| `universe/universe.*` | the boot, and the game's CD driver |
| `universe/window.*` | the SDL window |

Two things of the original are replaced, and the rest runs as it is on the disc:

1. the half of `loader` that needs AmigaDOS (opening and reading `intro.prg`);
2. the CD-ROM driver. `intro.prg` and `code.prg` carry a copy each, at `$77BD8`
   and `$8AF9C`, with one entry point: `d0` is the command (5 loads a file, 7
   plays tracks, 9 gives a track's length, 11 pauses, 12 resumes, 13 stops).

`tests/eeprom.cpp` checks the memory chip alone.

MIT licence.
