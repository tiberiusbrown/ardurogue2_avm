# ardurogue2_avm

Complete input-to-render turn benchmarks and the 100 ms performance
limit are documented in [bench/README.md](bench/README.md).
The free-form dungeon generator, validation measurements, and example maps
are documented in [docs/floor-generation.md](docs/floor-generation.md).
The deterministic host-native autoplay simulator, CLI, telemetry, and fixed-seed
validation are documented in [sim/README.md](sim/README.md).
The player-observation agent, runtime preferences, and evolutionary tuner are
documented in [docs/EXPLORER_AGENT.md](docs/EXPLORER_AGENT.md).
Run `python sim/check_balance.py` for a 10,000-seed balance scorecard with
floor mortality band checks; setup and options are in [sim/BALANCE.md](sim/BALANCE.md#human-readable-10k-scorecard).

This project builds an AVM image using an installed AVM SDK. It is a small
turn-based dungeon crawl for a 128x64 monochrome screen.

## Game

Every character starts with an equipped torch. Innate sight is one tile; lights,
rings of illumination, and amulets of brilliance add sight, capped at six tiles.
Blindness temporarily reduces sight to the player's tile while explored terrain
remains remembered. The Character screen shows effective light radius. The
offhand slot accepts one light or shield, with no bow or two-handed weapon
restriction.
Candles, torches, and lanterns burn probabilistically on elapsed turns; inventory
labels show approximate remaining turns. Shields add intrinsic defense and share
ordinary equipment enchantment and curse rules. See the mechanics, validation,
and balance measurements in [the implementation report](docs/LIGHTING_OFFHAND_BLINDNESS.md).

Descend through 16 dungeon depths, defeat the Lord of Darkness on the last
depth, pick up the Yendor Amulet, then climb back to the surface to win.
Upward travel is blocked until the Amulet is acquired. After that, downward
travel is blocked. Death also ends the run.

Most floors have connected rooms, corridors, doors, monsters, food, potions,
scrolls, weapons, armor, helms, boots, rings, and amulets. Depths 3-15 can
instead be open caves with no doors: one floor in four on the way down and one
in two on the way back. Explore the dungeon, fight by
walking into enemies, manage hunger, and gain levels. Only the active floor
exists. Descending permanently discards it. On the return journey, each depth
is a newly generated floor,
distinct from the floor at that depth during descent. Ascent floors have fresh
terrain, doors, and monsters, but no ordinary random loot or artifacts. This follows the
classic Rogue nonpersistent-floor model and saves 112 bytes of AVM RAM.
The active floor's explored map uses one bit per tile, and a spare bit in each
door coordinate records whether that door is open and another whether it is
hidden. Each inventory item uses two
bytes: a type byte and an info byte. Ordinary items use six value bits, a cursed
bit, and an identified bit. Fueled lights use all eight info bits as remaining fuel.
Arrows use all eight info bits as unsigned quantity
(0..255); curse and identification bits have no meaning, and arrows are always
known. Wands use four charge bits, three modifier bits,
and an individual identification bit. Ground slots store coordinates and a
complete item.
Save version 35 stores one active floor, four companions, and the high score table in an
890-byte AVM `Game`. Generation uses one temporary feature descriptor and flash templates,
with no room records. Version 33 and older saves are incompatible; no migration is attempted.
Ammo, weapons, and armor each occupy contiguous `ItemType` ranges. Inserting
Ammo near Food and bows within Weapons shifts raw saved item IDs. Long sword and chain mail preserve
the former generic equipment baselines. Equipment generation selects weighted
subtypes with independent enchantment and curse rolls. The former attack and
cached defense fields store strength and magic resistance.
It derives potion, scroll, ring, amulet, and wand appearances from the run seed
instead of storing mapping arrays. Nine bytes track discoveries across 68
identifiable types. It stores monster potion effects,
enemy aggression and disguises, player speed, and accessory slots.

The twenty potions include healing, strength, dexterity, experience,
invisibility, harming, poison, confusion, paralysis, slowing, blindness,
See Invisible, Extra Healing, Restore Vitality, Haste, Levitation, Fire Resistance,
Fire, Mana Restoration, and Friendship. Every new run assigns each type a different color. Potions of the same type keep that
color until drinking one reveals its effect for the rest of the run. Healing
also removes poison's weakening, while strength removes weakening before it
can increase strength. Strength potions cap permanent base STR at 12; strength
rings and weakness adjust effective STR separately. Confusion, paralysis, slowing, and invisibility wear off
after several turns.

The sixteen scrolls include the original nine that identify or enchant an item, remove a curse,
teleport the player, map the floor, or affect visible monsters with fear,
torment, confusion, or poison. Reading a scroll reveals its type. Each run
randomly assigns unknown scroll descriptions, and scrolls of the same type
stack in inventory.

About one door in five is hidden. It looks and behaves like plain wall, and
monsters cannot use it. Choose **Wait/Search** beside it (any of the eight
neighboring tiles) to find it; this always succeeds unless you are paralyzed.
Mapping scrolls and digging wands also reveal hidden doors. The stairs and the
Lord are never sealed off, but other parts of a floor can be, and a teleport can
put you inside one.

Walk into a closed door to open it. **Close Door** shuts an open door directly
above, below, or beside you. With one such door it closes at once; with several it
asks for a direction. An item or creature in the doorway blocks it. Closing
takes a turn, and a closed door blocks sight and projectiles. Capable enemies
can open it again.

Every character starts with Magic Dart and 6/6 MP. Learn nineteen other spells from
five fixed themed, nonstacking spellbooks through 40 or 60 ordinary turns of study.
Prepare food and light, choose a quiet location, and press B to cancel between
animated study updates. Any gameplay message interrupts learning and keeps the
book. **Cast Spell** is third in the action menu, and A in the dungeon casts the
last spell again. The HUD shows MP. Mana
regenerates silently every 16 nonstarving turns, or every 8 with Meditation
(every 32 when cursed). Mana Restoration potions recover 50–100% of maximum MP.
Use Item opens a book member menu; each spell requires separate study and a
book remains until all its spells are learned. HP amulet regeneration is silent. See the complete roster, targeting,
controls, and validation in [the magic guide](docs/SPELLS.md).

Up to four persistent companions follow, swap places with you, fight nearby
hostiles, and recall when stranded. Learn Summon Hound/Spider/Wisp/Golem from
the reliably early Book of Companions, tame eligible creatures with scrolls,
thrown Friendship potions, or Domination wands, feed a wandering dog a food
ration, or receive an altar companion. Companions never strike passive monsters,
and a companion's strike makes its target aggressive.
Use **Companions** to inspect HP and conditions or confirm permanent dismissal.
Pets can die, intercept your spells, and retain their ordinary glyphs when tamed.
See [the companion guide](docs/PETS.md) and [measured results](docs/PETS-RESULTS.md).

The six additional scrolls hold nearby visible monsters, discover traps, summon
a hostile creature, teleport visible monsters, explode in fire, or display ground
objects. See [the consumables guide](docs/CONSUMABLES.md) for all effects, thrown
behavior, duration ordering, generation weights, and validation results.

Rings and amulets are separate item types, with eleven rings and twelve amulets including artifacts. Rings
can be worn two at a time, and one amulet can be worn. Their effects include
bonuses to combat, visibility, speed, physical protection, health, and experience, plus
sustenance, regeneration, life drain, clarity, conservation, ironblood, and
invisibility. Cursed accessories reverse applicable bonuses and cannot be
removed once equipped. Fire immunity protects against dragon breath, while a
cursed fire ring doubles its damage before magic resistance.
Their unknown descriptions are independently permuted each run. Equipping
weapons, armor, helms, boots, rings, or amulets identifies them; until then, item text hides
equipment bonuses and the true types of jewelry.

All sixteen regular enemy species and the Lord of Darkness use ArduRogue's
strength, dexterity, speed, physical protection, health, XP, flags, and floor
encounter weights. Bats and dogs wander until attacked. A passive dog cannot be
meleed; bumping into one offers it food instead, and feeding it makes it a
companion. A provoked dog fights normally and can no longer be fed.
See the [companion guide](docs/PETS.md#feeding-dogs). Mimics appear as items and
stay put until attacked, phantoms are invisible, and capable enemies open doors.
Trolls and the Lord regenerate. Rattlesnakes and the Lord can poison;
tarantulas, fallen angels, and the Lord can paralyze; incubi, fallen angels, and
the Lord can confuse. Dragon breath travels in a straight line up to five tiles
and bursts over a three-by-three area. Walls, closed doors, and other monsters
block the line. The player has a base speed of 4. Enemy speed values are turn
costs, as in ArduRogue: lower values act more often. Slowing doubles an enemy's
turn cost; a slowed player gives enemies more turns.

The nine wands are force, teleportation, digging, fire, striking, ice, polymorph, lightning, and domination. Each type has a permuted unknown appearance (long, short, slender,
thick, twisted, curved, glossy, or forked). Using or identifying a wand reveals that
appearance's type for the run. Every individual wand also has one modifier:
normal, cursed, unreliable, spreading, powerful, or overpowered. Its modifier
and exact charges remain unknown until that specific wand is used or identified,
even when its type is already known. A wand starts with 3–10 charges, never
stacks, and crumbles after its last charge. Enchanting adds four charges, up to
15. Remove Curse changes cursed and unreliable wands to normal without
identifying them. Wands appear only during descent. Lightning fires a range-6
ray for 6–10 magic damage and one visible nearby arc for 4–7. Powerful increases
those rolls to 10–14 and 7–10, then adds a 4–7 third hit. Spreading fires in
N/E/S/W order with one activation-wide hit mask; overpowered combines both.
Cursed lightning inflicts 8–12 player magic damage and no monster attack;
unreliable chooses a random cardinal bearing. See the [expansion report](docs/MAGIC-EXPANSION-RESULTS.md).

Choose **Use Item** and select a wand. Normal and powerful wands ask for a
direction; B cancels without spending a charge or turn. Cursed wands immediately
target the player, unreliable wands immediately choose a random cardinal
direction, and spreading wands fire in all four directions at once. Powerful
wands amplify their effect; overpowered wands combine spreading and powerful.
Each activation spends one charge and one turn. Non-digging shots show
ArduRogue's accumulating animated ray. Fire wands add an animated three-by-three
burst, or five-by-five when powerful. Dragon breath keeps its five-tile range,
ordinary three-by-three burst, and fire immunity rules. Its fire damage is now
6..13 with a one-in-three eligible-turn breath chance. Monster statistics are
listed in `src/combat.cpp`.

Select **Throw/Shoot** from the action menu, choose a potion, then press a
direction. It travels up to eight tiles and shatters on the first monster,
closed door, or wall. A hit applies the potion to that monster and identifies
its type; a miss consumes the potion without revealing it. Harming can kill a
monster, while healing and strength cure poison. Confusion, paralysis,
slowing, and invisibility affect monsters temporarily. Dexterity and
experience have no effect on monsters. Status messages announce when these
conditions begin, expire, or are cured.
Identify, enchant, and remove curse scrolls open a second item selection.
Canceling that selection still consumes the scroll, as in ArduRogue.

### Combat rules

New players start with 18 HP, STR 5, DEX 4, magic resistance (MR) 2, and
speed 4. Level-ups add 3 maximum HP and restore health. Every fourth level
adds 1 MR; `(level - 1) / 3` adds Aim. Levels do not increase STR or raw damage.

A physical attack works the same way for both sides:

1. **Hit.** The chance is 75%, plus 5% for each point the attacker's Aim
   exceeds the defender's Dodge (minus 5% for each point below), limited to
   25..95%.
2. **Damage.** Roll the weapon's listed range evenly, then add its enchantment
   and the Strength bonus.
3. **Defense.** Subtract the defender's Defense. A hit always deals at least 1.

The player's Aim is DEX plus the level bonus and rings of attack. Dodge is DEX
plus the Dodge of everything worn. A monster's DEX is both its Aim and its
Dodge, its damage is its STR plus 0..2, and its armor is its Defense. The
Strength bonus is -2 at STR 1-2, -1 at 3-4, 0 at 5-6, +1 at 7-8, +2 at 9-10, and
+3 at 11 or more.

Weapon families each have one trait:

| Weapon | Damage | Trait |
| --- | --- | --- |
| Dagger | 1-2 | Strikes twice |
| Spear | 2-5 | Reaches two squares ahead |
| Long sword | 3-6 | +1 Defense |
| Mace | 3-5 | Ignores Defense |
| Two-handed sword | 4-8 | Also hits every other adjacent foe; no shield |
| Short bow | 4-7 shot, range 5 | 1-2 in melee |
| Long bow | 5-8 shot, range 6 | 1-2 in melee |
| Stormbringer (artifact) | 5-8 | Arcs to neighbors and can drink your life |
| Glass Sword (artifact) | 10-14 | Can shatter |
| Hammer of Ruin (artifact) | 6-9 | Ignores Defense and can shove |

Unarmed attacks deal 1-3. Thrown arrows without a bow deal 1-2 at range 3.

Body armor, helms, and boots each have their own slot. Helms and boots are
listed with Armor in the inventory and share its map icon.

| Body armor | Defense | Dodge |
| --- | --- | --- |
| Leather armor | 1 | +2 |
| Ring mail | 2 | +1 |
| Scale mail | 3 | 0 |
| Chain mail | 3 | +1 |
| Splint mail | 4 | 0 |
| Plate mail | 5 | -2 |
| Dragonhide (artifact) | 4 | +1, and fireproof |
| Titan Plate (artifact) | 7 | -2 |

| Shield, helm, or boots | Defense | Dodge | Other |
| --- | --- | --- | --- |
| Buckler | 1 | +1 | |
| Round shield | 2 | 0 | |
| Tower shield | 3 | -2 | |
| Leather cap | 1 | 0 | |
| Iron helm | 2 | -1 | |
| Miner's helm | 1 | 0 | +1 light |
| Horned Helm (artifact) | 2 | 0 | +2 Strength |
| Helm of Seeing (artifact) | 1 | 0 | Sees the invisible |
| Leather boots | 0 | +1 | |
| Iron boots | 1 | 0 | |
| Soft boots | 0 | 0 | Foes notice your light later |
| Boots of Speed (artifact) | 0 | +1 | Move faster |
| Winged Boots (artifact) | 0 | +1 | Float over traps |

Cursed gear cannot be removed, and a cursed artifact usually turns its special
effect against you. Weapons, body armor, shields, helms, and boots can all be
enchanted from -3 to +3, which adds directly to damage or Defense. Generated
enchantment is -2 at 5%, -1 at 10%, 0 at 70%, +1 at 10%, and +2 at 5%, with a
separate one-in-eight curse roll.

Identified gear and lights carry their numbers in their names, in lists and in
messages: `long sword +1 (4-7 +1 def)`, `chain mail (3 def +1 dodge)`,
`miner's helm (1 def +1 light)`, `lantern (+3 light)`. Putting on gear, a ring,
or an amulet with a special effect also says what it does, such as "Your
footsteps become softer." or "You become immune to fire." The inventory adds a
line under the list saying what the selected item does. In lists a small square
in the margin marks gear in use and `!` marks a known curse.

### Ammunition and supplies

Choose **Throw/Shoot**, select arrows (the Ammo group precedes Potions), then
press a cardinal direction. Every accepted shot consumes an arrow and a turn,
including misses, empty shots, and blockers; arrows are not recovered. A shot
stops at the first monster, wall, or closed door and passes open doors.

Inventory holds one stack per item type: up to 255 arrows or 63 food rations,
potions, or scrolls. A pickup fills the existing stack and leaves excess on the
ground; a full stack refuses further pickups. The 91-outcome supply roll
allocates Food 15, Arrows 5, Potions 20, Scrolls 8, Weapons 8, Armor 6, Helms
3, Boots 3, Wands 4, Rings 2, Amulets 2, Lights 10, and Shields 5.

### Artifacts and relics

Each run schedules artifacts independently on depths 5-15: each equipment or
jewelry artifact has a 1 in 128 chance of appearing and each relic 1 in 32.
Relics are one-use treasures that are known on sight:

| Relic | Effect |
| --- | --- |
| Elixir of Life | Full HP and MP, +10 maximum HP, cures ailments |
| Titan's Blood | +2 Strength (up to 14) and +1 Dexterity |
| Scroll of Annihilation | Destroys every foe you see (the Lord takes 40) |
| Scroll of Stasis | Stops every foe on the floor for 12 turns (the Lord for 4) |
| Wand of Death | Slays one foe in a straight line, three charges |
| Wand of Storms | Lightning hits every foe you see, three charges |

See [the artifact list](docs/ARTIFACTS.md).

### The way back

With the Amulet, each floor holds 8 monsters from its own table, with at least
8 STR and 18 HP each. The game announces each stretch: the Lord's guard, war
drums, the rising dead, a pack, spiders, a rabble, and finally a dragon at the
exit. The beasts that can be companions hunt the Amulet's bearer.

### Controls

| Screen | Control | Action |
| --- | --- | --- |
| Title | A | Start a run or continue a saved run |
| Title with a save | B | Start a new run |
| Dungeon | Direction pad | Move, attack, or open a door |
| Dungeon | Move onto an item | Prompt to pick up each item on the tile, topmost first |
| Dungeon | Move onto stairs | Prompt to take the stairs |
| Dungeon | A | Repeat the last spell, wand, shot, throw, or equipment action |
| Item selection (Use Item) | A on gear in use | Put it away or take it off |
| Pickup or stairs prompt | A/B | Confirm or cancel the action |
| Dungeon | B | Open the action menu |
| Action menu | Left/Right | Switch between the **Actions** and **Game** pages |
| Action menu | Up/Down, A | Choose the highlighted entry |
| Action menu | B | Return to the dungeon |
| Close Door direction | Direction pad | Close that door |
| Close Door direction | B | Cancel without spending a turn |
| Status prompt | A | Continue a long message after `[more]` |
| Item selection | Up/Down, A | Select an item for the chosen action |
| Item selection | B | Cancel selection |
| Identify/Enchant/Uncurse target selection | B | Cancel without consuming the scroll or a turn |
| Throw/Shoot selection | Up/Down, A | Choose arrows or a potion; Ammo appears first |
| Wand direction | Direction pad | Fire the selected wand |
| Wand direction | B | Cancel without spending a charge or turn |
| Projectile direction | Direction pad | Shoot/throw cardinally; B cancels without a turn |
| Confirmation | A/B | Confirm or cancel abandoning the game |
| Projectile direction, full map | B | Return to the dungeon |
| Character screen | A/B | Return to the dungeon without spending a turn |
| Detect Objects map | A/B | Return to the dungeon without spending a turn |

The action menu covers only the right half of the screen, so the dungeon stays
visible behind it. It opens on the **Actions** page: Wait/Search, Use Item, Cast
Spell, Throw/Shoot, Drop Item, and Close Door. The **Game** page holds Character,
Full Map, Companions, Help, Save & Exit, and Abandon Game. An inverted bar marks
the selected entry.

**Help** is a library of seven categories (Basics, Survival, Combat, Gear, Items,
Magic & Friends, and The Dungeon), each holding a few short topics. Up/Down and A
choose a category and then a topic; on a page, A or the direction pad turns
pages; B goes back one level and finally returns to the menu. Reading takes no
turn. Each topic is one flash string in `src/help.cpp`, word-wrapped and split
into screens as it is drawn by `src/text.cpp`: `\n` ends a line, and an empty
line separates blocks, which are kept whole on a screen where they fit. Help
explains how things work in general and leaves item statistics and exact numbers
for the player to discover. The native tests check that no word is lost or runs
off the screen.

A repeats a spell, wand, or shot by asking for its direction or
target again; spells and wands that need neither take effect at once. Cursed
and unreliable wands are never repeated. With nothing to repeat, A waits a turn.
Repeating never removes a weapon or worn gear. At startup the game waits for A
to be released, so the press that launched it is not read as input.

Saving exits to the title screen. Continuing consumes the save so a death
cannot be undone by reloading it. Every finished run, including an abandoned
one, competes for the four-row high score table. The title and end screens show
each row's score and how the run ended, in words such as "Killed by a
rattlesnake", "Starved to death", or "Escaped with the Amulet!". The end screen
also describes the run that just ended and highlights its row. The inventory has 20 slots. Dropped items occupy an available empty
ground slot on the active floor; one slot remains reserved for the Lord's
Amulet drop until it dies. Compatible food, arrows, potions, and scrolls merge into
ground stacks when possible. If the ground cannot hold an item, the game asks for an
explicit discard confirmation. The amulet cannot be dropped.

The dungeon screen shows dungeon depth, player level, health, and mana above a
word-wrapped status area. **Hungry** appears beside the level when food runs low,
with a one-time message, and changes to **Starving** when it runs out. The
Character screen lists experience, combat statistics, light radius, food, and
active conditions. Messages from one action, including enemy responses,
accumulate there; the next action clears them. Longer messages pause at
`[more]` until A is pressed.

## Build

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=RelWithDebInfo -DAVM_SDK_ROOT=/path/to/avm-sdk
cmake --build build --config RelWithDebInfo --target ardurogue2
```

The device build uses the selected SDK's compiler, linker, image packager,
headers, libraries, and interpreter files. Without `AVM_SDK_ROOT`, the
top-level configure builds native tests and floor inspection tools instead.
Open this project folder in VS Code to use the default build task.

Object files and `ardurogue2.elf` are always written to this project's ignored
`build/` directory. The Arduboy FX package stays at the project root as
`ardurogue2.arduboy`.
When built from the parent `avm` repository, CMake builds and installs the SDK
automatically before building this project.

## Source layout

Twenty map features include ten reusable hidden traps, nine single-use
interactive objects, and a reusable holy symbol. Wait/Search can discover adjacent
traps (and always finds adjacent hidden doors); movement triggers traps and
offers object prompts before the enemy turn.
Monsters also trigger traps on movement and final knockback landings. They do
not avoid known traps; environmental kills grant no player XP/score. Visible
activations reveal traps without exposing invisible monster identities.
See [map features and validation](docs/MAP_FEATURES.md) for the full roster,
generation, save encoding, and simulator results.

`src/model.hpp` defines the saved game layout. `src/game.hpp` exposes gameplay
actions, and `src/game_internal.hpp` shares helpers between gameplay modules.
`src/features.cpp` implements positioned feature effects and shared choices.
`src/state.cpp`, `src/combat.cpp`, and `src/items.cpp` implement run state,
combat and turns, and inventory behavior. `src/combat_math.cpp` contains the
shared hit, weapon-roll, STR, absorption, and MR arithmetic. `src/world.cpp`
handles runtime terrain and visibility. `src/world_gen.cpp` grows terrain,
adds loops, and chooses doors/stairs; `src/world_gen_population.cpp` populates
entities independently. `src/world_gen_templates.hpp` holds packed flash data.
These modules compile into the native test program.
`src/persistence.cpp` handles save policy, `src/status.cpp` formats messages,
`src/render.cpp` draws the display, `src/text.cpp` word-wraps flash text,
`src/help.cpp` holds the in-game help, and `src/ui.cpp` handles controls and
modes.
`src/main.cpp` initializes the app and runs the outer event loop. The AVM has
a separate 256-byte stack and 1024 bytes of global memory.

The native game checks build independently of the AVM SDK:

```sh
cmake -S . -B build/native -DCMAKE_BUILD_TYPE=RelWithDebInfo
cmake --build build/native --config RelWithDebInfo
ctest --test-dir build/native -C RelWithDebInfo --output-on-failure
```

The native suite includes deterministic range/overflow checks, hit chance,
Strength and Defense arithmetic, weapon traits, helms, boots, and relics,
paired-seed melee/ring/MR/fire checks, equipment encoding, bounded rolls,
scroll/curse and pickup/drop checks, generic predicates and grouping, strength
potion caps, generation distributions and curse independence across 4,096 seeds
and all depths, subtype weighting and subtype/enchantment independence, all
equipment names and shared icons, mimic appearance/flag checks and rendering
comparisons, and save/layout tests.
Assertions use integer totals with tolerances; decimal means are diagnostic
output only.

Shared visibility branches are generated by `tools/generate_ray_sight.py` into
`src/ray_sight_generated.hpp`. The header is checked in; the native suite checks
that it matches its generator and compares the shared rays against the existing
ray implementation and world visibility. Regenerate it with Python after changing
the generator.

Light circles use a half-tile radius bias: radius one covers all eight adjacent
tiles, and larger radii have wider edges at their cardinal extremes. Radius zero
still shows only the player's tile; walls and closed doors still block rays.

The AVM build uses an 890-byte saved layout and two-byte items, eight-byte
monsters, and four-byte ground items. The production and benchmark builds have a
complete 234-byte maximum stack bound and zero analysis gaps within the 256-byte
VM stack. Future changes must continue checking the linker report. The dungeon
view takes no static RAM for its working buffers: it borrows the screen buffer's
top-right corner, which is cleared before the stats are drawn there. Explored
terrain is preserved separately from current sight. See the [companion report](docs/PETS-RESULTS.md)
for RAM, flash, final-ELF benchmarks, and paired balance validation.


The learned magic roster now contains twenty spells. Fireburst, Phase Step,
Chain Lightning, Slumber, and Blood Bolt append IDs 11–15; the original eleven
retain their costs and mechanics. Four companion summons append IDs 16–19.
Blood Bolt explicitly costs 3 MP and 3 current
HP and can kill its caster. The [spell guide](docs/SPELLS.md) contains all exact
effects, study durations, and generation weights. Save version 35 rejects older
raw layouts; the saved Game is 890 bytes.
