# Overkill VI

A plugin for **GTA VI 1.0.2.1**, for Larp and its forks with
[VISE](https://github.com/letilav0/VISE), that makes
heavy damage tear people apart, piece by piece. A bullet, a car or a blast takes off
the exact piece it hits: a hand, a forearm, an upper arm, a foot, a calf, a thigh or
the head. A heavy direct hit from a tank shell, rocket or grenade blows the whole body apart; any other blast takes the limbs nearest to it.
People who lose a limb go down conscious, crawling and writhing, and bleed out; lose
only a hand or a foot and they live on. Your best kills get a kill cam: a quick
slow-motion sweep, or an advanced one where time
freezes at the kill and the camera flies to the victim.

It uses the game's own dismemberment, injury, ragdoll, camera and blood-pool systems,
so everything you see is the game's native effect. It adds no models, textures or sounds.

**Updating from 1.x? Do a [fresh install](#install).** This is a big update, so expect some bugs: see [Known issues](#known-issues).

## What's new in 2.0.1

- **People, animals and cars no longer vanish.** Overkill's hidden copy of you could take along whoever had hold of you. It is now made
  while you are healthy and left alone, and anything that still goes along is put back.
- **More runners.** Overkill now finds the game by its contents instead of by the file name Larp gives it. Runners other than Larp and
  its forks are untested: please report how it goes.

## What's new in 2.0

- **Jason and Lucia on their own terms.** A new page, **Overkill: Jason and Lucia**, sets how long the two of you take to
  bleed out and, with *Separate tuning* on, a whole dismemberment tuning of your own, apart from everyone else's.
- **Quick setup covers everything.** It now has every setting in the menu, page by page, and opens once after you install 2.0.
- **Nobody drops dead from a leg.** Only the head and the heart kill at once. Any other killing hit leaves people down,
  screaming in their own voice, for at least a few seconds while they bleed out. You too, with *Gore on you* like NPCs.
  Losing a whole leg is always fatal, and nobody who has lost a limb gets back up.
- **Dismemberment has its own switch.** The old *Enabled* row is now *Dismemberment* and does only that: off, nothing
  comes off, not even by the game's own bullet cuts. Kill cams, wounds, bodies, impact damage and the rest carry on.
- **Clearer menus.** The main page turns each feature on or off; everything else has a page of its own:
  Dismemberment, Injuries, Crashes and impacts, Bodies and blood, Kill cam, and Presets and files.
- **Losing a hand or foot yourself.** With *Gore on you* you fall limp and scream in your character's own voice while you bleed out. The more you lose, the worse you scream, up to the screams the game keeps for being on fire;
  lose your head and you die at once. Without a right
  hand you can't hold a weapon; without a left one, none that takes both hands.
- **Character protection.** You and your companion lose limbs only with *Gore on you* on (off by default). Otherwise the player, the other protagonist and the game's persistent cast
  are always protected from Overkill's dismemberment and bleed-out. There are no switches to disable this.
  Old `SpareCompanions` and `SpareStoryCharacters` values are ignored, including in presets. Ordinary peds remain eligible
  for dismemberment, alive or dead, even if the game reports they cannot take damage or they share your group.
- **Car crashes and hard impacts.** A new page, **Overkill: Crashes and impacts**, in three groups:
  - *Extra damage*: extra injury from hitting the ground, walls and cars, inside or outside a car.
  - *Getting out of moving cars*: people keep the car's speed for a moment instead of stopping dead.
  - *Dismemberment from impacts*: separate limb settings for hitting the ground or walls, being inside a crashing
    car, and being hit by a car. These never share your guns' settings, even in Simple mode. People inside a
    crashing car are hurt but keep their limbs by default.
    A car that hits someone hard enough takes the limb nearest the bumper.

  You can be hurt in impacts; you and your companion lose limbs only with *Gore on you* on. Story characters are left to the game.
- **Wounds.** The game has its own wounds for each part of the body but uses them for few kinds of hit. Turn on
  *Wounds* and every kind leaves them, with or without dismemberment (off by default). Bumps and light crashes leave none.
  On you, blood and wounds come off the way the game always does it.
- **Sliders and lists in the menu.** Left and right change a value, so going too far is one press back. Needs a recent VISE;
  older VISE menus still step to the next value on each press.
- **Animal attacks.** Bites and mauling from any animal (dogs, alligators, cougars...) can
  now tear off body parts, on the living and on bodies. The part comes off when the animal lets go,
  not when it bites: one part per grab. A heavy bite takes what it hit, or the limb nearest the jaws
  if it hit the body, and a finished shake, death roll or grab takes what was in its jaws. Big animals
  can take whole limbs; small ones no more than a hand, forearm, foot or calf. No animal
  takes the head off; the game's own damage to the face stays. An animal
  killed before it lets go takes nothing. Animals leave someone alone who is down
  after losing a limb. *Animal dismemberment* on the Overkill page turns it on or off;
  there is nothing else to tune.
- **Three starting points, redone.** *Realistic* and *Rockstar* now take limbs off far less often, and the new *Overkill*
  tuning is the goriest, though still not every hit takes something. If you tuned an earlier version, your own values stay:
  pick one on the Dismemberment page to get the new ones.
- **Chance a part comes off.** How often a hit that is heavy enough really takes the part off, per
  weapon. At 100% it always does; lower it for more variety.
- **Limbs go the way they were hit.** A cut limb moves with the attack: away from the shooter or
  the blast, or along with the car that hit it. How far depends on what did it and how hard: a
  blade's cut drops, a pistol barely pushes, a heavy rifle, a fast car or a close blast throws it.
- **Loose gore stays.** *Loose gore stays* on the Bodies and blood page keeps fingers, toes, eyes, brain, skull, muscle and
  bones around for 30 seconds up to 10 minutes. It starts at the game's own time.
- **How long bodies stay, and how many.** Two new rows on the Bodies and blood page. *Bodies
  stay* keeps each body for 30 seconds up to 30 minutes, or until there are too many,
  instead of the game clearing them soon after you look away. *Most bodies at once* clears
  the oldest past a limit (5 to 100). Bodies you can see fade out rather than vanish.
  Bodies a mission needs are always left to the game. Both start at the game's own handling.
- **A clean slate when you respawn.** Bodies, the bleeding, blood and loose gore are cleared when you come back after
  dying. Mission bodies and story characters stay.
- **Room for more.** The game shuts down when scripts and mods together keep more than 400 things. Overkill raises that to
  2,000 while the game starts, for every mod, and clears its oldest bodies if room still runs low.
- **Kill cams in other mods' slow motion.** While another mod has slowed the game, your kills
  still get the kill cam: the camera plays as usual at that mod's speed, without Overkill
  changing it. Turn it off with *Kill cams during other mods' slow motion*.
- **Fixes.** Survivors can be hurt and finished off instead of shrugging off hits, and losing the head always kills.
  Loading a preset no longer opens Quick setup again. Kill cams no longer miss kills where the lost head or blast
  finishes someone a moment later. A killing shot takes the part it hit even if they were nearly dead. Bodies Overkill kept are still cleared after you switch it off.

## What's new in 1.3.0

- **Works with Kerosene.** The same `overkill.asi` now runs under VISE or under ViceHook,
  the script hook Kerosene installs. With Kerosene, Overkill's settings pages appear in
  Kerosene's menu under **Addons > Overkill**. See [Install](#install).
- **Setup guide.** The first time you play with Overkill, a window walks you through the
  main settings: what each one does, with the choice to change it as you go. Open it again
  any time from the top of the Overkill menu page. Under Kerosene the game takes no input
  while it is open; under VISE it holds the game's input as much as VISE's own menu does,
  so your character may still move.

## What's new in 1.2.0

- **Lose a hand, live on.** Someone who loses a hand or a foot now goes down bleeding and
  writhing but stays alive, for as long as the game keeps them around. Two chances on the
  main page decide who lives: one for a hand or a foot (100% by default), one for a
  forearm, calf, whole arm or whole leg (0% by default: they bleed out). Headshots that
  take the head always kill.
- **Every weapon is tuned.** What it takes to cut now depends on what hit them: each
  weapon type (pistols, revolvers, compact and full-size SMGs, shotguns, rifles,
  sniper rifles, machine guns, launchers, thrown, blades, blunt weapons, explosions,
  vehicles) and each of the game's 88 weapons can have its own damage needed for every
  body part, or simply follow its type. A new **Overkill: Weapons and gore** page
  sets it all.
- **Three ways to tune:** Simple (one setting for everything), by weapon type, or by
  weapon type with any single weapon tuned on its own.
- **Range falloff.** Hits lose strength with distance, per weapon. Shotgun pellets
  spread: past close range they no longer take anything off.
- **Limbs drop or fly.** A cut limb either drops away or is blasted off, at a chance you
  set per weapon (blades always drop it).
- **Realistic Weapons and Rockstar Weapons.** Two built-in tunings, on the Presets page.
  Realistic Weapons follows the closest real-world weapon (most guns never take a limb
  off). Rockstar Weapons, the default, keeps the same order of power on top of the
  game's own weapon damage, so every gun can cut with a heavy enough hit.
- **Tidier menus.** The kill cam page shows one kind of kill at a time (pick it at the top),
  and the long-shot settings hide behind a switch. The presets page shows one slot at a
  time. Rows for switches that are off are hidden. "Lost heads kill, lost limbs bleed out"
  left the menu: it stays on, as `FatalCuts` in `overkill.ini`.
- **The machete and the cleaver count as blades.** The game files them as blunt weapons,
  so they were tuned like clubs.
- **Focus works with Overkill.** Focus slows time again (Overkill only takes over the game's
  timer while a kill cam runs), and kill cams now work while you're in Focus: the slower
  of the two wins.
- Replaced by the weapon tuning: Explosions, Vehicles, Gunshots, Damage needed,
  Gunshot chance and the Body parts page. Your old body-part values become the Simple
  settings.

## What's new in 1.0.1

- **Your partner and story characters are safe.** Lucia or Jason (whoever you're not
  playing), anyone in your group, and the game's story characters are no longer cut, put
  in the dying state or bled out. Two switches on the main page turn this off.
- **No more deaths from spawning or reloading.** When people spawn, or the game reloads
  after you die, it sets their health directly. Overkill took that as a big hit and could
  make them bleed out. It now waits a few seconds after spawns and loading, and only acts
  on damage the game says came from a person, a vehicle, an object or an explosion.

## What's new in 1.0.0

The first full release: every part of the gore and the kill cam can now be tuned in the
in-game menu, and saved as presets.

- **Damage needed per body part.** A new **Overkill: Body parts** page sets how much of
  a ped's health one hit must remove to take each part off: a hand or foot comes off far
  easier than a whole arm or leg, or the head. Bullets follow these too.
- **Smoother slow motion.** During a kill cam the slowed world now moves every frame
  instead of in visible steps.
- **A smoother advanced kill cam.** The camera moves are blended by the game every
  frame, so the fly-in, the close-up and the drift no longer stutter.
- **Long shots done properly.** On kills past 100 m, time stays frozen while the view
  zooms down the line of fire to the victim, so their surroundings and their detailed
  model load before the camera gets there (no more rough, low-detail victim, hitch or
  sudden jump in video memory). Kills past 200 m zoom, then cut straight to them. Kill
  cams that start while you are aiming down a scope no longer show the inside of it.
- **Choose how the camera gets there.** Each kind of kill can use by distance (the
  default), fly, zoom then cut, or cut.
- **More kill cam settings in the menu:** slow-motion speed, time between kill cams,
  the long-shot distance, how long the zoom holds, how long the close-up stays frozen,
  and the fly-in speed.
- **Presets.** A new **Overkill: Presets** page saves all your settings to one of three
  slots and loads them back.
- **Edit overkill.ini while you play.** Overkill notices when the file is saved and
  offers to apply the changes, or applies them straight away (`IniChanges`). Settings
  changed in the menu no longer rewrite the rest of the file.

## What's new in 0.5.0

- **Advanced kill cam.** Time freezes the moment they die, you included; the camera flies
  from your view to a close-up of the victim's head, then their death plays out in slow
  motion before the speed comes back and the view returns to you. Each kind of kill can
  use the advanced kill cam or the basic one; headshots use the advanced one by default.
- **Kill cams on sniper kills.** Your gunshot kills get the kill cam at any distance. The
  other kills (driving, explosion, bleed-out) keep a range, now a setting (60 m by default).
- **Kill cam settings on their own page.** The VISE menu now has an **Overkill: Kill cam**
  page next to **Overkill**, so the main page is short again.

## What's new in 0.4.0

- **The finer gore everywhere.** Gunshots, vehicles and explosions all cut the exact
  piece that was hit (hand, forearm, upper arm, foot, calf, thigh, head), not the whole
  limb. Gunshots go through the game's own bullet dismemberment, with three switches
  turned on in it: a fixed dismemberment chance, full pieces instead of partial ones,
  and cuts on bodies that have been dead a while.
- **A dying state.** Someone who loses an arm or a leg, or survives a big hit, goes into
  the game's own injured state: down, conscious, crawling and writhing, bleeding out.
- **A kill cam.** Your kills can slow the game and cut to a camera sweeping round the
  victim as they die. Each kind of kill (driving, headshot, other gunshot, explosion,
  bleed-out) has its own switch, chance and length.

## How it works

Every game tick, Overkill reads the health of every ped in the world. When a ped loses
a share of their health in a single hit, Overkill finds out what did it: the weapon
of whoever hurt them (or killed them), a vehicle, or an explosion within 8 m. It looks up
that weapon's tuning (or its type's), scales the hit down for distance (range falloff),
and reads which bone the game recorded for the hit. If what is left of the hit clears
that body part's threshold, the part comes off:

| The hit | What comes off |
| --- | --- |
| An explosion within 3 m of the body that takes 75% of their health | Head, both arms and both legs |
| Any other explosion | One to three limbs, nearest first; the heavier the blast, the more of them |
| A hit on the head | The head |
| A hit on a hand, forearm, upper arm, foot, calf or thigh | That piece (and everything beyond it) |
| A hit on the torso | Nothing; a big enough hit puts them into the dying state |

Hits on fingers, toes or the face count as the nearest piece. A ped can lose more
than one piece over several hits (a hand, then a leg); nothing comes off twice. The
player is never affected.

The game's own random bullet dismemberment is held off: the weapon tuning decides
every cut.

### Weapon tuning

On **Overkill: Dismemberment**, *Tune* chooses how deep the tuning goes:

| Mode | What applies |
| --- | --- |
| All weapons together (`Simple`) | One set of settings for every weapon. |
| By weapon type (`ByType`) | Each type's own settings (or Simple, for a type without its own). |
| Each weapon (`ByWeapon`) | A weapon's own settings, else its type's, else Simple. |

Each set says whether the weapon can take body parts off at all, how much of a
person's health one hit must take for each part (head, hand, forearm, whole arm,
foot, calf, whole leg; *never* keeps it on), how much a body hit must take to put
them down to bleed out, the range falloff (full strength up to one distance, weakest
from another, and how much counts out there), and how often a heavy enough hit really
takes the part off. Pick a type with *Weapon type*, and a single weapon with
*Weapon*; changing any row gives that weapon or type its own settings, and *Different from
its type* (or *shared settings*) off undoes that.

Weapon types are the game's own weapon groups. SMGs are split into compact (the game
calls them one-handed) and full-size. Hits with no listed weapon count as Explosions,
Vehicles, or Fists and other. Animals have one on/off switch instead of tuning.

Three built-in tunings are at the top of the same page. They set guns, blasts, blades, cars and falls. A part comes off when
the hit is heavy enough, and then only by chance:

| | Realistic | Rockstar (default) | Overkill |
| --- | --- | --- | --- |
| Small pistols and SMGs (.22, .32, .38) | Never cut | A hand or foot, 15% | Most parts, 50% |
| 9 mm and .45 pistols and SMGs | Never cut | Up to the elbow or knee, 20% | Every part, 60% |
| Magnums (.357, .44, .50) | A hand, 10% | Every part, 35% | Every part, 80% |
| Assault rifles, LMGs (5.56, 7.62x39) | A hand or foot, 10% | Every part, 25% | Every part, 60% |
| Battle and sniper rifles (7.62 NATO, .308) | Hands, feet, forearms, calves, the head, 25% | Every part, 40% | Every part, 80% |
| .50 anti-materiel | Every part, 70% | Every part, 85% | Every part, 95% |
| Shotguns, up close only | Hands, feet, forearms, calves, the head, 35 to 40% | Every part, 60 to 70% | Every part, 85 to 90% |
| Explosives | Everything, 80% | Everything, 90% | Everything |
| Machete, cleaver | A hand or forearm, 30% | Every part but the thigh, 50% | Every part but the thigh, 90% |
| Knives | Never cut | Never cut | A hand, 50% |
| Sledgehammer | Never cut | The head, 30% | The head, 70% |
| Other blunt weapons, fists, flash and fire | Never cut | Never cut | Never cut |
| Hit by a car | Only at very high damage, 30% | At high damage, 50% | From solid hits, 80% |

Jason and Lucia can have a tuning of their own: turn on *Separate tuning* on the *Jason and Lucia* page.

A hard car hit on the body takes the limb nearest to the bumper. In automatic fire every bullet gets its own chance.

Shotguns lose all cutting power past close range (Realistic: full to 3 m, nothing past
12 m; sawn-off shorter, long-barrel longer). Other guns lose part of it: pistols and SMGs
from 15 to 60 m, rifles from 50 to 300 m, battle rifles from 75 to 400 m, the .50 from
200 to 1000 m (Rockstar and Overkill are gentler).

### What happens next

| Lost | Result |
| --- | --- |
| The head, or the whole body | Dead at once. No more headless runners. |
| A hand or a foot | Down in the game's injured state: conscious, crawling and writhing, bleeding, but alive (`SurviveHandFoot`, 100% by default). |
| A larger piece of an arm or a leg, or badly hurt | Down in the game's injured state, bleeding out over 15 seconds, with blood spreading underneath (unless `SurviveLimb` lets them live; never after losing a whole leg). Nobody gets back on their feet. |

Wherever a body lands after a cut, the game's blood pools spread on the floor around
it: the most for a whole-body burst, less for a single piece.

### Kill cam

When you kill someone by driving into them, shooting them or blowing them up, Overkill
can cut to a kill cam. There are two kinds:

- **Basic:** the game slows to 0.15x and a camera sweeps round the victim and pushes in as
  they die, then eases back to your view as normal speed returns.
- **Advanced:** time freezes the moment they die, you included. The camera flies from
  your view to a close-up of their head (longer flights for longer shots), holds for a
  beat, then their death plays out in slow motion as the camera drifts round them. Then
  the speed comes back and the view returns to you.

How the advanced camera gets to the victim is set per kind of kill:

- **By distance** (default): it flies in. On long shots (past 100 m by default) time stays
  frozen while the view first zooms down the line of fire to them, so their area and
  their detailed model load before the camera arrives.
- **Fly:** always flies from your view.
- **Zoom, then cut:** zooms down the line of fire, then cuts to the close-up.
- **Cut:** straight to the close-up.

Kills past 200 m always zoom, then cut, so only the one place has to load.

Gunshot kills (headshots and others, sniper kills included) count at any distance.
Driving, explosion and bleed-out kills count within the kill cam range (60 m by default).
Each kind of kill has its own switch, style, chance and length:

| Kill | Default | Style | Chance | Length |
| --- | --- | --- | --- | --- |
| Driving (you ran them down) | on | basic | 85% | 1.5 s |
| Headshot | on | advanced | 100% | 1.5 s |
| Other gunshot | on | basic | 60% | 1.5 s |
| Explosion | on | basic | 85% | 1.5 s |
| Bleed-out (a maimed ped dying near you) | off | basic | 50% | 1.5 s |

The kill cam only starts while the game is running at normal speed, and it stops at once
if anything else changes the game's speed, so it never fights another mod's slow motion
or time stop. Deaths you did not cause never start it. GTA VI has its own "Cinematic
Kill Shot" camera (in the game's settings); lower its frequency if you get both.

## Requirements

- GTA VI **1.0.2.1**, running under Larp or one of its forks (Larp More Better, for example). Other runners with VISE may work since 2.0.1, but are untested.
- [**VISE**](https://github.com/letilav0/VISE/releases/latest), installed separately. Its own installer includes the VISE menu, where
  Overkill's settings are, and the overlay the setup needs. Overkill 2.0 was tested with VISE 0.9.9 on Larp More Better 0.8.1.
- Overkill checks the game code it calls at startup. On any other build it turns
  itself off and logs why, instead of risking a crash.
- Don't run it together with GoreVI: both switch on the same parts of the game's
  bullet dismemberment.

Kerosene is not supported in 2.0.

## Install

1. Install [VISE](https://github.com/letilav0/VISE/releases/latest) if you don't have it, with the VISE menu.
2. Close the game. If you want to be careful, copy your saves somewhere safe first (Larp More Better keeps them in `data\<number>\saves`).
3. **Coming from an older Overkill? Start fresh:** delete the old `overkill.asi` **and** `overkill.ini` from the `plugins` folder.
   Your old settings and presets go with them; keep a copy if you want to look something up.
4. Download the latest `OverkillVI` zip from [Releases](https://github.com/WinterMeat/OverkillVI/releases/latest) and copy
   `overkill.asi` and `overkill.ini` into VISE's `plugins` folder, next to your runner's `.exe` (for Larp More Better: `bin\plugins`).
5. Start the game and load in. **Go through the setup** when it opens, about 20 seconds after you start playing. *Gore on you* and *Wounds* are off
   until you turn them on there. If it does not open: VISE menu > **Extensions & Custom Menus > Overkill > Quick setup**.

The log (`vise.log`, next to the runner's `.exe`) should contain:

```text
overkill 2.0.1: dismemberment signatures verified; tuning=ByWeapon kill_cam=1 dying=1
```

## Known issues

2.0 changes a lot and has mostly been played on one PC, so there will be bugs.

- *Gore on you* gives you a fresh body behind a black screen when you respawn after losing limbs. The health bars may look wrong for a moment
  after that. This is the newest and least tested part: back up your saves before you use it, or leave it off.
- Loading a starting point can cause a short stutter.
- If the game runs slowly after you browse weapons in the VISE menu, turn off *Live Hover Previews* there. That is not Overkill.

Found one? Turn on *Write details to the log* (**Overkill: Presets and files**), make it happen again, and
[open an issue](https://github.com/WinterMeat/OverkillVI/issues) with your `vise.log`, your runner and VISE version, and what you were doing.

## Updating from Quicksilver

Quicksilver World Controls 0.3.0 to 0.4.1 had Overkill built in. If you used that, you can
keep it or remove it: when both are installed, `overkill.asi` does the work and the
built-in copy stands down (no double cuts or double blood), and both use the same
`plugins\overkill.ini`. `vise.log` then shows:

```text
[INFO] overkill (bundled): standalone overkill.asi is loaded; the bundled copy stands down
```

## Settings

Open the VISE menu (F4 or Insert) and go to **Extensions & Custom Menus > Overkill**;
that page turns each feature on or off, and each has a page for its details:

| Page | What is there |
| --- | --- |
| **Overkill** | Quick setup, Dismemberment, Wounds, Gore on you, Kill cam. |
| **Overkill: Dismemberment** | The three starting points, animals, and [weapon tuning](#weapon-tuning). |
| **Overkill: Jason and Lucia** | Your own bleed-out time and dismemberment tuning. |
| **Overkill: Injuries** | Who survives a lost limb, how long bleeding out takes, crawling. |
| **Overkill: Crashes and impacts** | Extra damage, getting out of moving cars, and what impacts take off. |
| **Overkill: Bodies and blood** | How long bodies and loose gore stay, body limit, blood pools. |
| **Overkill: Kill cam** | Settings for each kind of kill, range, slow motion. |
| **Overkill: Presets and files** | Presets, edits to `overkill.ini`, the log. |

On the impacts page, **Impact** picks which one the rows below it change: hitting the ground or walls, inside a crashing
car, or hit by a car. Each has its own settings (`Type.WorldImpacts`, `Type.OccupantCrashes`, `Type.Vehicles` in
`overkill.ini`, saved with presets), separate from your guns however those are tuned. **Reset this impact** restores its
defaults. An impact that can't tell which body part hit uses the **Body hit causes bleed-out** row.

The top row, **Quick setup**, goes through the settings of every page
(keyboard: arrows, Enter, Backspace, Esc; pad: d-pad, A, B). It opens by itself the first
time you play, until you finish or close it once (`SetupDone` in `overkill.ini`).
Changes apply immediately and are saved to `overkill.ini` beside `overkill.asi`. Left and right change a value.
Editing `overkill.ini` while the game runs works
too: by default the Overkill page asks whether to apply the edits (see `IniChanges`).

**Presets:** on **Overkill: Presets and files**, pick one of three slots, then save your settings to it or load it. A preset
holds every Overkill setting from all pages. Slots are kept in `overkill.ini` as `[preset1]` to `[preset3]`, so they can be
copied or shared too.

| Setting | INI key | Default | What it does |
| --- | --- | --- | --- |
| Dismemberment | `Dismemberment` | `true` | Whether body parts can come off at all, by Overkill or by the game's own bullet cuts. Nothing else depends on it. Older files say `Enabled`: still read when this key is missing. |
| Tune | `Tuning` | `ByWeapon` | `Simple`, `ByType` or `ByWeapon`: see [Weapon tuning](#weapon-tuning). |
| Simple settings | `Simple` | head 0.50, hand 0.10, forearm 0.20, upper arm 0.35, foot 0.10, calf 0.20, thigh 0.35, body 0.50 | One set for every weapon (Simple mode, and anything without its own). |
| A type's settings | `Type.<Type>` (`Type.Pistols`, `Type.CompactSMGs`, `Type.Shotguns`...) | Rockstar | `inherit` (use Simple), or its own settings. |
| A weapon's settings | `Weapon.<Name>` (`Weapon.Girardi ES9`...) | Rockstar | `inherit` (use its type), or its own settings. |
| Survive losing a hand or foot | `SurviveHandFoot` | `100` | Percent chance someone who loses a hand or a foot stays alive, down and writhing. |
| Survive losing an arm or lower leg | `SurviveLimb` | `0` | Percent chance for a forearm, calf or whole arm. The rest bleed out (`BleedOutSeconds`), and so does anyone who loses a whole leg. |
| (INI only) | `FatalCuts` | `true` | On: a hit in the head or the heart (upper chest) or a burst kills at once. Any other hit that would kill leaves them down, screaming and bleeding out: nothing but the head or heart ends it for the first 5 seconds. A lost hand, foot or limb puts them down to live on or bleed out. In a vehicle, people die as the game says. Off: the game decides, and people may keep standing after losing a piece. Losing your own head always kills you. |
| Time to bleed out | `BleedOutSeconds` | `15` | Seconds from losing a body part, or a heavy body hit, to death (2 to 120). |
| Animals take body parts off | `AnimalDismemberment` | `true` | Whether animal attacks take body parts off. |
| Wounds | `Wounds` | `false` | Weapons, explosions, vehicles, hard impacts and animals all leave the game's own wounds on the part they hit. Works with *Dismemberment* off too. People only, never story characters. On you and your companion as *Gore on you* says: never, only from the killing blow, or from every hit; they come off the way the game always does it. Crashes, falls and cars leave them only when they take 15% of full health or more. |
| Time to bleed out (Jason and Lucia) | `YourBleedOutSeconds` | `0` | The same for you and your companion (1 to 120). `0` uses `BleedOutSeconds`. |
| Separate tuning | `YourTuning` | `false` | Jason and Lucia go by their own dismemberment tuning, set on the *Jason and Lucia* page: a starting point, then every weapon and impact. It starts as a copy of everyone else's. Saved as `Your.Type.<Type>` and `Your.Weapon.<Name>`. |
| Gore on you | `PlayerGore` | `Off` | Dismemberment and wounds on you and your companion. `OnDeath`: the killing blow takes what it hit. `LikeNPCs`: every hit counts, by the same tuning as everyone else or your own (`YourTuning`), and a lost limb bleeds out: you go down limp and screaming (no crawling: the game keeps that from the player). Without a right hand you hold no weapon, without a left one none that takes both. The game makes enemy bullets weaker on you; for gore they count as hard as on NPCs (not shotguns). This is for gore only: you lose no extra health. The bullet that kills you also takes what it hit. After the respawn a whole body takes over behind a black screen. |
| Injured people crawl and writhe | `DyingState` | `true` | Off: maimed peds lie limp while they bleed out. |
| (INI only) | `DyingInjuryLevel` | `5` | The game's injury level held while dying (0 to 6). |
| Extra damage from falls and hard hits | `WorldImpactDamage` | `true` | Extra injury from hard landings and crashes when the game's own damage is too light, including after being thrown out. Flying through the air alone doesn't hurt. |
| Amount | `WorldImpactStrength` | `1` | How much that extra injury hurts outside a car: 1 is full strength, 0 adds none. |
| Extra damage inside crashing cars | `OccupantImpactStrength` | `0.35` | The same for people inside a crashing car: lighter by default, because the car protects them. |
| Only impacts harder than | `ImpactMinSpeed` | `8` | How sudden a stop must be to count as a hard hit. Metres per second in the INI (8 is about 29 km/h), km/h in the menu. Braking and small bumps never count. |
| Keep the car's speed | `PreserveExitMomentum` | `true` | Someone getting out of a moving car keeps its speed for a moment instead of stopping dead. Being thrown out in a crash is left to the game. |
| Impact | `Type.WorldImpacts`, `Type.OccupantCrashes`, `Type.Vehicles` | built-in | Limb settings for each kind of impact, separate from your guns in every tuning mode. `inherit` uses the built-in default. |
| Kill cam | `KillCam` | `true` | Master switch for the kill cam: off means no slowdown and no camera. |
| Range, except gunshots | `KillCamRange` | `60` | How far away a driving, explosion or bleed-out kill can be: 30, 60, 100, 200 or 500 m (INI: 10 to 2000). Gunshot kills count at any distance. |
| Kill type, then *Use the kill cam* | `KillCamDriving`, `KillCamHeadshot`, `KillCamGunshot`, `KillCamExplosion`, `KillCamBleedOut` | see [Kill cam](#kill-cam) | Which kills set it off. |
| Freeze time and fly to them (the advanced kill cam) | `KillCam<Kind>Advanced` | headshots `true`, others `false` | Advanced: time freezes, the camera flies in, then slow motion. Basic: the quicker slow-motion sweep. |
| Camera path | `KillCam<Kind>Approach` | `Auto` | How the advanced camera gets to the victim. `Auto` (by distance): flies, and past the long-shot distance first zooms down the line of fire while their area loads. `Fly`: always flies. `Zoom`: zooms down the line of fire, then cuts. `Cut`: straight to the close-up. Kills past 200 m always zoom, then cut. |
| Chance | `KillCam<Kind>Chance` | see [Kill cam](#kill-cam) | How likely it is for that kind of kill: 0, 10, 25, 50, 75, 90 or 100%. |
| Length | `KillCam<Kind>Seconds` | `1.5` | How long it stays on the victim: 0.75, 1, 1.5, 2, 3, 4 or 5 seconds (INI: 0.3 to 6). |
| Slow motion speed | `KillSlowMoSpeed` | `0.15` | Game speed during the kill cam: 5, 10, 15, 20, 25, 35 or 50% (INI: 0.05 to 0.9). |
| Long shots start at | `KillCamLongShotDistance` | `100` | From this distance the victim's area loads in full detail, the close-up stays frozen longer, and the `Auto` approach first zooms to them: 50, 75, 100, 150 or 200 m, or off (`0`). Kills past 200 m always count as long shots. |
| Pause on the zoom | `KillCamLongShotHold` | `0.45` | Seconds the zoom holds before the camera moves; farther shots hold up to twice this: 0.2, 0.3, 0.45, 0.6, 0.8 or 1 (INI: 0.1 to 2). |
| Pause on the close-up | `KillCamCloseUpFreeze` | `0.8` | Seconds time stays frozen on the close-up after a long shot: 0.3, 0.5, 0.8, 1.2, 1.6 or 2 (INI: 0.1 to 3). |
| Fly-in speed | `KillCamFlySpeed` | `1` | How fast the camera flies in: x0.5, x0.75, x1, x1.5 or x2 (INI: 0.25 to 4). |
| (INI only) | `KillSlowMoSeconds` | `0.65` | Shortest slow-motion hold, in seconds. |
| (INI only) | `KillSlowMoRecover` | `0.25` | Seconds to ease back to normal speed. |
| Also during other slow motion | `KillCamDuringOtherSlowMo` | `true` | Kill cams also play while another mod has changed the game's speed. The camera shows the kill as usual, but the game keeps that mod's speed: Overkill does not change it, and the advanced kill cam does not freeze time first. Off: no kill cams then. |
| Time between kill cams | `KillSlowMoCooldown` | `2` | Seconds before the next kill cam can start: 0, 1, 2, 3, 5 or 10 (INI: 0 to 30). |
| Blood pools from lost body parts | `BloodPools` | `true` | Blood on the floor where cut bodies land, and under those bleeding out. |
| Bodies stay | `BodyTime` | `0` | How long a body lies where it fell, in seconds: 30 seconds, 1, 2, 5, 10 or 30 minutes (INI: 1 to 3600). `0`: as long as the game keeps it. `-1`: until *Most bodies at once* clears it. With a time set, Overkill takes each body over from the game's clean-up and clears it itself, fading it out if you can see it. Bodies a mission needs are always left to the game. |
| Most bodies at once | `MaxBodies` | `0` | Past this many bodies the oldest are cleared first: 5, 10, 20, 30, 50, 75 or 100. `0`: no limit of your own; with a time set above, Overkill still keeps no more than 40, so the game always has room to spawn people. |
| Loose gore stays | `GoreTime` | `0` | How long loose fingers, toes, eyes, brain, skull, muscle and bones stay, in seconds: 30 seconds, 1, 2, 5 or 10 minutes (INI: up to 600). `0`: as long as the game keeps them (5 to 14 seconds). Applies to new gore only. |
| (INI only) | `BloodAmount` | `6` | Pools for a whole-body burst (1 to 20); a single piece leaves fewer. |
| (INI only) | `FullLimbs` | `true` | Bullets take the whole piece they hit, not a partial cut. |
| (INI only) | `PostMortem` | `true` | Bullets can still cut bodies that have been dead a while. |
| (INI only) | `ExplosionRadius` | `8.0` | How close an explosion must be to count, in metres. |
| (INI only) | `DirectBlastRadius` | `3.0` | A heavy explosion (75% of health) this close, in metres, tears the whole body apart. |
| Write details to the log | `Logging` | `false` | Writes one line per cut, per kill cam, per landing and per bleed-out to `vise.log`. |
| When overkill.ini is edited | `IniChanges` | `Ask` | What happens when you edit `overkill.ini` by hand while the game runs. `Ask`: rows at the top of the Overkill page offer to apply the edits now, to always apply them, or to stop asking. `Always`: edits apply as soon as the file is saved. `Off`: edits wait until you reload scripts. |

A tuning in the INI is one line: `cut` or `nocut`, each part's share of max health
(`head=0.30`, or `never`), `torso=` for the bleed-out, `falloff=15-60:0.50` (full
strength to 15 m, 50% from 60 m on) or `falloff=off`, and `chance=1.00` (how often a
heavy enough hit takes the part off). `drop=` from older versions is no longer used. For example:

```ini
Tuning=ByWeapon
Type.Shotguns=cut head=0.25 hand=0.10 forearm=0.15 upperarm=0.30 foot=0.10 calf=0.15 thigh=0.35 torso=0.35 falloff=5-15:0.00 chance=0.80
Weapon.Girardi ES9=inherit
```

`Explosions`, `Vehicles`, `Gunshots`, `HealthShare`, `GunshotChance`, `PartThresholds` and
`Cut<Part>` from 1.0 are no longer used (the old body-part values become `Simple` the
first time). `OnlyHitLimb`, `PreciseCuts` and `TorsoBurstShare` from older versions are
not used either.

With logging on, it looks like:

```text
[INFO] overkill: Duke 556 (Rifles, 14 m) took 150 of 150 health (100% counted, bone 0x34C53E77) -> head thrown (push 2.9 -1.7 0.7): accepted
[INFO] overkill: headshot kill, advanced kill cam (0.15x)
[INFO] overkill: Vehicles (3 m) took 100 of 150 health (67% counted, bone 0x3314F242) -> left calf thrown (push 3.4 0.6 1.4): accepted
[INFO] overkill: lost a leg, dying state (crawl and bleed out) over 15s
[INFO] overkill: body landed 0.43s after the cut (limb, 1 part(s), height 0.10) -> blood=1
[INFO] overkill: bled out
```

## Build

You need Visual Studio 2022 with the C++ x64 tools. Run `build.bat`; it produces
`overkill.asi`. The main logic is in `overkill_core.hpp`, with collision policy in
`impact_rules.hpp` and its game adapter in `vehicle_impacts.hpp`;
`overkill.cpp` wraps as a VISE plugin, a ViceHook script and a Kerosene addon. The VISE
SDK headers and Overkill's own declarations of the Kerosene addon ABI are in `include/`.

`python tests/test_body_management.py` builds and runs the isolated protection/body-management,
collision-policy, real vehicle-adapter crash replay and configuration-path checks. The replay replaces
the native boundary; it does not launch the game.
VISE hot reloads use the main plugins folder's INI, so settings persist across reloads and restarts.

## Integration APIs

The [gore API](docs/gore-api.md) exposes a small public C header for third-party callers. Compatible
revision 2 applies the normal survivor aftermath to accepted `bite()` cuts by default; callers can
detect support before scheduling their own tasks.

## Credits

See [CREDITS.md](CREDITS.md). In short: the dismemberment request layout comes from
the fxceless/bbc-mods chainsaw research, by way of
WinterMeat's fork of ApolloVulpez's
[QuicksilverVI](https://github.com/ApolloVulpez/QuicksilverVI), which also supplied the ragdoll request.
The three bullet-dismemberment switches were found by Ridz in GoreVI; Overkill writes
them anew against the game's code. VISE is by letilav0 and contributors.

## License

GPL-3.0-only (see [LICENSE](LICENSE)). The VISE SDK headers in `include/` keep their
MIT license ([LICENSES/VISE-MIT.txt](LICENSES/VISE-MIT.txt)).

This is an unofficial single-player community mod. It is not affiliated with or
endorsed by Rockstar Games or Take-Two. It contains no game code or assets.
