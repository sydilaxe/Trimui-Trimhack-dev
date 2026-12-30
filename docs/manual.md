# Trimhack: the manual

Trimhack is [NetHack 5.0](https://github.com/NetHack/NetHack) for the TrimUI Brick, Brick Hammer and Brick Pro under
MustardOS, played with the buttons alone. You explore a dungeon that is different every time, looking for the Amulet of
Yendor. It waits for you: nothing moves until you do. When your hero dies, that game is over.

This manual covers playing NetHack with Trimhack's buttons and menus. For the rules of the game itself, choose
**NetHack help** in the game menu, or read the Guidebook at [nethack.org](https://nethack.org).

![A new game, with NetHack's tiles](manual/tiles.png)

## Install and update

1. Copy `Trimhack-mustardos.muxapp` into the `ARCHIVE` folder of the first SD card.
2. On the Brick, open **Applications > Archive Manager** and install it.
3. Open **Applications > Trimhack**.

With Wi-Fi on, Trimhack looks for a newer version when it starts, and the slot screen then offers **Update to v...**. In a
game, use **START > Check for updates**; your game is saved first. Updating, either way, keeps your saved games, scores,
options, button choices and volumes.

## Start a game

![The save slots](manual/slots.png)

Trimhack first asks how you want to play: **Traditional**, the flat map from above, or **3D**, the same game as a lit
dungeon seen from an angle ([The 3D view](#the-3d-view)). It's only how the map is drawn: a saved game plays in
either, and **START > Map style** changes it any time. The one you used last is already picked out.

There are five save slots, each with its own hero. **A** plays a slot; an empty one starts a new game. **X** deletes the
game in a slot, after asking.

For a new game, type a name (**START** when done), then choose **Pick for me** or **Let me choose** for role, race, gender
and alignment. For a first game, a Valkyrie or a Samurai is a sturdy choice.

**To stop playing**, choose **START > Save and exit**. If MustardOS closes the app, the game saves itself into its slot.

**The screen:** messages at the top, the map in the middle, and two lines about your hero at the bottom. `HP` is your hit
points, `Pw` the power for spells, `AC` your armour (lower is better), `Xp` your experience level, `Dlvl` how deep you
are. The top-right corner says what **A** does where you stand.

## Buttons

| Button | On the map | In a list |
|---|---|---|
| **D-pad, left stick** | move; two directions together for a diagonal | move; left and right change tab |
| **B + direction** | run | |
| **A** | do what the top-right corner says | choose, or mark |
| **B** | cancel | back |
| **X** | every command | mark all |
| **Y** | what you carry | how many of a stack |
| **L1** | fire what is in your quiver * | page up |
| **R1** | apply or use a tool * | page down |
| **L2** | travel to a spot * | page up |
| **R2** | cast a spell * | page down |
| **F1** | zoom the map * | |
| **F2** | message log * | |
| **SELECT** | message log | |
| **START** | game menu | done |
| **MENU** | game menu | back |
| **Right stick** (Brick Pro) | look around the map; in 3D, turn and tilt the view | |
| **R3** (Brick Pro) | the whole level, and back | |
| **L3** (Brick Pro) | back to your hero, facing north | |

\* At first. These six are yours to change: see the next section.

**What A does** depends on where you stand: it takes the stairs or a ladder, picks up what lies there, drops through a trap
door or hole you know of, looks at a fountain, sink, altar or throne, and anywhere else searches for hidden things.

**To attack**, move into a monster. **To open a door**, walk into it.

### Put a command on a button

Press **X**, move to the command, and press **L1, R1, L2, R2, F1 or F2**. That button now runs it, and the list shows the
button beside the command. It is remembered. On a Brick or Brick Hammer, **Map overview** (Game tab) is a good one to
place, as there is no R3.

## Prompts

- **Which item?** A list of what fits. **A** chooses, **B** cancels.
- **Which direction?** The D-pad. **A** is yourself or right here, **L1** up, **R1** down.
- **Yes or no** and other short questions are buttons on the screen.
- **How many?** In a list where you can mark several things, **A** marks one, **Y** sets how many, **X** marks all, and
  **START** is done.
- **A spot on the map** (travel, look at): the D-pad moves the cursor, **A** picks, **B** cancels. **L1** and **R1** jump to
  monsters and objects, **L2** and **R2** to the stairs, and **X** lists more places.
- **Text** (a name, a wish, an engraving) has a keyboard: **A** types, **B** deletes, **Y** is a space, **X** changes to
  capitals and symbols, **START** is done, **SELECT** cancels. When you engrave, **L1** writes *Elbereth*, which many
  monsters won't cross.

![The keyboard](manual/keyboard.png)

## What you carry

![The inventory](manual/inventory.png)

**Y** opens the inventory. **A** on an item lists what you can do with it: eat, drink, read, wear, wield, zap, throw, drop
and so on. Items known to be blessed are green, cursed ones red and uncursed ones cyan.

The **character page** (START > Character) shows your hit points, power and experience, the six attributes, where you are,
and what fills each slot on your body. **A** on a slot offers what to do with that item, **X** shows NetHack's own
attributes and **Y** your conduct.

![The character page](manual/character.png)

## Every command

**X** opens them in six tabs; left and right change tab, and **A** runs the one you are on.

![The commands](manual/commands.png)

### Common

| Command | What it does |
|---|---|
| Context action (A) | what the A button does here |
| Search | look for hidden doors and traps next to you, for one turn |
| Search / rest 20 turns | the same for 20 turns, or until something interrupts you |
| Pick up | take what lies here |
| Inventory | what you carry |
| Fire quiver | shoot or throw what is in your quiver |
| Throw | throw any item |
| Apply / use | use a tool: a key, a lamp, a pick-axe, a bag |
| Travel to... | walk to a spot you pick on the map |
| Go down (>) | take the stairs or ladder down |
| Go up (<) | take the stairs or ladder up |
| Kick | kick a door, a box or a monster |
| Pray | ask your god for help: once in a while, and when in real trouble |
| Message log | the messages so far |

### Items

| Command | What it does |
|---|---|
| Eat | eat something you carry, or that lies here |
| Quaff (drink) | drink a potion, or from a fountain or sink here |
| Read | read a scroll or a spellbook |
| Wield weapon | take a weapon in hand |
| Swap weapons | change between your weapon and the alternate one |
| Fill quiver | choose what Fire shoots |
| Wear armor | put on armour |
| Take off armor | take it off |
| Put on accessory | put on a ring, an amulet or a blindfold |
| Remove accessory | take it off |
| Zap wand | use a wand |
| Drop | drop one item |
| Drop many | drop several at once |
| Loot box / bag | open a container lying here |
| Dip | dip an item into a potion, a fountain or water |
| Rub | rub a lamp or a stone |
| Invoke artifact | use an artifact's special power |
| Tip container | empty a container onto the floor |
| Adjust letters | give an item another letter |
| Name / call | name a monster, an item or a kind of item |
| Equipment worn | what you wear and hold |
| Count gold | how much gold you have |

### Actions

| Command | What it does |
|---|---|
| Open door | open a door beside you |
| Close door | close one |
| Fight (attack) | attack a square, even if you see nothing there |
| Force lock | break open a locked box with your weapon |
| Untrap | disarm a trap |
| Engrave | write on the floor |
| Sit | sit down: on a throne, for one |
| Jump | jump, if you can |
| Ride | get on or off a saddled mount |
| Chat | talk to someone beside you |
| Pay shopkeeper | pay for what you picked up |
| Offer sacrifice | offer a corpse on an altar |
| Wipe face | wipe your face clean |
| Toggle autopickup | pick up gold, scrolls, potions and other light things by walking over them, or not |

### Magic

| Command | What it does |
|---|---|
| Cast spell | cast a spell you know |
| List spells | the spells you know |
| Enhance skills | improve a skill you have trained enough |
| Turn undead | drive off the undead (Priests and Knights) |
| Monster ability | use the power of the monster you have turned into |
| Teleport | teleport, if you are able to |
| Pray | as in Common |

### Info

| Command | What it does |
|---|---|
| Character page | your hero at a glance |
| Look here | what lies here |
| Look at... | what something on the map is |
| What is a symbol | look something up in NetHack's encyclopedia |
| Attributes | what you know of your own abilities |
| Dungeon overview | the notable places you have found |
| Discoveries | the kinds of item you have identified |
| Conduct | the vows you have kept |
| Show terrain | the level without its monsters and objects |
| Message log | the messages so far |
| Map overview (whole level) | the whole level on the screen, and back |
| NetHack help | NetHack's own help |

### Game

| Command | What it does |
|---|---|
| Trimhack controls | the buttons, and what is on them now |
| Map overview (whole level) | as in Info |
| Map style (tiles / Fendeep / Lamplit / 3D / text) | the next map style |
| 3D look (Fendeep / plain) | the 3D view's stone: Fendeep's, or plain bricks |
| Map zoom + | closer |
| Map zoom - | further away |
| Toggle line walls | in the text style: walls as lines, or as NetHack's characters |
| Toggle fade to dark | draw what is out of sight darker, or not |
| Sound volumes | effects and ambience |
| Check for updates | look for a newer Trimhack |
| NetHack options | NetHack's own settings |
| Save and exit | save into this slot and leave |
| Quit (lose game) | give up this hero for good |
| Redraw screen | draw everything again |

## The game menu

![The game menu](manual/menu.png)

**START** or **MENU** opens it.

| Choice | What it does |
|---|---|
| Resume | back to the game |
| Character | the character page |
| Save and exit | save into this slot and leave |
| Controls and buttons | the buttons, and what is on them now |
| Map zoom in | closer; five steps |
| Map zoom out | further away |
| Map style | NetHack tiles, Fendeep, Lamplit, 3D or text; remembered |
| 3D look | in 3D: Fendeep's painted stone and ground, or plain bricks; remembered |
| Line-drawn walls (text) | in the text style: walls as lines, or as NetHack's characters |
| Fade to dark | what you remember but can't see now is drawn darker |
| Sound volumes | effects and ambience, 0 to 10 |
| Message log | the messages so far |
| NetHack options | NetHack's own settings |
| NetHack help | NetHack's own help |
| Check for updates | look for a newer Trimhack |
| Quit game (no save) | give up this hero for good |

**Fendeep** is Trimhack's own painted map style:

![Fendeep](manual/fendeep.png)

**Lamplit** is a flat map style drawn from the 3D view's models:

![Lamplit](manual/lamplit.png)

### The 3D view

![The 3D view](manual/3d.png)

You carry a lamp. Lit rooms glow, dark ones show only what it reaches, and what you remember but can't see is dim and
blue. Lava, spells and explosions throw their own light. Walls on the near side of a room are cut low so you can see in.
The stone and ground are painted like Fendeep's; **START > 3D look** changes them to plain bricks and back.
A thin dark line runs round creatures, things and doors, to tell them apart from the ground and each other.

**On a Brick Pro**, the right stick turns the view left and right, and tilts it up and down. Up on the d-pad or left stick
is always away from you, whichever way you face, and the top-left corner says which way that is. **L3** faces north again.
Hold **B** with the right stick to slide the map instead.

Every other button does what it does on the flat map, and **Map zoom** brings the view closer. The overview (**R3**) stays
flat, with north at the top. Your pet has a pink frame.

## Sound

**START > Sound volumes** sets the effects (7 at first) and the ambience (5 at first) from 0, off, to 10.

**Effects** play for fighting and being hit, doors, kicks, stairs, levelling up, eating, drinking, praying, dying, and
picking up things and gold. NetHack also names sounds as they happen (a dog's bark, a splash, breaking glass, thunder,
laughter), and Trimhack plays those too: what you hear can come from something you can't see.

**The ambience** changes with the place:

| Where | What you hear |
|---|---|
| The Dungeons | cave air, dripping water |
| Gnomish Mines | cave air, a deep rumble |
| Minetown | quieter cave air, drips, a breath of wind |
| Sokoban | wind, faint cave air |
| The Oracle | fountains, dripping water |
| Medusa's island, the castle, Juiblex's swamp | running water |
| Gehennom | fire, a drone of dread, a rumble |
| The quest | wind |
| Vlad's Tower, Fort Ludios, the Wizard's Tower | strong wind over a low rumble |
| The Planes | rumble, gale, fire, water, and an eerie drone on the Astral Plane |

**Your own sounds:** the effects are WAV files in the app's `sounds` folder. `hit.wav`, `hit2.wav` and so on are takes of
the same sound, and one is picked at random. Replace them or add more. `sounds.txt` in that folder says which message or
event plays which sound; it explains itself at the top. Updating Trimhack puts its own files back, so keep copies.

## Files

Everything is in `MUOS/application/Trimhack` on the SD card.

| File | What it is |
|---|---|
| `save/` | your saved games, `slot1` to `slot5` |
| `.nethackrc` | NetHack's options, to edit as you like |
| `trimhack.cfg` | your buttons, map style, zoom and volumes |
| `dumplog/` | a summary of each finished game |
| `log.txt` | what the game printed last time |
| `launch.sh` | the start script, with the settings below |

To use a setting, remove the `#` in front of its line in `launch.sh`. An update replaces that file, so set it again after.

| Setting | What it does |
|---|---|
| `TRIMHACK_SOUND=0` | no sound at all |
| `TRIMHACK_BUFFER=2048` | a bigger sound buffer, if it crackles (1024 otherwise) |
| `TRIMHACK_UPDATE=0` | never look for a newer version |
| `TRIMHACK_JOYMAP=A=5,B=4` | other button numbers, if a system update has moved them |

## If something is wrong

- **The screen stays dark when it opens** (Brick Pro): wait a few seconds; Trimhack wakes the screen itself.
- **A slot is dimmed:** its game was saved by an older NetHack that this one can't read. Choosing it asks before a new game
  takes its place.
- **"Couldn't check for updates":** Wi-Fi is off, or GitHub can't be reached.
- **Anything else:** open an issue on Trimhack's GitHub page with `log.txt` from just after it happened.

## Credits

NetHack is by the NetHack DevTeam, under the NetHack General Public License, as is Trimhack. The recordings are public
domain (CC0), from OpenGameArt: `sounds/CREDITS.txt` names them. The font is DejaVu Sans Mono.
The models of Lamplit and the 3D view are from Super-duper NetHack by Trailmarks HQ, changed for Trimhack, under the
same licence: `SuperDuper-LICENSE.txt`.
