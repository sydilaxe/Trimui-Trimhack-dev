Trimhack: NetHack 5.0 for the TrimUI Brick, Brick Hammer and Brick Pro
under MustardOS. Played with the buttons only.

CONTROLS
  D-pad / left stick  Move. Press two directions together for a diagonal.
  B + direction       Run.
  A                   Context action: go up/down stairs, pick up, else search
                      (the top-right corner says which).
  B                   Cancel / back.
  X                   Command popup: every command, in tabs. Move to one and
                      press L1, R1, L2, R2, F1 or F2 to put it on that button.
  Y                   Inventory. A on an item: what to do with it.
  L1 R1 L2 R2 F1 F2   Your commands (at first: fire, apply, travel, cast,
                      map zoom, message log).
  SELECT              Message log.
  START / MENU        Game menu: save, map style (NetHack tiles / Fendeep /
                      Lamplit / 3D / text, remembered), 3D look, zoom, fade to dark (what
                      is out of sight drawn darker), sound, options, help.

  Brick Pro:
  Right stick         Look around the map (the view moves; acting brings it back).
                      In 3D: turn and tilt the view (hold B to look around).
  R3 (click right)    Overview: the whole level on the screen. Again to close.
  L3 (click left)     Back to your hero (in 3D, facing north again).
  (On the Brick, "Map overview" is in the X popup's Game tab: put it on a button.)

  Prompts are lists you pick from. A direction prompt: d-pad, A = here,
  L1 = up (<), R1 = down (>). Text (names, wishes, engraving) uses an
  on-screen keyboard: A types, B deletes, Y space, X shift, START done
  (L1 writes Elbereth when engraving).

  Picking a spot on the map (travel, look): d-pad moves the cursor, A picks,
  B cancels, L1/R1 jump between monsters/objects, L2/R2 to stairs.

SOUND
  Effects for fighting, doors, kicks, stairs, levelling up, eating, drinking,
  praying, dying and picking things up, and a cave ambience that changes
  with the place: the Gnomish Mines, Minetown, Sokoban, the Oracle, Medusa's
  island and the castle, Gehennom, the quest, the towers and the Planes.
  Volumes: START > Sound volumes (0 is off). All recordings, public domain
  (CC0): sounds/CREDITS.txt. The effects are WAV files in sounds/, several
  takes each (hit.wav, hit2.wav ...; yours can replace or add to them), and
  sounds/sounds.txt says which message plays which.
  NetHack 5.0 also names its own sounds as they happen (a pet barking or
  mewing, a splash, breaking glass, an explosion, falling rock, thunder,
  laughter, hissing); the @ lines at the end of sounds.txt say which
  recording each one plays.

UPDATES
  With Wi-Fi on, Trimhack checks for a new version when it starts. If there is
  one, the slot screen shows "Update to vX": choose it, and Trimhack downloads
  it and restarts. START > Check for updates does the same during a game (it
  saves your game first). Your saves, scores, options and settings are never
  touched. To turn the check off, set TRIMHACK_UPDATE=0 in launch.sh.

SAVE SLOTS
  Five slots. The start screen shows each slot's hero; A plays it (an empty
  slot starts a new game), X deletes the saved game in a slot.
  START > Save and exit saves into the slot you are playing.

FILES (in this folder)
  save/          your saved games, slot1..slot5 (START > Save and exit)
  .nethackrc     NetHack's options
  trimhack.cfg   Trimhack's settings and button choices (written by the game)
  log.txt        what the game printed last time (send it with bug reports)
  dumplog/       a summary of each finished game

The game saves by itself, into its slot, if MustardOS closes it.

NetHack is (c) Stichting Mathematisch Centrum and M. Stephenson, under the
NetHack General Public License (NetHack-LICENSE.txt). DejaVu Sans Mono:
see DejaVu-LICENSE.txt. The 3D models: Super-duper NetHack by Trailmarks HQ,
changed for Trimhack (SuperDuper-LICENSE.txt).
