# Trimhack

[NetHack 5.0](https://github.com/NetHack/NetHack) for the **TrimUI Brick, Brick Hammer and Brick Pro**
under **MustardOS (muOS)**, played with the buttons alone: no keyboard needed.

**Latest release:** [v0.7.1](../../releases/tag/v0.7.1) · [all releases](../../releases)

**Manual:** [docs/manual.md](docs/manual.md): every button, command and menu, sound and settings. Each release also has it
as `Trimhack-Manual.pdf`.

Trimhack is a new NetHack window port (`trimui`, in [`src/`](src)) drawn with SDL2:

- **Traditional or 3D**, asked when Trimhack starts: the flat map, or the same game as a lit 3D dungeon
  ([below](#lamplit-and-the-3d-view)). The last one used is offered first.
- **Five map styles**, switched in the game menu (START → Map style) and remembered: NetHack's own
  16×16 tiles shown at 2× (default), **Fendeep** (Trimhack's own painted 32×32 set, below), **Lamplit**
  (flat tiles drawn from the 3D models), **3D**, or coloured text with line-drawn walls. Five zoom steps each; the map follows the hero.
- **Fade to dark.** What you remember but can't see now is drawn darker, and fades as it leaves your sight
  (START → Fade to dark turns it off). You and the monsters you sense stay bright.
- **Command popup (X).** Every command, in tabs (Common, Items, Actions, Magic, Info, Game).
  Highlight one and press **L1, R1, L2, R2, F1 or F2** to put it on that button; saved in `trimhack.cfg`.
- **Prompts are popups.** "What do you want to eat? [fg or ?*]" becomes a list of those items;
  direction prompts take the d-pad; yes/no questions are buttons; names, wishes and engravings use an
  on-screen keyboard (L1 writes *Elbereth*).
- **Inventory actions.** Y opens the inventory; A on an item offers what makes sense for it (eat, quaff,
  wear, put on, zap, apply, drop, throw, ...). In the tile styles, lists show each item's picture.
- **Character page** (START → Character, or Info in the command popup): the hero's portrait, hit points,
  power and experience as bars, the six attributes, armour class, gold, where you are, how you are, and
  every equipment slot with what is in it. A on a slot offers what to do with that item; X shows NetHack's
  attributes, Y the conduct.
- **Context button.** A goes up or down stairs, picks up what is here, or else searches; the top-right
  corner says which.
- **Sound.** Effects for fighting, doors, kicks, stairs, levelling up, eating, drinking, praying, dying
  and picking things up, and a **cave ambience made live** that changes with the place (below). NetHack
  5.0 also names its own sounds as they happen (pets barking and mewing, splashes, breaking glass,
  explosions, falling rock, thunder, laughter, hissing), and Trimhack plays those too.
- **Brick Pro:** the right stick looks around the map (in 3D it turns and tilts the view), R3 shows the whole level, L3 comes back.
- **Five save slots.** The start screen lists each slot's hero (name, race and role, experience level,
  where, turn); A plays a slot, X deletes its game. The game saves itself if MustardOS closes it.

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
| Right stick (Pro) | look around the map; in 3D, turn and tilt the view (with B held: look around) | |
| R3 / L3 (Pro) | whole-level overview / back to the hero | |

Picking a spot on the map (travel `_`, look `;`): the d-pad moves the cursor, A picks, B cancels,
L1/R1 jump to monsters/objects, L2/R2 to stairs, X lists the rest.

Buttons are read from MustardOS's `muOS-Keys` controller as raw joystick numbers (so A stays A whatever
the A/B layout setting), detected at run time on the Brick and the Brick Pro — see
[Trimui-Brick-Resources](https://github.com/sydilaxe/Trimui-Brick-Resources) `docs/input.md`.
`TRIMHACK_JOYMAP=A=5,B=4,...` in `launch.sh` changes the numbers if a firmware moves them.

## Fendeep

Trimhack's own tileset: a painted, earthy faerie-tale dungeon (worn flagstones, weathered stone,
gnarled folk), made entirely by [`tools/tileset/fendeep.py`](tools/tileset/fendeep.py) at build time
(no outside art). Each tile is drawn large with soft lit shapes, paper grain and darker wash edges,
then shrunk to 32×32, shown 1:1 on the Brick. Objects, monsters, traps and effects are see-through
(magenta key) and drawn over the floor actually under them. Stage 1 painted the terrain, traps, effects
and every object. Stage 2 paints every monster ([`tools/tileset/monsters.py`](tools/tileset/monsters.py)):
each is drawn from a body plan picked by its class (standing folk, four-legged beasts, insects and spiders,
serpents and nagas, fish, bats and birds, dragons, blobs, jellies, fungi, vortices, elementals, golems,
the dead, angels and demons), then shaped by NetHack's own data for it: its colour, its size, and words in
its name (a lord wears a circlet, a king a crown, a wizard a starry pointed hat and staff, a soldier a helm
and spear, a dwarf a beard and pick, a Valkyrie a winged helm, a tourist a straw hat and camera).
`make fendeep` rebuilds `build/fendeep-nh5.bmp` and a sheet of every tile (`build/fendeep-nh5-sheet.png`);
it needs Pillow.

## Lamplit and the 3D view

NetHack 5.0 only. The models (every monster, object, trap and fixture) come from
[Super-duper NetHack](https://github.com/trailmarkshq/super-duper-nethack) by Trailmarks HQ, which plays
NetHack in a browser with three.js. There is no browser on the Brick, so only the models are used, exported
once as plain triangles into `package/superduper/models.sdm.gz` ([how](tools/superduper/README.md)).

- [`src/r3d.c`](src/r3d.c) is a small software renderer: triangles into colour, normal and depth, then light
  worked out once per pixel. It runs on the CPU, so it needs no 3D driver, and works in CI.
- [`src/view3d.c`](src/view3d.c) turns the map into the scene: walls as blocks (low on the near side of a
  room), the hero's lamp, light standing on lit squares, shadows, creatures gliding from square to square,
  beams, explosions and sparks. It shows only what the flat map shows. It draws only when something changes.
- [`tools/tileset/lamplit.py`](tools/tileset/lamplit.py) ties the models to NetHack's tile list, and
  [`lamplit.c`](tools/tileset/lamplit.c) draws Lamplit's 64×64 tiles with the same renderer (`make lamplit`).
- Its stone, floors, water and lava are Fendeep's, painted as surfaces that repeat without a seam by
  [`fendeep3d.py`](tools/tileset/fendeep3d.py). START → 3D look switches to the renderer's own plain bricks.
- A thin dark line runs round creatures and things, just outside them, and along the walls' edges.
- The view is drawn at half the screen's resolution. `TRIMHACK_3D_SCALE` in `launch.sh` changes that: `1` is
  sharpest, `3` fastest. `TRIMHACK_3D_TIME=1` writes each picture's time to `log.txt`.

## Sound

All recordings, all **CC0** (public domain), from OpenGameArt: see
[`package/sounds/CREDITS.txt`](package/sounds/CREDITS.txt). [`tools/sounds/make_sounds.py`](tools/sounds/make_sounds.py)
downloads the packs (checked by SHA-256), picks the takes, trims and levels them, and writes
`package/sounds/` and `package/ambience/` (committed, so the build doesn't need it).

Effects are WAV files in the game's `sounds/` folder, several takes each (`hit.wav`, `hit2.wav`, ...):
one is picked at random, never the same twice running. Replace or add takes freely.
[`sounds/sounds.txt`](package/sounds.txt) says which message plays which sound (regular expressions,
first match wins). Stairs, level up, pickup and gold, and eating and drinking are played by the game
itself.

NetHack 5.0 has its own sound interface: as things happen it names them (`se_door_open`, `se_splash`,
`se_canine_bark`, ... 185 in all, in its `include/seffects.h`). Trimhack registers itself as 5.0's sound
library ([`src/trimui_sound.c`](src/trimui_sound.c), `SND_LIB_TRIMUI` in the patch) and plays each one by
the `@` lines at the end of `sounds.txt`: `splash @splash @loud_splash ...` plays `splash.wav` for those
effects. 136 have a recording of their own, and 47 more borrow the nearest one (a horse whinnies with the
dog's whine, bees buzz with the hiss, a zap plays the prayer chime). Only applause and the confirm-prompt
sound (`paranoid_confirmation`) stay quiet. When an effect plays, the message that goes with it doesn't play a second
sound. The two cover different ground: 5.0 has no effects for fighting, eating or stairs, and none for a
potion shattering on a wall, so those still come from messages. `TRIMHACK_SOUNDLOG=1` prints each effect
and sound as it plays.

The ambience is recorded loops (`ambience/*.ogg`: cave air, dripping water, a river, fire, wind, a deep
rumble, an eerie drone, a dread drone) layered per place and crossfaded as you move:

| Where | Layers |
| --- | --- |
| The Dungeons | cave air, dripping water |
| Gnomish Mines | cave air, a deep rumble |
| Minetown | quieter cave air, drips, a breath of wind |
| Sokoban | wind, faint cave air |
| The Oracle | fountains and dripping water |
| Medusa's island, the castle, Juiblex's swamp | running water |
| Gehennom | fire, a dread drone, rumble |
| The quest | wind |
| Vlad's Tower, Fort Ludios, the Wizard's Tower | strong wind over a low rumble |
| Planes of Earth / Air / Fire / Water, Astral | rumble / gale / fire / water / an eerie drone |

Volumes are in the game menu (START → Sound volumes). Sound follows the Brick notes: 48 kHz float stereo
through SDL (PipeWire on MustardOS), a 1024-frame buffer (`TRIMHACK_BUFFER`), the device reopened when
one comes or goes; `TRIMHACK_SOUND=0` turns it off. `make audiotest` renders every ambience and effect
through SDL's disk driver.

## Install

1. Get `Trimhack-mustardos.muxapp` from the [latest release](../../releases/latest) (or a GitHub Actions
   build's artifacts).
2. Copy it into `ARCHIVE/` at the root of the SD card.
3. MustardOS: **Applications > Archive Manager**, install it. It lands in `MUOS/application/Trimhack/`.

Updating keeps your saves, scores, `.nethackrc`, button choices and volumes (none of them are in the
archive).

On the Brick Pro the screen can stay dark when an app opens under MustardOS: Trimhack runs
`wake_screen.sh` 0.4 s after its window opens and rebuilds its renderer 2.5 s later, on a timer, so it
works while the first menu waits for a button.

## Build

Needs `make`, a C compiler, `git`, `python3`, `zip`, and zig 0.14 (`pip install ziglang==0.14.1`).

```bash
make package        # build/Trimhack-mustardos.muxapp (device binary built with zig)
```

```bash
make manual         # build/Trimhack-Manual.pdf from docs/manual.md (needs markdown-it-py and Chrome or Chromium)
```

`tools/manual.py` fails, and CI with it, when the commands, the game menu or the six buttons in the manual aren't the
game's.

```bash
make run            # desktop build in a window (needs SDL2 dev files)
```

How it is put together:

- `make` clones NetHack at tag `NetHack-5.0.1_Release` (released December 2026), its own copy of Lua included, into
  `build/nethack5` and applies [`patches/nethack-5.0.1-trimui.patch`](patches/nethack-5.0.1-trimui.patch)
  (registers the window port, puts saves in slots, lets it know when the game is picking a map position,
  drops `compress`).
- NetHack's own Linux hints build its tools (makedefs, dlb, tilemap, tile2bmp) on the build machine to make
  `nhdat` (the Lua level files included), `nhtiles.bmp` and the generated sources; the data is the same on the
  device (both LP64, little-endian). Lua is compiled into the game.
- The game is cross-compiled with `zig cc -target aarch64-linux-gnu.2.28 -mcpu=cortex_a53` against a stub
  `libSDL2-2.0.so.0` (the firmware's SDL2 is used at run time). The binary needs glibc 2.25 or newer.
- Fendeep is painted for 5.0's tile list: each monster's male and female tile (folk get long hair and no
  beard on the female one; a monster that is always one sex looks the same on both), the stone statue 5.0
  draws for every monster, and its new map tiles and objects.

### NetHack 3.6.7

The port also still builds against NetHack 3.6.7: add `NHV=3` to any target (`make NHV=3 run`,
`make NHV=3 package`). It uses `build/nethack`, [`patches/nethack-3.6.7-trimui.patch`](patches/nethack-3.6.7-trimui.patch)
and its own output folders (`build/desktop-nh3`, `build/device-nh3`). [`src/nhcompat.h`](src/nhcompat.h) covers the
differences between the two. Each save slot records the NetHack version that wrote it. 5.0.1 loads
games saved by 5.0.0. It can't load a 3.6.7 save, so the slot list marks one with its version and offers to start a new game there.

Desktop keys (for testing): arrows move, Enter = A, Esc = B, Tab = X, Insert = Y, PgUp/PgDn = L1/R1,
Home/End = L2/R2, F1/F2, F9 = SELECT, F10 = START, and letters go straight to NetHack.
`TRIMHACK_SCRIPT=file` plays scripted button presses and saves screenshots (see `src/tui_input.c`).

## Versions and releases

The version is `TRIMHACK_VERSION` in [`src/version.h`](src/version.h) (`make version` prints it); the
game menu's title and `log.txt` show it, and the package carries it in `VERSION`. The manual has a picture of the
game menu: `make menu-shot` (needs Pillow) takes it again for a new version.

To release: set the new version in `src/version.h` and the **Latest release** line above, merge that, then push a tag `vX.Y.Z` (or create a release on GitHub, or run the **build** workflow by hand
with `release_tag` filled in). CI builds the package **as the tag's version**, checks that the binary
and `VERSION` carry it, and publishes `Trimhack-mustardos.muxapp` and its `.sha256` with
[`.github/release-notes.md`](.github/release-notes.md). CI fails when
the tag isn't that version, when the two differ, or when they are behind the newest tag.

## Updates

[`src/update.c`](src/update.c) and [`src/net.c`](src/net.c) are the updater the other sydilaxe apps share
(Mbed TLS for HTTPS, pinned and checked by SHA-256 at build time; `cacert.pem` beside the game). It
asks `api.github.com` for this repository's latest release and, if it is newer than the game,
downloads `Trimhack-mustardos.muxapp` and swaps the changed files in, each checked before any is
replaced. It never writes the player's files: `save/`, `dumplog/`, `.nethackrc`, `trimhack.cfg`,
`record`, `logfile`, `xlogfile`, `perm`, `log.txt`. Then the game exits with status 75 and `launch.sh`
starts the new one. The check is on by default on the device (`TRIMHACK_UPDATE=0` in `launch.sh` turns
it off) and off on the desktop (`TRIMHACK_UPDATE=1` turns it on). `make update-test` and
`make update-game-test` run it all against a local fake GitHub (`tools/fake_github.py`).

## Files on the device

| File | |
| --- | --- |
| `save/` | saved games: `slot1`..`slot5`, and `slotN.info` describing each for the start screen |
| `.nethackrc` | NetHack's options (made from `nethackrc.default` the first time) |
| `trimhack.cfg` | Trimhack's settings: button choices, tiles/text, zoom |
| `log.txt` | the game's output from the last run |
| `dumplog/` | a summary of each finished game |

## Licences

NetHack is under the NetHack General Public License (`NetHack-LICENSE.txt` in the package). Trimhack's
window port is under the same licence. DejaVu Sans Mono: Bitstream Vera / DejaVu licence.
The 3D models are Super-duper NetHack's (Trailmarks HQ), changed, under the NetHack General Public License
([`package/superduper/LICENSE.txt`](package/superduper/LICENSE.txt)). stb_truetype: public domain. `third_party/brick` and `tools/mksdlstub.py` come from
Trimui-Brick-Resources; the SDL2 headers are zlib-licensed.
