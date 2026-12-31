# Chrono Trigger: bit-exact decompilation and native remaster

## Bring your classic game to a new generation

**Jeffrey Wilbur, Strut B, LLC** ·
[retro@strutb.com](mailto:retro@strutb.com)

If you hold the rights to a classic game, I would love to help it live again.
This repository shows what I do: I take a shipped cartridge back to readable,
commented source that rebuilds the original ROM byte for byte, check every
routine's C against the original's own code, and then bring the game to today's
hardware as a true native port, with no emulation of any processor. I take the approach of an art curator: preserving, then restoring the art as original to the intent and quality of the artist as possible.

Here all of that is done for the whole of Chrono Trigger, in both its American and Japanese versions, and Chrono Trigger Remastered runs on Mac, Windows, Linux, Android and iOS. From there a game can grow: widescreen, native resolution, touch controls,
and builds for the platforms your players use, all without losing the game they
remember.

- **Preserve** it: source you own and can read, maintain and build on, recovered
  from the code that shipped, checked against the original at every step.
- **Remaster** it: modern screens and controls, on the platforms your audience
  plays on today, with the feel of the original intact.
- **Reach new players**, and give your longtime fans the version they always
  pictured.

If you have a game you would like to see again, write to me at
[retro@strutb.com](mailto:retro@strutb.com).

## Chrono Trigger

This is a complete decompilation of *Chrono Trigger* for the Super Famicom and
Super NES (1995). It covers both the Japanese and American versions, along with
the sound driver they share. I decompiled the whole game twice, once to assembly
and once to C:

| | What it is | How it's checked |
|---|---|---|
| **ASM** | commented 65816 and SPC700 assembly, with names in place of addresses | it rebuilds both ROMs with 0 differing bytes |
| **C** | readable, documented C for every routine | it's tested to do exactly what the assembly does |

Every routine in the original is decompiled to both, including code the game
never uses. The full rules are in [the standard](docs/ct/STANDARD.md).

## License and ownership

**I claim no ownership whatsoever of the decompiled source code.**
*Chrono Trigger*, its code and its assets belong to their rights holders. The
assembly and C here are a reconstruction of their work, so they aren't mine to
own, license or give away. There's no game data in this repository. You need
your own copies of the ROMs to build anything.

I made this for preservation, and because I love this game. I want people to
still be able to read, study, build and play what Square made in 1995, long
after the cartridges and consoles are gone.

The tools are my own work, and I've dedicated them to the public domain under
[CC0 1.0 Universal](https://creativecommons.org/publicdomain/zero/1.0/). You can
use them for anything, and you don't need to ask or credit me. I chose CC0 over
the Unlicense because it includes a fallback license for countries where you
can't legally waive copyright.

## The Decompilation Standard

The purpose of a decompilation, as opposed to a recompilation, is preservation.
The goal is to recover the game itself, as it was written, so that it outlives
the original hardware and media. Being able to play it and port it is a welcome
side effect.

For a game written in C, bit-exact means that every function, built with the
original compiler, reproduces the original machine code byte for byte. Chrono
Trigger was written by hand in assembly, so there's no original compiler to
match. There are two tests instead. The assembly has to rebuild both ROMs byte
for byte, and the C for every routine has to do what its assembly does.

## Game background

Square released *Chrono Trigger* in Japan in March 1995 and in North America
that August. It came to the PlayStation in 1999, and that version reached
America in 2001 as part of *Final Fantasy Chronicles*.

Both cartridges are 4 MB HiROM FastROM with 8 KB of battery-backed RAM for saved
games, and no coprocessor. The main SNES CPU (a 65816) runs everything except
the sound. The SPC700 sound CPU runs its own driver, which the main CPU uploads
to it ([docs/ct/SOUND_DRIVER.md](docs/ct/SOUND_DRIVER.md)). Both programs were
written in assembly, and there's no sign of a compiler in the ROMs.

The scene program is unusual. It's compressed in the ROM, gets unpacked into
work RAM and runs from there, and it overwrites some of its own instructions
while it runs.

### Bank map

These addresses are for the US version. The Japanese ones are slightly shifted,
and the tools work out the difference.

| Where | What |
|---|---|
| `C0` | Field: the main loop, maps, people, the event engine and its commands, the vectors |
| `C1:0000-7FFF` | Battle display: menus, animation scripts |
| `C1:8000-FFFF` | Battle logic: the loop, turns, enemy scripts, attacks and damage |
| `C2:0000-7FFF`, `C6:E000-EE42` | World map: its engine, objects and scripts, the Epoch, text windows |
| `C2:8000-FFFF`, `FF:F548-FC56` | Menus, shops, name entry, saved games |
| `C3:0000-10CB` | Unpacking and the scene loader |
| `C3:1313` | Scene program, compressed. It's unpacked to `$7E:3000` and runs there |
| `C7` | Sound: the main CPU's side, and the SPC700 sound driver |
| `CC:E000`, `CD`, `CE`, `CF:E300`, `D1` | Battle display: battle start, effect scripts, transfers, interrupts |
| `FD:A8A5-B956` | Battle logic: a fighter's stats, items, experience |
| `FD:C000-FFFF` | Startup, the field's line tables, the title |

The game also writes two small pieces of code itself while it runs: a block move
at `$7E:9690` and an unrolled copy loop at `$7E:B574`.

Everything else in the ROM is data. It isn't in this repository, and the
assembly includes it from your ROM when you build.

## Chrono Trigger Remastered

https://github.com/user-attachments/assets/f2f3782e-b47c-46d5-8ce7-91759e677161

![The Millennial Fair in a 32:9 window](docs/ct/native/shots/ultrawide-fair.png)

This is my native port of the game, written in C from the finished
decompilation, with no emulation whatsoever. I want it to stay as close to the
original game as possible, with some added features for modern hardware.

It's written against [nativeshvc](https://github.com/jeff-strutb/nativeshvc), my
native engine for decompiled SNES games. nativeshvc provides what the SNES
provided, like the graphics, sound and input, but does it natively on modern
hardware. It's to decompiled SNES games what Unity is to its games: you write
the game against one API, and it builds for every platform the engine supports.

You can get it from the
[Releases page](https://github.com/jeff-strutb/chronotrigger/releases). You'll
need your own copies of the US and Japanese ROMs
([how to set it up](#playing-it)).

| ![The Epoch flying over a castle and forest](docs/ct/native/shots/epoch.png)<br>Flying the Epoch | ![Crono on top of the Black Omen, high above the Earth](docs/ct/native/shots/black-omen.png)<br>The Black Omen |
|---|---|
| ![A palace on a mountain above a sea of clouds](docs/ct/native/shots/zeal.png)<br>Zeal | ![The fair with a stick and buttons for touch](docs/ct/native/shots/touch-talk.png)<br>Touch controls on a phone |

- **Available on Mac, Windows, Linux, Android and iOS.** It's written true
  native from end to end, so any modern platform is viable for a port.
- **The cinematics from the PlayStation version, natively decoded with no
  re-encoding.** They play straight from the original data on your own disc, and
  they're upscaled to 4x in real time ([details](docs/ct/native/MOVIES.md)).
- Widescreen in any window shape, all the way out to 32:9. You see more of the
  world, and where the maps used to end, I added new scenery made from the
  game's own art ([details](docs/ct/native/WIDE_VIEW.md)).
- Native resolution on any display. Anything that rotates, scales or tilts is
  drawn at full resolution.
- No slowdown and no sprite flicker.
- The original soundtrack, played live by a native synthesizer. On the SNES,
  sound effects stole notes from the music. Now every note gets played!
- A restored English script, which brings back what was cut or toned down for
  the American release. It uses your own copy of the DS version
  ([details](docs/ct/native/RESTORED.md)).
- The original English and Japanese scripts, too. You can switch between all
  three any time while you play.
- Quick save anywhere, even in the middle of a battle or a cinematic
  ([details](docs/ct/native/PAUSE.md)).
- Touch controls built specifically for this game. You tap the person, enemy or
  menu item you want ([details](docs/ct/native/TOUCH.md)).
- Keyboard and controller buttons you can change to whatever you like.
- Optionally, "Cathode": my cutting edge shader for true CRT simulation.
- More than 180 bugs in the original fixed, and every one is documented
  ([the list](docs/ct/native/ORIGINAL_BUGS.md)).

Here's an example of the restored script. The 1995 version is on the left, and
the restored one is on the right:

![Ayla's line in the 1995 English script and in the restored one](docs/ct/native/restored/ayla-both-like.png)

## Why there are two decompilations

When a game was written in C, you can feed the right C to the original compiler
and get the original bytes back, so one decompilation is enough. Chrono Trigger
was written in assembly, so no C will ever compile back to the same bytes. I
decompiled each routine twice instead, the same way I did for Aladdin, Stunt
Race FX and Rondo of Blood.

- **The assembly is byte exact.** It rebuilds both ROMs byte for byte, uses
  names for every address, and documents each routine the same way the C does.
  If the two ever disagree, the assembly and the original ROM are right.
- **The C is behavior exact.** Each routine makes the same writes to memory and
  hardware as its assembly, in the same order, and leaves the same registers and
  flags for whatever called it. It's written as normal, readable C, and it
  doesn't try to match the original's timing cycle for cycle. If the original
  has a bug that would crash the console, the C documents it and doesn't
  reproduce it.

Most routines are the same in the American and Japanese versions. Where they
differ, both versions are in the source side by side, so you can see exactly
what changed.

## The native game

The code for the remaster is in `native/ct`. I wrote the game's C from the
decompilation, routine by routine, and each update does one 60 Hz frame of the
original's work. There's no emulated processor, video chip, sound chip or memory
bus.

The features are listed [above](#chrono-trigger-remastered).
[BUILD.md](docs/ct/native/BUILD.md) explains how to build it, and
[PLAN.md](docs/ct/native/PLAN.md) covers the design.

### Playing it

The [Releases page](https://github.com/jeff-strutb/chronotrigger/releases) has
downloads for Mac, Windows, Linux (x86-64 and ARM), Android, iPhone and iPad.
They don't include any game data. The first time you start the game, it asks for
your US and Japanese ROMs, plus the PlayStation disc and the DS cartridge if you
have them. It checks each one by MD5 and sets itself up from there. After that
you won't need them again, even when you update.

Your saves are kept in the game's own folder, so **if you delete the game, you
delete your saves**. On Windows and Linux they're in `saves` next to the game.
On the Mac they're in `Chrono Trigger Data` next to the app. On phones and
tablets they're inside the app. There's more about this, and about how the
downloads are built, in [release/README.md](release/README.md).

## Current Status

There are two milestones, and I measure both in bytes of the original's code:

- **M1**: the C is written and passes the check against the assembly.
- **M2**: M1, and the assembly is also byte exact with names for everything.

`python3 tools/ct/progress.py` generates the numbers and pictures below, so
please don't edit them by hand.

<!-- progress:start -->
**M1 100.0%, M2 100.0%** of 548,063 B of code: both versions, the sound driver they share counted once, and code nothing reaches included.

```
M1  C written and certified by the equivalence check
    US  ████████████████████████████████████████  100.0%   277,163 / 277,163 B
    JP  ████████████████████████████████████████  100.0%   277,443 / 277,443 B
M2  assembly byte exact and symbolic as well
    US  ████████████████████████████████████████  100.0%   277,163 / 277,163 B
    JP  ████████████████████████████████████████  100.0%   277,443 / 277,443 B
```

![Progress of each version by part of the game](docs/ct/progress.svg)

![Every routine by part of the game, colored by status](docs/ct/progress-map.svg)

Each box is one routine, and its size is how many bytes of code it has. Blue is M2, light blue is M1 only, amber is written but not checked yet, and grey is still to do. If a routine is in both versions, it's drawn once at the US size with the lower status of the two. Hover over a box to see its name and address.

| | US | Japan |
|---|---|---|
| ROM image rebuilt from source | 0 differing bytes | 0 differing bytes |
| Routines certified | 3,825 of 3,825, and 152 of 152 in the sound driver | 3,820 of 3,820, and 152 of 152 in the sound driver |
| Instructions the check ran, sound driver aside | 124,908 of 125,940; 70 routines have some that never ran | 125,034 of 126,059; 66 routines have some that never ran |

A routine only counts once its C matches the assembly in every state that was tried, and then all of its bytes count, including any instructions those states never reached. Percentages are rounded down.
<!-- progress:end -->

## More

- [docs/ct/STANDARD.md](docs/ct/STANDARD.md): what each decompilation has to do,
  and how the C is checked.
- [docs/ct/WRITING.md](docs/ct/WRITING.md): how to read, write, name, file and
  check a routine.
- [docs/ct/SOUND_DRIVER.md](docs/ct/SOUND_DRIVER.md): the SPC700 sound driver,
  its memory and commands, and how its C is checked.

## Progress in detail

The totals include every byte of code in the game, even the code that nothing
seems to use. The tools find it by following calls, jumps, tables and pointers.

<!-- progress-detail:start -->
**Chrono Trigger (US)**

| Part | Code | Written, not certified | M1 | M2 |
|---|--:|--:|---|---|
| Field and events | 72,646 B | 0.0%: 0 B | `████████████` 100.0%: 72,646 B | `████████████` 100.0%: 72,646 B |
| Battle logic | 35,981 B | 0.0%: 0 B | `████████████` 100.0%: 35,981 B | `████████████` 100.0%: 35,981 B |
| Battle graphics | 68,394 B | 0.0%: 0 B | `████████████` 100.0%: 68,394 B | `████████████` 100.0%: 68,394 B |
| Menus and shops | 32,476 B | 0.0%: 0 B | `████████████` 100.0%: 32,476 B | `████████████` 100.0%: 32,476 B |
| World map | 33,376 B | 0.0%: 0 B | `████████████` 100.0%: 33,376 B | `████████████` 100.0%: 33,376 B |
| Scene program | 21,042 B | 0.0%: 0 B | `████████████` 100.0%: 21,042 B | `████████████` 100.0%: 21,042 B |
| Unpacking and scene loader | 4,037 B | 0.0%: 0 B | `████████████` 100.0%: 4,037 B | `████████████` 100.0%: 4,037 B |
| Sound, S-CPU side | 2,668 B | 0.0%: 0 B | `████████████` 100.0%: 2,668 B | `████████████` 100.0%: 2,668 B |
| Sound driver (SPC700) | 6,543 B | 0.0%: 0 B | `████████████` 100.0%: 6,543 B | `████████████` 100.0%: 6,543 B |
| **All** | 277,163 B | 0.0%: 0 B | `████████████` 100.0%: 277,163 B | `████████████` 100.0%: 277,163 B |

**Chrono Trigger (Japan)**

| Part | Code | Written, not certified | M1 | M2 |
|---|--:|--:|---|---|
| Field and events | 72,646 B | 0.0%: 0 B | `████████████` 100.0%: 72,646 B | `████████████` 100.0%: 72,646 B |
| Battle logic | 35,981 B | 0.0%: 0 B | `████████████` 100.0%: 35,981 B | `████████████` 100.0%: 35,981 B |
| Battle graphics | 68,548 B | 0.0%: 0 B | `████████████` 100.0%: 68,548 B | `████████████` 100.0%: 68,548 B |
| Menus and shops | 32,716 B | 0.0%: 0 B | `████████████` 100.0%: 32,716 B | `████████████` 100.0%: 32,716 B |
| World map | 33,305 B | 0.0%: 0 B | `████████████` 100.0%: 33,305 B | `████████████` 100.0%: 33,305 B |
| Scene program | 20,999 B | 0.0%: 0 B | `████████████` 100.0%: 20,999 B | `████████████` 100.0%: 20,999 B |
| Unpacking and scene loader | 4,037 B | 0.0%: 0 B | `████████████` 100.0%: 4,037 B | `████████████` 100.0%: 4,037 B |
| Sound, S-CPU side | 2,668 B | 0.0%: 0 B | `████████████` 100.0%: 2,668 B | `████████████` 100.0%: 2,668 B |
| Sound driver (SPC700) | 6,543 B | 0.0%: 0 B | `████████████` 100.0%: 6,543 B | `████████████` 100.0%: 6,543 B |
| **All** | 277,443 B | 0.0%: 0 B | `████████████` 100.0%: 277,443 B | `████████████` 100.0%: 277,443 B |
<!-- progress-detail:end -->

```bash
python3 tools/ct/build.py          # build both ROMs from source and compare them with yours
python3 tools/ct/equiv.py          # check the C against the assembly, one routine at a time
python3 tools/ct/equiv.py --linked # the same, with the C calling C
python3 tools/ct/equiv.py --plant 200  # break 200 routines on purpose to test the check itself
python3 tools/ct/ccheck.py all     # compile every C file for both versions and check how it's filed
python3 tools/ct/spcbuild.py       # build the sound driver and compare it
python3 tools/ct/spcequiv.py       # check the sound driver's C
python3 tools/ct/progress.py       # update the numbers and pictures on this page
```

### How the C is verified

For each routine in each version, `equiv.py` sets up a made-up starting state,
runs the original's code in a 65816 interpreter, runs the C from the same state,
and compares the two. It does this with many different states and looks at:

- every write to memory and hardware, in order
- all of memory at the end
- the registers and flags that the calling code reads

Any difference fails the routine. Every routine is checked on its own, calling
the original's code, and then again with C calling C. They all pass both, in
both versions. The numbers above only count the first check. For the American
version, the second one used up to 200 random states per routine instead of
1,500. The sound driver has its own check, `spcequiv.py`, which runs every
instruction.

This is a lot of testing, but it isn't a mathematical proof. The states are made
up and don't come from recorded gameplay, reads aren't compared one by one, and
some instructions are never reached (they're counted in the table above).
When I break routines on purpose with `--plant`, a small number of those breaks
go unnoticed. Section 6 of [the standard](docs/ct/STANDARD.md) has all the
details.

### Commit checks

A routine isn't finished until it's documented and filed with the code it
belongs to. The pre-commit hook rejects routines without a full header, files
named after an address, raw addresses in the assembly, and any ROM data. Every
commit and its message also go through a provenance check.

### Architecture

    src/ct/                 the C decompilation, by area: field, battle, btlgfx, menu, world,
                            scene, system, sound, with the headers in include/
    asm/ct/                 the assembly decompilation, in the same areas
    config/ct/              names of RAM and ROM tables, jump tables, entry points, and places that aren't code
    tools/ct/               ROM reader, code map, version matching, generators, build, checks, progress
    tools/common/           the commit checks
    .githooks/              the hooks that run them
    docs/ct/                the standard, how to write and check a routine, the sound driver, the pictures
    native/ct/              the native game
    release/                builds, checks and publishes the downloads
    references/             your ROMs (not tracked)
    build/                  everything generated (not tracked)

### Building & Setup

You'll need Python 3, git and a C++ compiler, plus clang if you want to run the
checks on the C.

- **`./setup.sh`** checks both ROMs, downloads and builds asar 1.91 into
  `build/ct/asar`, installs the git hooks, and generates the C headers and
  assembly includes. It doesn't install anything on your system. You can also
  run one part at a time with `./setup.sh roms`, `asar`, `hooks` or `generate`.
- **`python3 tools/ct/build.py`** builds both ROMs, using the data from yours.

### Reference ROMs (you supply; not tracked in git)

```
references/Chrono Trigger (USA).sfc
    SHA-1  de5822f4f2f7a55acb8926d4c0eaa63d5d989312     4,194,304 bytes
    MD5    a2bc447961e52fd2227baed164f729dc
references/Chrono Trigger (Japan).sfc
    SHA-1  a82f0fba9bb111ffd0a878853a4563917d9b67bb     4,194,304 bytes
    MD5    9d56fb54af198d43dcd62550767999df
```

These are dumps without a copier header. The tools check the SHA-1 and won't
accept any other dump.
