Trimhack: NetHack 5.0 for the TrimUI Brick, Brick Hammer and Brick Pro running MustardOS, played
with the buttons alone.

**Install on MustardOS**

Copy `Trimhack-mustardos.muxapp` into the `ARCHIVE` folder of the first SD card, install it from
**Applications → Archive Manager**, then open **Applications → Trimhack**. Installing over an older
version keeps your saved games, scores, `.nethackrc` and button choices (`trimhack.cfg`). From this
version on, Trimhack can also update itself over Wi-Fi.

**New in 0.7.2**
- 3D: a thin dark line runs round creatures, things and doors, to tell them apart from the ground and each other.
- Fixed: a new hero, if the game was closed before their first turn, could lose their slot's name and be taken for
  an old NetHack 3.6.7 game.

**New in 0.7.1**
- 3D has Fendeep's painted stone, floors, water and lava. START → 3D look switches to plain bricks and back.
- Brick Pro: in 3D the right stick turns and tilts the view. Up is always away from you; L3 faces north again.
- Fixed: in 3D, stray bits of wall showed where walls meet at corners.

**New in 0.7.0: 3D**
- Trimhack asks at the start how you want to play: Traditional, or 3D. 3D is the same NetHack 5.0 game and the
  same saves, drawn as a lit dungeon: your lamp, shadows, and spells that light the walls.
- Lamplit, a new flat map style, is drawn from the same models (START → Map style).
- The models are from Super-duper NetHack by Trailmarks HQ, changed for Trimhack.

**A manual**
- `Trimhack-Manual.pdf`, attached below: every button and command, prompts, the game menu, sound, files and settings.

**NetHack 5.0**
- Trimhack now runs NetHack 5.0.1, the December 2026 update: security fixes, and many bug fixes (among them
  spellcasting monsters summoning more often than intended).
- Games saved by NetHack 5.0.0 (Trimhack 0.6.0) carry on in 5.0.1. An older Trimhack can't load them
  again once 5.0.1 has saved them.
- Games saved by the 3.6.7 build can't be loaded by 5.0. Their slots show dimmed, marked with the
  NetHack version, and picking one asks before starting a new game there.

**Playing**
- Tiles (NetHack's own set at 2×) or text with line-drawn walls; START → game menu to switch, zoom, save.
- X: every command, in tabs. Highlight one and press L1, R1, L2, R2, F1 or F2 to put it on that button.
- Y: inventory; A on an item offers what to do with it. A on the map: stairs, pick up, or search.
- Prompts are lists, buttons, a direction prompt or an on-screen keyboard.

**Fendeep**
- Trimhack's own painted tileset, a third map style next to NetHack's tiles and text (START → Map style;
  remembered). Terrain, traps, effects, every object and every monster painted, the inventory and the
  character page included.

**Fade to dark**
- What you remember but can't see right now is drawn darker, and squares fade smoothly as they leave
  your sight. START → Fade to dark turns it off.

**Updates over Wi-Fi**
- Installed copies update themselves from here: the slot screen offers a newer release, or START →
  Check for updates. Saves, scores, options and settings are kept.

**Save slots**
- Five slots on the start screen, each showing its hero; A plays a slot, X deletes its game.

**Sound**
- Real recordings, all public domain (CC0, from OpenGameArt): fighting, being hit, doors, kicks, stairs,
  levelling up, eating, drinking, praying, dying, picking things up and gold, several takes each.
- NetHack 5.0's own sound effects: the game names its sounds as they happen, and Trimhack plays them.
  Pets bark, growl, whine and mew; you hear splashes, bubbling, breaking glass, explosions, falling rock,
  thunder, laughter, roars, hissing, chains, rustling paper and squelches. 183 of 5.0's 185 effects play a
  sound: 136 with their own recording, the rest borrowing the nearest one.
- Recorded ambience layered per place: cave air and drips, the Mines' rumble, rivers and fountains,
  Gehennom's fire and dread, wind in the quest and the towers, and the Planes. START → Sound volumes
  (0 turns either off).

**Brick Pro**
- The right stick looks around the map, R3 shows the whole level, L3 comes back to the hero.
- The screen wake now runs on a timer, so the screen comes on while the first menu waits.

**Logs**
- `log.txt` in `MUOS/application/Trimhack/` has the game's output from the last run: send it with any report.

The SHA-256 of the package is attached beside it.
