# The native game: building

`native/ct` is the game as C on [nativeshvc](https://github.com/jeff-strutb/nativeshvc), whose checkout is expected beside this one, in version
6.42 or later (one before 6.40.3 can lose the GPU on NVIDIA cards with the display filter on Vulkan). Run everything from the root of the repository. To play, take a
[download](../../../release/README.md) instead: it needs none of this.

## 1. The game's data, from your own cartridges

The data is copyrighted and never committed. `convert.py` checks both ROMs and writes `native/ct/assets/game.dat`, which the build puts beside the
program. It holds data only, in the form the game uses: no program code, no addresses of the console.

```bash
python3 native/ct/tools/convert.py
```

| Version | File in `references/` | SHA-1 |
|---|---|---|
| Chrono Trigger (USA) | `Chrono Trigger (USA).sfc` | `de5822f4f2f7a55acb8926d4c0eaa63d5d989312` |
| Chrono Trigger (Japan) | `Chrono Trigger (Japan).sfc` | `a82f0fba9bb111ffd0a878853a4563917d9b67bb` |

Both are needed: one program has both languages, and the player changes from one to the other while playing.

With the DS version in `references/` as well, `Chrono Trigger (USA) (En,Fr).nds` (SHA-1 `11f9e8204e484eab42181b210c9f214584be75bf`), the restored
English script is made too, and is what a new player sees ([RESTORED.md](RESTORED.md)). Without it the game has the two original languages.

With the disc of *Final Fantasy Chronicles* (Rev 1) in `references/` as well, its movies are put beside `game.dat` ([MOVIES.md](MOVIES.md)).
Without it the game is whole without them.

The downloads have the same converter in C (`native/ct/setup/convert`), a file for each part, which the game runs on its first launch. What is
changed in a part here is changed there too: `release/data.sh` stops when the two do not make the same bytes.

## 2. The icon

Both forms of it are in `native/ct/icon`. After a change of the square picture `icon_phone.png` this makes the computer's form, `icon.png`,
anew. It needs `rsvg-convert` (librsvg):

```bash
native/ct/icon/make.sh
```

## 3. The game

The engine's own tool configures and builds each platform (`headless`, `macos`, `ios`, `android`, `windows`, `windows-vulkan`, `linux`):

```bash
../nativeshvc/tools/nshvc-build macos native/ct
```

On Linux the compiler has to be Clang, so there it is `CC=clang ../nativeshvc/tools/nshvc-build linux native/ct`.

The result is in `native/ct/build/<platform>`. The game has no code of its own for any platform but what keeps its state together in memory
(`src/system/state.h`, `CMakeLists.txt`); hosts and renderers are the engine's.

A build made here has its data in it and asks for nothing. It keeps saved games, the quick save and the settings with the game, not in the
system's folders (`save_in_game_folder` in `src/system/main.c`); the downloads have places of their own
([release/README.md](../../../release/README.md)):

| The game on | keeps them in |
|---|---|
| macOS | `chrono-trigger-save`, beside the app; not in it, for that would break the app's signature |
| Windows, Linux | `save`, beside the program |
| a phone or tablet | the app's own storage, the only place the system allows |

What an earlier version kept in the system's folder is copied over once, and left there too. Where the game's folder cannot be written, the
system's is used, and the log says so. On a Mac a build made here has them in `native/ct/build`, so move them out before removing that.

`python3 native/ct/tools/check_state.py` reads the source and says whether every pointer in the game's state is known to the quick save and to
running ahead. `python3 native/ct/tests/localization.py` and `native/ct/tests/languages.sh` go over the texts of all languages.
