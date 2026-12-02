# Trimhack

[NetHack 3.6.7](https://github.com/NetHack/NetHack) for the **TrimUI Brick, Brick Hammer and Brick Pro**
under **MustardOS (muOS)**, played with the buttons alone: no keyboard needed.

**Latest release:** [v0.1.0](../../releases/tag/v0.1.0) · [all releases](../../releases)

Trimhack is a new NetHack window port (`trimui`, in [`src/`](src)) drawn with SDL2:

- **Tiles or text.** NetHack's own 16×16 tileset shown at 2× (default), or coloured text with
  line-drawn walls. Switch in the game menu (START); five zoom steps for each, the map follows the hero.
- **Command popup (X).** Every command, in tabs (Common, Items, Actions, Magic, Info, Game).
  Highlight one and press **L1, R1, L2, R2, F1 or F2** to put it on that button; saved in `trimhack.cfg`.
- **Prompts are popups.** "What do you want to eat? [fg or ?*]" becomes a list of those items;
  direction prompts take the d-pad; yes/no questions are buttons; names, wishes and engravings use an
  on-screen keyboard (L1 writes *Elbereth*).
- **Inventory actions.** Y opens the inventory; A on an item offers what makes sense for it (eat, quaff,
  wear, put on, zap, apply, drop, throw, ...).
- **Context button.** A goes up or down stairs, picks up what is here, or else searches; the top-right
  corner says which.
- Saved games are listed at start ("Continue as ..."); the game saves itself if MustardOS closes it.

## Controls

| Button | In the dungeon | In lists |
| --- | --- | --- |
| D-pad / left stick | move (two directions together: diagonal) | move |
| B + direction | run | |
| A | context action | choose / mark |
| B | (cancel) | back / cancel |
| X | command popup | mark all (multi-pick) |
| Y | inventory | how many (multi-pick) |
| L1 R1 L2 R2 F1 F2 | your commands (fire, apply, travel, cast, zoom, message log at first) | page up / down |
| SELECT | message log | |
| START / MENU | game menu | done (multi-pick) |

Picking a spot on the map (travel `_`, look `;`): the d-pad moves the cursor, A picks, B cancels,
L1/R1 jump to monsters/objects, L2/R2 to stairs, X lists the rest.

Buttons are read from MustardOS's `muOS-Keys` controller as raw joystick numbers (so A stays A whatever
the A/B layout setting), detected at run time on the Brick and the Brick Pro — see
[Trimui-Brick-Resources](https://github.com/sydilaxe/Trimui-Brick-Resources) `docs/input.md`.
`TRIMHACK_JOYMAP=A=5,B=4,...` in `launch.sh` changes the numbers if a firmware moves them.

## Install

1. Get `Trimhack-mustardos.muxapp` from the [latest release](../../releases/latest) (or a GitHub Actions
   build's artifacts).
2. Copy it into `ARCHIVE/` at the root of the SD card.
3. MustardOS: **Applications > Archive Manager**, install it. It lands in `MUOS/application/Trimhack/`.

Updating keeps your saves, scores, `.nethackrc` and button choices (none of them are in the archive).

## Build

Needs `make`, a C compiler, `git`, `python3`, `zip`, and zig 0.14 (`pip install ziglang==0.14.1`).

```bash
make package        # build/Trimhack-mustardos.muxapp (device binary built with zig)
```

```bash
make run            # desktop build in a window (needs SDL2 dev files)
```

How it is put together:

- `make` clones NetHack at tag `NetHack-3.6.7_Released` into `build/nethack` and applies
  [`patches/nethack-3.6.7-trimui.patch`](patches/nethack-3.6.7-trimui.patch) (registers the window port,
  lets it know when the game is picking a map position, drops `compress`).
- NetHack's own tools (makedefs, lev_comp, dgn_comp, dlb, tilemap, tile2bmp) are built and run on the
  build machine to make `nhdat`, `nhtiles.bmp` and the generated sources; the data is the same on the
  device (both LP64, little-endian).
- The game is cross-compiled with `zig cc -target aarch64-linux-gnu.2.28 -mcpu=cortex_a53` against a stub
  `libSDL2-2.0.so.0` (the firmware's SDL2 is used at run time). The binary needs glibc 2.17 or newer.

Desktop keys (for testing): arrows move, Enter = A, Esc = B, Tab = X, Insert = Y, PgUp/PgDn = L1/R1,
Home/End = L2/R2, F1/F2, F9 = SELECT, F10 = START, and letters go straight to NetHack.
`TRIMHACK_SCRIPT=file` plays scripted button presses and saves screenshots (see `src/tui_input.c`).

## Versions and releases

The version is `TRIMHACK_VERSION` in [`src/version.h`](src/version.h) (`make version` prints it); the
game menu's title and `log.txt` show it, and the package carries it in `VERSION`.

To release: push a tag `vX.Y.Z` (or create a release on GitHub, or run the **build** workflow by hand
with `release_tag` filled in). CI builds the package **as the tag's version**, checks that the binary
and `VERSION` carry it, and publishes `Trimhack-mustardos.muxapp` and its `.sha256` with
[`.github/release-notes.md`](.github/release-notes.md). Afterwards bump `src/version.h` and the
**Latest release** line above together (CI checks they match).

## Files on the device

| File | |
| --- | --- |
| `save/` | saved games |
| `.nethackrc` | NetHack's options (made from `nethackrc.default` the first time) |
| `trimhack.cfg` | Trimhack's settings: button choices, tiles/text, zoom |
| `log.txt` | the game's output from the last run |
| `dumplog/` | a summary of each finished game |

## Licences

NetHack is under the NetHack General Public License (`NetHack-LICENSE.txt` in the package). Trimhack's
window port is under the same licence. DejaVu Sans Mono: Bitstream Vera / DejaVu licence.
stb_truetype: public domain. `third_party/brick` and `tools/mksdlstub.py` come from
Trimui-Brick-Resources; the SDL2 headers are zlib-licensed.
